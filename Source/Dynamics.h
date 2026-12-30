#pragma once
// Pressure and tone: compressor, 3-band press, transient shaper, 4-band EQ (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.4.3 to 3.4.6). Own code, no JUCE, no latency.
// Sources of the formulas: Giannoulis, Massberg, Reiss (JAES 2012) for the compressor, Simper (Cytomic, 2013) for the equaliser.
// Compressor and transient shaper look at the highest value of the last few milliseconds (PeakHold) instead of the bare wave: a low note then has one steady level and is not
// modulated in the rhythm of its own wave. The press keeps the bare detector of the version Louis heard (Tools/effekt_prototyp/proc.cpp, mode "druck").
#include "FxModule.h"

namespace wts
{
inline double fxDb (double x) noexcept { return 6.0205999132796239 * std::log2 (std::max (x, 1.0e-6)); }
inline double fxGain (double db) noexcept { return std::exp2 (db * 0.16609640474436813); }

// Highest value of the last `hold` samples, counted in pieces of 16
struct PeakHold
{
    float piece[64] {}, past = 0, cur = 0; int at = 0, count = 0, len = 1;
    void reset() noexcept { for (auto& p : piece) p = 0; past = cur = 0; at = count = 0; }
    void setLength (double samples) noexcept { len = std::max (1, std::min (63, (int) std::lround (samples / 16.0 - 0.5))); }
    float run (float a) noexcept
    {
        cur = std::max (cur, a); const float y = std::max (past, cur);
        if (++count == 16) { count = 0; piece[at] = cur; cur = 0; past = 0; for (int k = 0; k < len; ++k) past = std::max (past, piece[(at - k) & 63]); at = (at + 1) & 63; }
        return y;
    }
};

struct CompParams { float mix = 0, thresh = -16, ratio = 4, att = 10, rel = 120, scHp = 120, makeup = 0; };
class Compressor
{
public:
    void prepare (double s) noexcept { sr = s; reset(); }
    void reset() noexcept { count = 0; g = 0; hold.reset(); for (auto& t : hp) t.reset(); mix.reset(); make.reset(); for (auto* v : { &th, &ra, &hz }) v->reset(); setHz = -1; }
    void process (float* l, float* r, int n, const CompParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                const float c = fxCoef (0.02, sr, 16); const float s = fxCoef (0.006, sr, 16); mix.to (p.mix, s); make.to (p.makeup, s); T = th.step (p.thresh, c); slope = 1.0 / (double) ra.step (std::max (1.0f, p.ratio), c) - 1.0;
                aAtt = 1.0 - std::exp (-1.0 / (0.001 * std::max (0.05f, p.att) * sr)); aRel = 1.0 - std::exp (-1.0 / (0.001 * std::max (1.0f, p.rel) * sr));
                hold.setLength (sr * std::min (0.006, 0.00003 * p.rel));
                const float f = hz.step (p.scHp, c); if (f != setHz) { setHz = f; const double w = std::tan (3.14159265358979 * std::min ((double) f, 0.45 * sr) / sr); a1 = 1.0 / (1.0 + w * (w + 1.41421356237)); a2 = w * a1; a3 = w * a2; }
            }
            count = (count + 1) & 15;
            double lo, hL, hR; hp[0].process (l[i], a1, a2, a3, lo, hL); hp[1].process (r[i], a1, a2, a3, lo, hR);
            const double d = fxDb (hold.run ((float) std::max (std::abs (hL), std::abs (hR)))) - T;
            const double want = 2.0 * d < -kKnee ? 0.0 : 2.0 * d > kKnee ? slope * d : slope * (d + 0.5 * kKnee) * (d + 0.5 * kKnee) / (2.0 * kKnee);
            g += (want - g) * (want < g ? aAtt : aRel);
            const float y = 1.0f + mix.v * ((float) fxGain (g + (double) make.v) - 1.0f); l[i] *= y; r[i] *= y; mix.next(); make.next();
        }
    }
    float gainDb() const noexcept { return (float) g; }
private:
    static constexpr double kKnee = 6.0;
    double sr = 48000, g = 0, slope = 0, aAtt = 0, aRel = 0, a1 = 1, a2 = 0, a3 = 0; float T = 0, setHz = -1; int count = 0; PeakHold hold; Tpt2 hp[2]; FxSlide mix, make; FxGlide th, ra, hz;
};

