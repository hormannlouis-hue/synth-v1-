#pragma once
// Modules 22 to 24 of the effect chain (order "Hybrid 3", docs/Hybrid-Plan.md 6.2): filter, tool, second drive. Own code, no JUCE.
// Nothing here is oversampled: a way must not slip against the main one. The antiderivative curves come half a sample late and dull. FxHalfShelf gives back what they
// have lost (together 0.1 samples late, flat within 0.5 dB up to 15 kHz), so the dry share can stay as it is.
#include "FxModule.h"
#include "ExtFilter.h"
#include "NoteDrive.h"
#include "DcBlock.h"

namespace wts
{
struct FxHalfShelf { double y = 0; double run (double x) noexcept { y = 1.65 * x - 0.65 * y; if (std::abs (y) < 1.0e-15) y = 0; return y; } };
inline float fxClamp01 (float x) noexcept { return std::min (1.0f, std::max (0.0f, x)); }
inline constexpr double kFxNominal = 0.15;                              // rms of a usual input, for the level match of the curves

// ------------------------------------------------------------------ 22: one filter for everything, the kinds of the voice filters
struct FilterFxParams { int kind = 0; float hz = 1000, res = 0.3f, var = 0.5f, drive = 0, mix = 0; const float *hzMod = nullptr, *varMod = nullptr; };
class FilterFx
{
public:
    int kComb = 4096;                                    // pairs, half of them for each of two combs; the longest one needs 2954 at 192 kHz
    void prepare (double s) { sr = s; kComb = 4096; while (kComb / 2 < (int) (sr / 60.0)) kComb *= 2; for (auto& c : comb) c.assign ((size_t) (2 * kComb), 0.0f); fadeLen = 16 * std::max (1, (int) std::ceil (0.010 * sr / 16.0)); reset(); }
    void reset() noexcept
    {
        count = 0; at = fadeLen; for (auto* f : { &oct[0], &oct[1], &res, &resB, &var, &varB, &drv, &drvB }) f->reset(); mix.reset(); g.on = m.on = heat.on = false; now = 0; fresh = true;
        for (auto& v : lane) { v.kind = 0; v.s.reset (1); } peakIn = 0; quiet = 0; hush = 0; for (int c = 0; c < 2; ++c) { last[c] = 0; shelf[c] = {}; }
    }
    void process (float* l, float* r, int n, const FilterFxParams& p) noexcept
    {
        for (int i = 0; i < n;)
        {
            if (count == 0) tick (p, i);
            const int k = std::min (n - i, 16 - count); float a[2][16], b[2][16]; const float* in[2] { l + i, r + i }; const bool fades = at < fadeLen;
            for (int j = 0; j < k; ++j)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const double x = (double) in[c][j], u = (double) g.v * x; peakIn = std::max (peakIn, std::abs (in[c][j])); double y = x;
                    if (heat.v > 0.0f) y += (double) heat.v * (shelf[c].run ((double) m.v * curve::soft (u, last[c])) - x); else shelf[c].y = x;
                    last[c] = u; b[c][j] = (float) y; a[c][j] = fades ? (float) y * fxSmoothstep (std::min (1.0f, 2.0f * (float) (at + j) / (float) fadeLen)) : (float) y;      // a kind that takes over is let in softly: an empty comb would hand on the edge
                }
                g.next(); m.next(); heat.next();
            }
            run (lane[now], a[0], a[1], count, k); if (fades) run (lane[now ^ 1], b[0], b[1], count, k);
            for (int j = 0; j < k; ++j)
            {
                if (fades) { const float w = fxSmoothstep ((float) ++at / (float) fadeLen); for (int c = 0; c < 2; ++c) a[c][j] = b[c][j] + w * (a[c][j] - b[c][j]); }
                l[i + j] += mix.v * (a[0][j] - l[i + j]); r[i + j] += mix.v * (a[1][j] - r[i + j]); mix.next();
            }
            i += k; count = (count + k) & 15;
        }
    }
    // The answer of the filter at one frequency for the picture and the tests: kind and Var as the module uses them
    static int kindOf (int kind) noexcept { return kind <= 0 || kind >= kNumFilterKinds ? (int) fkMorph : kind; }      // entry 0: the morphing one, all the way at its low-pass
    static double varOf (int kind, double var) noexcept { return kindOf (kind) == kind ? var : 0.0; }
    // There is no note here: a comb rings between C2 and C6 (Var), a ring modulator always takes the frequency of the knob
    static double keyOf (int kind) noexcept { return kind == fkRing ? 60.0 + 12.0 * 1.9342 : 60.0; }
