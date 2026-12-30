#pragma once
// Movement sources of the modulation matrix (docs/Messung-Motor-3.md, section 3): LFO 3, two drawable curves, step modulator. Pure functions of the
// position, no JUCE, no allocation. A position is counted in cycles (LFO, curves) or steps (step modulator) and may be negative (pre-roll of a host).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wts
{
inline constexpr int kCurvePoints = 16, kMaxSteps = 32, kNumMovers = 4;      // movers: 0 LFO 3, 1 and 2 the curves, 3 the steps
inline constexpr float kStepBeats[] = { 0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 2.0f, 4.0f };    // 1/32, 1/16T, 1/16, 1/8T, 1/8, 3/16, 1/4, 1/2, 1 bar
inline constexpr int kNumStepRates = (int) (sizeof (kStepBeats) / sizeof (kStepBeats[0]));

struct MoverClock { int mode = 0; float beats = 0.0f, hz = 1.0f; };          // mode 0 runs on (synced: tied to the position of the host), 1 restarts per note and voice, 2 one pass per note, then it holds; beats per cycle or step, 0 = free (hz)

inline double fracOf (double x) noexcept { return x - std::floor (x); }
inline float smooth01 (float t) noexcept { t = std::min (1.0f, std::max (0.0f, t)); return t * t * (3.0f - 2.0f * t); }

// Up to 16 points on 0..1, values -1..1; bend of the piece that starts at a point: 0 straight, > 0 late, < 0 early. The first point sits at 0, the last one at 1.
struct CurveShape
{
    int n = 3;
    float x[kCurvePoints] { 0.0f, 0.5f, 1.0f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, y[kCurvePoints] { -1.0f, 1.0f, -1.0f }, bend[kCurvePoints] {};

    static float bendOf (float t, float b) noexcept
    {
        if (std::abs (b) < 1.0e-3f) return t;
        const float k = 7.0f * b; return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
    }
    int count() const noexcept { return std::max (2, std::min (n, kCurvePoints)); }
    float xAt (int i) const noexcept      // positions in order, whatever the parameters say
    {
        const int c = count(); if (i <= 0) return 0.0f; if (i >= c - 1) return 1.0f;
        float v = 0.0f; for (int k = 1; k <= i; ++k) v = std::max (v, std::min (1.0f, x[k])); return v;
    }
    float at (float p) const noexcept
    {
        const int c = count(); p = std::min (1.0f, std::max (0.0f, p));
        float x0 = 0.0f;
        for (int i = 0; i < c - 1; ++i)
        {
            const float x1 = i + 1 == c - 1 ? 1.0f : std::max (x0, std::min (1.0f, x[i + 1]));
            if (p < x1 || i == c - 2) return x1 - x0 < 1.0e-6f ? y[i + 1] : y[i] + (y[i + 1] - y[i]) * bendOf ((p - x0) / (x1 - x0), bend[i]);
            x0 = x1;
        }
        return y[c - 1];
    }
};

// Position in passes -> value. loopFrom: after the first pass only the part behind it repeats (at the same speed).
inline float curveValue (const CurveShape& c, double pos, bool once, float loopFrom) noexcept
{
    if (once) return c.at ((float) std::min (1.0, std::max (0.0, pos)));
    if (loopFrom <= 0.0f || pos < 1.0) return c.at ((float) fracOf (pos));
    const double from = std::min (0.95, (double) loopFrom), len = 1.0 - from;
    return c.at ((float) (from + fracOf ((pos - 1.0) / len) * len));
}

struct StepShape { int n = 16; float v[kMaxSteps] {}; float glide = 0.0f, swingPct = 50.0f; };

inline int wrapStep (long long k, int n) noexcept { const long long m = k % n; return (int) (m < 0 ? m + n : m); }

// Position in steps -> value. Swing as in the sequencer and the arpeggiator: the second step of a pair starts at swingPct of the pair.
inline float stepValue (const StepShape& s, double pos, bool perNote, bool once) noexcept
{
    const int n = std::max (1, std::min (s.n, kMaxSteps));
    const double pair = std::floor (pos * 0.5), in = pos - 2.0 * pair, sw = 0.02 * (double) std::min (75.0f, std::max (50.0f, s.swingPct));
    const bool second = in >= sw; const double frac = second ? (in - sw) / (2.0 - sw) : in / sw;
    long long k = 2 * (long long) pair + (second ? 1 : 0);
    if (once && k >= n) return s.v[n - 1];
    const float cur = s.v[wrapStep (k, n)], was = perNote && k == 0 ? cur : s.v[wrapStep (k - 1, n)];
    return s.glide <= 0.0f ? cur : was + (cur - was) * smooth01 ((float) frac / std::min (1.0f, s.glide));
}

inline float randomAt (uint32_t seed, long long k) noexcept      // -1..1, the same for the same cycle
{
    uint32_t x = seed ^ ((uint32_t) k * 0x9E3779B1u) ^ 0x5BD1E995u; x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return (float) (x >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

// Shapes: 0 sine, 1 triangle, 2 square, 3 saw down, 4 saw up, 5 smooth random, 6 sample and hold
inline float lfoValue (int shape, double pos, float phase, bool once, uint32_t seed) noexcept
{
    const double q = (once ? std::min (0.9999999, pos) : pos)      // one pass: the end is held, it does not wrap
                      + (double) phase, c = std::floor (q); const float p = (float) (q - c);
    switch (shape)
    {
        case 1:  return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case 2:  return p < 0.5f ? 1.0f : -1.0f;
        case 3:  return 1.0f - 2.0f * p;
        case 4:  return 2.0f * p - 1.0f;
        case 5:  { const float a = randomAt (seed, (long long) c), b = randomAt (seed, (long long) c + 1); return a + (b - a) * smooth01 (p); }
        case 6:  return randomAt (seed, (long long) c);
        default: return std::sin (6.28318530718f * p);
    }
}

// --- suggestions for the step modulator (message thread) ---------------------------------------------------------------------------------------
enum StepSequence { sqEuclid, sqFibonacci, sqCollatz, sqPi, kNumStepSequences };
// Fills n steps with values -1..1 from a sequence of numbers; `variant` picks the pulses, the modulus, the start number or the place in pi. Returns what was used (pulses, modulus, start, place).
int suggestSteps (int sequence, int variant, int n, float* out) noexcept;
// "Follow the melody": the steps must not have the length of the melody (or a divisor of it): that would be key tracking only. 16 -> 13, 32 -> 29, 8 -> 5.
int offsetLength (int steps, int melodyLength) noexcept;
}