struct PressParams { float depth = 0, time = 1, up = 0.6f, dn = 0.6f, gain[3] { 0, 0, 0 }; };
class Press
{
public:
    void prepare (double s) noexcept { sr = s; reset(); }
    void reset() noexcept
    {
        count = 0; setTime = -1; for (int q = 0; q < 2; ++q) { a[q].reset(); a[q].setFreq (kLow, sr); b[q].reset(); b[q].setFreq (kHigh, sr); c[q].reset(); }
        for (int k = 0; k < 3; ++k) { g[k] = 0; out[k].reset(); } depth.reset(); up.reset(); dn.reset();
    }
    void process (float* l, float* r, int n, const PressParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                const float s = fxCoef (0.008, sr, 16); depth.to (p.depth, s); up.to (p.up, s); dn.to (p.dn, s); for (int k = 0; k < 3; ++k) out[k].to (p.gain[k], s);
                if (p.time != setTime) { setTime = p.time; for (int k = 0; k < 3; ++k) { ca[k] = 1.0 - std::exp (-1.0 / (kAtt[k] * p.time * sr)); cr[k] = 1.0 - std::exp (-1.0 / (kRel[k] * p.time * sr)); } }
            }
            count = (count + 1) & 15;
            double z[3][2]; const float* in[2] { l + i, r + i };
            for (int q = 0; q < 2; ++q)
            {
                float lo, hi, m, h; a[q].process (*in[q], lo, hi); b[q].process (hi, m, h);
                double x, y; c[q].process (lo, b[q].a1, b[q].a2, b[q].a3, x, y);           // the low band takes the same turn of phase the split at 2500 Hz gives the others: low-pass + high-pass = allpass
                z[0][q] = 2.0 * (x + y) - (double) lo; z[1][q] = m; z[2][q] = h;
            }
            double s[2] { 0, 0 };
            for (int k = 0; k < 3; ++k)
            {
                const double v = k == 0 ? std::abs (0.5 * (z[0][0] + z[0][1])) : std::max (std::abs (z[k][0]), std::abs (z[k][1])), d = fxDb (v);
                double want = 0; if (d > kHi[k]) want = -0.75 * (d - kHi[k]) * dn.v; else if (d < kLo[k]) { const double t = std::min (1.0, std::max (0.0, (d + 60.0) / 12.0)); want = up.v * t * t * (3.0 - 2.0 * t) * std::min (18.0, 0.75 * (kLo[k] - d)); }
                want *= depth.v; g[k] += (want - g[k]) * (want < g[k] ? ca[k] : cr[k]);
                const double y = fxGain (g[k] + (double) out[k].v); s[0] += z[k][0] * y; s[1] += z[k][1] * y; out[k].next();
            }
            depth.next(); up.next(); dn.next(); l[i] = (float) ceiling (s[0]); r[i] = (float) ceiling (s[1]);
        }
    }
    static constexpr double kHi[3] { -18, -18, -20 }, kLo[3] { -34, -36, -38 }, kAtt[3] { 0.02, 0.012, 0.006 }, kRel[3] { 0.16, 0.11, 0.08 }, kLow = 150.0, kHigh = 2500.0;
private:
    static double ceiling (double x) noexcept { const double y = std::abs (x); return y <= 1.4 ? x : std::copysign (1.4 + 0.6 * std::tanh ((y - 1.4) / 0.6), x); }      // untouched up to +3 dBFS, never above +6
    double sr = 48000, g[3] {}, ca[3] {}, cr[3] {}; float setTime = -1; int count = 0; Lr4 a[2], b[2]; Tpt2 c[2]; FxSlide depth, up, dn, out[3];
};

struct TransientParams { float att = 0, sus = 0, speed = 1; };
class Transients
{
public:
    void prepare (double s) noexcept { sr = s; smooth = 1.0 - std::exp (-1.0 / (0.001 * sr)); hold.setLength (0.01 * sr); reset(); }
    void reset() noexcept { count = 0; setSpeed = -1; for (auto& x : e) x = 0; g = 0; hold.reset(); att.on = sus.on = false; }
    void process (float* l, float* r, int n, const TransientParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                att.to (0.01f * p.att); sus.to (0.01f * p.sus);
                if (p.speed != setSpeed) { setSpeed = p.speed; for (int k = 0; k < 4; ++k) { up[k] = 1.0 - std::exp (-1.0 / (kUp[k] * p.speed * sr)); down[k] = 1.0 - std::exp (-1.0 / (kDown[k] * p.speed * sr)); } }
            }
            count = (count + 1) & 15;
            const double v = hold.run (std::max (std::abs (l[i]), std::abs (r[i]))); for (int k = 0; k < 4; ++k) e[k] += (v - e[k]) * (v > e[k] ? up[k] : down[k]);
            double want = 0; if (att.v != 0.0f) want += std::min (15.0, std::max (-15.0, 0.6 * att.v * std::max (0.0, ratio (e[0], e[1])))); if (sus.v != 0.0f) want += std::min (18.0, std::max (-18.0, 0.8 * sus.v * std::max (0.0, ratio (e[3], e[2]))));
            g += (want - g) * smooth; if (std::abs (g) < 1.0e-9) g = 0; const float y = g == 0.0 ? 1.0f : (float) fxGain (g); l[i] *= y; r[i] *= y; att.next(); sus.next();
        }
    }