private:
    struct Lane { int kind = 0; ext::State s; ext::Coefs a, b; };
    void run (Lane& v, float* x, float* y, int first, int n) noexcept { ext::Runner::run (kindOf (v.kind), v.s, v.a, v.b, comb[&v == &lane[0] ? 0 : 1].data(), kComb - 1, sr, x, y, first, n); }
    void tick (const FilterFxParams& p, int i) noexcept
    {
        const float k = fxCoef (0.012, sr, 16), s = fxCoef (0.006, sr, 16); const float hz = oct[1].step (oct[0].step (std::log2 (std::max (20.0f, p.hz)), k), k), q = resB.step (res.step (p.res, k), k), w = varB.step (var.step (p.var, k), k);
        const double o = std::min (14.2877, std::max (4.3219, (double) hz + 4.0 * (p.hzMod != nullptr ? (double) p.hzMod[i] : 0.0))), v = (double) fxClamp01 (w + (p.varMod != nullptr ? p.varMod[i] : 0.0f));      // matrix: +-1 = four octaves, the whole of Var
        // the diode and the exact ladder sing by themselves at full resonance. A voice ends that with its envelope, here nothing would: once nothing comes in any more it is held just below singing
        if (peakIn > 1.0e-5f) quiet = 0; else if (quiet < (1 << 24)) quiet += 16; peakIn = 0;
        const float still = quiet > (int) (0.25 * sr) ? 1.0f : 0.0f; hush += (still - hush) * fxCoef (still > hush ? 0.05 : 0.002, sr, 16);
        const float d = drvB.step (drv.step (p.drive, k), k); g.to ((float) drive::factorOf (d)); m.to ((float) drive::matchOf (vdTape, d, 0.0, kFxNominal)); heat.to (fxSmoothstep (d / 0.03f)); mix.to (p.mix, s);
        if (fresh) { fresh = false; lane[now].kind = p.kind; make (lane[now].b, p.kind, o, q, v); }
        else if (p.kind != lane[now].kind && at >= fadeLen) { now ^= 1; at = 0; lane[now].kind = p.kind; lane[now].s.reset (1); make (lane[now].b, p.kind, o, q, v); }
        for (auto& x : lane) { x.a = x.b; make (x.b, x.kind, o, q, v); }
    }
    void make (ext::Coefs& c, int kind, double o, double q, double v) noexcept { const double calm = kindOf (kind) == fkDiode ? 0.8 : kindOf (kind) == fkLadder ? 0.9 : 1.0; if (q > calm) q -= (double) hush * (q - calm); ext::make (c, kindOf (kind), o, q, varOf (kind, v), keyOf (kind), sr); }
    double sr = 48000, last[2] {}; float peakIn = 0, hush = 0; int quiet = 0; int count = 0, now = 0, at = 0, fadeLen = 480; bool fresh = true; FxGlide oct[2], res, resB, var, varB, drv, drvB; FxRamp g, m, heat; FxSlide mix; FxHalfShelf shelf[2]; Lane lane[2]; std::vector<float> comb[2];
};

