#pragma once
// Distortion per note (docs/Hybrid-Plan.md, 4.2): every voice has its own curve, so a chord does not make new notes between its notes.
// Doubled rate and first-order antiderivative (Curves.h) together, both half-band filters are the one of the oscillators. The result comes kLate samples late;
// whatever else belongs to the voice has to wait as long (Late).
#include "Curves.h"
#include "HybridParams.h"
#include <array>
#include <cstring>

namespace wts::drive
{
inline constexpr int kLate = 15, kRun = 16, kTaps = 8;

// Half of a half-band filter: the centre and the weights of the odd neighbours, the nearest first
struct HalfBand { float centre = 0.5f, side[kTaps] {}; };

inline double factorOf (double amount) noexcept { return std::exp2 (4.584962500721156 * amount); }      // 1 .. 24
inline constexpr double biasOf (int kind, double x) noexcept { return kind == vdOctave ? x : x * (kind == vdHard ? 0.8 : 1.2); }      // hard clipping: a bias of 1 would leave nothing of a soft tone

// "Oktave": the rectifier needs a note, so the values of its two filters come with the pitch, once per tick
struct OctaveSet { double lp = 0.0, a[2] {}, hp = 0.0, aHp = 0.0; };                                    // low-pass with 24 dB at the note, high-pass with 12 dB there at the doubled rate
inline constexpr double kButter[2] { 1.84775907, 0.76536686 }, kButter1 = 1.41421356;
inline OctaveSet octaveAt (double step) noexcept      // step: the note in cycles per sample
{
    OctaveSet o; const double f = std::min (0.4, std::max (1.0e-4, step)); o.lp = std::tan (3.14159265358979323846 * f); for (int q = 0; q < 2; ++q) o.a[q] = 1.0 / (1.0 + o.lp * (o.lp + kButter[q]));
    o.hp = std::tan (1.57079632679489661923 * f); o.aHp = 1.0 / (1.0 + o.hp * (o.hp + kButter1)); return o;
}

inline double restOf (int kind, double x) noexcept
{
    switch (kind)
    {
        case vdTape:  return x / std::sqrt (1.0 + x * x);
        case vdDiode: return curve::diode (x, x);
        case vdHard:  return curve::clip (x, 1.0);
        case vdOctave: return 0.0;                                          // it takes its offset out by itself
        default:      return curve::tubeAt (x);
    }
}

// How much level a curve takes from a tone, as log2 of its gain, for an input of 1/16, 1/8 .. 32 (rms of the source times factor) and bias 0, 0.5 and 1. Measured with K-weighting:
// sine, triangle and saw, open and through a low-pass at 1 kHz, E2 and A3; the middle between the loudest and the quietest of them.
inline constexpr int kLevelSteps = 10;
inline constexpr float kLevel[5][3][kLevelSteps] = {
    { { 0.303f, 0.089f, -0.018f, -0.162f, -0.530f, -1.232f, -2.104f, -3.042f, -4.008f, -4.988f },
      { 0.018f, -0.276f, -0.407f, -0.474f, -0.658f, -1.252f, -2.105f, -3.041f, -4.007f, -4.987f },
      { -0.560f, -1.074f, -1.375f, -1.366f, -1.128f, -1.330f, -2.118f, -3.043f, -4.007f, -4.987f } },
    { { 0.301f, 0.083f, -0.044f, -0.243f, -0.669f, -1.344f, -2.169f, -3.077f, -4.028f, -4.999f },
      { -0.108f, -0.442f, -0.584f, -0.614f, -0.780f, -1.364f, -2.170f, -3.077f, -4.027f, -4.999f },
      { -0.665f, -1.232f, -1.589f, -1.595f, -1.246f, -1.439f, -2.184f, -3.078f, -4.027f, -4.999f } },
    { { 0.295f, 0.055f, -0.140f, -0.458f, -0.976f, -1.742f, -2.639f, -3.591f, -4.563f, -5.547f },
      { 0.018f, -0.276f, -0.407f, -0.476f, -0.905f, -1.718f, -2.632f, -3.587f, -4.562f, -5.546f },
      { -0.560f, -1.074f, -1.375f, -1.366f, -1.164f, -1.746f, -2.634f, -3.586f, -4.561f, -5.546f } },
    { { 0.305f, 0.099f, 0.025f, 0.003f, -0.343f, -1.158f, -2.070f, -3.024f, -3.997f, -4.981f },
      { 0.305f, 0.099f, 0.025f, -0.075f, -0.401f, -1.164f, -2.069f, -3.023f, -3.997f, -4.981f },
      { 0.305f, 0.092f, -0.203f, -0.479f, -0.646f, -1.193f, -2.073f, -3.023f, -3.996f, -4.981f } },
    { { -1.841f, -1.842f, -1.846f, -1.861f, -1.920f, -2.104f, -2.529f, -3.208f, -4.043f, -4.955f },      // the octave: at the pitch of the tone
      { -2.117f, -2.118f, -2.122f, -2.137f, -2.193f, -2.363f, -2.739f, -3.342f, -4.121f, -5.002f },
      { -2.007f, -2.008f, -2.014f, -2.034f, -2.108f, -2.323f, -2.772f, -3.433f, -4.229f, -5.114f } } };
// The gain that keeps the loudness. rms: of the sources as their knobs stand, not of the sound, so a note that decays still loses less level than without the curve
inline double matchOf (int kind, double amount, double bias, double rms) noexcept
{
    const double x = std::min ((double) kLevelSteps - 1.001, std::max (0.0, std::log2 (std::max (1.0e-3, rms)) + 4.584962500721156 * amount + 4.0)), y = std::min (1.999, std::max (0.0, 2.0 * bias));
    const int i = (int) x, j = (int) y; const double t = x - (double) i, w = y - (double) j; const auto& T = kLevel[std::min (4, std::max (0, kind - 1))];
    auto at = [&] (int row) { return (double) T[row][i] + t * (double) (T[row][i + 1] - T[row][i]); };
    return std::exp2 (-(at (j) + w * (at (j + 1) - at (j))) - 4.584962500721156 * amount - 0.027);      // the last bit: middle of what the whole plugin measures, C2 to C5
}

// What the curve gets during a control tick; everything runs in straight lines over its 16 samples
struct Setting
{
    int kind = vdOff;
    double g = 1.0, gS = 0.0, b = 0.0, bS = 0.0, out = 1.0, outS = 0.0, mix = 1.0, mixS = 0.0;      // factor, bias, level match, share of the distorted sound
    OctaveSet oct;
    double c1[4] {}, k[2] {}, hp = 0.0, hpS = 0.0; bool hpOn = false;                               // high-pass, two second-order sections: g and 1/(1 + g (g + k)); its share
};

// The values between the samples; out[2i] is the input kTaps samples ago, out[2i + 1] half a sample later. past: the last 2 kTaps - 1 inputs
inline void doubled (const HalfBand& h, float* past, const float* in, float* out, int n) noexcept
{
    constexpr int P = 2 * kTaps - 1; float x[P + kRun]; std::memcpy (x, past, sizeof (float) * (size_t) P); std::memcpy (x + P, in, sizeof (float) * (size_t) n); std::memcpy (past, x + n, sizeof (float) * (size_t) P);
    float between[kRun]; for (int i = 0; i < n; ++i) between[i] = 0.0f;
    for (int k = 0; k < kTaps; ++k) { const float c = 2.0f * h.side[k]; const float *l = x + P - (kTaps - 1) + k, *r = x + P - kTaps - k; for (int i = 0; i < n; ++i) between[i] += c * (l[i] + r[i]); }
    const float mid = 2.0f * h.centre; const float* c = x + P - kTaps; for (int i = 0; i < n; ++i) { out[2 * i] = mid * c[i]; out[2 * i + 1] = between[i]; }
}
// The way back, kTaps - 1 samples later. w: the last 2 (2 kTaps - 1) values, then 2n new ones
inline void halved (const HalfBand& h, const float* w, float* out, int n) noexcept
{
    const float* mids = w + 2 * (2 * kTaps - 1) - (2 * kTaps - 2); for (int i = 0; i < n; ++i) out[i] = h.centre * mids[2 * i];
    for (int k = 0; k < kTaps; ++k) { const float q = h.side[k]; const float *l = mids - (2 * k + 1), *r = mids + (2 * k + 1); for (int i = 0; i < n; ++i) out[i] += q * (l[2 * i] + r[2 * i]); }
}

class Channel
{
public:
    void reset() noexcept { *this = {}; }
    void resetHighpass() noexcept { for (auto& p : z) p[0] = p[1] = 0.0; }
    void resetDrive() noexcept { double kept[2][2]; std::memcpy (kept, z, sizeof z); reset(); std::memcpy (z, kept, sizeof z); }

