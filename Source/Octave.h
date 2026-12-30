#pragma once
// Clean octave for the shimmer (docs/Effekte-Plan.md section 4): short-time spectrum, the phase of every bin doubled (z^2 / |z|), back with a transform of half the length. Doubling
// is a whole-number step, so the octave is exact and no phase has to be remembered. Own code. Left and right share one complex transform (left = real, right = imaginary part).
// The arithmetic of one step is spread evenly over the samples until the next step (work()), so no single small block has to carry a whole transform. Price: one step more delay.
#include <vector>
#include <cmath>
#include <algorithm>
#include "Simd.h"

namespace wts
{
class OctaveUp
{
public:
    void prepare (double sampleRate)
    {
        N = 4096; while ((double) N < 4096.0 * sampleRate / 48000.0 * 0.75) N <<= 1;           // 4096 at 44.1 / 48 kHz, 8192 at 88.2 / 96 kHz
        K = N / 2; H = N / 8; bits = 0; while ((1 << bits) < N) ++bits;
        for (auto* v : { &inL, &inR, &win, &re, &im, &tr, &ti }) v->assign ((size_t) N, 0.0f);
        for (auto* v : { &outL, &outR }) v->assign ((size_t) (2 * K), 0.0f);
        wout.assign ((size_t) K, 0.0f); xr.assign ((size_t) K, 0.0f); xi.assign ((size_t) K, 0.0f);
        const double tau = 6.283185307179586;
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (tau * i / N));
        for (int i = 0; i < K; ++i) wout[(size_t) i] = (float) (0.5 - 0.5 * std::cos (tau * i / K));
        for (int half = 1; half < N; half <<= 1) for (int k = 0; k < half; ++k) { tr[(size_t) (half + k)] = (float) std::cos (-tau * k / (2 * half)); ti[(size_t) (half + k)] = (float) std::sin (-tau * k / (2 * half)); }
        revN.resize ((size_t) N); revK.resize ((size_t) K); for (int i = 0; i < N; ++i) revN[(size_t) i] = rev (i, bits); for (int i = 0; i < K; ++i) revK[(size_t) i] = rev (i, bits - 1);
        total = 2 * N + bits * (N / 2) + 2 * K + (bits - 1) * (K / 2) + 2 * K; budget = total / (H / 16 - 1) + 16;
        reset();
    }
    void reset() noexcept
    {
        for (auto* v : { &inL, &inR, &outL, &outR }) std::fill (v->begin(), v->end(), 0.0f);
        w = cnt = rd = 0; stage = -1;
    }
    template <typename F> void eachLine (F&& f) { for (auto* v : { &inL, &inR, &outL, &outR }) f (*v); }
    void restart() noexcept { w = cnt = rd = 0; stage = -1; }             // the lines are clean already
    int memory() const noexcept { return N + 2 * K + 2 * H; }             // so long an input can still be heard
    int delaySamples() const noexcept { return N - K / 2 + H; }           // middle of the window to middle of the output, plus the step for the arithmetic

