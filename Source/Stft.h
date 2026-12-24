#pragma once
// Short-time spectrum shared by the spectral effects and the pitched echo (docs/Effekte-2-Plan.md section 2). Hann window on the way in and on the way out. Own code.
// Left and right share one complex transform (left = real, right = imaginary part). The arithmetic of one step is spread evenly over the samples until the next step (work()), as in
// Octave.h, so no single small block has to carry a whole transform. Price: one step more delay, latency() = window + step, and that only in the wet way.
// What happens to the spectrum is the business of an `Op`: it works through the bins in passes, each in small pieces:
//     void begin() noexcept;                              a new step starts (once per step(): read the settings here)
//     int passes() const; int length (int pass) const;    how many pieces of work a pass has (may depend on the passes before)
//     int cost (int pass) const;                          price of one piece, in butterflies
//     int total() const;                                  price of all passes together, never less than what really comes
//     void run (int pass, int from, int n, StftBins&);    pieces from .. from + n - 1
#include "SpectralVoice.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace wts
{
using spec::F4;
#if WTS_SPEC_SSE
inline F4 fMax (F4 a, F4 b) noexcept { return { _mm_max_ps (a.v, b.v) }; }
inline F4 fMin (F4 a, F4 b) noexcept { return { _mm_min_ps (a.v, b.v) }; }
inline F4 fSqrt (F4 a) noexcept { return { _mm_sqrt_ps (a.v) }; }
inline F4 fDiv (F4 a, F4 b) noexcept { return { _mm_div_ps (a.v, b.v) }; }
inline F4 fLess (F4 a, F4 b, F4 yes, F4 no) noexcept { const auto m = _mm_cmplt_ps (a.v, b.v); return { _mm_or_ps (_mm_and_ps (m, yes.v), _mm_andnot_ps (m, no.v)) }; }
#else
inline F4 fMax (F4 a, F4 b) noexcept { return F4::make ([&] (int i) { return a.v[i] > b.v[i] ? a.v[i] : b.v[i]; }); }
inline F4 fMin (F4 a, F4 b) noexcept { return F4::make ([&] (int i) { return a.v[i] < b.v[i] ? a.v[i] : b.v[i]; }); }
inline F4 fSqrt (F4 a) noexcept { return F4::make ([&] (int i) { return std::sqrt (a.v[i]); }); }
inline F4 fDiv (F4 a, F4 b) noexcept { return F4::make ([&] (int i) { return a.v[i] / b.v[i]; }); }
inline F4 fLess (F4 a, F4 b, F4 yes, F4 no) noexcept { return F4::make ([&] (int i) { return a.v[i] < b.v[i] ? yes.v[i] : no.v[i]; }); }
#endif

// Bins 0 .. bins-1 of both channels; the arrays are padded to a multiple of four. Bin 0 and the topmost one are silent on the way back.
struct StftBins { float *re[2] {}, *im[2] {}; int bins = 0; };

// One complex transform, cut into rounds and pieces so that the work can be spread. The input goes in sorted by order[]; four() is the first two rounds in one, then pass() for the distances 4, 8, ..
struct FftRounds
{
    int N = 4096, bits = 12; std::vector<int> order; std::vector<float> re, im, tr, ti;
    void size (int window)
    {
        N = window; bits = 0; while ((1 << bits) < N) ++bits; for (auto* v : { &re, &im, &tr, &ti }) v->assign ((size_t) N, 0.0f);
        for (int half = 1; half < N; half <<= 1) for (int k = 0; k < half; ++k) { tr[(size_t) (half + k)] = (float) std::cos (-6.283185307179586 * k / (2 * half)); ti[(size_t) (half + k)] = (float) std::sin (-6.283185307179586 * k / (2 * half)); }
        order.resize ((size_t) N); for (int i = 0; i < N; ++i) { int y = 0, x = i; for (int b = 0; b < bits; ++b) { y = (y << 1) | (x & 1); x >>= 1; } order[(size_t) i] = y; }
    }
    static constexpr int kFour = 5; static constexpr int passCost (int k) noexcept { return k == 2 ? 8 : k == 3 ? 6 : 4; }      // prices of the pieces, measured (only their ratio counts)
    // the first two rounds of the transform in one: no factors needed. sign: 1 forward, -1 back
    static void four (float* a, float* b, float sign, int from, int n) noexcept
    {
        for (int i = 4 * from; i < 4 * (from + n); i += 4)
        {
            const float r0 = a[i] + a[i + 1], r1 = a[i] - a[i + 1], r2 = a[i + 2] + a[i + 3], r3 = a[i + 2] - a[i + 3], i0 = b[i] + b[i + 1], i1 = b[i] - b[i + 1], i2 = b[i + 2] + b[i + 3], i3 = b[i + 2] - b[i + 3];
            a[i] = r0 + r2; b[i] = i0 + i2; a[i + 2] = r0 - r2; b[i + 2] = i0 - i2; a[i + 1] = r1 + sign * i3; b[i + 1] = i1 - sign * r3; a[i + 3] = r1 - sign * i3; b[i + 3] = i1 + sign * r3;
        }
    }
    // butterflies, four at a time, of the round with distance `half` (4 or more)
    void pass (float sign, int half, int from, int n) noexcept
    {
        const F4 sg = F4::all (sign); from *= 4; n *= 4;
        while (n > 0)
        {
            const int k0 = from & (half - 1), base = (from - k0) * 2, m = std::min (n, half - k0);
            float *ar = re.data() + base + k0, *ai = im.data() + base + k0, *br = ar + half, *bi = ai + half; const float *c = tr.data() + half + k0, *s = ti.data() + half + k0;
            for (int k = 0; k < m; k += 4)
            {
                const F4 x = F4::load (br + k), y = F4::load (bi + k), cc = F4::load (c + k), ss = F4::load (s + k) * sg, tq = x * cc - y * ss, tp = x * ss + y * cc, ur = F4::load (ar + k), ui = F4::load (ai + k);
                (ur + tq).store (ar + k); (ui + tp).store (ai + k); (ur - tq).store (br + k); (ui - tp).store (bi + k);
            }
            from += m; n -= m;
        }
    }
};

class Stft : private FftRounds
{
public:
    static int windowFor (int at48, double sampleRate) noexcept { int n = at48; while ((double) n < (double) at48 * sampleRate / 48000.0 * 0.75) n <<= 1; return n; }      // the same length in time at 88.2 / 96 kHz
    void prepare (int window, int overlap)
    {
        size (window); M = N / 2 + 1; win.assign ((size_t) N, 0.0f);
        const size_t pad = (size_t) ((M + 7) & ~3); line.assign ((size_t) (6 * N), 0.0f); inL = line.data(); inR = inL + N; outL = inR + N; outR = outL + 2 * N;
        store.assign (4 * pad, 0.0f); for (int c = 0; c < 2; ++c) { bin.re[c] = store.data() + (size_t) (2 * c) * pad; bin.im[c] = bin.re[c] + pad; } bin.bins = M;
        const double tau = 6.283185307179586; energy = 0;
        inPrice = N >= 8192 ? 42 : kWindow; joinPrice = N >= 8192 ? 20 : kJoin;      // the large ones hop through more memory than the nearest cache holds: twice the time per unit, measured
        own = N / 4 * (inPrice + kWindow + 2 * kFour) + M * kSplit + N / 2 * joinPrice; for (int k = 2; k < bits; ++k) own += 2 * (N / 8 * passCost (k));
        for (int i = 0; i < N; ++i) { win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (tau * i / N)); energy += (double) win[(size_t) i] * win[(size_t) i]; } setStep (N / overlap);
        restart();
    }
    // any step up to about a sixth of the window: the sum of the squared windows is flat to -80 dB. The new one counts from the next step on; it may be called from begin()
    void setStep (int samples) noexcept { H = samples; gain = (float) (H / energy / N); }
    std::vector<float>& memory() noexcept { return line; }               // what has to be cleared before restart()
    void restart() noexcept { w = cnt = rd = 0; stage = -1; }
    void reset() noexcept { std::fill (line.begin(), line.end(), 0.0f); restart(); }
    int window() const noexcept { return N; }
    int step() const noexcept { return H; }
    int bins() const noexcept { return M; }
    int latency() const noexcept { return N + H; }                        // exact: an unchanged spectrum gives the input so many samples later

    template <typename Op> void process (float l, float r, float& ol, float& orr, Op& op) noexcept
    {
        inL[w] = l; inR[w] = r; w = (w + 1) & (N - 1);
        if (++cnt == H)
        {
            cnt = 0; start = w; stage = 0; at = 0; op.begin(); outAt = (rd + H + 1) & (2 * N - 1);
            budget = (own + op.total()) / (H / 16 - 1) + 16;
        }
        if ((cnt & 15) == 0 && stage >= 0) work (op);
        ol = outL[rd]; orr = outR[rd]; outL[rd] = outR[rd] = 0.0f; rd = (rd + 1) & (2 * N - 1);
    }

private:
    static constexpr int kWindow = 11, kSplit = 4, kJoin = 6;
    void split (int from, int n) noexcept                                  // the two channels out of the one transform
    {
        for (int k = from; k < from + n; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) ((N - k) & (N - 1));
            bin.re[0][k] = 0.5f * (re[a] + re[b]); bin.im[0][k] = 0.5f * (im[a] - im[b]); bin.re[1][k] = 0.5f * (im[a] + im[b]); bin.im[1][k] = 0.5f * (re[b] - re[a]);
        }
    }
    void join (int from, int n) noexcept                                   // and back, already sorted for the way back
    {
        for (int k = from; k < from + n; ++k)
        {
            if (k == 0) { const size_t p = (size_t) order[0], q = (size_t) order[(size_t) (N / 2)]; re[p] = im[p] = re[q] = im[q] = 0.0f; continue; }
            const size_t p = (size_t) order[(size_t) k], q = (size_t) order[(size_t) (N - k)]; const float lr = bin.re[0][k], li = bin.im[0][k], rr = bin.re[1][k], ri = bin.im[1][k];
            re[p] = lr - ri; im[p] = li + rr; re[q] = lr + ri; im[q] = rr - li;
        }
    }
    template <typename Op> void work (Op& op) noexcept
    {
        const int rounds = bits - 1, ops = op.passes(), opAt = rounds + 2, joinAt = opAt + ops, last = joinAt + rounds + 1; int left = budget;      // 0 window, 1..rounds, split, op, join, rounds, out
        while (left > 0 && stage >= 0)
        {
            int len, cost;
            if (stage == 0 || stage == last) { len = N / 4; cost = stage == 0 ? inPrice : kWindow; }
            else if (stage == 1 || stage == joinAt + 1) { len = N / 4; cost = kFour; }
            else if (stage <= rounds || (stage > joinAt && stage < last)) { len = N / 8; cost = passCost (stage <= rounds ? stage : stage - joinAt); }
            else if (stage == opAt - 1) { len = M; cost = kSplit; }
            else if (stage == joinAt) { len = N / 2; cost = joinPrice; }
            else { len = op.length (stage - opAt); cost = std::max (1, op.cost (stage - opAt)); }
            const int n = std::min (len - at, std::max (1, left / cost));
            if (n > 0)
            {
                if (stage == 0) for (int i = 4 * at; i < 4 * (at + n); ++i) { const int j = (start + i) & (N - 1); const size_t t = (size_t) order[(size_t) i]; re[t] = inL[j] * win[(size_t) i]; im[t] = inR[j] * win[(size_t) i]; }
                else if (stage == 1) four (re.data(), im.data(), 1.0f, at, n);
                else if (stage <= rounds) pass (1.0f, 1 << stage, at, n);
                else if (stage == opAt - 1) split (at, n);
                else if (stage < joinAt) op.run (stage - opAt, at, n, bin);
                else if (stage == joinAt) join (at, n);
                else if (stage == joinAt + 1) four (re.data(), im.data(), -1.0f, at, n);
                else if (stage < last) pass (-1.0f, 1 << (stage - joinAt), at, n);
                else for (int i = 4 * at; i < 4 * (at + n); ++i) { const int j = (outAt + i) & (2 * N - 1); const float f = gain * win[(size_t) i]; outL[j] += re[(size_t) i] * f; outR[j] += im[(size_t) i] * f; }
            }
            left -= n * cost; if ((at += n) >= len) { at = 0; if (++stage > last) stage = -1; }
        }
    }

    int H = 512, M = 2049, w = 0, cnt = 0, rd = 0, stage = -1, at = 0, start = 0, outAt = 0, budget = 1, own = 1, inPrice = 11, joinPrice = 6; float gain = 1; double energy = 1;
    std::vector<float> line, win, store; float *inL = nullptr, *inR = nullptr, *outL = nullptr, *outR = nullptr; StftBins bin;
};
}
