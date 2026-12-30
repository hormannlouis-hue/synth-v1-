#include "WtGen.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <mutex>

namespace wts::wtgen
{
namespace
{
    using C = std::complex<double>;
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kH = 1023;           // highest harmonic of a base frame
    using Spec = std::vector<C>;        // index = harmonic number (0 unused), time = sum Re(c_h * exp(i 2 pi h n / N))

    struct Rng   // mulberry32
    {
        uint32_t s;
        explicit Rng (uint32_t seed) : s (seed) {}
        double next() { s += 0x6D2B79F5u; uint32_t z = s; z = (z ^ (z >> 15)) * (z | 1u); z ^= z + (z ^ (z >> 7)) * (z | 61u); return ((z ^ (z >> 14)) >> 0) / 4294967296.0; }
    };

    // evaluates a time formula x(p), p in [0,1), on an oversampled grid and reads the harmonics back by FFT (no aliasing from the formula)
    Spec specFromFormula (const std::function<double (double)>& fn)
    {
        const int M = 16384;
        std::vector<C> a ((size_t) M);
        for (int n = 0; n < M; ++n) a[(size_t) n] = { fn ((double) n / M), 0.0 };
        fft (a, false);
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h) c[(size_t) h] = 2.0 * a[(size_t) h] / (double) M;
        return c;
    }

    // alignment: rotate (time-shift) spectrum b so that its fundamental has the phase of a's
    void alignTo (const Spec& a, Spec& b)
    {
        if (std::abs (a[1]) < 1e-9 || std::abs (b[1]) < 1e-9) return;
        const double d = std::arg (a[1]) - std::arg (b[1]);
        for (int h = 1; h <= kH; ++h) b[(size_t) h] *= std::polar (1.0, d * h);
    }