    // n samples from place `first` of the tick; the output replaces the input
    void run (const Setting& s, const HalfBand& h, float dcCoef, float* io, int first, int n) noexcept
    {
        if (s.kind == vdOctave) { runOctave (s, h, dcCoef, io, first, n); return; }
        constexpr int P = 2 * kTaps - 1;                                   // samples from the past
        float x[P + kRun]; std::memcpy (x, in, sizeof in); std::memcpy (x + P, io, sizeof (float) * (size_t) n); std::memcpy (in, x + n, sizeof in);
        // doubled rate: every second value is an input sample, those between come from the filter
        double u[2 * kRun + 1]; float between[kRun]; for (int i = 0; i < n; ++i) between[i] = 0.0f;
        for (int k = 0; k < kTaps; ++k) { const float c = 2.0f * h.side[k]; const float *l = x + P - (kTaps - 1) + k, *r = x + P - kTaps - k; for (int i = 0; i < n; ++i) between[i] += c * (l[i] + r[i]); }
        const float mid = 2.0f * h.centre; const float* c = x + P - kTaps;
        u[0] = last; double dry[2 * kRun + 1]; dry[0] = lastDry; for (int i = 0; i < n; ++i) { dry[2 * i + 1] = (double) (mid * c[i]); dry[2 * i + 2] = (double) between[i]; }
        double g[2 * kRun], b[2 * kRun], y[2 * kRun];
        for (int j = 0; j < 2 * n; ++j) { const double t = (double) first + 0.5 * (double) j; g[j] = s.g + s.gS * t; b[j] = s.b + s.bS * t; u[j + 1] = g[j] * dry[j + 1] + b[j]; }
        switch (s.kind)
        {
            case vdTape:  for (int j = 0; j < 2 * n; ++j) y[j] = curve::soft (u[j + 1], u[j]); break;
            case vdDiode: for (int j = 0; j < 2 * n; ++j) y[j] = curve::diode (u[j + 1], u[j]); break;
            case vdHard:  for (int j = 0; j < 2 * n; ++j) y[j] = curve::hard (u[j + 1], u[j]); break;
            default:      for (int j = 0; j < 2 * n; ++j) y[j] = curve::tube (u[j + 1], u[j]); break;
        }
        const double r0 = restOf (s.kind, s.b), rS = s.bS == 0.0 ? 0.0 : (restOf (s.kind, s.b + s.bS * (double) kRun) - r0) / (double) kRun;      // silence stays silence; over the whole tick, so it does not matter where a block ends
        float w[2 * P + 2 * kRun]; std::memcpy (w, shaped, sizeof shaped); float* f = w + 2 * P;
        for (int j = 0; j < 2 * n; ++j)
        {
            const double t = (double) first + 0.5 * (double) j, m = s.mix + s.mixS * t;
            f[j] = (float) (m * (s.out + s.outS * t) * (y[j] - (r0 + rS * t)) + (1.0 - m) * 0.5 * (dry[j + 1] + dry[j]));
        }
        last = u[2 * n]; lastDry = dry[2 * n]; std::memcpy (shaped, w + 2 * n, sizeof shaped);
        // back: the centre lies on the input samples
        const float* mids = f - (2 * kTaps - 2); float o[kRun]; for (int i = 0; i < n; ++i) o[i] = h.centre * mids[2 * i];
        for (int k = 0; k < kTaps; ++k) { const float q = h.side[k]; const float *l = mids - (2 * k + 1), *r = mids + (2 * k + 1); for (int i = 0; i < n; ++i) o[i] += q * (l[2 * i] + r[2 * i]); }
        // The curve makes an offset of its own. It is looked for in what the curve added (x[i] is the input kLate samples ago), so the low notes keep their phase against the sub.
        for (int i = 0; i < n; ++i) { dc += (double) dcCoef * ((double) o[i] - (double) x[i] - dc); io[i] = (float) ((double) o[i] - dc); }
        if (first + n == kRun && std::abs (dc) < 1.0e-15) dc = 0.0;          // at the end of the tick only: not a matter of the block size
    }

