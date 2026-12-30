#include "Wavetable.h"
#include "Shaper.h"
#include "Fft.h"
#include <cmath>
#include <algorithm>

namespace wts
{
namespace
{
    // Harmonic amplitude (sine phase) of each classic frame.
    double harmonicAmp (int frame, int h)
    {
        switch (frame)
        {
            case 0:  return h == 1 ? 1.0 : 0.0;                                         // sine
            case 1:  return (h & 1) ? (((h >> 1) & 1) ? -1.0 : 1.0) / ((double) h * h) : 0.0; // triangle
            case 2:  return 1.0 / h;                                                    // saw
            default: return (h & 1) ? 1.0 / h : 0.0;                                    // square
        }
    }
}

WavetableSet::WavetableSet (bool buildClassicNow)
{
    {   // two levels per octave; levels that would repeat the previous harmonic count are skipped
        int n = 0, last = 0;
        for (int l = 0; n < kNumLevels; ++l)
        {
            const int h = std::max (1, (int) std::floor (1024.0 * std::pow (2.0, -l / 2.0)));
            if (h == last) continue;
            maxHarmonics[(size_t) n++] = last = h;
        }
    }
    if (buildClassicNow) buildClassic(); else numFrames = 0;
}

void WavetableSet::buildClassic()
{
    numFrames = kNumFrames;
    allocate (kNumFrames);

    // One sine cycle, indexed by (h * n) & mask: exact, no per-sample trig in the inner loop.
    std::vector<double> sine ((size_t) kFrameSize);
    for (int n = 0; n < kFrameSize; ++n)
        sine[(size_t) n] = std::sin (2.0 * 3.14159265358979323846 * n / kFrameSize);

    for (int f = 0; f < kNumFrames; ++f)
    {
        double norm = 1.0;
        for (int l = 0; l < kNumLevels; ++l)
        {
            float* t = data.data() + (size_t) ((f * kNumLevels + l) * kStride + kEdge);
            std::vector<double> acc ((size_t) kFrameSize, 0.0), accNF ((size_t) kFrameSize, 0.0);
            const int Hl = maxHarmonics[(size_t) l];
            for (int h = 1; h <= Hl; ++h)
            {
                // Lanczos sigma per level (same window as buildFromFrames); without it the classic saw/square carried the full Gibbs ripple (Neon review)
                const double sx = (double) h / (double) (Hl + 1), sg = std::sin (3.14159265358979323846 * sx) / (3.14159265358979323846 * sx);
                const double a = harmonicAmp (f, h) * sg;
                if (a == 0.0) continue;
                for (int n = 0; n < kFrameSize; ++n)
                {
                    const double v = a * sine[(size_t) ((h * n) & kMask)];
                    acc[(size_t) n] += v; if (h > 1) accNF[(size_t) n] += v;
                }
            }
            if (l == 0)   // normalise every frame by the peak of the UNSMOOTHED full-bandwidth frame (keeps the level of the table as before the sigma); same factor for all levels
            {
                std::vector<double> raw ((size_t) kFrameSize, 0.0);
                for (int h = 1; h <= Hl; ++h)
                {
                    const double a = harmonicAmp (f, h);
                    if (a == 0.0) continue;
                    for (int n = 0; n < kFrameSize; ++n) raw[(size_t) n] += a * sine[(size_t) ((h * n) & kMask)];
                }
                double peak = 0.0;
                for (double v : raw) peak = std::max (peak, std::abs (v));
                norm = peak > 0.0 ? 1.0 / peak : 1.0;
            }
            float* tn = dataNF.data() + (size_t) ((f * kNumLevels + l) * kStride + kEdge);
            for (int n = 0; n < kFrameSize; ++n)
            {
                t[n] = (float) (acc[(size_t) n] * norm);
                tn[n] = (float) (accNF[(size_t) n] * norm);       // same normalisation factor (taken from the full table), as in the report
            }
        }
    }
    closeEdges();
    measureMotion();
    measureForms();
}

void WavetableSet::allocate (int nFrames)
{
    data.assign ((size_t) nFrames * kNumLevels * kStride, 0.0f);
    dataNF.assign (data.size(), 0.0f);
}

// Copies the neighbours to both ends of every table (see kEdge).
void WavetableSet::closeEdges()
{
    for (auto* d : { &data, &dataNF })
        for (size_t at = 0; at < d->size(); at += (size_t) kStride)
        {
            float* t = d->data() + at + kEdge;
            for (int k = 0; k < kEdge; ++k) { t[k - kEdge] = t[kFrameSize - kEdge + k]; t[kFrameSize + k] = t[k]; }
        }
}
}