    Spec morph (const Spec& a, const Spec& b, double t)       // magnitude linear, phase along the shortest arc
    {
        Spec o ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double ma = std::abs (a[(size_t) h]), mb = std::abs (b[(size_t) h]);
            const double pa = std::arg (a[(size_t) h]), pb = std::arg (b[(size_t) h]);
            double d = pb - pa; while (d > kPi) d -= 2 * kPi; while (d < -kPi) d += 2 * kPi;
            const double ph = (ma > 1e-12 && mb > 1e-12) ? pa + d * t : (ma > mb ? pa : pb);
            o[(size_t) h] = std::polar (ma + (mb - ma) * t, ph);
        }
        return o;
    }

    inline C sinePh (double amp) { return C (0.0, -amp); }                                                       // sin-phase harmonic coefficient

    double frac (double x) { return x - std::floor (x); }
    double foldTri (double u) { return (2.0 / kPi) * std::asin (std::sin (kPi * 0.5 * u)); }       // triangle fold into [-1,1]

    // ---- table definitions -------------------------------------------------------------------------------------------
    struct Def { const char* name; std::function<Spec (double t)> frame; };

    Spec tilt (double a0, double a1, double t)
    {
        const double a = a0 + (a1 - a0) * t;
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinePh (std::pow ((double) h, -a));
        return c;
    }
    Spec formant (double c1a, double c1b, double c2a, double c2b, double w, double t)
    {
        const double f1 = c1a + (c1b - c1a) * t, f2 = c2a + (c2b - c2a) * t;
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double g1 = std::exp (-0.5 * std::pow ((h - f1) / (w * (1.0 + 0.1 * f1)), 2.0));
            const double g2 = 0.7 * std::exp (-0.5 * std::pow ((h - f2) / (w * (1.0 + 0.1 * f2)), 2.0));
            c[(size_t) h] = sinePh ((0.08 + g1 + g2) / std::pow ((double) h, 0.6));
        }
        return c;
    }
    Spec oddEven (double evenFrom, double evenTo, double exp0, double exp1, double t)
    {
        const double e = evenFrom + (evenTo - evenFrom) * t, a = exp0 + (exp1 - exp0) * t;
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h) c[(size_t) h] = sinePh (((h & 1) ? 1.0 : e) / std::pow ((double) h, a));
        return c;
    }
    Spec pulse (double w0, double w1, double soft, double t)
    {
        const double w = w0 + (w1 - w0) * t;
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h)
            c[(size_t) h] = std::polar ((2.0 / (kPi * h)) * std::sin (kPi * h * w) / std::pow ((double) h, soft), -kPi * h * w);   // pulse of width w, centred
        return c;
    }
    Spec skewTri (double s0, double s1, double t)
    {
        const double s = s0 + (s1 - s0) * t;
        return specFromFormula ([s] (double p) { return p < s ? -1.0 + 2.0 * p / s : 1.0 - 2.0 * (p - s) / (1.0 - s); });
    }
    Spec fold (int kind, double g0, double g1, double bias, double t)
    {
        const double g = g0 + (g1 - g0) * t;
        return specFromFormula ([=] (double p)
        {
            const double base = kind == 0 ? std::sin (2 * kPi * p) : (kind == 1 ? 2.0 * p - 1.0 : (p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p));
            return foldTri (g * base + bias);
        });
    }
    Spec pm (int car, int mod, double i0, double i1, double t)
    {
        const double I = i0 + (i1 - i0) * t;
        return specFromFormula ([=] (double p) { return std::sin (2 * kPi * car * p + I * std::sin (2 * kPi * mod * p)); });
    }
    Spec comb (int n, double t)           // all harmonics -> only multiples of n (plus the fundamental, fading)
    {
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double keep = (h % n == 0) ? 1.0 : (h == 1 ? 1.0 - 0.6 * t : 1.0 - t);
            c[(size_t) h] = sinePh (keep / (double) h);
        }
        return c;
    }
    Spec randomSpec (Rng& r, double tiltA, double gate)
    {
        Spec c ((size_t) (kH + 1), C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double on = (r.next() < gate || h <= 2) ? 0.25 + 0.75 * r.next() : 0.0;
            c[(size_t) h] = std::polar (on / std::pow ((double) h, tiltA), 0.35 * kPi * (r.next() - 0.5) * (h > 8 ? 1.0 : 0.0));
        }
        return c;
    }
    Spec grit (const Spec& base, const std::vector<double>& rndPhase, double a0, double a1, double t)
    {
        Spec o ((size_t) (kH + 1), C (0, 0));
        const double a = a0 + (a1 - a0) * t;
        for (int h = 1; h <= kH; ++h) o[(size_t) h] = std::polar (std::pow ((double) h, -a), -0.5 * kPi + t * rndPhase[(size_t) h]);
        (void) base;
        return o;
    }

    const char* const kNames[kNumTables] = {
        "Tilt Open", "Tilt Close", "Formant A-O", "Formant E-I", "Formant Wide", "Formant Narrow",
        "Saw to Square", "Square to Hollow", "Pulse Narrowing", "Pulse Soft", "Skew Ramp",
        "Fold Sine", "Fold Saw", "Fold Tri Bias", "PM 1-1", "PM 1-2", "PM 2-3",
        "Comb 2", "Comb 3", "Comb 4",
        "Morph A", "Morph B", "Morph C", "Morph D", "Morph E", "Morph F",
        "Grit 1", "Grit 2", "Grit 3", "Grit 4" };
}

const char* tableName (int index) { return kNames[std::max (0, std::min (index, kNumTables - 1))]; }

