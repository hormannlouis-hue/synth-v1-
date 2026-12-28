#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Simd.h"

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
    // In memory every table carries the neighbours of its ends (8 samples on each side), so the four points of a read always lie side by side.
    static constexpr int kEdge = 8, kStride = kFrameSize + 2 * kEdge;

    explicit WavetableSet (bool buildClassicNow = true);     // false: empty (numFrames 0) until buildFromFrames
    void buildClassic();
    // Generated table: `nFrames` single-cycle frames of kFrameSize samples (already normalised, DC-free). Mip levels are made per frame by
    // FFT truncation with a Lanczos sigma window; the level-0 frame is the reference, no per-level renormalisation (same factor for all
    // levels). Allocates: message thread only, never on a set that the audio thread is reading.
    // keepLevels: the frames already have their final level (bank Core), no gain per table.
    void buildFromFrames (const float* frames, int nFrames, bool keepLevels = false);
    // The partials of `from` over one fixed set of phases (all sines) and 64 frames: two tables made this way can be mixed without any partial cancelling (o1_tbl_b)
    void buildAligned (const WavetableSet& from);
    void release() { data = {}; dataNF = {}; formOf = {}; numFrames = 0; }      // message thread, never on a set that is being read
    int numFrames = kNumFrames;
    // Teil E (Neon review): one gain per table, applied identically to every frame, level and the no-fundamental copy.
    // Reference = unweighted median RMS of the C2/C3 levels over all frames; the factor is capped to +-6 dB.
    static constexpr double kTableRefRms = 0.50;
    float tableGain = 1.0f;
    double tableMedianRms = 0.0;      // before the gain (for the bench)

    // Smallest level whose highest harmonic * increment stays <= 0.5 (Nyquist).
    WTS_INLINE int levelForIncrement (double cyclesPerSample) const noexcept
    {
        int level = 0;
        while (level < kNumLevels - 1 && maxHarmonics[(size_t) level] * cyclesPerSample > 0.5)
            ++level;
        return level;
    }

    // Continuous mip position: two adjacent *safe* levels (both free of aliasing for this increment) and the weight of the
    // lower one. The weight falls smoothly to 0 where the lower level would stop being safe, so a pitch sweep never
    // switches levels with a jump. (log-linear in the increment between the two level thresholds.)
    struct Mip { int level; float w; float soft = 0.0f; };                 // soft: 0 = between two frames in a straight line, 1 = a curve through four of them ("Tabellen weich lesen")
    WTS_INLINE Mip mipFor (double cyclesPerSample) const noexcept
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
        return (noFund ? dataNF.data() : data.data()) + (size_t) ((frame * kNumLevels + level) * kStride + kEdge);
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
        if (m.soft > 0.0f) return readSoft (phase, pos, m, nf);
#if WTS_SSE2
        // The four tables (two frames, two levels) at once: one lane per table, every lane does exactly what read() does.
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;
        const float fp = pos * (float) (numFrames - 1);
        int f0 = (int) fp;
        if (f0 > numFrames - 2) f0 = numFrames - 2;
        const float fr = fp - (float) f0;
        const double p = phase * kFrameSize;
        const int i = (int) p;
        const __m128 f = _mm_set1_ps ((float) (p - (double) i));
        const float* t = table (f0, m.level, nf) + (i & kMask) - 1;
        const float* t2 = m.w >= 1.0f ? t : t + kStride;                      // the last level has no lower one
        const __m128 a0 = _mm_loadu_ps (t), a1 = _mm_loadu_ps (t2), b0 = _mm_loadu_ps (t + kNumLevels * kStride), b1 = _mm_loadu_ps (t2 + kNumLevels * kStride);
        const __m128 x = _mm_unpacklo_ps (a0, a1), y = _mm_unpacklo_ps (b0, b1), z = _mm_unpackhi_ps (a0, a1), w = _mm_unpackhi_ps (b0, b1);
        const __m128 r = curve (_mm_movelh_ps (x, y), _mm_movehl_ps (y, x), _mm_movelh_ps (z, w), _mm_movehl_ps (w, z), f);      // lanes: frame / level 0 0, 0 1, 1 0, 1 1
        const __m128 mix = _mm_add_ps (r, _mm_mul_ps (_mm_sub_ps (_mm_movehl_ps (r, r), r), _mm_set1_ps (fr)));
        const float a = _mm_cvtss_f32 (mix);
        if (m.w >= 1.0f) return a;
        const float b = _mm_cvtss_f32 (_mm_shuffle_ps (mix, mix, 1));
        return b + (a - b) * m.w;