// ------------------------------------------------------------------ 23: tool
struct ToolParams
{
    float hp = 20, lp = 20000, mono = 0, width = 100, pan = 0, gain = 0; bool flipL = false, flipR = false;
    bool neutral() const noexcept { return hp <= 20.01f && lp >= 19990.0f && mono < 0.5f && std::abs (width - 100.0f) < 1.0e-3f && std::abs (pan) < 1.0e-4f && std::abs (gain) < 1.0e-3f && ! flipL && ! flipR; }
};
class Tool
{
public:
    void prepare (double s) noexcept { sr = s; reset(); }
    void reset() noexcept { count = 0; for (auto* f : { &hz[0], &hz[1], &lz[0], &lz[1], &mz[0], &mz[1] }) f->reset(); for (auto* x : { &hpOn, &lpOn, &monoOn, &width, &gl, &gr }) x->reset(); for (int c = 0; c < 2; ++c) { h[c].reset(); t[c].reset(); } side.reset(); }
    void process (float* l, float* r, int n, const ToolParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p);
            count = (count + 1) & 15;
            double x[2] { l[i], r[i] }, lo, hi;
            for (int c = 0; c < 2; ++c) { h[c].process (x[c], H.a1, H.a2, H.a3, lo, hi); x[c] += (double) hpOn.v * (hi - x[c]); t[c].process (x[c], T.a1, T.a2, T.a3, lo, hi); x[c] += (double) lpOn.v * (lo - x[c]); }
            // Mono below: only the difference of the sides loses its lows. The middle is not touched, so nothing turns against the clean sub.
            const double mid = 0.5 * (x[0] + x[1]); double s = 0.5 * (x[0] - x[1]); float sl, sh; side.process ((float) s, sl, sh); s = (double) width.v * (s + (double) monoOn.v * ((double) sh - s));
            l[i] = (float) ((double) gl.v * (mid + s)); r[i] = (float) ((double) gr.v * (mid - s));
            for (auto* v : { &hpOn, &lpOn, &monoOn, &width, &gl, &gr }) v->next();
        }
    }
private:
    struct Set { double a1 = 1, a2 = 0, a3 = 0; void at (double hz, double sr) noexcept { const double w = std::tan (3.14159265358979 * std::min (hz, 0.45 * sr) / sr); a1 = 1.0 / (1.0 + w * (w + 1.41421356237)); a2 = w * a1; a3 = w * a2; } };
    void tick (const ToolParams& p) noexcept
    {
        const float k = fxCoef (0.012, sr, 16), s = fxCoef (0.006, sr, 16); auto slide = [k] (FxGlide* f, float to) { return (double) std::exp2 (f[1].step (f[0].step (std::log2 (to), k), k)); };
        H.at (slide (hz, std::max (20.0f, p.hp)), sr); T.at (slide (lz, std::max (100.0f, p.lp)), sr); side.setFreq ((float) slide (mz, std::max (20.0f, p.mono)), sr);
        hpOn.to (p.hp > 20.01f ? 1.0f : 0.0f, s); lpOn.to (p.lp < 19990.0f ? 1.0f : 0.0f, s); monoOn.to (p.mono >= 0.5f ? 1.0f : 0.0f, s); width.to (0.01f * p.width, s);
        const float g = std::pow (10.0f, 0.05f * p.gain); gl.to ((p.flipL ? -g : g) * std::min (1.0f, 1.0f - p.pan), s); gr.to ((p.flipR ? -g : g) * std::min (1.0f, 1.0f + p.pan), s);
    }
    double sr = 48000; int count = 0; FxGlide hz[2], lz[2], mz[2]; FxSlide hpOn, lpOn, monoOn, width, gl, gr; Set H, T; Tpt2 h[2], t[2]; Lr4 side;
};

// ------------------------------------------------------------------ 24: second drive
// High-pass (24 dB) -> bias -> curve -> without its offset -> with a bias the same high-pass again: a lopsided curve makes new low notes out of a chord (C minor: 24.8 Hz), and the one in front cannot stop them.
struct Drive2Params { int kind = 0; float amt = 0.4f, bias = 0, mix = 1, hp = 150, gain = 0; const float* amtMod = nullptr; };
class Drive2
{
public:
    static bool sounds (int kind) noexcept { return kind > vdOff && kind <= vdHard; }      // the spare entries are "off"
    void prepare (double s) noexcept { sr = s; fadeLen = 16 * std::max (1, (int) std::ceil (0.010 * sr / 16.0)); for (auto& d : dc) d.prepare (sr); reset(); }
    void reset() noexcept
    {
        count = 0; at = fadeLen; now = 0; fresh = true; g.on = false; for (auto* f : { &hz[0], &hz[1], &amt[0], &amt[1], &bias[0], &bias[1] }) f->reset(); for (auto* x : { &hpOn, &behind, &mix, &gain }) x->reset();
        for (auto& v : lane) v = {}; for (int c = 0; c < 2; ++c) { dc[c].reset(); shelf[c] = {}; for (auto& q : z[c]) q[0] = q[1] = 0; }
    }
    void process (float* l, float* r, int n, const Drive2Params& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) tick (p, i);
            const bool fades = at < fadeLen; const double w = fades ? (double) fxSmoothstep ((float) ++at / (float) fadeLen) : 1.0; float* ch[2] { l + i, r + i };
            for (int c = 0; c < 2; ++c)
            {
                const double x = (double) *ch[c], in = x + (double) hpOn.v * (high (z[c], x) - x); double y = lane[now].run (c, (double) g.v * in);
                if (fades) { const double o = lane[now ^ 1].run (c, (double) g.v * in); y = o + w * (y - o); }
                y = dc[c].process (y); const double again = high (z[c] + 2, y); y += (double) behind.v * (again - y);
                *ch[c] = (float) ((double) (mix.v * gain.v) * shelf[c].run (y) + (1.0 - (double) mix.v) * x);
            }
            for (auto& v : lane) v.next(); g.next(); for (auto* s : { &hpOn, &behind, &mix, &gain }) s->next();
            count = (count + 1) & 15;
        }
    }