void generate (int index, uint32_t seed, std::vector<float>& frames)
{
    index = std::max (0, std::min (index, kNumTables - 1));
    frames.assign ((size_t) kFrames * kFrameLen, 0.0f);
    Rng rng (seed * 2654435761u + (uint32_t) index * 40503u + 17u);

    // per-table random material (keyframes / phases) is drawn once, before the frame loop
    std::vector<Spec> keys;
    std::vector<double> rph ((size_t) (kH + 1), 0.0);
    if (index >= 20 && index <= 25)
    {
        const double tiltA = 0.8 + 0.25 * (index - 20) * 0.5, gate = 0.35 + 0.1 * ((index - 20) % 3);
        for (int k = 0; k < 4; ++k) { keys.push_back (randomSpec (rng, tiltA, gate)); if (k) alignTo (keys[(size_t) k - 1], keys.back()); }
    }
    if (index >= 26) for (int h = 1; h <= kH; ++h) rph[(size_t) h] = (rng.next() - 0.5) * 2.0 * kPi * (index == 26 ? 0.4 : 1.0);

    for (int f = 0; f < kFrames; ++f)
    {
        const double t = (double) f / (kFrames - 1);
        Spec c;
        switch (index)
        {
            case 0:  c = tilt (0.75, 2.0, t); break;
            case 1:  c = tilt (2.0, 0.75, t); break;
            case 2:  c = formant (3, 12, 9, 18, 1.4, t); break;
            case 3:  c = formant (5, 3, 14, 22, 1.2, t); break;
            case 4:  c = formant (4, 16, 10, 8, 2.8, t); break;
            case 5:  c = formant (2, 9, 12, 26, 0.7, t); break;
            case 6:  c = oddEven (1.0, 0.0, 1.0, 1.0, t); break;
            case 7:  c = oddEven (0.0, 1.0, 1.0, 2.0, t); break;
            case 8:  c = pulse (0.5, 0.04, 0.0, t); break;
            case 9:  c = pulse (0.5, 0.15, 0.5, t); break;
            case 10: c = skewTri (0.5, 0.02, t); break;
            case 11: c = fold (0, 1.0, 7.0, 0.0, t); break;
            case 12: c = fold (1, 1.0, 5.0, 0.0, t); break;
            case 13: c = fold (2, 1.0, 6.0, 0.35, t); break;
            case 14: c = pm (1, 1, 0.0, 6.0, t); break;
            case 15: c = pm (1, 2, 0.0, 6.0, t); break;
            case 16: c = pm (2, 3, 0.0, 5.0, t); break;
            case 17: c = comb (2, t); break;
            case 18: c = comb (3, t); break;
            case 19: c = comb (4, t); break;
            case 20: case 21: case 22: case 23: case 24: case 25:
            {
                const double x = t * 3.0; const int k = std::min (2, (int) x);
                c = morph (keys[(size_t) k], keys[(size_t) k + 1], x - k);
                break;
            }
            default: c = grit (Spec(), rph, 0.9 + 0.3 * (index - 26), 1.6 + 0.2 * (index - 26), t); break;
        }
        // frame: DC and Nyquist zero, harmonics 1..kH; NO sigma here: WavetableSet::buildFromFrames applies the Lanczos sigma exactly once per
        // mip level (Neon review: the old code smoothed twice at level 0, sinc^2 instead of sinc).
        std::vector<C> a ((size_t) kFrameLen, C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const C v = c[(size_t) h] * 0.5;
            a[(size_t) h] = v; a[(size_t) (kFrameLen - h)] = std::conj (v);
        }
        fft (a, true);
        // gain from the smoothed frame (what WavetableSet level 0 will actually contain: one Lanczos sigma), applied to the raw frame
        std::vector<C> sm ((size_t) kFrameLen, C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double x = (double) h / (double) (kH + 1);
            const C v = c[(size_t) h] * (std::sin (kPi * x) / (kPi * x)) * 0.5;
            sm[(size_t) h] = v; sm[(size_t) (kFrameLen - h)] = std::conj (v);
        }
        fft (sm, true);
        double sum2 = 0.0, pk = 0.0;
        for (auto& v : sm) { sum2 += v.real() * v.real(); pk = std::max (pk, std::abs (v.real())); }
        const double rms = std::sqrt (sum2 / kFrameLen);
        const double sc = rms > 1e-12 ? std::min (0.5 / rms, 0.98 / pk) : 0.0;     // common RMS 0.5, never above 0.98 peak
        for (int n = 0; n < kFrameLen; ++n) frames[(size_t) f * kFrameLen + (size_t) n] = (float) (a[(size_t) n].real() * sc);
    }
}

// ---------------------------------------------------------------------------------------------------- bank "Core"
namespace
{
    using Mag = std::vector<double>;            // partial levels, index = harmonic number (0 unused)

    Mag magOf (const Spec& c) { Mag m ((size_t) (kH + 1), 0.0); for (int h = 1; h <= kH; ++h) m[(size_t) h] = std::abs (c[(size_t) h]); return m; }
    template <class F> Mag mags (F f) { Mag m ((size_t) (kH + 1), 0.0); for (int h = 1; h <= kH; ++h) m[(size_t) h] = f ((double) h); return m; }
    double fadeDb (double s, double range = 60.0) { return s >= 1.0 ? 1.0 : std::pow (10.0, -range * (1.0 - std::max (0.0, s)) / 20.0); }     // level runs evenly in dB
    double bump (double h, double c, double w) { const double x = (h - c) / w; return std::exp (-0.5 * x * x); }