    void process (float l, float r, float& ol, float& orr) noexcept
    {
        inL[(size_t) w] = l; inR[(size_t) w] = r; w = (w + 1) & (N - 1);
        if (++cnt == H) { cnt = 0; start = w; outAt = (rd + H) & (2 * K - 1); stage = 0; at = 0; }
        if ((cnt & 15) == 0 && stage >= 0) work();
        ol = outL[(size_t) rd]; orr = outR[(size_t) rd]; outL[(size_t) rd] = outR[(size_t) rd] = 0.0f; rd = (rd + 1) & (2 * K - 1);
    }

private:
    static int rev (int x, int b) noexcept { int y = 0; for (int i = 0; i < b; ++i) { y = (y << 1) | (x & 1); x >>= 1; } return y; }
    // butterflies at .. at+n of one pass, half = distance. Four at a time from the next multiple of four on; a run may begin and end anywhere, the bits do not depend on it
    static void pass (float* a, float* b, const float* cr, const float* ci, float sign, int half, int from, int n) noexcept
    {
        const int end = from + n, four = std::min (end, (from + 3) & ~3), last = four + ((end - four) & ~3);
        single (a, b, cr, ci, sign, half, from, four);
        if (half < 4)                                                     // the partners lie within one or two vectors
        {
            const int k1 = half == 2 ? 1 : 0; const float *c = cr + half, *s = ci + half; const F4 cc = F4::of (c[0], c[k1], c[0], c[k1]), ss = F4::of (s[0], s[k1], s[0], s[k1]) * F4::all (sign);
            for (int f = four; f < last; f += 4)
            {
                float *pr = a + 2 * f, *pi = b + 2 * f; const F4 r0 = F4::load (pr), r1 = F4::load (pr + 4), i0 = F4::load (pi), i1 = F4::load (pi + 4); F4 r[2], i[2];
                if (half == 1) { turn (F4::evens (r0, r1), F4::evens (i0, i1), F4::odds (r0, r1), F4::odds (i0, i1), cc, ss, r, i); F4::zipLow (r[0], r[1]).store (pr); F4::zipHigh (r[0], r[1]).store (pr + 4); F4::zipLow (i[0], i[1]).store (pi); F4::zipHigh (i[0], i[1]).store (pi + 4); }
                else { turn (F4::lowHalves (r0, r1), F4::lowHalves (i0, i1), F4::highHalves (r0, r1), F4::highHalves (i0, i1), cc, ss, r, i); F4::lowHalves (r[0], r[1]).store (pr); F4::highHalves (r[0], r[1]).store (pr + 4); F4::lowHalves (i[0], i[1]).store (pi); F4::highHalves (i[0], i[1]).store (pi + 4); }
            }
        }
        else for (int f = four; f < last;)
        {
            const int k0 = f & (half - 1), base = (f - k0) * 2, m = std::min (last - f, half - k0); const F4 sg = F4::all (sign);
            float *ar = a + base + k0, *ai = b + base + k0, *br = ar + half, *bi = ai + half; const float *c = cr + half + k0, *s = ci + half + k0;
            for (int k = 0; k < m; k += 4) { F4 r[2], i[2]; turn (F4::load (ar + k), F4::load (ai + k), F4::load (br + k), F4::load (bi + k), F4::load (c + k), F4::load (s + k) * sg, r, i); r[0].store (ar + k); i[0].store (ai + k); r[1].store (br + k); i[1].store (bi + k); }
            f += m;
        }
        single (a, b, cr, ci, sign, half, last, end);
    }
    static void turn (F4 ur, F4 ui, F4 x, F4 y, F4 c, F4 s, F4* r, F4* i) noexcept { const F4 tq = x * c - y * s, tp = x * s + y * c; r[0] = ur + tq; i[0] = ui + tp; r[1] = ur - tq; i[1] = ui - tp; }
    static void single (float* a, float* b, const float* cr, const float* ci, float sign, int half, int from, int end) noexcept
    {
        for (int f = from; f < end; ++f)
        {
            const int k = f & (half - 1), at = (f - k) * 2 + k; const float c = cr[half + k], s = ci[half + k] * sign, x = a[at + half], y = b[at + half], tq = x * c - y * s, tp = x * s + y * c, ur = a[at], ui = b[at];
            a[at] = ur + tq; b[at] = ui + tp; a[at + half] = ur - tq; b[at + half] = ui - tp;
        }
    }
    void work() noexcept
    {
        int left = budget;
        while (left > 0 && stage >= 0)
        {
            int len, cost = 1;
            if (stage == 0) { len = N; cost = 2; } else if (stage <= bits) len = N / 2; else if (stage == bits + 1) { len = N / 4; cost = 4; } else if (stage <= 2 * bits) len = K / 2; else { len = K; cost = 2; }
            const int n = std::min (len - at, std::max (1, left / cost));
            if (stage == 0)                                              // window, sorted for the transform
                for (int i = at; i < at + n; ++i) { const size_t j = (size_t) ((start + i) & (N - 1)), t = (size_t) revN[(size_t) i]; re[t] = inL[j] * win[(size_t) i]; im[t] = inR[j] * win[(size_t) i]; }
            else if (stage <= bits) pass (re.data(), im.data(), tr.data(), ti.data(), 1.0f, 1 << (stage - 1), at, n);
            else if (stage == bits + 1) for (int k = at; k < at + n; ++k) twice (k);
            else if (stage <= 2 * bits) pass (xr.data(), xi.data(), tr.data(), ti.data(), -1.0f, 1 << (stage - bits - 2), at, n);
            else
            {
                const float g = 2.0f / (float) N / 1.5f;
                for (int i = at; i < at + n; ++i) { const size_t j = (size_t) ((outAt + i) & (2 * K - 1)); const float f = g * wout[(size_t) i]; outL[j] += xr[(size_t) i] * f; outR[j] += xi[(size_t) i] * f; }
            }
            left -= n * cost; if ((at += n) >= len) { at = 0; if (++stage > 2 * bits + 1) stage = -1; }
        }
    }
    static void square (float& a, float& b) noexcept { const float m = std::sqrt (a * a + b * b); if (m > 1.0e-12f) { const float x = (a * a - b * b) / m; b = 2.0f * a * b / m; a = x; } else a = b = 0.0f; }
    // bin k: split into left and right, double the phases (seen from the middle of the window: factor (-1)^k before and after), write bin k and its mirror image into the half transform
    void twice (int k) noexcept
    {
        const size_t p = (size_t) revK[(size_t) k], q = (size_t) revK[(size_t) ((K - k) & (K - 1))];
        if (k == 0) { xr[p] = xi[p] = 0.0f; const size_t m = (size_t) revK[(size_t) (K / 2)]; xr[m] = xi[m] = 0.0f; return; }
        const size_t a = (size_t) k, b = (size_t) (N - k);
        float lr = 0.5f * (re[a] + re[b]), li = 0.5f * (im[a] - im[b]), rr = 0.5f * (im[a] + im[b]), ri = 0.5f * (re[b] - re[a]);
        square (lr, li); square (rr, ri); const float s = (k & 1) ? -0.5f : 0.5f; lr *= s; li *= s; rr *= s; ri *= s;                       // half: the mirror bin carries the other half
        xr[p] = lr - ri; xi[p] = li + rr; xr[q] = lr + ri; xi[q] = -li + rr;
    }

    int N = 4096, K = 2048, H = 512, bits = 12, w = 0, cnt = 0, rd = 0, stage = -1, at = 0, start = 0, outAt = 0, total = 1, budget = 1;
    std::vector<int> revN, revK;
    std::vector<float> inL, inR, win, wout, re, im, xr, xi, tr, ti, outL, outR;
};
}