private:
    struct Lane
    {
        int kind = vdTube; FxRamp b, out, rest; double last[2] {};
        double run (int c, double v) noexcept
        {
            const double u = v + (double) b.v; double y;
            switch (kind) { case vdTape: y = curve::soft (u, last[c]); break; case vdDiode: y = curve::diode (u, last[c]); break; case vdHard: y = curve::hard (u, last[c]); break; default: y = curve::tube (u, last[c]); break; }
            last[c] = u; return (double) out.v * (y - (double) rest.v);
        }
        void next() noexcept { b.next(); out.next(); rest.next(); }
    };
    double high (double (*s)[2], double v) const noexcept      // two sections, Butterworth
    {
        for (int q = 0; q < 2; ++q) { const double v3 = v - s[q][1], v1 = a[q] * (s[q][0] + G * v3), v2 = s[q][1] + G * v1; s[q][0] = 2.0 * v1 - s[q][0]; s[q][1] = 2.0 * v2 - s[q][1]; v -= drive::kButter[q] * v1 + v2; }
        return v;
    }
    void tick (const Drive2Params& p, int i) noexcept
    {
        const float k = fxCoef (0.012, sr, 16), s = fxCoef (0.006, sr, 16); G = std::tan (3.14159265358979 * (double) std::exp2 (hz[1].step (hz[0].step (std::log2 (std::max (20.0f, p.hp)), k), k)) / sr); for (int q = 0; q < 2; ++q) a[q] = 1.0 / (1.0 + G * (G + drive::kButter[q]));
        const float d = fxClamp01 (amt[1].step (amt[0].step (p.amt, k), k) + (p.amtMod != nullptr ? p.amtMod[i] : 0.0f)), e = bias[1].step (bias[0].step (p.bias, k), k); g.to ((float) drive::factorOf (d));
        hpOn.to (p.hp > 20.01f ? 1.0f : 0.0f, s); behind.to (p.hp > 20.01f ? fxSmoothstep (p.bias / 0.05f) : 0.0f, s); mix.to (p.mix, s); gain.to (std::pow (10.0f, 0.05f * p.gain), s);
        if (fresh) { fresh = false; if (sounds (p.kind)) lane[now].kind = p.kind; }
        else if (sounds (p.kind) && p.kind != lane[now].kind && at >= fadeLen) { now ^= 1; at = 0; lane[now] = {}; lane[now].kind = p.kind; }      // "off" fades out with the kind that was there
        for (auto& v : lane) { const double b = drive::biasOf (v.kind, e); v.b.to ((float) b); v.rest.to ((float) drive::restOf (v.kind, b)); v.out.to ((float) drive::matchOf (v.kind, d, e, kFxNominal)); }
    }
    double sr = 48000, G = 0, a[2] {}, z[2][4][2] {}; int count = 0, now = 0, at = 0, fadeLen = 480; bool fresh = true; Lane lane[2]; FxRamp g; FxGlide hz[2], amt[2], bias[2]; FxSlide hpOn, behind, mix, gain; FxHalfShelf shelf[2]; DcBlocker dc[2];
};
}