    struct Core { const char* name; int frames; bool flat; };     // flat: the phase vector is searched for a low peak (all frames together), otherwise plain sine phase
    const Core kCore[kNumCore] = {
        { "Basic Shapes", 4, false }, { "Tilt Open", 32, true }, { "Formant A-O", 32, true }, { "Formant E-I", 32, true }, { "Saw to Square", 32, false }, { "Square to Hollow", 32, false },
        { "Pulse Narrowing", 32, true }, { "PM 1-2", 32, true }, { "PM 2-3", 32, true }, { "Comb 2", 32, false }, { "Comb 4", 32, true }, { "Morph B", 32, true },
        { "Phase Dispersed Saw", 64, false }, { "Analog Warmth", 32, false }, { "Vocal A-E-I-O-U", 32, true }, { "Wavefold Smooth", 32, true }, { "Comb Glide", 32, false },
        { "Harmonic Stack", 32, false }, { "Metallic Bell", 32, true }, { "Reed Nasal", 32, true }, { "Bowed String", 32, true }, { "Spectral Glass", 64, true } };

    // One phase vector for all frames with a low peak in every one of them: clip, keep the phases of the clipped wave, repeat (the usual crest factor iteration,
    // own implementation; the frames vote with their excess peak). Levels are never touched. Message thread, about 0.1 s.
    std::vector<double> flatPhases (const std::vector<Mag>& m)
    {
        const int nF = (int) m.size(); std::vector<double> ph ((size_t) (kH + 1), -0.5 * kPi);
        for (int h = 1; h <= kH; ++h) ph[(size_t) h] = -0.5 * kPi - kPi * std::fmod (h * (h - 1.0) / 16.0, 2.0);
        std::vector<double> best = ph; double bestPeak = 1e9;
        for (int it = 0; it < 140; ++it)
        {
            std::vector<C> vote ((size_t) (kH + 1), C (0, 0)); double worst = 0;
            for (int k = 0; k < 16; ++k)
            {
                const Mag& a = m[(size_t) (k * (nF - 1) / 15)]; std::vector<C> x ((size_t) kFrameLen, C (0, 0));
                for (int h = 1; h <= kH; ++h) { const C v = std::polar (0.5 * a[(size_t) h], ph[(size_t) h]); x[(size_t) h] = v; x[(size_t) (kFrameLen - h)] = std::conj (v); }
                fft (x, true); double e = 0, pk = 0; for (auto& v : x) { e += v.real() * v.real(); pk = std::max (pk, std::abs (v.real())); }
                const double rms = std::sqrt (e / kFrameLen), crest = pk / rms, lim = rms * std::max (1.45, 0.8 * std::min (crest, 2.2)); worst = std::max (worst, crest);
                for (auto& v : x) v = { std::max (-lim, std::min (lim, v.real())) / rms, 0.0 };
                fft (x, false); const double w = std::pow (crest, 12.0);
                for (int h = 1; h <= kH; ++h) vote[(size_t) h] += w * x[(size_t) h];
            }
            if (worst < bestPeak) { bestPeak = worst; best = ph; }
            for (int h = 1; h <= kH; ++h) if (std::abs (vote[(size_t) h]) > 1e-9) ph[(size_t) h] = std::arg (vote[(size_t) h]);
        }
        return best;
    }

    Mag vocal (double t)
    {
        // formants 1..3 as harmonic numbers of a C3 (about 131 Hz), vowels A E I O U
        static const double k[5][3] = { { 5.6, 8.4, 18.8 }, { 4.1, 14.1, 19.0 }, { 2.1, 17.6, 23.0 }, { 4.4, 6.4, 18.5 }, { 2.3, 6.7, 17.0 } };
        const double x = t * 4.0; const int i = std::min (3, (int) x); const double u = x - i;
        double f[3]; for (int j = 0; j < 3; ++j) f[j] = k[i][j] * std::pow (k[i + 1][j] / k[i][j], u);         // the peaks MOVE, they are not crossfaded
        return mags ([&] (double h) { return (0.03 / h + bump (h, f[0], 0.8) + 0.6 * bump (h, f[1], 0.9) + 0.4 * bump (h, f[2], 1.2) + (h == 1 ? 0.35 : 0.0)) / std::pow (h, 0.3); });
    }
    Mag stack (double t)
    {
        const double x = t * 7.0;
        return mags ([&] (double h)
        {
            const int H = (int) h; const int stage = H == 1 ? 0 : H == 2 ? 1 : H == 3 ? 2 : H == 4 ? 3 : H == 6 ? 4 : H == 8 ? 5 : H == 12 ? 6 : 7;
            const double from = stage == 7 ? 3.0 : stage - 1.0, len = stage == 7 ? 4.0 : 1.4;
            return (stage == 0 ? 1.0 : fadeDb ((x - from) / len, 50.0)) / h;
        });
    }
}

const char* coreName (int index) { return kCore[std::max (0, std::min (index, kNumCore - 1))].name; }

