#include "WtGen.h"
#include "Fft.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>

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
}