    void highpass (const Setting& s, float* io, int first, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            double v = (double) io[i]; const double dryIn = v;
            for (int q = 0; q < 2; ++q)
            {
                const double g = s.c1[2 * q], a1 = s.c1[2 * q + 1], v3 = v - z[q][1], v1 = a1 * (z[q][0] + g * v3), v2 = z[q][1] + g * v1;
                z[q][0] = 2.0 * v1 - z[q][0]; z[q][1] = 2.0 * v2 - z[q][1]; v -= s.k[q] * v1 + v2;
            }
            io[i] = (float) (dryIn + (s.hp + s.hpS * (double) (first + i)) * (v - dryIn));
        }
        if (first + n == kRun) for (auto& p : z) for (double& v : p) if (std::abs (v) < 1.0e-15) v = 0.0;
    }

private:
    // A rectifier folds the fundamental up by an octave, but only if there is nothing else: a saw keeps a fundamental 43 dB above it. So a low-pass at the note comes first. Behind the
    // rectifier the high-pass takes the offset out (within a period, so a note does not start with a thump), then the amount makes the octave rougher.
    // The bias leads to a half wave, which keeps half of the fundamental.
    void runOctave (const Setting& s, const HalfBand& h, float dcCoef, float* io, int first, int n) noexcept
    {
        constexpr int P = 2 * kTaps - 1; float dryAt[kRun]; for (int i = 0; i < n; ++i) dryAt[i] = i < kLate ? in[i] : io[i - kLate];      // the input kLate samples ago (P is kLate)
        static_assert (P == kLate); float low[kRun], dry[2 * kRun], wet[2 * kRun]; const OctaveSet& o = s.oct;
        for (int i = 0; i < n; ++i)
        {
            double v = (double) io[i];
            for (int q = 0; q < 2; ++q) { const double v3 = v - oz[q][1], v1 = o.a[q] * (oz[q][0] + o.lp * v3), v2 = oz[q][1] + o.lp * v1; oz[q][0] = 2.0 * v1 - oz[q][0]; oz[q][1] = 2.0 * v2 - oz[q][1]; v = v2; }
            low[i] = (float) v;
        }
        doubled (h, in, io, dry, n); doubled (h, inLow, low, wet, n);
        float w[2 * P + 2 * kRun]; std::memcpy (w, shaped, sizeof shaped); float* f = w + 2 * P;
        for (int j = 0; j < 2 * n; ++j)
        {
            const double t = (double) first + 0.5 * (double) j, m = s.mix + s.mixS * t, half = 0.5 * (s.b + s.bS * t), a = (double) wet[j], d = a - lastLow;
            auto area = [half] (double x) { return 0.5 * ((1.0 - half) * x * std::abs (x) + half * x * x); };
            const double c = 0.5 * (a + lastLow), y = std::abs (d) > 1.0e-6 ? (area (a) - area (lastLow)) / d : (1.0 - half) * std::abs (c) + half * c; lastLow = a;
            const double v3 = y - oz[2][1], v1 = o.aHp * (oz[2][0] + o.hp * v3), v2 = oz[2][1] + o.hp * v1; oz[2][0] = 2.0 * v1 - oz[2][0]; oz[2][1] = 2.0 * v2 - oz[2][1];
            const double u = (s.g + s.gS * t) * (y - kButter1 * v1 - v2), rough = curve::soft (u, last); last = u;
            f[j] = (float) (m * (s.out + s.outS * t) * rough + (1.0 - m) * 0.5 * ((double) dry[j] + lastDry)); lastDry = (double) dry[j];
        }
        std::memcpy (shaped, w + 2 * n, sizeof shaped); halved (h, w, io, n);
        // what is left of an offset is looked for beside the dry share, so that keeps its phase against the sub
        for (int i = 0; i < n; ++i) { const double m = s.mix + s.mixS * (double) (first + i); dc += (double) dcCoef * ((double) io[i] - (1.0 - m) * (double) dryAt[i] - dc); io[i] = (float) ((double) io[i] - dc); }
        if (first + n == kRun) { if (std::abs (dc) < 1.0e-15) dc = 0.0; for (auto& p : oz) for (double& v : p) if (std::abs (v) < 1.0e-15) v = 0.0; }
    }

    double oz[3][2] {}, lastLow = 0.0; float inLow[2 * kTaps - 1] {};
    float in[2 * kTaps - 1] {}, shaped[2 * (2 * kTaps - 1)] {}; double last = 0.0, lastDry = 0.0, dc = 0.0, z[2][2] {};
};

// What does not go through the curve waits: kLate samples
struct Late
{
    float past[kLate] {};
    void reset() noexcept { *this = {}; }
    // io becomes (1 - w) * now + w * then; w runs from g in steps of gS, counted from the start of the tick
    void run (float* io, int first, int n, float g, float gS) noexcept
    {
        float x[kLate + kRun]; std::memcpy (x, past, sizeof past); std::memcpy (x + kLate, io, sizeof (float) * (size_t) n); std::memcpy (past, x + n, sizeof past);
        for (int i = 0; i < n; ++i) { const float w = g + gS * (float) (first + i); io[i] = w >= 1.0f ? x[i] : (1.0f - w) * io[i] + w * x[i]; }
    }
};
}