int generateCore (int index, std::vector<float>& frames)
{
    index = std::max (0, std::min (index, kNumCore - 1));
    const Core& def = kCore[index]; const int nF = def.frames;
    frames.assign ((size_t) nF * kFrameLen, 0.0f);
    std::vector<Spec> keys;
    if (index == 11)      // the keyframes of the old "Morph B"
    {
        Rng rng (kDefaultSeed * 2654435761u + 21u * 40503u + 17u);
        for (int k = 0; k < 4; ++k) keys.push_back (randomSpec (rng, 0.8 + 0.25 * 0.5, 0.45));
    }
    std::vector<Mag> all; std::vector<std::function<double (double)>> turn;
    for (int f = 0; f < nF; ++f)
    {
        const double t = (double) f / (nF - 1);
        Mag m; std::function<double (double)> phase;      // extra phase, only for the dispersed saw
        switch (index)
        {
            case 0:  m = mags ([&] (double h) { const bool odd = ((int) h & 1) != 0; return f == 0 ? (h == 1 ? 1.0 : 0.0) : f == 1 ? (odd ? 1.0 / (h * h) : 0.0) : f == 2 ? 1.0 / h : (odd ? 1.0 / h : 0.0); }); break;
            case 1:  m = magOf (tilt (0.75, 2.0, t)); break;
            case 2:  case 3:
            {
                const double f1 = index == 2 ? 3.0 + 9.0 * t : 5.0 - 2.0 * t, f2 = index == 2 ? 9.0 + 9.0 * t : 14.0 + 14.0 * t, w = 0.65;
                m = mags ([&] (double h) { return (0.02 + bump (h, f1, w * (1 + 0.1 * f1)) + 0.7 * bump (h, f2, w * (1 + 0.1 * f2))) / std::pow (h, 0.6) / (1.0 + std::pow (h / 60.0, 2.0)); }); break;
            }
            case 4:  m = mags ([&] (double h) { return (((int) h & 1) ? 1.0 : fadeDb (1.0 - t)) / h; }); break;
            case 5:  m = mags ([&] (double h) { return (((int) h & 1) ? 1.0 : fadeDb (t)) / std::pow (h, 1.0 + t); }); break;
            case 6:  {
                const double wd = 0.5 * std::pow (0.08, t);      // the zeros of the pulse are softened and the even partials fade in: no partial jumps from nothing to full
                m = mags ([&] (double h) { const double q = std::sin (kPi * h * wd); return std::sqrt (q * q + 0.0025) / h * (((int) h & 1) ? 1.0 : fadeDb (2.5 * t)); }); break;
            }
            case 7:  m = magOf (pm (1, 2, 0.0, 6.0, t)); break;
            case 8:  m = magOf (pm (2, 3, 0.0, 5.0, t)); break;
            case 9:  case 10:
            {
                const int n = index == 9 ? 2 : 4;
                m = mags ([&] (double h) { return ((int) h % n == 0 ? 1.0 : h == 1 ? 1.0 - 0.6 * t : fadeDb (1.0 - t)) / h; }); break;
            }
            case 11: { const double x = t * 3.0; const int k = std::min (2, (int) x); m = mags ([&] (double h) { const double fl = 0.01 / std::pow (h, 0.925), a = std::max (fl, std::abs (keys[(size_t) k][(size_t) h])), b = std::max (fl, std::abs (keys[(size_t) k + 1][(size_t) h])); return a * std::pow (b / a, x - k); }); break; }
            case 12:
            {
                m = mags ([] (double h) { return 1.0 / h; });
                const double a = std::max (0.0, 1.0 - 2.0 * t), s = std::max (0.0, 2.0 * t - 1.0);      // first half: peak -> plain saw, second half: saw -> dispersed
                phase = [=] (double h) { return 0.5 * kPi * a * 0.19 - kPi * s * h * (h - 1.0) / 800.0; };
                break;
            }
            case 13: { const double g = std::pow (10.0, t), b = 0.45 * g * t; m = magOf (specFromFormula ([=] (double p) { return std::tanh (g * (std::sin (2 * kPi * p) + (0.03 + 0.12 * t) * std::sin (4 * kPi * p)) + b); })); break; }
            case 14: m = vocal (t); break;
            case 15: { const double g = 0.5 * std::pow (20.0, t); m = magOf (specFromFormula ([=] (double p) { return std::sin (g * std::sin (2 * kPi * p) + 0.25 * std::cos (4 * kPi * p)); })); break; }
            case 16: m = mags ([&] (double h) { const double c = std::cos (kPi * h * 0.06 * t); return (0.05 + 0.95 * c * c) / h; }); break;
            case 17: m = stack (t); break;
            case 18:
            {
                const double I = 0.3 + 6.2 * t;
                m = magOf (specFromFormula ([=] (double p) { const double w = 2 * kPi * p; return std::sin (w + I * (0.5 * std::sin (3 * w) + 0.3 * std::sin (5 * w) + 0.2 * std::sin (7 * w))); }));
                for (int h = 1; h <= kH; ++h) m[(size_t) h] /= 1.0 + std::pow (h / 20.0, 2.0);
                break;
            }
            case 19: m = mags ([&] (double h)
                {
                    const bool odd = ((int) h & 1) != 0; const double band = (odd ? 1.0 : 0.12) * (0.05 + bump (h, 6.0, 2.8) + (h == 1 ? 0.35 : 0.0)), dark = 1.0 / (h * h);
                    return std::pow (dark, 1.0 - t) * std::pow (band, t) / (1.0 + std::pow (h / (16.0 + 16.0 * t), 3.0));
                }); break;
            case 20: m = mags ([&] (double h)
                {
                    const double body = 1.0 + 1.8 * bump (h, 2.5, 0.8) + 2.6 * bump (h, 9.0, 1.8), c = std::cos (kPi * h * (0.02 + 0.06 * t));
                    return body * (0.06 + 0.94 * c * c) / std::pow (h, 1.7 - 0.8 * t) / (1.0 + std::pow (h / 60.0, 2.0));
                }); break;
            default: { const double c = std::pow (28.0, t); m = mags ([&] (double h) { const double q = 6.0 * (h / c - c / h); return (0.03 / h + 1.0 / (1.0 + q * q) + (h == 1 ? 0.2 : 0.0)) / std::pow (h, 0.2); }); break; }
        }
        all.push_back (m); turn.push_back (phase);
    }
    std::vector<double> flat ((size_t) (kH + 1), -0.5 * kPi);
    if (def.flat)      // searched once per table and session (never on the audio thread; the lock is for the dice thread and several instances)
    {
        static std::mutex lock; static std::vector<double> known[kNumCore];
        const std::lock_guard<std::mutex> g (lock);
        if (known[index].empty()) known[index] = flatPhases (all);
        flat = known[index];
    }
    for (int f = 0; f < nF; ++f)
    {
        // level from the frame as the oscillator reads it (level 0: one Lanczos sigma), applied to the raw frame
        const Mag& m = all[(size_t) f]; const auto& phase = turn[(size_t) f];
        std::vector<C> raw ((size_t) kFrameLen, C (0, 0)), sm ((size_t) kFrameLen, C (0, 0));
        for (int h = 1; h <= kH; ++h)
        {
            const double x = (double) h / (double) (kH + 1), sg = std::sin (kPi * x) / (kPi * x);
            const C v = std::polar (0.5 * m[(size_t) h], flat[(size_t) h] + (phase ? phase ((double) h) : 0.0));
            raw[(size_t) h] = v; raw[(size_t) (kFrameLen - h)] = std::conj (v);
            sm[(size_t) h] = v * sg; sm[(size_t) (kFrameLen - h)] = std::conj (v * sg);
        }
        const std::vector<C> raw0 = raw; fft (raw, true); fft (sm, true);
        double sum2 = 0.0, pk = 0.0;
        for (auto& v : sm) { sum2 += v.real() * v.real(); pk = std::max (pk, std::abs (v.real())); }
        for (int H : { 512, 256, 128, 64, 32, 16 })      // the darker mip levels hold fewer partials and may peak a little higher: they count as well
        {
            std::vector<C> q ((size_t) kFrameLen, C (0, 0));
            for (int h = 1; h <= H; ++h) { const double x = (double) h / (double) (H + 1); const C v = raw0[(size_t) h] * (std::sin (kPi * x) / (kPi * x)); q[(size_t) h] = v; q[(size_t) (kFrameLen - h)] = std::conj (v); }
            fft (q, true); for (auto& v : q) pk = std::max (pk, std::abs (v.real()));
        }
        const double rms = std::sqrt (sum2 / kFrameLen), sc = std::min (0.5 / rms, 0.985 / pk);
        for (int n = 0; n < kFrameLen; ++n) frames[(size_t) f * kFrameLen + (size_t) n] = (float) (raw[(size_t) n].real() * sc);
    }
    return nF;
}
}
