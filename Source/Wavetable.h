#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wts
{
// Band-limited wavetable set: kNumFrames morphable single-cycle frames,
// each stored at kNumLevels mip levels (two per octave). Level L contains only
// harmonics <= maxHarmonics[L], so a voice picks the first level whose top
// harmonic stays below Nyquist for its phase increment -> no aliasing.
// Built once in the constructor (allocates); read-only afterwards, so it is
// safe to share with the audio thread without locks.
class WavetableSet
{
public:
    static constexpr int kFrameSize = 2048;           // samples per frame
    static constexpr int kMask      = kFrameSize - 1;
    static constexpr int kNumFrames = 4;               // classic set: sine, triangle, saw, square
    static constexpr int kMaxFrames = 64;              // generated sets: up to 64 frames
    static constexpr int kNumLevels = 19;              // 1024 harmonics ... 1

    explicit WavetableSet (bool buildClassicNow = true);     // false: empty (numFrames 0) until buildFromFrames
    void buildClassic();
    // Generated table: `nFrames` single-cycle frames of kFrameSize samples (already normalised, DC-free). Mip levels are made per frame by
    // FFT truncation with a Lanczos sigma window; the level-0 frame is the reference, no per-level renormalisation (same factor for all
    // levels). Allocates: message thread only, never on a set that the audio thread is reading.
    // keepLevels: the frames already have their final level (bank Core), no gain per table.
    void buildFromFrames (const float* frames, int nFrames, bool keepLevels = false);
    int numFrames = kNumFrames;
    // Teil E (Neon review): one gain per table, applied identically to every frame, level and the no-fundamental copy.
    // Reference = unweighted median RMS of the C2/C3 levels over all frames; the factor is capped to +-6 dB.
    static constexpr double kTableRefRms = 0.50;
    float tableGain = 1.0f;
    double tableMedianRms = 0.0;      // before the gain (for the bench)

    // Smallest level whose highest harmonic * increment stays <= 0.5 (Nyquist).
    int levelForIncrement (double cyclesPerSample) const noexcept
    {
        int level = 0;
        while (level < kNumLevels - 1 && maxHarmonics[(size_t) level] * cyclesPerSample > 0.5)
            ++level;
        return level;
    }

    // Continuous mip position: two adjacent *safe* levels (both free of aliasing for this increment) and the weight of the
    // lower one. The weight falls smoothly to 0 where the lower level would stop being safe, so a pitch sweep never
    // switches levels with a jump. (log-linear in the increment between the two level thresholds.)
    struct Mip { int level; float w; };
    Mip mipFor (double cyclesPerSample) const noexcept
    {
        const int L = levelForIncrement (cyclesPerSample);
        if (L >= kNumLevels - 1) return { L, 1.0f };                          // last level (fundamental only)
        const double tCur  = 0.5 / (double) maxHarmonics[(size_t) L];         // above this increment level L is unsafe
        const double tPrev = L > 0 ? 0.5 / (double) maxHarmonics[(size_t) (L - 1)]   // above this level L-1 was unsafe
                                   : tCur * 0.70710678;                       // level 0: start blending half an octave early
        double s = std::log (cyclesPerSample / tPrev) / std::log (tCur / tPrev);
        s = s < 0.0 ? 0.0 : (s > 1.0 ? 1.0 : s);
        return { L, (float) (1.0 - s) };                                      // output = w * level L + (1-w) * level L+1
    }

    // noFund: second copy of every table with partial 1 (the fundamental) removed (Reese-style "fundamental removal"; the sub supplies it)
    const float* table (int frame, int level, bool noFund = false) const noexcept
    {
        return (noFund ? dataNF.data() : data.data()) + (size_t) ((frame * kNumLevels + level) * kFrameSize);
    }

    // 4-point Catmull-Rom read, phase in [0,1).
    static inline float read (const float* t, double phase) noexcept
    {
        const double p = phase * kFrameSize;
        const int i = (int) p;
        const float f = (float) (p - (double) i);
        const float p0 = t[(i - 1) & kMask], p1 = t[i & kMask],
                    p2 = t[(i + 1) & kMask], p3 = t[(i + 2) & kMask];
        const float c1 = 0.5f * (p2 - p0);
        const float c2 = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3;
        const float c3 = 0.5f * (p3 - p0) + 1.5f * (p1 - p2);
        return ((c3 * f + c2) * f + c1) * f + p1;
    }

    // Morph position 0..1 across all frames; two table reads + crossfade.
    inline float readMorph (double phase, float pos, int level, bool nf = false) const noexcept
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;   // clamp to [0,1]; NaN -> 0 (no out-of-range frame index)
        const float fp = pos * (float) (numFrames - 1);
        int f0 = (int) fp;
        if (f0 > numFrames - 2) f0 = numFrames - 2;
        const float fr = fp - (float) f0;
        const float a = read (table (f0, level, nf), phase);
        const float b = read (table (f0 + 1, level, nf), phase);
        return a + (b - a) * fr;
    }

    // Same as readMorph, with a smooth crossfade between the two mip levels `m.level` and `m.level + 1`.
    inline float readMorphMip (double phase, float pos, Mip m, bool nf = false) const noexcept
    {
        const float a = readMorph (phase, pos, m.level, nf);
        if (m.w >= 1.0f) return a;
        const float b = readMorph (phase, pos, m.level + 1, nf);
        return b + (a - b) * m.w;
    }

    std::array<int, kNumLevels> maxHarmonics {};

    // For the timbre drift: how much the levels of the audible partials 1..12 move around morph position `pos`, in dB rms per unit of position,
    // and how strongly they answer to the ripple partner read (see kRippleShift): mean |cos (2 pi h shift)|. Per table and position, so that the drift is as strong everywhere.
    static constexpr double kRippleShift = 0.21;
    struct Motion { float perPos, typical, ripple, corr; };     // perPos: the liveliest place within reach (limits the walk), typical: the mean there; corr: how much of the partner adds up in phase (autocorrelation of the frame at kRippleShift), for the level match
    // level (power) of the morphed frame at `pos`: two frames with different phases dip in between; the drift takes that out again
    float powerAt (float pos) const noexcept
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;
        const float x = pos * (float) (numFrames - 1); const int f = std::min ((int) x, numFrames - 2); const float b = x - (float) f, a = 1.0f - b;
        return a * a * powerOf[(size_t) f] + b * b * powerOf[(size_t) f + 1] + 2.0f * a * b * crossOf[(size_t) f] + 1.0e-9f;
    }
    float fundamentalAt (float pos) const noexcept      // share of partial 1 in the power of the frame at `pos` (0..1)
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;
        const float x = pos * (float) (numFrames - 1); const int f = std::min ((int) x, numFrames - 2);
        return fundOf[(size_t) f] + (fundOf[(size_t) f + 1] - fundOf[(size_t) f]) * (x - (float) f);
    }
    Motion motionAt (float pos) const noexcept
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;
        const float x = pos * (float) (numFrames - 1), y = std::max (0.0f, x - 0.5f);
        const int f = std::min ((int) x, numFrames - 2), i = std::min ((int) y, numFrames - 2), j = std::min (i + 1, numFrames - 2);
        const float a = std::min (1.0f, y - (float) i), b = x - (float) f;
        return { moveDb[(size_t) i] + (moveDb[(size_t) j] - moveDb[(size_t) i]) * a, moveAvg[(size_t) i] + (moveAvg[(size_t) j] - moveAvg[(size_t) i]) * a, rippleOf[(size_t) f] + (rippleOf[(size_t) f + 1] - rippleOf[(size_t) f]) * b, corrOf[(size_t) f] + (corrOf[(size_t) f + 1] - corrOf[(size_t) f]) * b };
    }

private:
    void measureMotion();
    std::array<float, kMaxFrames> moveDb {}, moveAvg {}, rippleOf {}, corrOf {}, powerOf {}, crossOf {}, fundOf {};
    std::vector<float> data, dataNF;
};
}
