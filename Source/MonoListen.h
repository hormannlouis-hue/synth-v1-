#pragma once
// "Mono" in the header (docs/Hybrid-Plan.md 6.5 D): listen to (L + R) / 2 behind the limiter, and a meter for the level that is lost that way. Only for listening: no parameter, not in
// the project, never in a mixdown. Own code, no JUCE.
#include <algorithm>
#include <atomic>
#include <cmath>

namespace wts
{
class MonoListen
{
public:
    static constexpr float kNothing = 100.0f;                            // meter: silence
    std::atomic<bool> on { false }; std::atomic<float> loss { kNothing };
    void prepare (double sr) noexcept { step = (float) (1.0 / (0.010 * sr)); rate = sr; reset(); }
    void reset() noexcept { g = on.load() ? 1.0f : 0.0f; mid = all = 0.0; loss.store (kNothing); }
    void process (float* l, float* r, int n, bool offline) noexcept
    {
        if (r == nullptr) return;
        const bool want = on.load (std::memory_order_relaxed) && ! offline; if (offline) g = 0.0f;
        if (n <= 0) return;
        float sum[4] {}, both[4] {}; int k = 0;                             // the meter only looks at the mean of a block: it runs in every instance, all the time
        for (; k + 4 <= n; k += 4) for (int j = 0; j < 4; ++j) { const float a = l[k + j], b = r[k + j], s = a + b; sum[j] += s * s; both[j] += a * a + b * b; }
        for (; k < n; ++k) { const float s = l[k] + r[k]; sum[0] += s * s; both[0] += l[k] * l[k] + r[k] * r[k]; }
        const double keep = std::exp (-(double) n / rate), in = (1.0 - keep) / (double) n;
        mid = keep * mid + in * 0.25 * ((double) sum[0] + sum[1] + sum[2] + sum[3]); all = keep * all + in * 0.5 * ((double) both[0] + both[1] + both[2] + both[3]);
        if (want || g > 0.0f) for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]);
            if (want ? g < 1.0f : g > 0.0f) g = want ? std::min (1.0f, g + step) : std::max (0.0f, g - step);
            if (g > 0.0f) { const float w = g * g * (3.0f - 2.0f * g); l[i] = g >= 1.0f ? m : l[i] + w * (m - l[i]); r[i] = g >= 1.0f ? m : r[i] + w * (m - r[i]); }
        }
        if (! (all < 1.0e6)) mid = all = 0.0;                             // a NaN would stay for good
        if (all < 1.0e-20) mid = all = 0.0;
        loss.store (all < 1.0e-7 ? kNothing : (float) std::max (-60.0, 10.0 * std::log10 (std::max (1.0e-12, mid) / all)), std::memory_order_relaxed);
    }
private:
    float g = 0.0f, step = 0.002f; double mid = 0.0, all = 0.0, rate = 48000.0;
};
}