namespace wts
{
void WavetableSet::buildFromFrames (const float* frames, int nFrames, bool keepLevels)
{
    nFrames = std::max (2, std::min (nFrames, kMaxFrames));
    const double pi = 3.14159265358979323846;
    allocate (nFrames);
    std::vector<std::complex<double>> spec ((size_t) kFrameSize), tmp ((size_t) kFrameSize);
    for (int f = 0; f < nFrames; ++f)
    {
        for (int n = 0; n < kFrameSize; ++n) spec[(size_t) n] = { (double) frames[(size_t) f * kFrameSize + (size_t) n], 0.0 };
        fft (spec, false);
        for (int l = 0; l < kNumLevels; ++l)
        {
            const int H = std::min (maxHarmonics[(size_t) l], kFrameSize / 2 - 1);        // Nyquist bin never used
            for (int nf = 0; nf < 2; ++nf)
            {
                float* t = (nf ? dataNF.data() : data.data()) + (size_t) ((f * kNumLevels + l) * kStride + kEdge);
                if (nf != 0 && H < 2) { std::fill_n (t, kFrameSize, 0.0f); continue; }
                std::fill (tmp.begin(), tmp.end(), std::complex<double> (0.0, 0.0));      // DC and Nyquist bins stay zero
                for (int h = (nf ? 2 : 1); h <= H; ++h)
                {
                    const double x = (double) h / (double) (H + 1);                        // Lanczos sigma
                    const double sg = std::sin (pi * x) / (pi * x);
                    tmp[(size_t) h] = spec[(size_t) h] * sg;
                    tmp[(size_t) (kFrameSize - h)] = std::conj (tmp[(size_t) h]);
                }
                fft (tmp, true);
                for (int n = 0; n < kFrameSize; ++n) t[n] = (float) (tmp[(size_t) n].real() / (double) kFrameSize);
            }
        }
    }
    numFrames = nFrames;

    // one gain per table: unweighted median RMS at the C2 and C3 mip levels (48 kHz) over all frames
    std::vector<double> rs;
    for (double cps : { 65.406 / 48000.0, 130.813 / 48000.0 })
    {
        const int l = levelForIncrement (cps);
        for (int f = 0; f < nFrames; ++f)
        {
            const float* t = table (f, l, false);
            double a = 0; for (int n = 0; n < kFrameSize; ++n) a += (double) t[n] * t[n];
            rs.push_back (std::sqrt (a / kFrameSize));
        }
    }
    std::sort (rs.begin(), rs.end());
    tableMedianRms = 0.5 * (rs[rs.size() / 2 - 1] + rs[rs.size() / 2]);
    double g = tableMedianRms > 1e-9 ? kTableRefRms / tableMedianRms : 1.0;
    g = std::min (2.0, std::max (0.5, g));
    tableGain = keepLevels ? 1.0f : (float) g;
    measureMotion();
    if (! keepLevels)
    {
        for (auto& v : data)   v *= tableGain;
        for (auto& v : dataNF) v *= tableGain;
    }
    measureForms();      // a folder hears the level: after the gain
    closeEdges();
}
}