#else
        const float a = readMorph (phase, pos, m.level, nf);
        if (m.w >= 1.0f) return a;
        const float b = readMorph (phase, pos, m.level + 1, nf);
        return b + (a - b) * m.w;
#endif
    }

    // The same through four frames, without a kink at any of them; at the ends of the table the last frame stands in for the one beyond. Weights sum up to one.
    WTS_INLINE static void softWeights (float t, float soft, float* w) noexcept
    {
        const float t2 = t * t, t3 = t2 * t, a = 1.0f - t;
        w[0] = soft * (0.5f * (2.0f * t2 - t - t3)); w[1] = a + soft * (0.5f * (2.0f - 5.0f * t2 + 3.0f * t3) - a); w[2] = t + soft * (0.5f * (t + 4.0f * t2 - 3.0f * t3) - t); w[3] = soft * (0.5f * (t3 - t2));
    }
    float readSoft (double phase, float pos, Mip m, bool nf) const noexcept
    {
        Places p; Frames fr; alignas (16) float at[4] { pos, 0, 0, 0 }, out[4]; placeOf (phase, p, 0); for (int k = 1; k < 4; ++k) { p.at[k] = 0; p.f[k] = 0.0f; } framesOf (at, 1, fr); readRunSoft (p, fr, 1, m, nf, out); return out[0];
    }

    // --- a stretch of samples of one oscillator at once -------------------------------------------------------------------------------
    // Same results as readMorphMip sample by sample: `Places` = where the reads are (table index and fraction), `Frames` = which two frames they mix.
    static constexpr int kRun = 32;                    // most samples per run (one control tick at twice the rate); the readers work in fours and may fill up to the next multiple of four
    struct Places { alignas (16) int at[kRun]; alignas (16) float f[kRun]; };
    struct Frames { alignas (16) int off[kRun]; alignas (16) float mix[kRun]; };

    static void placeOf (double phase, Places& p, int i) noexcept { const double x = phase * kFrameSize; const int k = (int) x; p.at[i] = k & kMask; p.f[i] = (float) (x - (double) k); }

    static double wrapped (double x) noexcept { const double t = (double) (int) x; return x - (t > x ? t - 1.0 : t); }                  // x - floor (x) for |x| < 2^31
    static double wrapUp (double x) noexcept { return x < 1.0 ? x : (x < 2.0 ? x - 1.0 : x - std::floor (x)); }                      // the same for x >= 0, mostly below one

    // Where n phases read. at[] is filled up to the next multiple of four.
    static void placesOf (const double* x, int n, Places& p) noexcept
    {
#if WTS_SSE2
        const __m128d size = _mm_set1_pd ((double) kFrameSize); const __m128i mask = _mm_set1_epi32 (kMask);
        int i = 0;
        for (; i + 4 <= n; i += 4)
        {
            const __m128d a = _mm_mul_pd (_mm_loadu_pd (x + i), size), b = _mm_mul_pd (_mm_loadu_pd (x + i + 2), size); const __m128i ka = _mm_cvttpd_epi32 (a), kb = _mm_cvttpd_epi32 (b);
            _mm_store_si128 (reinterpret_cast<__m128i*> (p.at + i), _mm_and_si128 (_mm_unpacklo_epi64 (ka, kb), mask));
            _mm_store_ps (p.f + i, _mm_movelh_ps (_mm_cvtpd_ps (_mm_sub_pd (a, _mm_cvtepi32_pd (ka))), _mm_cvtpd_ps (_mm_sub_pd (b, _mm_cvtepi32_pd (kb)))));
        }
        for (; i < n; ++i) placeOf (x[i], p, i);
#else
        for (int i = 0; i < n; ++i) placeOf (x[i], p, i);
#endif
        for (int k = n; (k & 3) != 0; ++k) { p.at[k] = 0; p.f[k] = 0.0f; }
    }

    void framesOf (const float* pos, int n, Frames& out) const noexcept
    {
#if WTS_SSE2
        const __m128 top = _mm_set1_ps ((float) (numFrames - 1)); const __m128i last = _mm_set1_epi32 (numFrames - 2), size = _mm_set1_epi32 (kNumLevels * kStride / 16);
        static_assert (kNumLevels * kStride % 16 == 0 && kNumLevels * kStride / 16 < 32768);
        for (int i = 0; i < n; i += 4)
        {
            const __m128 fp = _mm_mul_ps (_mm_min_ps (_mm_max_ps (_mm_loadu_ps (pos + i), _mm_setzero_ps()), _mm_set1_ps (1.0f)), top);      // NaN -> 0
            __m128i f0 = _mm_cvttps_epi32 (fp); f0 = _mm_add_epi32 (f0, _mm_cmpgt_epi32 (f0, last));
            _mm_store_ps (out.mix + i, _mm_sub_ps (fp, _mm_cvtepi32_ps (f0)));
            _mm_store_si128 (reinterpret_cast<__m128i*> (out.off + i), _mm_slli_epi32 (_mm_madd_epi16 (f0, size), 4));
        }
#else
        for (int i = 0; i < n; ++i)
        {
            const float x = pos[i] > 0.0f ? (pos[i] < 1.0f ? pos[i] : 1.0f) : 0.0f, fp = x * (float) (numFrames - 1); const int f0 = std::min ((int) fp, numFrames - 2);
            out.mix[i] = fp - (float) f0; out.off[i] = f0 * kNumLevels * kStride;
        }
#endif
    }

    // readRun through four frames. One sample or many: the same operations
    void readRunSoft (const Places& p, const Frames& fr, int n, Mip m, bool nf, float* out) const noexcept
    {
        const float* const base = table (0, m.level, nf) - 1; constexpr int next = kNumLevels * kStride; const int last = (numFrames - 2) * next; const bool one = m.w >= 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float w[4]; softWeights (fr.mix[i], m.soft, w); const int off = fr.off[i]; const float* t = base + p.at[i] + off; const float *q[4] { off > 0 ? t - next : t, t, t + next, off < last ? t + 2 * next : t + next };
            auto level = [&] (int by) noexcept
            {
#if WTS_SSE2
                alignas (16) float y[4]; __m128 a = _mm_loadu_ps (q[0] + by), b = _mm_loadu_ps (q[1] + by), c = _mm_loadu_ps (q[2] + by), d = _mm_loadu_ps (q[3] + by); _MM_TRANSPOSE4_PS (a, b, c, d); _mm_store_ps (y, curve (a, b, c, d, _mm_set1_ps (p.f[i])));
#else
                float y[4]; for (int k = 0; k < 4; ++k) y[k] = curve (q[k] + by, p.f[i]);
#endif
                return (y[0] * w[0] + y[1] * w[1]) + (y[2] * w[2] + y[3] * w[3]);
            };
            const float x = level (0); if (one) { out[i] = x; continue; } const float z = level (kStride); out[i] = z + (x - z) * m.w;
        }
    }

    // `at` has to hold valid places up to the next multiple of four
    void readRun (const Places& p, const Frames& fr, int n, Mip m, bool nf, float* out) const noexcept
    {
        if (m.soft > 0.0f) { readRunSoft (p, fr, n, m, nf, out); return; }
        const float* const base = table (0, m.level, nf) - 1; constexpr int next = kNumLevels * kStride;
#if WTS_SSE2
        const bool one = m.w >= 1.0f; const __m128 w = _mm_set1_ps (m.w);
        for (int i = 0; i < n; i += 4)
        {
            if (n - i <= 2)      // one or two left (block size 1, the edges of a block, a note start): alone is cheaper than four lanes, same operations as readMorphMip
            {
                for (; i < n; ++i)
                {
                    const float* t = base + p.at[i] + fr.off[i]; const float* t2 = one ? t : t + kStride;
                    const __m128 a0 = _mm_loadu_ps (t), a1 = _mm_loadu_ps (t2), b0 = _mm_loadu_ps (t + next), b1 = _mm_loadu_ps (t2 + next);
                    const __m128 x = _mm_unpacklo_ps (a0, a1), y = _mm_unpacklo_ps (b0, b1), z = _mm_unpackhi_ps (a0, a1), v = _mm_unpackhi_ps (b0, b1);
                    const __m128 r = curve (_mm_movelh_ps (x, y), _mm_movehl_ps (y, x), _mm_movelh_ps (z, v), _mm_movehl_ps (v, z), _mm_set1_ps (p.f[i]));
                    const __m128 mix = _mm_add_ps (r, _mm_mul_ps (_mm_sub_ps (_mm_movehl_ps (r, r), r), _mm_set1_ps (fr.mix[i])));
                    const float a = _mm_cvtss_f32 (mix), b = _mm_cvtss_f32 (_mm_shuffle_ps (mix, mix, 1));
                    out[i] = one ? a : b + (a - b) * m.w;
                }
                return;
            }
            alignas (16) int o[4]; _mm_store_si128 (reinterpret_cast<__m128i*> (o), _mm_add_epi32 (_mm_load_si128 (reinterpret_cast<const __m128i*> (p.at + i)), _mm_load_si128 (reinterpret_cast<const __m128i*> (fr.off + i))));
            const float *a = base + o[0], *b = base + o[1], *c = base + o[2], *d = base + o[3]; const __m128 f = _mm_load_ps (p.f + i), mix = _mm_load_ps (fr.mix + i);
            auto level = [&] (int at) noexcept { const __m128 x = four (a + at, b + at, c + at, d + at, f), y = four (a + at + next, b + at + next, c + at + next, d + at + next, f); return _mm_add_ps (x, _mm_mul_ps (_mm_sub_ps (y, x), mix)); };
            __m128 r = level (0);
            if (! one) { const __m128 r2 = level (kStride); r = _mm_add_ps (r2, _mm_mul_ps (_mm_sub_ps (r, r2), w)); }
            _mm_storeu_ps (out + i, r);
        }
#else
        for (int i = 0; i < n; ++i)
        {
            const float* t = base + p.at[i] + fr.off[i];
            auto level = [&] (const float* q) noexcept { const float x = curve (q, p.f[i]), y = curve (q + next, p.f[i]); return x + (y - x) * fr.mix[i]; };
            out[i] = level (t); if (m.w < 1.0f) { const float r2 = level (t + kStride); out[i] = r2 + (out[i] - r2) * m.w; }
        }
#endif
    }

    // Phases of `count` oscillators over n samples: ph += inc[i] * ratio * drift, wrapped to [0, 1). Writes where each one reads; with `back` (timbre drift) that is
    // back[i] of a turn earlier, and `partner` gets the second read kRippleShift further on. at[] is filled up to the next multiple of four.
    static void runPhases (double* const* ph, const double* ratio, const double* drift, int count, const double* inc, int n, Places* out, const double* back, Places* partner) noexcept
    {
        bool plain = back == nullptr;                  // every phase below one and every step below one: the wrap is a comparison
        for (int u = 0; u < count; ++u) plain = plain && *ph[u] < 1.0 && inc[0] * ratio[u] * drift[u] < 0.99 && inc[n - 1] * ratio[u] * drift[u] < 0.99;
        for (int u = 0; u < count; ++u) for (int i = n; (i & 3) != 0; ++i) { out[u].at[i] = 0; out[u].f[i] = 0.0f; if (partner != nullptr) { partner[u].at[i] = 0; partner[u].f[i] = 0.0f; } }
#if WTS_SSE2
        if (plain)
        {
            constexpr int kMost = 8; __m128d p[kMost / 2], r[kMost / 2], d[kMost / 2]; const int pairs = (count + 1) / 2; const __m128d one = _mm_set1_pd (1.0), size = _mm_set1_pd ((double) kFrameSize);
            for (int k = 0; k < pairs; ++k) { const int u = 2 * k, w = std::min (u + 1, count - 1); p[k] = _mm_set_pd (*ph[w], *ph[u]); r[k] = _mm_set_pd (ratio[w], ratio[u]); d[k] = _mm_set_pd (drift[w], drift[u]); }
            Places spare;
            for (int i = 0; i < n; ++i)
            {
                const __m128d in = _mm_set1_pd (inc[i]);
                for (int k = 0; k < pairs; ++k)
                {
                    const __m128d x = _mm_mul_pd (p[k], size); const __m128i at = _mm_cvttpd_epi32 (x); const __m128 f = _mm_cvtpd_ps (_mm_sub_pd (x, _mm_cvtepi32_pd (at)));
                    Places &a = out[2 * k], &b = 2 * k + 1 < count ? out[2 * k + 1] : spare;
                    a.at[i] = _mm_cvtsi128_si32 (at); b.at[i] = _mm_cvtsi128_si32 (_mm_shuffle_epi32 (at, 1)); _mm_store_ss (a.f + i, f); _mm_store_ss (b.f + i, _mm_shuffle_ps (f, f, 1));
                    const __m128d q = _mm_add_pd (p[k], _mm_mul_pd (_mm_mul_pd (in, r[k]), d[k])); p[k] = _mm_sub_pd (q, _mm_and_pd (_mm_cmpge_pd (q, one), one));
                }
            }
            for (int k = 0; k < pairs; ++k) { _mm_store_sd (ph[2 * k], p[k]); if (2 * k + 1 < count) _mm_storeh_pd (ph[2 * k + 1], p[k]); }
            return;
        }
#endif
        for (int u = 0; u < count; ++u)
        {
            double p = *ph[u];
            for (int i = 0; i < n; ++i)
            {
                double q = p; if (back != nullptr) { q -= back[i]; q -= std::floor (q); }
                placeOf (q, out[u], i);
                if (partner != nullptr) { q += kRippleShift; if (q >= 1.0) q -= 1.0; placeOf (q, partner[u], i); }
                p += inc[i] * ratio[u] * drift[u]; p -= std::floor (p);
            }
            *ph[u] = p;
        }
    }

    std::array<int, kNumLevels> maxHarmonics {};

    // For the timbre drift: how much the levels of the audible partials 1..12 move around morph position `pos`, in dB rms per unit of position,
    // and how strongly they answer to the ripple partner read (see kRippleShift): mean |cos (2 pi h shift)|. Per table and position, so that the drift is as strong everywhere.
    static constexpr double kRippleShift = 0.21;
    struct Motion { float perPos, typical, ripple, corr; };     // perPos: the liveliest place within reach (limits the walk), typical: the mean there; corr: how much of the partner adds up in phase (autocorrelation of the frame at kRippleShift), for the level match
    // level (power) of the morphed frame at `pos`: two frames with different phases dip in between; the drift takes that out again
    WTS_INLINE float powerAt (float pos) const noexcept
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
    // Level match and mean of the shaping kinds of Shaper.h for one frame: 17 amounts of 6 numbers each (log2 of the gain at C2, C3 .. C6; mean)
    static constexpr int kFormKinds = 4, kFormNotes = 5, kFormRow = 17 * (kFormNotes + 1);
    const float* formTrim (int frame, int kind) const noexcept { return formOf.data() + (size_t) ((frame * kFormKinds + kind) * kFormRow); }
    Motion motionAt (float pos) const noexcept
    {
        pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;
        const float x = pos * (float) (numFrames - 1), y = std::max (0.0f, x - 0.5f);
        const int f = std::min ((int) x, numFrames - 2), i = std::min ((int) y, numFrames - 2), j = std::min (i + 1, numFrames - 2);
        const float a = std::min (1.0f, y - (float) i), b = x - (float) f;
        return { moveDb[(size_t) i] + (moveDb[(size_t) j] - moveDb[(size_t) i]) * a, moveAvg[(size_t) i] + (moveAvg[(size_t) j] - moveAvg[(size_t) i]) * a, rippleOf[(size_t) f] + (rippleOf[(size_t) f + 1] - rippleOf[(size_t) f]) * b, corrOf[(size_t) f] + (corrOf[(size_t) f + 1] - corrOf[(size_t) f]) * b };
    }

