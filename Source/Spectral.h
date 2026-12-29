#pragma once
// Module "Spektral" (docs/Effekte-2-Plan.md section 3): Standbild (frozen chord), Verwischen (every bin rings on by itself), Teilton-Echo (every third of an octave has its own echo
// time on the beat grid). Own code. Everything that costs time runs inside Stft and is spread over the samples there.
#include "Stft.h"
#include "FxModule.h"
#include "FxMotion.h"
#include <atomic>

namespace wts
{
struct SpectralFxParams
{
    int mode = 0, when = 2, sync = 2, steps = 8, pattern = 2; float mix = 0, life = 0.35f, tilt = 0, fb = 0.55f, time = 2, bassHz = 150; bool freeze = false, wetOnly = false;
    const float* mixMod = nullptr;
};

// What the first two kinds share: the spectrum of the step before and the swaying of the phases
struct SpectralSway
{
    std::vector<float> prev, off; int pad = 0; uint32_t rnd = 1;
    void prepare (int bins) { pad = (bins + 7) & ~3; prev.assign ((size_t) (4 * pad), 0.0f); off.assign ((size_t) (2 * pad), 0.0f); }
    void reset() noexcept { std::fill (prev.begin(), prev.end(), 0.0f); std::fill (off.begin(), off.end(), 0.0f); rnd = 0x1234567u; }
    float* pr (int c) noexcept { return prev.data() + 2 * c * pad; }
    float* pi (int c) noexcept { return pr (c) + pad; }
    // The phases sway around their place, they never walk away from it: a random walk would take up to 5 dB and the tone would fall apart. Gives the turn as (cos, sin).
    void step (int c, int k, F4 life, F4& co, F4& si) noexcept
    {
        float r[4]; for (float& x : r) { rnd = rnd * 1664525u + 1013904223u; x = (float) (int32_t) rnd * (1.0f / 2147483648.0f); }
        float* p = off.data() + c * pad + k; const F4 half = F4::all (0.499f), x = fMin (half, fMax (F4::zero() - half, F4::load (p) * F4::all (0.985f) + life * F4::load (r))); x.store (p);
        si = spec::sinTurns (x); co = spec::sinTurns (F4::all (0.25f) - x.abs());
    }
};
// turn per step of a bin: X * conj (X before), brought to length 1. That is the momentary frequency, and no angle has to be calculated
inline void spectralTurn (F4 a, F4 b, F4 pa, F4 pb, F4& c, F4& s) noexcept
{
    const F4 x = a * pa + b * pb, y = b * pa - a * pb, k = fDiv (F4::all (1.0f), fSqrt (x * x + y * y + F4::all (1.0e-30f))); c = x * k; s = y * k;
}

class SpectralStill
{
public:
    static constexpr int kImages = 4;
    void prepare (Stft& stft, double sampleRate) { S = &stft; sr = sampleRate; bins = stft.bins(); pad = (bins + 7) & ~3; mem.assign ((size_t) (kImages * 2 * 4 * pad), 0.0f); sum.assign ((size_t) (4 * pad), 0.0f); }
    void restart() noexcept { for (auto& x : im) x = {}; now = -1; wait = wait2 = -1; since = 1 << 28; bars.reset(); bar = false; heard = 0; lastWhen = -1; wasFrozen = false; keys = true; }
    bool live() const noexcept { return now >= 0 && ! im[now].gone; }
    void grid (const FxBlock& b, int i) noexcept { bars.begin (b, i, b.bar, b.barStart, sr, 0.05); }
    // once per sample: decides when a picture is taken and when it dies away
    void tick (const FxBlock& b, int i, int& event, const SpectralFxParams& p, float l, float r) noexcept
    {
        heard += (0.5f * (l * l + r * r) - heard) * hearing;
        bool start = false; while (event < b.startEvents && b.starts[event] <= b.pos + i) { start = start || b.starts[event] == b.pos + i; ++event; }
        const bool down = b.gate == nullptr || b.gate[i] > 0.5f, beat = bars.tick(); const int late = (int) (0.117 * sr);
        if (p.when != lastWhen) { if (lastWhen >= 0 && ! (p.when == 0 && p.freeze)) leave(); wasFrozen = false; lastWhen = p.when; wait = wait2 = -1; }      // a picture that was still to be taken belonged to the old way of taking it
        bool off = b.cut && b.pos + i == 0; for (int k = 0; k < b.offEvents; ++k) off = off || b.offs[k] == b.pos + i;      // stop, jump, "all notes off"
        if (off) { leave(); wait = wait2 = -1; if (p.when == 0) wasFrozen = p.freeze; }
        if (p.when == 0) { if (p.freeze && ! wasFrozen) wait = late; if (! p.freeze && wasFrozen) { leave(); wait = -1; } wasFrozen = p.freeze; }
        else
        {
            if (! down && keys) leave();
            if (start && ! keys && ! b.songOn) bars.startNow();              // without a song the first key is the one
            if (start && since > (int) (0.04 * sr))                          // the keys of a chord count as one
            {
                since = 0;
                if (bar && wait >= 0) { if (late - wait < (int) (0.06 * sr)) wait = late; }                          // played a little behind the beat
                else if (p.when == 1 || ! live()) { if (wait < 0) wait = late; else wait2 = late; }
            }
            if (p.when == 2 && beat && down) { wait = late; bar = true; }
        }
        keys = down; if (since < 1 << 28) ++since; if (wait > 0) --wait; if (wait2 > 0) --wait2;
    }
    void set (const SpectralFxParams& p) noexcept { life = p.life; hold = p.time; hearing = fxCoef (0.02, sr); }
    void leave() noexcept { for (auto& x : im) x.gone = true; }

