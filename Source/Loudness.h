#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Loudness reference of the factory presets, shared by the plugin (Dice re-level), the HostTest and the measurement bench: one definition, one constant.
// Message-thread / offline use only (allocates).
namespace wts::loud
{
inline constexpr double kRefLu = -22.5;          // momentary-max loudness (K-weighted, 400 ms blocks, 100 ms hop, no gating) of a single note at master -6 dB, out_trim included
inline constexpr double kCapSingleDb = -5.05;    // sample peak of the single note, full chain (what Tools/calc_trims.py keeps the factory presets under)
inline constexpr double kCapMedianDb = -7.5;     // the same for a patch with random start phases, whose equal notes differ by several dB: the median of a few notes (Tests/HostContractTest.cpp asks for -7.2)
inline constexpr double kCapChordDb = -2.0;      // sample peak of the four-note chord (pads, spacey, keys)
inline constexpr double kSampleRate = 48000.0;   // the K-weighting coefficients below are for 48 kHz; the probe always renders at this rate
inline constexpr double kHoldSec = 4.0;          // held time of the measuring note (+ the attack when it is slower than 0.25 s)

inline double db20 (double v) noexcept { return 20.0 * std::log10 (v + 1.0e-30); }
inline double db10 (double v) noexcept { return 10.0 * std::log10 (v + 1.0e-30); }

struct KWeight   // ITU-R BS.1770 K-weighting (shelf + high pass), 48 kHz
{
    double z[2][2][2] {};   // [stage][channel][state]
    double step (int st, int ch, double x) noexcept
    {
        static constexpr double b[2][3] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, { 1.0, -2.0, 1.0 } };
        static constexpr double a[2][2] = { { -1.69065929318241, 0.73248077421585 }, { -1.99004745483398, 0.99007225036621 } };
        double* s = z[st][ch]; const double y = b[st][0] * x + s[0]; s[0] = b[st][1] * x - a[st][0] * y + s[1]; s[1] = b[st][2] * x - a[st][1] * y; return y;
    }
};

// Largest momentary loudness (LU = dB re 1 LUFS) of the first `to` samples.
inline double momentaryMaxLu (const float* l, const float* r, int to)
{
    KWeight k; std::vector<double> e ((size_t) std::max (0, to), 0.0);
    for (int i = 0; i < to; ++i) { const double a = k.step (1, 0, k.step (0, 0, l[i])), b = k.step (1, 1, k.step (0, 1, r[i])); e[(size_t) i] = a * a + b * b; }
    const int blk = (int) (0.4 * kSampleRate), hop = (int) (0.1 * kSampleRate); double best = -200.0;
    for (int a0 = 0; a0 + blk <= to; a0 += hop) { double ms = 0; for (int i = a0; i < a0 + blk; ++i) ms += e[(size_t) i]; best = std::max (best, -0.691 + db10 (ms / blk)); }
    return best;
}

// Integrated loudness (BS.1770-4: 400 ms blocks, 75 % overlap, absolute gate -70 LUFS, relative gate -10 LU).
inline double integratedLufs (const float* l, const float* r, int to)
{
    KWeight k; std::vector<double> e ((size_t) std::max (0, to), 0.0), z;
    for (int i = 0; i < to; ++i) { const double a = k.step (1, 0, k.step (0, 0, l[i])), b = k.step (1, 1, k.step (0, 1, r[i])); e[(size_t) i] = a * a + b * b; }
    const int blk = (int) (0.4 * kSampleRate), hop = (int) (0.1 * kSampleRate);
    for (int a0 = 0; a0 + blk <= to; a0 += hop) { double ms = 0; for (int i = a0; i < a0 + blk; ++i) ms += e[(size_t) i]; z.push_back (ms / blk); }
    auto mean = [&z] (double gate) { double s = 0; int n = 0; for (double v : z) if (-0.691 + db10 (v) > gate) { s += v; ++n; } return n > 0 ? -0.691 + db10 (s / n) : -200.0; };
    return mean (std::max (-70.0, mean (-70.0) - 10.0));
}

inline double samplePeak (const float* x, int n) noexcept { double pk = 0; for (int i = 0; i < n; ++i) pk = std::max (pk, (double) std::abs (x[i])); return pk; }

// 4x true peak (linear): windowed-sinc interpolation of the three points between samples, only searched near the peaks.
inline double truePeak (const float* x, int n)
{
    constexpr double kPi = 3.14159265358979323846;
    double pk = samplePeak (x, n);
    static const struct W { double w[3][16]; W() { for (int ph = 0; ph < 3; ++ph) for (int k = 0; k < 16; ++k) { const double t = (double) (k - 7) - (ph + 1) * 0.25; const double s = std::abs (t) < 1e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t); w[ph][k] = s * (0.5 + 0.5 * std::cos (kPi * t / 8.5)); } } } tab;
    for (int i = 8; i + 9 < n; ++i)
    {
        if (std::abs (x[i]) < 0.25 * pk && std::abs (x[i + 1]) < 0.25 * pk) continue;
        for (int ph = 0; ph < 3; ++ph) { double s = 0; for (int k = 0; k < 16; ++k) s += tab.w[ph][k] * x[i + k - 7]; pk = std::max (pk, std::abs (s)); }
    }
    return pk;
}

// The trim (dB, before clamping) that brings a patch measured at out_trim 0 to the reference without breaking the peak caps; chordPeakDb < -150 = no chord measured.
struct TrimResult { double trim = 0, lu0 = -200, peak0 = -200, chordPeak0 = -200; bool peakCapped = false, clamped = false, silent = false; };
inline TrimResult solveTrim (double lu0, double peak0, double chordPeak0 /* dBFS, < -150 = none */, double minDb, double maxDb)
{
    TrimResult r; r.lu0 = lu0; r.peak0 = peak0; r.chordPeak0 = chordPeak0;
    if (lu0 < -100.0 || peak0 < -150.0) { r.silent = true; r.trim = 0.0; return r; }     // nothing audible to level: leave the trim alone (0)
    double t = kRefLu - lu0; const double capS = kCapSingleDb - peak0;
    double cap = capS; if (chordPeak0 > -150.0) cap = std::min (cap, kCapChordDb - chordPeak0);
    if (cap < t) { t = cap; r.peakCapped = true; }
    if (t < minDb) { t = minDb; r.clamped = true; } else if (t > maxDb) { t = maxDb; r.clamped = true; }
    r.trim = t; return r;
}
}