namespace wts
{
void WavetableSet::buildAligned (const WavetableSet& from)
{
    constexpr int N = kFrameSize, F = kMaxFrames; const double pi = 3.14159265358979323846; std::vector<double> mag ((size_t) (from.numFrames * (N / 2)), 0.0); std::vector<std::complex<double>> spec ((size_t) N); std::vector<float> frames ((size_t) (F * N));
    const int top = std::min (maxHarmonics[0], N / 2 - 1);
    for (int f = 0; f < from.numFrames; ++f)
    {
        const float* t = from.table (f, 0); for (int n = 0; n < N; ++n) spec[(size_t) n] = (double) t[n]; fft (spec, false);
        for (int h = 1; h <= top; ++h) { const double x = (double) h / (double) (top + 1); mag[(size_t) (f * (N / 2) + h)] = std::abs (spec[(size_t) h]) / std::max (0.05, std::sin (pi * x) / (pi * x)); }      // level 0 has its window already, buildFromFrames() puts it on again
    }
    for (int f = 0; f < F; ++f)
    {
        const double at = (double) f / (double) (F - 1) * (double) (from.numFrames - 1); const int a = std::min ((int) at, from.numFrames - 2); const double w = at - (double) a; std::fill (spec.begin(), spec.end(), std::complex<double>());
        for (int h = 1; h <= top; ++h) { const double *m = mag.data() + a * (N / 2), v = m[h] + (m[N / 2 + h] - m[h]) * w; spec[(size_t) h] = { 0.0, -v }; spec[(size_t) (N - h)] = { 0.0, v }; }
        fft (spec, true); for (int n = 0; n < N; ++n) frames[(size_t) (f * N + n)] = (float) (spec[(size_t) n].real() / (double) N);
    }
    buildFromFrames (frames.data(), F, true);
}
// What a shaping kind does to the level of every frame, weighted as the ear does (ITU-R BS.1770: +4 dB above 1.7 kHz, less below 38 Hz), and how much DC it adds
void WavetableSet::measureForms()
{
    constexpr int P = 128, H = P / 2, O = kFormNotes; formOf.assign ((size_t) (numFrames * kFormKinds * kFormRow), 0.0f); const double hz[O] { 65.406, 130.81, 261.63, 523.25, 1046.5 };
    double ear[O][H]; for (int o = 0; o < O; ++o) for (int h = 0; h < H; ++h)
    {
        const double f = h * hz[o], a = f / 1681.97, b = f / 38.135, a2 = a * a, b2 = b * b, top = std::pow (10.0, 4.0 / 20.0), mid = std::pow (top, 0.4996667741545416), q2 = 0.5;      // shelf and high-pass as analogue second-order filters, q = 1/sqrt (2) and 1/2
        ear[o][h] = ((1.0 - top * a2) * (1.0 - top * a2) + mid * mid * a2 / q2) / ((1.0 - a2) * (1.0 - a2) + a2 / q2) * b2 * b2 / ((1.0 + b2) * (1.0 + b2));
    }
    std::vector<std::complex<double>> spec ((size_t) P);
    for (int f = 0; f < numFrames; ++f)
    {
        constexpr int W = 3, first[W + 1] { 0, 3, 4, 5 }; double x[W][P], before[O];                              // the two high notes play darker tables than the others
        auto loud = [&] (const double* y, int from, int to, double* out) { for (int j = 0; j < P; ++j) spec[(size_t) j] = y[j]; fft (spec, false); for (int o = from; o < to; ++o) { double e = 1.0e-9; for (int h = 1; h < H; ++h) e += std::norm (spec[(size_t) h]) * ear[o][h]; out[o] = e; } };
        for (int w = 0; w < W; ++w)
        {
            const double most = w == 0 ? (double) H : 20000.0 / hz[first[w]]; int level = 0; while (level < kNumLevels - 1 && maxHarmonics[(size_t) level] > most) ++level;
            for (int j = 0; j < P; ++j) x[w][j] = (double) table (f, level)[(j * kFrameSize) / P];
            loud (x[w], first[w], first[w + 1], before);
        }
        for (int k = 0; k < kFormKinds; ++k)
            for (int i = 0; i < 17; ++i)
            {
                float* out = formOf.data() + (size_t) ((f * kFormKinds + k) * kFormRow + (O + 1) * i); const double g = shaper::driveOf (wkSineFold + k, (double) i / 16.0); double after[O] {};
                for (int w = 0; w < W; ++w)
                {
                    double y[P], mean = 0.0; for (int j = 0; j < P; ++j) { y[j] = shaper::formAt (wkSineFold + k, g * x[w][j]); mean += y[j] / P; }
                    if (w == 0) out[O] = (float) mean;
                    loud (y, first[w], first[w + 1], after);
                }
                for (int o = 0; o < O; ++o) out[o] = (float) std::min (2.0, std::max (-2.0, 0.5 * std::log2 (before[o] / after[o])));
            }
    }
}
void WavetableSet::measureMotion()
{
    const double pi = 3.14159265358979323846; std::vector<std::array<double, 13>> lv ((size_t) numFrames); std::vector<double> top ((size_t) numFrames, 0.0);
    for (int f = 0; f < numFrames; ++f)
    {
        const float* t = table (f, 0); double hi = 1e-12, sum = 0; int n = 0;
        for (int h = 1; h <= 12; ++h)
        {
            double re = 0, im = 0;
            for (int k = 0; k < kFrameSize; ++k) { const double a = 2.0 * pi * (double) ((h * k) & kMask) / kFrameSize; re += t[k] * std::cos (a); im += t[k] * std::sin (a); }
            lv[(size_t) f][(size_t) h] = std::sqrt (re * re + im * im); hi = std::max (hi, lv[(size_t) f][(size_t) h]);
        }
        const double first = lv[(size_t) f][1];
        top[(size_t) f] = 20.0 * std::log10 (hi);
        for (int h = 1; h <= 12; ++h)
        {
            double& v = lv[(size_t) f][(size_t) h]; v = 20.0 * std::log10 (v / hi + 1e-12);           // dB below the strongest
            if (v > -50.0) { sum += std::abs (std::cos (2.0 * pi * h * kRippleShift)); ++n; }
        }
        rippleOf[(size_t) f] = (float) (sum / std::max (1, n));
        const float* u = table (std::min (f + 1, numFrames - 1), 0); const int lag = (int) std::lround (kRippleShift * kFrameSize); double pw = 0, ac = 0, cr = 0;
        for (int k = 0; k < kFrameSize; ++k) { pw += (double) t[k] * t[k]; ac += (double) t[k] * t[(k + lag) & kMask]; cr += (double) t[k] * u[k]; }
        corrOf[(size_t) f] = (float) (ac / (pw + 1e-12)); fundOf[(size_t) f] = (float) std::min (1.0, 2.0 * first * first / (kFrameSize * pw + 1e-12)); powerOf[(size_t) f] = (float) (pw / kFrameSize); crossOf[(size_t) f] = (float) (cr / kFrameSize);
    }
    std::array<float, kMaxFrames> raw {};
    for (int f = 0; f + 1 < numFrames; ++f)
    {
        double s2 = 0; int n = 0;
        for (int h = 1; h <= 12; ++h)
        {
            const double a = lv[(size_t) f][(size_t) h], b = lv[(size_t) f + 1][(size_t) h]; if (a < -50.0 && b < -50.0) continue;
            const double d = std::max (a, -60.0) - std::max (b, -60.0) + top[(size_t) f] - top[(size_t) f + 1]; s2 += d * d; ++n;      // absolute levels
        }
        raw[(size_t) f] = (float) (std::sqrt (s2 / std::max (1, n)) * (numFrames - 1));
    }
    const int reach = std::max (0, (int) std::lround (0.08 * (numFrames - 1)));      // the walk reaches into the neighbours: the liveliest of them counts
    for (int f = 0; f + 1 < numFrames; ++f)
    {
        float m = 0, s = 0; int n = 0; for (int k = std::max (0, f - reach); k <= std::min (numFrames - 2, f + reach); ++k) { m = std::max (m, raw[(size_t) k]); s += raw[(size_t) k]; ++n; }
        moveDb[(size_t) f] = m; moveAvg[(size_t) f] = s / (float) n;
    }
}
}