    // ---- inside the transform
    void begin() noexcept
    {
        const float step = (float) (S->step() / sr), up = 1.0f - std::exp (-step / 0.12f), down = std::exp (-6.9077553f * step / std::max (0.01f, hold)); grab = -1;
        if (wait == 0)
        {
            const bool sound = heard > 1.0e-6f; if (sound || lastWhen != 0) { wait = wait2; wait2 = -1; bar = false; }      // by hand: it waits for a sound. Otherwise the old picture stays
            if (sound) { leave(); now = (now + 1) & (kImages - 1); grab = now; im[now] = {}; im[now].used = true; im[now].gone = lastWhen != 0 && ! keys; }      // a short note: its picture appears and dies away at once
        }
        count = 0; for (int k = 0; k < kImages; ++k) { auto& x = im[k]; if (! x.used) continue; x.rise += (1.0f - x.rise) * up; if (x.gone) x.fall *= down; if (x.fall < 1.0e-4f) { x = {}; if (now == k) now = -1; continue; } list[count++] = k; }
        std::fill (sum.begin(), sum.end(), 0.0f); swayLife = F4::all (life * 0.22f * 0.15915494f); makeUp = 1.0f + 0.16f * life * life;
    }
    int passes() const noexcept { return 2 + count; }
    int length (int) const noexcept { return 2 * (pad / 4); }
    int cost (int pass) const noexcept { return pass == 0 ? (grab >= 0 ? 24 : 8) : pass <= count ? 11 : count == 0 ? 2 : 37; }
    int total() const noexcept { int t = 0; for (int k = 0; k < passes(); ++k) t += length (k) * cost (k); return t; }
    void run (int pass, int from, int n, StftBins& b) noexcept
    {
        const int per = pad / 4;
        for (int q = from; q < from + n; ++q)
        {
            const int c = q >= per ? 1 : 0, k = 4 * (q - c * per); float *re = b.re[c] + k, *imag = b.im[c] + k;
            if (pass == 0)
            {
                const F4 x = F4::load (re), y = F4::load (imag); float *pr = sway.pr (c) + k, *pi = sway.pi (c) + k;
                if (grab >= 0) { F4 co, si; spectralTurn (x, y, F4::load (pr), F4::load (pi), co, si); float* m = image (grab, c) + k; x.store (m); y.store (m + pad); co.store (m + 2 * pad); si.store (m + 3 * pad); }
                x.store (pr); y.store (pi);
            }
            else if (pass <= count)
            {
                const int j = list[pass - 1]; float* m = image (j, c) + k; const F4 x = F4::load (m), y = F4::load (m + pad), co = F4::load (m + 2 * pad), si = F4::load (m + 3 * pad), u = x * co - y * si, v = x * si + y * co, g = F4::all (im[j].rise * im[j].fall);
                if (j != grab) { u.store (m); v.store (m + pad); }
                float* t = sum.data() + 2 * c * pad + k; const bool same = j == grab; (F4::load (t) + g * (same ? x : u)).store (t); (F4::load (t + pad) + g * (same ? y : v)).store (t + pad);
            }
            else if (count == 0) { F4::zero().store (re); F4::zero().store (imag); }
            else { F4 co, si; sway.step (c, k, swayLife, co, si); const float* t = sum.data() + 2 * c * pad + k; const F4 g = F4::all (makeUp), x = F4::load (t) * g, y = F4::load (t + pad) * g; (x * co - y * si).store (re); (x * si + y * co).store (imag); }
        }
    }
    SpectralSway sway;
private:
    struct Image { bool used = false, gone = false; float rise = 0, fall = 1; };
    float* image (int j, int c) noexcept { return mem.data() + (size_t) ((j * 2 + c) * 4 * pad); }
    Stft* S = nullptr; double sr = 48000; int bins = 0, pad = 0, now = -1, wait = -1, wait2 = -1, since = 1 << 28, lastWhen = -1, grab = -1, count = 0, list[kImages] {}; bool bar = false, wasFrozen = false, keys = true;
    float life = 0, hold = 2, heard = 0, hearing = 0.001f, makeUp = 1; F4 swayLife = F4::zero(); Image im[kImages]; std::vector<float> mem, sum; FxGrid bars;
};

class SpectralSmear
{
public:
    void prepare (Stft& stft, double sampleRate) { S = &stft; sr = sampleRate; bins = stft.bins(); pad = (bins + 7) & ~3; amp.assign ((size_t) (2 * (pad + 2 * kEdge)), 0.0f); mem.assign ((size_t) (2 * 6 * pad), 0.0f); }
    void restart() noexcept { std::fill (amp.begin(), amp.end(), 0.0f); std::fill (mem.begin(), mem.end(), 0.0f); }
    void set (const SpectralFxParams& p) noexcept { life = p.life; hold = p.time; tilt = p.tilt; }
    void begin() noexcept { fall = std::exp (-6.9077553f * (float) (S->step() / sr) / std::max (0.01f, hold)); swayLife = F4::all (life * 0.22f * 0.15915494f); }
    int passes() const noexcept { return 2; }
    int length (int) const noexcept { return 2 * (pad / 4); }
    int cost (int pass) const noexcept { return pass == 0 ? 8 : 67; }
    int total() const noexcept { return 75 * length (0); }
    void run (int pass, int from, int n, StftBins& b) noexcept
    {
        const int per = pad / 4; const float ct = std::max (-1.0f, std::min (1.0f, tilt));
        const F4 zero = F4::zero(), one = F4::all (1.0f), tiny = F4::all (1.0e-9f), noisy = F4::all (std::min (0.0f, ct)), tonal = F4::all (std::max (0.0f, ct)), rel = F4::all (fall), up = F4::all (0.35f);
        for (int q = from; q < from + n; ++q)
        {
            const int c = q >= per ? 1 : 0, k = 4 * (q - c * per); float *re = b.re[c] + k, *im = b.im[c] + k, *a = amp.data() + c * (pad + 2 * kEdge) + kEdge + k; const F4 x = F4::load (re), y = F4::load (im);
            if (pass == 0) { const F4 v = fSqrt (x * x + y * y), m = F4::load (a); v.store (nowOf (c) + k); (m + (v - m) * F4::all (0.15f)).store (a); continue; }      // averaged over 0.07 s: single bins of noise jump up and down, a tone stands
            // how much the bin stands out from its neighbourhood: 0 = noise, 1 = a tone
            F4 mean = zero; for (int j = -12; j <= 12; j += 3) mean = mean + F4::load (a + j); mean = mean * F4::all (1.0f / 9.0f) + tiny;
            const F4 now = F4::load (nowOf (c) + k), top = fMax (fMax (fMax (F4::load (a - 2), F4::load (a - 1)), fMax (F4::load (a + 1), F4::load (a + 2))), F4::load (a)), tone = fMin (one, fMax (zero, (fDiv (top, mean) - F4::all (1.8f)) * F4::all (1.0f / 1.5f)));
            const F4 want = now * (one + noisy * tone - tonal * (one - tone));
            float *m = mem.data() + (size_t) (c * 5 * pad) + k, *ur = m + pad, *ui = ur + pad, *dr = ui + pad, *di = dr + pad, *pr = sway.pr (c) + k, *pi = sway.pi (c) + k;
            F4 co, si; spectralTurn (x, y, F4::load (pr), F4::load (pi), co, si); x.store (pr); y.store (pi);
            const F4 have = F4::load (m), oc = F4::load (dr), os = F4::load (di), oldR = F4::load (ur), oldI = F4::load (ui), inv = fDiv (one, now + F4::all (1.0e-20f));
            // want < have: the bin rings on alone, otherwise it follows the sound
            const F4 level = fLess (want, have, have * rel, have + (want - have) * up), newR = fLess (want, have, oldR * oc - oldI * os, x * inv), newI = fLess (want, have, oldR * os + oldI * oc, y * inv);
            fLess (want, have, oc, co).store (dr); fLess (want, have, os, si).store (di);
            const F4 lv = fLess (level, F4::all (1.0e-12f), zero, level), len = F4::all (1.5f) - F4::all (0.5f) * (newR * newR + newI * newI), nr = newR * len, ni = newI * len; lv.store (m); nr.store (ur); ni.store (ui);
            F4 sc, ss; sway.step (c, k, swayLife, sc, ss); (lv * (nr * sc - ni * ss)).store (re); (lv * (nr * ss + ni * sc)).store (im);
        }
    }
    SpectralSway sway;
private:
    static constexpr int kEdge = 16;
    float* nowOf (int c) noexcept { return mem.data() + (size_t) ((10 + c) * pad); }
    Stft* S = nullptr; double sr = 48000; int bins = 0, pad = 0; float life = 0, hold = 2, tilt = 0, fall = 0; F4 swayLife = F4::zero(); std::vector<float> amp, mem;
};

// Whole frames wait in a ring and are only moved in time, so nothing happens to the sound. For the repeats to stay on the beat, the step of the transform itself is chosen
// so that a step of the beat is a whole number of frames.
class SpectralEcho
{
public:
    static constexpr float kLongest = 4.0f;                               // seconds; longer patterns get fewer steps
    void prepare (Stft& stft, double sampleRate)
    {
        S = &stft; sr = sampleRate; bins = stft.bins(); pad = (bins + 3) & ~3; base = stft.window() / 8; frame = 4 * pad; frames = 0; while ((double) (frames - 16) * base < (double) kLongest * sr) frames += 64;
        uint32_t z = 77; for (auto& c : dice) for (float& x : c) { z = z * 1664525u + 1013904223u; x = (float) (z >> 8) / 16777216.0f; }
        band[0] = 0; numBands = 0; int cur = 0; for (int k = 0; k < bins; ++k) { const int q = std::min (kBands - 1, std::max (0, (int) std::floor (3.0 * std::log2 (std::max (1.0, k * sr / stft.window()) / 160.0)))); while (cur < q) band[++cur] = k; } numBands = cur + 1; band[numBands] = bins;
        const int longest = 2 * base; int n = 64; while (n < longest) n *= 2; for (auto& x : trim) x.assign ((size_t) n, 0.0f); mask = n - 1; full = 1.0f / (0.25f * (float) stft.window()); S->setStep (base);
    }
    size_t need() const noexcept { return (size_t) frames * (size_t) frame; }
    void restart() noexcept { for (auto& x : trim) std::fill (x.begin(), x.end(), 0.0f); w = f = filled = 0; quiet = 1 << 20; tuned = -1; }
    void set (const SpectralFxParams& p, float* memory, double bpm) noexcept
    {
        ring = memory; fb = p.fb; static constexpr double beats[] { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 }; const double r = beats[std::min (5, std::max (0, p.sync))] * 60.0 / std::max (10.0, bpm) * sr;
        if (r != raster || p.steps != steps || p.pattern != pattern) { raster = r; steps = p.steps; pattern = p.pattern; again = true; }
        if (tuned < 0) { tune(); tuned = raster; again = true; }             // at the start, before the first sample: later the way in would jump by the new rest
    }
    void put (float& l, float& r) noexcept                                // on the way in: the rest of the running time that is no whole frame
    {
        trim[0][(size_t) w] = l; trim[1][(size_t) w] = r; l = trim[0][(size_t) ((w - rest) & mask)]; r = trim[1][(size_t) ((w - rest) & mask)]; w = (w + 1) & mask;
    }
    float stepError() const noexcept { return (float) std::abs (raster - (double) std::lround (raster / S->step()) * S->step()); }

