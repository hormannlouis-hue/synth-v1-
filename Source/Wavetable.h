#pragma once
#include <array>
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
    static constexpr int kNumFrames = 4;               // sine, triangle, saw, square
    static constexpr int kNumLevels = 19;              // 1024 harmonics ... 1

    WavetableSet();

    // Smallest level whose highest harmonic * increment stays <= 0.5 (Nyquist).
    int levelForIncrement (double cyclesPerSample) const noexcept
    {
        int level = 0;
        while (level < kNumLevels - 1 && maxHarmonics[(size_t) level] * cyclesPerSample > 0.5)
            ++level;
        return level;
    }

    const float* table (int frame, int level) const noexcept
    {
        return data.data() + (size_t) ((frame * kNumLevels + level) * kFrameSize);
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
    inline float readMorph (double phase, float pos, int level) const noexcept
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;   // clamp to [0,1]; NaN -> 0 (no out-of-range frame index)
        const float fp = pos * (float) (kNumFrames - 1);
        int f0 = (int) fp;
        if (f0 > kNumFrames - 2) f0 = kNumFrames - 2;
        const float fr = fp - (float) f0;
        const float a = read (table (f0, level), phase);
        const float b = read (table (f0 + 1, level), phase);
        return a + (b - a) * fr;
    }

    std::array<int, kNumLevels> maxHarmonics {};

private:
    std::vector<float> data;
};
}
