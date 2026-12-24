#pragma once
// Clean octave for the shimmer (docs/Effekte-Plan.md section 4): short-time spectrum, the phase of every bin doubled (z^2 / |z|), back with a transform of half the length. Doubling
// is a whole-number step, so the octave is exact and no phase has to be remembered. Own code. Left and right share one complex transform (left = real, right = imaginary part).
// The arithmetic of one step is spread evenly over the samples until the next step (work()), so no single small block has to carry a whole transform. Price: one step more delay.
#include <vector>
#include <cmath>
#include <algorithm>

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
    // butterflies at .. at+n of one pass, half = distance
    static void pass (float* a, float* b, const float* cr, const float* ci, float sign, int half, int from, int n) noexcept
    {
        while (n > 0)
        {
            const int k0 = from & (half - 1), base = (from - k0) * 2, m = std::min (n, half - k0);
            float *ar = a + base + k0, *ai = b + base + k0, *br = ar + half, *bi = ai + half; const float *c = cr + half + k0, *s = ci + half + k0;
            for (int k = 0; k < m; ++k)
            {
                const float tq = br[k] * c[k] - sign * bi[k] * s[k], tp = sign * br[k] * s[k] + bi[k] * c[k], ur = ar[k], ui = ai[k];
                ar[k] = ur + tq; ai[k] = ui + tp; br[k] = ur - tq; bi[k] = ui - tp;
            }
            from += m; n -= m;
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