private:
#if WTS_SSE2
    // The curve of read() for four reads side by side, in the same order of operations.
    static inline __m128 curve (__m128 p0, __m128 p1, __m128 p2, __m128 p3, __m128 f) noexcept
    {
        const __m128 half = _mm_set1_ps (0.5f);
        const __m128 c1 = _mm_mul_ps (half, _mm_sub_ps (p2, p0));
        const __m128 c2 = _mm_sub_ps (_mm_add_ps (_mm_sub_ps (p0, _mm_mul_ps (_mm_set1_ps (2.5f), p1)), _mm_add_ps (p2, p2)), _mm_mul_ps (half, p3));
        const __m128 c3 = _mm_add_ps (_mm_mul_ps (half, _mm_sub_ps (p3, p0)), _mm_mul_ps (_mm_set1_ps (1.5f), _mm_sub_ps (p1, p2)));
        return _mm_add_ps (_mm_mul_ps (_mm_add_ps (_mm_mul_ps (_mm_add_ps (_mm_mul_ps (c3, f), c2), f), c1), f), p1);
    }
    static inline __m128 four (const float* a, const float* b, const float* c, const float* d, __m128 f) noexcept      // four reads, each from the four points at its pointer
    {
        const __m128 r0 = _mm_loadu_ps (a), r1 = _mm_loadu_ps (b), r2 = _mm_loadu_ps (c), r3 = _mm_loadu_ps (d);
        const __m128 x = _mm_unpacklo_ps (r0, r1), y = _mm_unpacklo_ps (r2, r3), z = _mm_unpackhi_ps (r0, r1), w = _mm_unpackhi_ps (r2, r3);
        return curve (_mm_movelh_ps (x, y), _mm_movehl_ps (y, x), _mm_movelh_ps (z, w), _mm_movehl_ps (w, z), f);
    }
#else
    static inline float curve (const float* p, float f) noexcept
    {
        const float c1 = 0.5f * (p[2] - p[0]), c2 = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3], c3 = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
        return ((c3 * f + c2) * f + c1) * f + p[1];
    }
#endif
    void allocate (int nFrames);
    void closeEdges();
    void measureMotion();
    void measureForms();
    std::vector<float> formOf;
    std::array<float, kMaxFrames> moveDb {}, moveAvg {}, rippleOf {}, corrOf {}, powerOf {}, crossOf {}, fundOf {};
    std::vector<float> data, dataNF;
};
}