    void begin() noexcept
    {
        if (filled > 0) f = (f + 1) % frames;
        if (quiet > frames && tuned != raster) { filled = 0; tune(); tuned = raster; again = true; }      // nothing sounds any more: the step may change
        if (again) { again = false; place(); }
        filled = std::min (frames, filled + 1); power = 0; ++quiet;
    }
    int passes() const noexcept { return 1; }
    int length (int) const noexcept { return ring != nullptr ? 2 * numBands : 1; }
    int cost (int) const noexcept { return ring != nullptr ? 4 * bins / numBands : 1; }
    int total() const noexcept { return cost (0) * length (0); }
    void run (int, int from, int n, StftBins& b) noexcept
    {
        if (ring == nullptr) { for (int c = 0; c < 2; ++c) { std::fill_n (b.re[c], bins, 0.0f); std::fill_n (b.im[c], bins, 0.0f); } return; }
        // the bands are of very different width: the pieces are counted in equal shares of the bins instead
        const int all = 2 * bins, share = 2 * numBands; int k = (int) ((long long) all * from / share); const int end = (int) ((long long) all * (from + n) / share);
        while (k < end)
        {
            const int c = k >= bins ? 1 : 0, a = k - c * bins; int q = 0; while (a >= band[q + 1]) ++q;
            const int m = std::min (band[q + 1] - a, end - k); piece (c, q, a, m, b); k += m;
        }
        if (from + n >= share && power > 1.0e-10f / (full * full)) quiet = 0;
    }
private:
    static constexpr int kBands = 32;
    void tune() noexcept                                                   // the step (up to a sixth of the window) with the smallest rest
    {
        int best = base; double least = 1.0e9; for (int h = base; h <= base * 19 / 16; ++h) { const double e = std::abs (raster - (double) std::lround (raster / h) * h) + 1.0e-4 * (h - base); if (e < least) { least = e; best = h; } }
        S->setStep (best); const int late = S->window() + best; lead = (late + best - 1) / best; rest = lead * best - late;
    }
    void place() noexcept
    {
        const double h = S->step(); const int most = std::max (1, (int) (kLongest * sr / raster)), n = std::max (1, std::min (steps, most));
        for (int c = 0; c < 2; ++c) for (int i = 0; i < kBands; ++i)
        {
            int t = pattern == 0 ? 1 + i % n : pattern == 1 ? n - i % n : pattern == 2 ? (n > 1 ? 1 + std::abs (i % (2 * n - 2) - (n - 1)) : 1) : 1 + std::min (n - 1, (int) (dice[c][i] * (float) n));
            while (t * raster < lead * h) ++t;                               // shorter than the transform itself takes: the next line of the grid
            loop[c][i] = std::max (lead, std::min (frames - 1, (int) std::lround (t * raster / h)));
        }
    }
    void piece (int c, int q, int a, int m, StftBins& b) noexcept
    {
        const int D = loop[c][q], late = D - lead; float* to = ring + (size_t) f * (size_t) frame + 2 * c * pad + a;
        const float* back = D < filled ? ring + (size_t) ((f - D + frames) % frames) * (size_t) frame + 2 * c * pad + a : nullptr, *out = late < filled ? ring + (size_t) ((f - late + frames) % frames) * (size_t) frame + 2 * c * pad + a : nullptr;
        float *re = b.re[c] + a, *im = b.im[c] + a; const F4 g = F4::all (fb), s = F4::all (full * full); F4 pw = F4::zero(); int k = 0;
        auto four = [&] (float* x, float* y, float* tr, float* ti, const float* br, const float* bi, const float* orr, const float* oi)
        {
            F4 nr = F4::load (x), ni = F4::load (y);
            if (br != nullptr) { const F4 u = F4::load (br), v = F4::load (bi), k1 = fDiv (g, fSqrt (F4::all (1.0f) + s * (u * u + v * v))); nr = nr + k1 * u; ni = ni + k1 * v; }       // saturation: no bin can grow beyond full scale
            nr.store (tr); ni.store (ti); pw = pw + nr * nr + ni * ni;
            if (orr != nullptr) { F4::load (orr).store (x); F4::load (oi).store (y); } else { F4::zero().store (x); F4::zero().store (y); }
        };
        for (; k + 4 <= m; k += 4) four (re + k, im + k, to + k, to + pad + k, back != nullptr ? back + k : nullptr, back != nullptr ? back + pad + k : nullptr, out != nullptr ? out + k : nullptr, out != nullptr ? out + pad + k : nullptr);
        if (k < m)
        {
            float t[8][4] {}; const int left = m - k; const bool same = out == to;
            for (int j = 0; j < left; ++j) { t[0][j] = re[k + j]; t[1][j] = im[k + j]; if (back != nullptr) { t[4][j] = back[k + j]; t[5][j] = back[pad + k + j]; } if (out != nullptr && ! same) { t[6][j] = out[k + j]; t[7][j] = out[pad + k + j]; } }
            four (t[0], t[1], t[2], t[3], back != nullptr ? t[4] : nullptr, back != nullptr ? t[5] : nullptr, out == nullptr ? nullptr : (same ? t[2] : t[6]), out == nullptr ? nullptr : (same ? t[3] : t[7]));
            for (int j = 0; j < left; ++j) { re[k + j] = t[0][j]; im[k + j] = t[1][j]; to[k + j] = t[2][j]; to[pad + k + j] = t[3][j]; }
        }
        power += pw.sum();
    }
    Stft* S = nullptr; double sr = 48000, raster = 0, tuned = -1; float* ring = nullptr; int bins = 0, pad = 0, base = 256, frame = 0, frames = 0, numBands = 0, band[kBands + 1] {}, loop[2][kBands] {}, steps = 0, pattern = -1, lead = 9, rest = 0, f = 0, filled = 0, quiet = 0, w = 0, mask = 0;
    float dice[2][kBands] {}, fb = 0, full = 1, power = 0; bool again = true; std::vector<float> trim[2];
};

class SpectralFx
{
public:
    enum Kind { still, smear, echo, numKinds };
    void prepare (double sampleRate)
    {
        sr = sampleRate; split.prepare (sr); big.prepare (Stft::windowFor (4096, sr), 8); small.prepare (Stft::windowFor (2048, sr), 8); st.prepare (big, sr); sm.prepare (big, sr); ec.prepare (small, sr);
        st.sway.prepare (big.bins()); sm.sway.prepare (big.bins()); memory.store (nullptr); own.clear(); own.shrink_to_fit(); restart();
    }
    void provide() { if (memory.load() == nullptr) { own.assign (ec.need(), 0.0f); memory.store (own.data(), std::memory_order_release); } }      // never on the audio thread; does nothing the second time
    template <typename F> void eachLine (F&& f) { f (big.memory()); f (small.memory()); }
    void restart() noexcept { split.reset(); mix.reset(); dip.reset(); count = 0; big.restart(); small.restart(); feed = modV = 0; fresh (still); fresh (smear); fresh (echo); }
    void process (const FxBlock& b, const SpectralFxParams& p) noexcept
    {
        int event = 0; bool gridded = false;
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const int want = p.mode >= 0 && p.mode < numKinds ? p.mode : (int) still; const bool first = dip.cur < 0;
                if (dip.tick (want, sr) && ! first) { (want == echo ? small : big).reset(); fresh (want); feed = 0; }
                split.tick (p.bassHz); mix.to (p.wetOnly ? 1.0f : p.mix, fxCoef (0.008, sr, 16)); modC = fxCoef (0.01, sr); st.set (p); sm.set (p); ec.set (p, memory.load (std::memory_order_acquire), b.bpm);
            }
            count = (count + 1) & 15; float loL, loR, hL, hR, wl = 0, wr = 0; split.process (b.l[i], b.r[i], loL, loR, hL, hR);
            if (feed < 1.0f) { feed = std::min (1.0f, feed + (float) (1.0 / (0.02 * sr))); const float k = fxSmoothstep (feed); hL *= k; hR *= k; }      // a sound cut off hard would be kept as a crack
            if (dip.cur == still) { if (! gridded) { st.grid (b, i); gridded = true; } st.tick (b, i, event, p, hL, hR); big.process (hL, hR, wl, wr, st); }
            else if (dip.cur == smear) big.process (hL, hR, wl, wr, sm);
            else { ec.put (hL, hR); small.process (hL, hR, wl, wr, ec); }
            modV += ((p.mixMod != nullptr ? std::min (1.5f, std::max (0.0f, mix.v + p.mixMod[i])) - mix.v : 0.0f) - modV) * modC;      // the matrix comes in steps of 16 samples, and it may drive the part against an end
            const float g = dip.next() * (p.wetOnly ? 1.0f : std::min (1.5f, std::max (0.0f, mix.v + modV))); mix.next();
            if (p.wetOnly) b.l[i] = b.r[i] = 0.0f;
            b.l[i] += g * wl; b.r[i] += g * wr;
        }
    }
private:
    void fresh (int kind) noexcept { if (kind == still) { st.restart(); st.sway.reset(); } else if (kind == smear) { sm.restart(); sm.sway.reset(); } else ec.restart(); }
    double sr = 48000; FxSplit split; FxSlide mix; FxDip dip; Stft big, small; SpectralStill st; SpectralSmear sm; SpectralEcho ec; int count = 0; float feed = 0, modV = 0, modC = 0.002f; std::vector<float> own; std::atomic<float*> memory { nullptr };
};
}