private:
    static double ratio (double x, double y) noexcept { return 6.0205999132796239 * std::log2 ((x + 1.0e-6) / (y + 1.0e-6)); }
    static constexpr double kUp[4] { 0.0015, 0.025, 0.003, 0.003 }, kDown[4] { 0.08, 0.08, 0.02, 0.25 };      // attack pair: fast, slow; sustain pair: fast, slow
    double sr = 48000, smooth = 0.02, e[4] {}, up[4] {}, down[4] {}, g = 0; float setSpeed = -1; int count = 0; PeakHold hold; FxRamp att, sus;
};

struct EqParams { float hz[4] { 100, 500, 2500, 8000 }, db[4] {}, q[4] { 0.70710678f, 1, 1, 0.70710678f }; };
class Eq4
{
public:
    void prepare (double s) noexcept { sr = s; reset(); }
    void reset() noexcept { count = 0; for (auto& b : band) b = {}; }
    void process (float* l, float* r, int n, const EqParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) for (int k = 0; k < 4; ++k) tick (band[k], k, p);
            count = (count + 1) & 15; double x[2] { l[i], r[i] };
            for (auto& b : band)
            {
                if (b.moving) for (int k = 0; k < 6; ++k) b.c[k] += b.step[k];
                for (int q = 0; q < 2; ++q)
                {
                    const double v3 = x[q] - b.ic2[q], v1 = b.c[0] * b.ic1[q] + b.c[1] * v3, v2 = b.ic2[q] + b.c[1] * b.ic1[q] + b.c[2] * v3; b.ic1[q] = 2.0 * v1 - b.ic1[q]; b.ic2[q] = 2.0 * v2 - b.ic2[q];
                    x[q] = b.c[3] * x[q] + b.c[4] * v1 + b.c[5] * v2;
                }
            }
            l[i] = (float) x[0]; r[i] = (float) x[1];
        }
    }
private:
    struct Band { FxGlide hz[2], db[2], q[2]; float h = -1, d = 0, w = 0; bool moving = false; double c[6] { 1, 0, 0, 1, 0, 0 }, goal[6] {}, step[6] {}, ic1[2] {}, ic2[2] {}; };      // c: a1 a2 a3 m0 m1 m2, they move in straight lines from grid point to grid point
    void tick (Band& b, int k, const EqParams& p) noexcept
    {
        const float c = fxCoef (0.008, sr, 16), h = b.hz[1].step (b.hz[0].step (std::log2 (std::max (10.0f, p.hz[k])), c), c), d = b.db[1].step (b.db[0].step (p.db[k], c), c), w = b.q[1].step (b.q[0].step (std::log2 (std::max (0.1f, p.q[k])), c), c);
        if (b.moving) { for (int j = 0; j < 6; ++j) b.c[j] = b.goal[j]; b.moving = false; }
        if (h == b.h && d == b.d && w == b.w) return;
        const bool first = b.h < 0; double m0, m1, m2; b.h = h; b.d = d; b.w = w; const double A = std::pow (10.0, d / 40.0), g0 = std::tan (3.14159265358979 * std::min ((double) std::exp2 (h), 0.45 * sr) / sr), k0 = std::exp2 (-(double) w); double g = g0, kk = k0;
        if (k == 0) { g = g0 / std::sqrt (A); m0 = 1; m1 = k0 * (A - 1.0); m2 = A * A - 1.0; }                                          // low shelf
        else if (k == 3) { g = g0 * std::sqrt (A); m0 = A * A; m1 = k0 * (1.0 - A) * A; m2 = 1.0 - A * A; }                             // high shelf
        else { kk = k0 / A; m0 = 1; m1 = kk * (A * A - 1.0); m2 = 0; }                                                                  // bell
        const double a1 = 1.0 / (1.0 + g * (g + kk)), to[6] { a1, g * a1, g * g * a1, m0, m1, m2 };
        for (int j = 0; j < 6; ++j) { b.goal[j] = to[j]; if (first) b.c[j] = to[j]; else b.step[j] = (to[j] - b.c[j]) / 16.0; }
        b.moving = ! first;
    }
    double sr = 48000; int count = 0; Band band[4];
};
}
