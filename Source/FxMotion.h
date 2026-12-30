#pragma once
// Movement: phaser, flanger with through-zero, chorus 2, rotor, frequency shifter, tremolo / auto-pan (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.3). Own code, no JUCE, no latency.
// Everything below `fx_bass_hz` goes round all of them: dry and mono as it came in. Sources of the methods: Kiiski, Esqueda, Välimäki (DAFx 2016) for the phaser without delay in its
// loop, Smith, Serafin, Abel, Berners (DAFx 2002) for the rotor, the allpass pair for the frequency shifter after Olli Niemitalo (2003).
#include "FxModule.h"

namespace wts
{
inline constexpr double kTwoPi = 6.283185307179586;

// Slow oscillator: free in Hz or in step with the beat. While the host runs, the phase drifts to the place the song position asks for, it never jumps.
// The place is rounded, because the last bits of a song position depend on the block size of the host
struct FxLfo
{
    double ph = 0, inc = 0; FxGlide hz;
    void reset() noexcept { ph = 0; inc = 0; hz.reset(); }
    static double beats (int sync) noexcept { static constexpr double b[11] { 0, 0.25, 0.5, 0.75, 1, 1.5, 2, 4, 8, 16, 32 }; return sync > 0 && sync < 11 ? b[sync] : 0.0; }
    void tick (float rate, int sync, const FxBlock& b, int i, double sr) noexcept
    {
        const double len = beats (sync), bpm = std::max (10.0, b.bpm); inc = (double) std::exp2 (hz.step ((float) std::log2 (len > 0.0 ? bpm / (60.0 * len) : (double) std::max (0.01f, rate)), fxCoef (0.03, sr, 16))) / sr;
        if (len > 0.0 && b.rolling) { const double at = std::floor ((b.ppq + (double) (b.pos + i) * bpm / (60.0 * sr)) / len * 1.0e8 + 0.381966) * 1.0e-8, d = at - ph, e = d - std::floor (d + 0.5); if (std::abs (e) > 1.0e-4) inc += std::max (-0.004 / 16, std::min (0.004 / 16, 0.05 * e / 16)); }
    }
    void next() noexcept { ph += inc; if (ph >= 1.0) ph -= 1.0; else if (ph < 0.0) ph += 1.0; }
};
// The kind of a module changes: the wet part dips to nothing for a moment (8 ms down, 8 ms up), the new kind starts there
struct FxDip
{
    int cur = -1; float x = 1, v = 1, d = 0;
    void reset() noexcept { cur = -1; x = v = 1; d = 0; }
    bool tick (int want, double sr) noexcept      // true = the kind has just changed
    {
        if (cur < 0) { cur = want; return true; }
        v = fxSmoothstep (x); bool turned = false; const float s = (float) (16.0 / (0.008 * sr)); if (want != cur) { if (x <= 0.0f) { cur = want; turned = true; } else x = std::max (0.0f, x - s); } else x = std::min (1.0f, x + s);
        d = (fxSmoothstep (x) - v) / 16.0f; return turned;
    }
    float next() noexcept { const float y = v; v += d; return y; }
};
struct FxLine      // short delay line with a cubic read
{
    std::vector<float> b; int mask = 0, w = 0;
    void prepare (double samples) { int n = 16; while (n < (int) samples + 8) n *= 2; b.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void reset() noexcept { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
    void put (float x) noexcept { w = (w + 1) & mask; b[(size_t) w] = x; }
    float at (double d) const noexcept      // d samples ago, 1 or more
    {
        d = std::max (1.0, std::min (d, (double) mask - 3.0)); const int k = (int) d; const float f = (float) (d - (double) k); auto g = [&] (int j) { return b[(size_t) ((w - j) & mask)]; };
        const float p0 = g (k - 1), p1 = g (k), p2 = g (k + 1), p3 = g (k + 2), c1 = 0.5f * (p2 - p0), c2 = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3, c3 = 0.5f * (p3 - p0) + 1.5f * (p1 - p2); return ((c3 * f + c2) * f + c1) * f + p1;
    }
    float fine (double d) const noexcept      // six points instead of four, for delays that sweep fast through bright sounds; 3 samples or more
    {
        d = std::max (3.0, std::min (d, (double) mask - 4.0)); const int k = (int) d; const double f = d - (double) k; auto g = [&] (int j) { return (double) b[(size_t) ((w - j) & mask)]; };
        const double a = f + 2, c = f + 1, e = f - 1, h = f - 2, m = f - 3, q = e * h * m, r = a * c;      // Lagrange over the places -2..3
        return (float) (c * f * q / -120.0 * g (k - 2) + a * f * q / 24.0 * g (k - 1) - r * q / 12.0 * g (k) + r * f * h * m / 12.0 * g (k + 1) - r * f * e * m / 24.0 * g (k + 2) + r * f * e * h / 120.0 * g (k + 3));
    }
};
inline double fxTriangle (double p) noexcept { return std::asin (0.98 * std::sin (kTwoPi * p)) / 1.3704614844717768; }      // triangle with slightly rounded corners, -1..1

// Holds the loudness: compares what goes in with what comes out over about half a second and moves slowly, so attacks and the movement itself stay as they are
struct FxLevel
{
    double in = 0, out = 0, db = 0; float g = 1, d = 0; bool fresh = true;
    void reset() noexcept { *this = {}; }
    void add (float a, float b, float x, float y) noexcept { in += (double) a * a + (double) b * b; out += (double) x * x + (double) y * y; }
    void tick (double sr) noexcept      // on the grid, before the samples of the next 16
    {
        const double keep = std::exp (-16.0 / (0.4 * sr)), was = std::pow (10.0, db / 20.0);
        if (in > 1.0e-6 && out > 1.0e-9) db += (std::max (-4.0, std::min (4.0, 10.0 * std::log10 (in / out))) - db) * (1.0 - std::exp (-16.0 / (0.3 * sr)));
        in *= keep; out *= keep; g = (float) was; d = (float) ((std::pow (10.0, db / 20.0) - was) / 16.0);
    }
    float next() noexcept { const float y = g; g += d; return y; }
};

struct PhaserParams { float mix = 0, rate = 0.4f, depth = 0.7f, fb = 0.5f, hz = 900, bassHz = 150; bool twelve = false; int sync = 0; const float* hzMod = nullptr; };
class Phaser
{
public:
    void prepare (double s) noexcept { sr = s; split.prepare (s); reset(); }
    void reset() noexcept { count = 0; split.reset(); lfo.reset(); dip.reset(); mix.reset(); fb.reset(); depth.reset(); hz.reset(); for (auto& q : z) for (auto& x : q) x = 0; a[0].on = a[1].on = false; }
    void process (const FxBlock& b, const PhaserParams& p) noexcept
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const float s = fxCoef (0.008, sr, 16); split.tick (p.bassHz); lfo.tick (p.rate, p.sync, b, i, sr); mix.to (p.mix, s); fb.to (std::max (-0.9f, std::min (0.9f, p.fb)), s); if (dip.tick (p.twelve ? 12 : 6, sr)) for (auto& q : z) for (auto& x : q) x = 0;
                const float dep = 2.5f * depth.step (p.depth, s), base = hz.step (std::log2 (p.hz) + (p.hzMod != nullptr ? 3.0f * p.hzMod[i] : 0.0f), fxCoef (0.004, sr, 16));      // matrix: +-1 = 3 octaves
                for (int q = 0; q < 2; ++q) { const double f = std::max (150.0, std::min (std::min (20000.0, 0.42 * sr), std::exp2 ((double) base + (double) dep * std::sin (kTwoPi * (lfo.ph + 0.25 * q))))), t = std::tan (0.5 * kTwoPi * f / sr); a[q].to ((t - 1.0) / (t + 1.0)); }
            }
            count = (count + 1) & 15; float lo[2], hi[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]); const int N = dip.cur; const double f = fb.v; const float m = mix.v * dip.next();
            for (int q = 0; q < 2; ++q)
            {
                const double A = a[q].v; double S = 0, AN = A * A; AN = AN * AN * AN; if (N == 12) AN *= AN; for (int k = 0; k < N; ++k) S = A * S + z[q][k];
                const double x = ((double) hi[q] + f * std::tanh (S)) / (1.0 - f * AN); double y = x; for (int k = 0; k < N; ++k) { const double o = A * y + z[q][k]; z[q][k] = y - A * o; y = o; }
                float& out = q == 0 ? b.l[i] : b.r[i]; out = lo[q] + hi[q] + m * ((float) ((1.0 - 0.5 * std::abs (f)) * 0.5 * (x + y)) - hi[q]); a[q].next();
            }
            mix.next(); fb.next(); lfo.next();
        }
    }
private:
    struct Line16 { double v = 0, d = 0; bool on = false; void to (double t) noexcept { if (! on) { v = t; d = 0; on = true; } else d = (t - v) / 16.0; } void next() noexcept { v += d; } };
    double sr = 48000, z[2][12] {}; int count = 0; FxSplit split; FxLfo lfo; FxDip dip; FxSlide mix, fb; FxGlide depth, hz; Line16 a[2];
};

struct FlangerParams { float mix = 0, rate = 0.25f, depth = 0.6f, fb = 0.4f, ms = 1.5f, bassHz = 150; bool zero = false; const float* depthMod = nullptr; };
class Flanger
{
public:
    void prepare (double s) { sr = s; split.prepare (s); for (auto& x : line) x.prepare (0.0125 * sr); reset(); }
    void reset() noexcept { count = 0; split.reset(); lfo.reset(); dip.reset(); mix.reset(); fb.reset(); depth.reset(); ms[0].reset(); ms[1].reset(); for (auto& x : line) x.reset(); d[0].on = d[1].on = false; back[0] = back[1] = 0; }
    void process (const FxBlock& b, const FlangerParams& p) noexcept
    {
        const double fix = 0.0015 * sr;
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const float s = fxCoef (0.008, sr, 16); split.tick (p.bassHz); lfo.tick (p.rate, 0, b, i, sr); mix.to (p.mix, s); fb.to (std::max (-0.9f, std::min (0.9f, p.fb)), s); const bool turned = dip.tick (p.zero ? 1 : 0, sr);
                const float dep = depth.step (std::min (1.0f, std::max (0.0f, p.depth + (p.depthMod != nullptr ? p.depthMod[i] : 0.0f))), s), man = ms[1].step (ms[0].step (std::log2 (p.ms), fxCoef (0.04, sr, 16)), fxCoef (0.04, sr, 16));
                for (int q = 0; q < 2; ++q)
                {
                    const double t = fxTriangle (lfo.ph + (dip.cur == 1 ? 1.0 / 6.0 : 0.25) * q); if (turned) d[q].on = false;
                    d[q].to ((float) (dip.cur == 1 ? 0.0012 * sr * (double) dep * t : std::max (1.0, 0.001 * sr * std::max (0.1, std::min (12.0, std::exp2 ((double) man + (double) dep * t))))));
                }
            }
            count = (count + 1) & 15; float lo[2], hi[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]); const float open = dip.next(), f = fb.v * open, m = mix.v * open, g = 1.0f / std::sqrt (1.0f + 1.0f / (1.0f - 0.8f * f * f)), h = std::sqrt (0.5f * (1.0f - 0.5f * f * f));
            for (int q = 0; q < 2; ++q)
            {
                line[q].put (hi[q] + f * back[q]); float y, wet;
                if (dip.cur == 1) { y = line[q].at (fix) - line[q].at (fix + (double) d[q].v); wet = h * y; back[q] = std::tanh (0.5f * y); }      // both taps read the same line, so they cancel whatever is in it
                else { y = line[q].at ((double) d[q].v); wet = g * (hi[q] + y); back[q] = std::tanh (y); }
                float& out = q == 0 ? b.l[i] : b.r[i]; out = lo[q] + hi[q] + m * (wet - hi[q]); d[q].next();
            }
            mix.next(); fb.next(); lfo.next();
        }
    }
private:
    double sr = 48000; int count = 0; float back[2] {}; FxSplit split; FxLfo lfo; FxDip dip; FxSlide mix, fb; FxGlide depth, ms[2]; FxRamp d[2]; FxLine line[2];
};

struct Chorus2Params { int kind = 1; float mix = 0, rate = 0.6f, depth = 0.5f, tone = 8000, bassHz = 150; const float* mixMod = nullptr; };
class Chorus2
{
public:
    void prepare (double s) { sr = s; split.prepare (s); for (auto& x : line) x.prepare (0.014 * sr); reset(); }
    void reset() noexcept { count = 0; split.reset(); lfo.reset(); fast = 0; dip.reset(); mix.reset(); level.reset(); depth.reset(); tone.reset(); for (auto& x : line) x.reset(); for (auto& q : d) for (auto& x : q) x.on = false; for (auto& q : lp) q[0] = q[1] = 0; }
    void process (const FxBlock& b, const Chorus2Params& p) noexcept
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const float s = fxCoef (0.008, sr, 16); split.tick (p.bassHz); lfo.tick (p.rate, 0, b, i, sr); mix.to (std::min (1.0f, std::max (0.0f, p.mix + (p.mixMod != nullptr ? p.mixMod[i] : 0.0f))), s); level.tick (sr); const bool turned = dip.tick (p.kind == 2 ? 2 : 1, sr); const double dep = depth.step (p.depth, fxCoef (0.03, sr, 16));
                const float w = std::tan (3.14159265f * std::min (std::exp2 (tone.step (std::log2 (p.tone), s)), (float) (0.45 * sr)) / (float) sr); k = w / (1.0f + w); if (turned) for (auto& q : d) for (auto& x : q) x.on = false;
                const double quick = 0.25 * dep * 2.0 * std::sin (kTwoPi * fast); fast += 6.1 * 16.0 / sr; fast -= std::floor (fast); const int taps = dip.cur == 1 ? 4 : 3;
                for (int q = 0; q < 2; ++q) for (int t = 0; t < taps; ++t) d[q][t].to ((float) (0.001 * sr * (dip.cur == 1 ? 6.5 + kApart[t] * (1.0 - dep) + 2.2 * dep * std::sin (kTwoPi * (lfo.ph + 0.25 * t + 0.125 * q)) : 7.0 + 4.0 * dep * std::sin (kTwoPi * (lfo.ph + t / 3.0 + q / 6.0)) + quick)));
            }
            count = (count + 1) & 15; float lo[2], hi[2], y[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]); const int taps = dip.cur == 1 ? 4 : 3;
            for (int q = 0; q < 2; ++q)
            {
                line[q].put (hi[q]); float s = 0; for (int t = 0; t < taps; ++t) { s += line[q].at ((double) d[q][t].v); d[q][t].next(); }
                if (dip.cur == 2) { s *= 0.57735f; s = std::max (-1.6f, std::min (1.6f, s)); s -= 0.06f * s * s * s; } else s *= 0.5f;      // several delays of one sound add up like noise: 1 / root of their number
                for (int u = 0; u < (dip.cur == 2 ? 2 : 1); ++u) { const float v = (s - lp[q][u]) * k, o = v + lp[q][u]; lp[q][u] = o + v; s = o; } y[q] = s;
            }
            if (dip.cur == 1) { const float a = y[0], c = y[1]; y[0] = 0.95f * a + 0.31f * c; y[1] = 0.95f * c + 0.31f * a; }
            const float m = mix.v * dip.next(), wet = 0.70711f * m, dry = std::sqrt (1.0f - 0.5f * m * m), a = dry * hi[0] + wet * y[0], c = dry * hi[1] + wet * y[1], g = level.next(); level.add (hi[0], hi[1], a, c); b.l[i] = lo[0] + g * a; b.r[i] = lo[1] + g * c; mix.next(); lfo.next();
        }
    }
private:
    static constexpr double kApart[4] { -2.3, -0.6, 0.9, 2.1 };            // a shallow setting keeps the four delays apart, or they would add up to one loud copy
    FxLevel level; double sr = 48000, fast = 0; int count = 0; float k = 0.5f, lp[2][2] {}; FxSplit split; FxLfo lfo; FxDip dip; FxSlide mix; FxGlide depth, tone; FxRamp d[2][4]; FxLine line[2];
};

struct RotorParams { float mix = 0, drive = 0.2f, bal = 0.55f, spread = 0.8f, bassHz = 150; int speed = 0; const float* speedMod = nullptr; };
class Rotor
{
public:
    static constexpr double kHorn = 0.166 /* 0.17 m; the turning filter bends the pitch a little too */, kDrum = 0.15, kSound = 343.0;
    void prepare (double s) { sr = s; split.prepare (s); for (auto& q : line) for (auto& x : q) x.prepare (0.003 * sr); reset(); }
    void reset() noexcept
    {
        count = 0; split.reset(); for (auto& x : band) { x.reset(); x.setFreq (800.0, sr); } for (auto& q : line) for (auto& x : q) x.reset(); mix.reset(); level.reset(); drive.reset(); bal.reset(); spread.reset(); turn[0] = turn[1] = 0; c[0] = c[1] = 1; s[0] = s[1] = 0; hz[0] = hz[1] = -1; for (auto& x : u1) x = 0;
        lp[0] = lp[1] = 0; for (auto& x : cut) x.on = false; for (auto& q : side) for (auto& x : q) x.on = false;
    }
    void process (const FxBlock& b, const RotorParams& p) noexcept
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const float k = fxCoef (0.008, sr, 16); split.tick (p.bassHz); mix.to (p.mix, k); drive.to (p.drive, k); bal.to (p.bal, k); level.tick (sr); const double a = 1.0471975511965976 * (double) spread.step (p.spread, fxCoef (0.03, sr, 16)); side[0][0].to ((float) std::cos (a)); side[0][1].to ((float) std::sin (a));
                // each part has its own weight: horn quick, drum slow. Matrix: +-1 = four times as fast or slow
                const float m = p.speedMod != nullptr ? std::exp2 (2.0f * p.speedMod[i]) : 1.0f; static constexpr double fastHz[2] { 6.67, 5.67 }, slowHz[2] { 0.8, 0.67 }, up[2] { 0.8, 2.5 }, down[2] { 1.1, 3.0 };
                for (int q = 0; q < 2; ++q)
                {
                    const double want = (p.speed == 1 ? fastHz[q] : p.speed == 2 ? 0.0 : slowHz[q]) * (double) m; if (hz[q] < 0) hz[q] = want; hz[q] += (want - hz[q]) * (1.0 - std::exp (-16.0 / ((want > hz[q] ? up[q] : down[q]) * sr)));
                    turn[q] += (q == 0 ? 1.0 : -1.0) * hz[q] * 16.0 / sr; turn[q] -= std::floor (turn[q]); const double w = (q == 0 ? 1.0 : -1.0) * kTwoPi * hz[q] / sr; rc[q] = std::cos (w); rs[q] = std::sin (w); const double r = 1.5 - 0.5 * (c[q] * c[q] + s[q] * s[q]); c[q] *= r; s[q] *= r;
                }
                for (int q = 0; q < 2; ++q) { const double t = c[0] * (double) side[0][0].v + (q == 0 ? -1.0 : 1.0) * s[0] * (double) side[0][1].v, f = std::tan (0.5 * kTwoPi * std::min (0.45 * sr, 1800.0 * std::exp2 (2.96 * (0.5 + 0.5 * t))) / sr); cut[q].to ((float) (f / (1.0 + f))); }
            }
            count = (count + 1) & 15; float lo[2], hi[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]); const double g = 1.0 + 5.0 * (double) drive.v; const double ca = side[0][0].v, sa = side[0][1].v; double wet[2] {};
            const double gh = 1.315 * std::sin (1.5707963 * (double) bal.v), gd = 1.54 * std::cos (1.5707963 * (double) bal.v);
            for (int q = 0; q < 2; ++q)
            {
                const double u = g * (double) hi[q], v = u - u1[q], F = soft (u), y = (std::abs (v) > 1.0e-5 ? (F - soft (u1[q])) / v : std::tanh (0.5 * (u + u1[q]))) / std::pow (g, 0.6); u1[q] = u;
                float drum, horn; band[q].process ((float) y, drum, horn); line[q][0].put (horn); line[q][1].put (drum);
                const double sg = q == 0 ? -sa : sa, th = c[0] * ca + s[0] * sg, td = c[1] * ca + s[1] * sg;
                double h = line[q][0].fine (3.0 + kHorn / kSound * sr * (1.0 - th)); const double e = (h - (double) lp[q]) * (double) cut[q].v; h = e + (double) lp[q]; lp[q] = (float) (h + e); cut[q].next();
                wet[q] = 1.72 * gh * (0.65 + 0.35 * th) * h + 1.26 * gd * (0.8 + 0.2 * td) * (double) line[q][1].at (3.0 + kDrum / kSound * sr * (1.0 - td));
            }
            level.add (hi[0], hi[1], (float) wet[0], (float) wet[1]); const double gain = level.next(); wet[0] *= gain; wet[1] *= gain;
            for (int q = 0; q < 2; ++q) { const double x = c[q] * rc[q] - s[q] * rs[q]; s[q] = s[q] * rc[q] + c[q] * rs[q]; c[q] = x; }
            b.l[i] = lo[0] + hi[0] + mix.v * ((float) wet[0] - hi[0]); b.r[i] = lo[1] + hi[1] + mix.v * ((float) wet[1] - hi[1]); mix.next(); drive.next(); bal.next(); side[0][0].next(); side[0][1].next();
        }
    }
private:
    static double soft (double u) noexcept { const double a = std::abs (u); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531; }
    FxLevel level; double sr = 48000, turn[2] {}, c[2] { 1, 1 }, s[2] {}, rc[2] { 1, 1 }, rs[2] {}, hz[2] { -1, -1 }, u1[2] {}; int count = 0; float lp[2] {}; FxSplit split; Lr4 band[2]; FxLine line[2][2]; FxSlide mix, drive, bal; FxGlide spread; FxRamp cut[2], side[1][2];
};

struct ShifterParams { float mix = 0, hz = 0, fine = 0, fb = 0, bassHz = 150; bool stereo = true; const float* mod = nullptr; float time = 0, blur = 0; const float *timeMod = nullptr, *blurMod = nullptr; };
// The way back of the frequency shifter, longer than one sample ("fshift_time", "fshift_blur", order Hybrid 5b): every round is shifted once more, a spiral without an end. At time 0 and blur 0 it
// is not there at all. A new time is faded in (30 ms), so a turn of the knob makes no other pitch. Nothing here is ever louder than what goes in: the feedback alone says how long it rings.
class ShiftLoop
{
public:
    static constexpr float kLongest = 500.0f;
    void prepare (double s) { sr = s; const size_t n = (size_t) (0.501 * sr) + 32; low = 1.0 - std::exp (-kTwoPi * 50.0 / sr); top = 1.0 - std::exp (-kTwoPi * std::min (14000.0, 0.45 * sr) / sr); for (auto& c : ch) { c.line.assign (n, 0.0f); for (int k = 0; k < kSteps; ++k) c.step[k].assign ((size_t) std::lround (length (k, &c == &ch[1]) * sr) + 1, 0.0f); } reset(); }
    void reset() noexcept { live = false; at = next = fade = 0; seen = 0; blur.reset(); away.reset(); forget(); }
    static float together (float ms, float mod) noexcept { const float x = std::max (0.0f, std::min (1.0f, std::sqrt (std::max (0.0f, ms) / kLongest) + mod)); return kLongest * x * x; }      // on the scale of the knob
    static float turnOf (float blur) noexcept { return 0.9f - 0.4f * blur; }
    static float shareOf (float blur) noexcept { const float x = std::min (1.0f, blur * (1.0f / 0.15f)); return x * x * (3.0f - 2.0f * x); }
    // how much longer a round takes where the blur holds on longest (for the tail): about two thirds of what its four steps could do together, measured
    static float blurSeconds (float blur) noexcept { const float g = turnOf (blur); return blur > 0.0f ? 0.65f * 0.0546f * (1.0f + g) / (1.0f - g) : 0.0f; }
    // on the grid of 16 samples. true: ask back() and hear()
    bool tick (float ms, float wantBlur) noexcept
    {
        const int want = (int) std::lround (0.001 * (double) std::min (kLongest, std::max (0.0f, ms)) * sr); wantBlur = std::min (1.0f, std::max (0.0f, wantBlur)); const bool on = want > 0 || wantBlur > 0.0f;
        if (! live) { if (! on) { blur.reset(); away.reset(); blur.to (0.0f, 1.0f); away.to (0.0f, 1.0f); seen = 1; return false; } live = true; forget(); soft = seen != 0 ? std::max (16, (int) (0.03 * sr)) : 1; if (seen == 0) at = next = want; }      // seen: it has already run without, so what comes now is faded in
        if (fade == 0 && want != at) { next = want; fade = fadeLen = std::max (16, (int) (0.03 * sr)); }
        seen = 1; const float c = fxCoef (0.02, sr, 16); blur.to (wantBlur, c); away.to (on ? 1.0f : 0.0f, c);
        if (! on && at == 0 && fade == 0 && std::abs (blur.v) < 1.0e-6f && std::abs (away.v) < 1.0e-6f) { live = false; return false; }
        turn = turnOf (blur.v); share = shareOf (blur.v); return true;
    }
    double back (int q, double last) noexcept      // last: the sample before, which is what comes back at time 0
    {
        Ch& c = ch[q]; auto tap = [&] (int d) { if (d == 0) return last; if (d > c.filled) return 0.0; int k = c.w - d; if (k < 0) k += (int) c.line.size(); return (double) c.line[(size_t) k]; };
        double x = tap (at); if (fade > 0) { const double u = (double) fade / fadeLen; x = u * x + (1.0 - u) * tap (next); }
        if (share > 0.0f || c.used)      // four allpasses: the same level at every frequency, spread in time
        {
            c.used = true; double y = c.in < soft ? x * c.in++ / soft : x; for (int k = 0; k < kSteps; ++k) { auto& l = c.step[k]; const int n = (int) l.size(), p = c.sw[k]; const double d = p < c.sf[k] || c.sf[k] >= n ? (double) l[(size_t) p] : 0.0, v = y - (double) turn * d; l[(size_t) p] = (float) v; y = (double) turn * v + d; if (c.sf[k] < n) ++c.sf[k]; c.sw[k] = p + 1 < n ? p + 1 : 0; }
            x += (double) share * (y - x);
        }
        // partials that have run down to nothing or up to the top leave the loop, they would come back mirrored
        const double hp = x - c.low; c.low += kLow() * hp; const double hp2 = hp - c.low2; c.low2 += kLow() * hp2; c.top += kTop() * (hp2 - c.top); return x + (double) away.v * (c.top - x);
    }
    void hear (int q, double y) noexcept { Ch& c = ch[q]; if (c.filled < soft) y *= (double) c.filled / soft; c.line[(size_t) c.w] = (float) y; if (++c.w >= (int) c.line.size()) c.w = 0; if (c.filled < (int) c.line.size()) ++c.filled; }
    void step() noexcept { blur.next(); away.next(); if (fade > 0 && --fade == 0) at = next; }
private:
    static constexpr int kSteps = 4; static double length (int k, bool right) noexcept { constexpr double ms[kSteps] { 5.3, 8.9, 14.1, 22.7 }; return 0.001 * ms[k] * (right ? 1.07 : 1.0); }
    struct Ch { std::vector<float> line, step[kSteps]; int w = 0, filled = 0, in = 0, sw[kSteps] {}, sf[kSteps] {}; bool used = false; double low = 0, low2 = 0, top = 0; };
    // the lines keep their old numbers, `filled` says how many of them count: nothing has to be cleared. Switched on under a sound, what they take in begins softly
    void forget() noexcept { for (auto& c : ch) { c.w = c.filled = c.in = 0; c.used = false; for (int k = 0; k < kSteps; ++k) c.sw[k] = c.sf[k] = 0; c.low = c.low2 = c.top = 0; } }
    double kLow() const noexcept { return low; } double kTop() const noexcept { return top; }
    double sr = 48000, low = 0.0065, top = 0.84; int at = 0, next = 0, fade = 0, fadeLen = 1, seen = 0, soft = 1; bool live = false; float turn = 0.9f, share = 0; FxSlide blur, away; Ch ch[2];
};
class Shifter
{
public:
    void prepare (double s) { sr = s; split.prepare (s); loop.prepare (s); reset(); }
    void reset() noexcept { count = 0; split.reset(); loop.reset(); round = false; mix.reset(); fb.reset(); wide.reset(); hz[0].reset(); hz[1].reset(); for (auto& x : st) x = {}; ph[0] = ph[1] = 0; }
    // knob and matrix meet on the scale of the knob (cubic): +-1 = the whole way
    static float together (float knob, float mod) noexcept { const float x = std::max (-1.0f, std::min (1.0f, std::cbrt (knob / 500.0f) + mod)); return 500.0f * x * x * x; }
    void process (const FxBlock& b, const ShifterParams& p) noexcept
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0) { const float s = fxCoef (0.008, sr, 16); split.tick (p.bassHz); mix.to (p.mix, s); fb.to (std::max (-0.85f, std::min (0.85f, p.fb)), s); wide.to (p.stereo ? -1.0f : 1.0f, s); shift = hz[1].step (hz[0].step ((p.mod != nullptr && p.mod[i] != 0.0f ? together (p.hz, p.mod[i]) : p.hz) + p.fine, 0.5f * s), 0.5f * s); round = loop.tick (p.timeMod != nullptr && p.timeMod[i] != 0.0f ? ShiftLoop::together (p.time, p.timeMod[i]) : p.time, p.blur + (p.blurMod != nullptr ? p.blurMod[i] : 0.0f)); }
            count = (count + 1) & 15; float lo[2], hi[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]); const float g = std::sqrt (1.0f - fb.v * fb.v);
            for (int q = 0; q < 2; ++q)
            {
                St& t = st[q]; const double x = (double) hi[q] + (double) fb.v * std::tanh (round ? loop.back (q, t.back) : t.back), A = chain (t.a, kA, x), B = chain (t.b, kB, x), w = kTwoPi * ph[q], y = t.late * std::cos (w) + B * std::sin (w); t.late = A; t.back = y; if (round) loop.hear (q, y);
                float& out = q == 0 ? b.l[i] : b.r[i]; out = lo[q] + hi[q] + mix.v * (g * (float) y - hi[q]); ph[q] += (double) shift * (q == 0 ? 1.0 : (double) wide.v) / sr; ph[q] -= std::floor (ph[q]);
            }
            mix.next(); fb.next(); wide.next(); if (round) loop.step();
        }
    }
private:
    static constexpr double kA[4] { 0.6923878 * 0.6923878, 0.9360654322959 * 0.9360654322959, 0.9882295226860 * 0.9882295226860, 0.9987488452737 * 0.9987488452737 }, kB[4] { 0.4021921162426 * 0.4021921162426, 0.8561710882420 * 0.8561710882420, 0.9722909545651 * 0.9722909545651, 0.9952884791278 * 0.9952884791278 };
    struct Sec { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; }; struct St { Sec a[4], b[4]; double late = 0, back = 0; };
    static double chain (Sec* s, const double* c, double x) noexcept { for (int k = 0; k < 4; ++k) { const double y = c[k] * (s[k].y2 - x) + s[k].x2; s[k].x2 = s[k].x1; s[k].x1 = x; s[k].y2 = s[k].y1; s[k].y1 = y; x = y; } return x; }
    double sr = 48000, ph[2] {}; float shift = 0; int count = 0; FxSplit split; FxSlide mix, fb, wide; FxGlide hz[2]; St st[2]; ShiftLoop loop; bool round = false;
};

struct TremoloParams { float depth = 0, rate = 4, shape = 0, bassHz = 150; int sync = 0, mode = 0; const float* depthMod = nullptr; };
class Tremolo
{
public:
    void prepare (double s) noexcept
    {
        sr = s; split.prepare (s);
        for (int k = 0; k <= kSteps; ++k) { const double h = hard ((double) k / kSteps), t = std::tanh (h); double m = 0; for (int i = 0; i < 256; ++i) m += std::pow (std::tanh (h * std::sin (kTwoPi * (i + 0.5) / 256)) / t, 2.0); power[k] = (float) (m / 256); }
        reset();
    }
    void reset() noexcept { count = 0; split.reset(); lfo.reset(); for (auto& x : band) { x.reset(); x.setFreq (600.0, sr); } for (auto& x : low) x.reset(); depth.reset(); shape.reset(); side.reset(); high.reset(); }
    void process (const FxBlock& b, const TremoloParams& p) noexcept
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (count == 0)
            {
                const float s = fxCoef (0.008, sr, 16); split.tick (p.bassHz); lfo.tick (p.rate, p.sync, b, i, sr); depth.to (std::min (1.0f, std::max (0.0f, p.depth + (p.depthMod != nullptr ? p.depthMod[i] : 0.0f))), s); shape.to (p.shape, s);
                side.to (p.mode == 1 ? 0.5f : 0.0f, fxCoef (0.03, sr, 16)); high.to (p.mode == 2 ? 0.5f : 0.0f, fxCoef (0.03, sr, 16));      // the three modes differ only in which part swings against which: they glide into each other
            }
            count = (count + 1) & 15; float lo[2], hi[2]; split.process (b.l[i], b.r[i], lo[0], lo[1], hi[0], hi[1]);
            const double k = hard ((double) shape.v), t = 1.0 / std::tanh (k), d = depth.v; const float at = shape.v * (float) kSteps; const int j = std::min (kSteps - 1, std::max (0, (int) at)); const double m = power[j] + (at - (float) j) * (power[j + 1] - power[j]), norm = 1.0 / std::sqrt (1.0 - d + 0.25 * d * d * (1.0 + m));      // as loud on average as without
            auto gain = [&] (double ph) { return (float) (norm * (1.0 - 0.5 * d + 0.5 * d * std::tanh (k * std::sin (kTwoPi * ph)) * t)); };
            const float a = gain (lfo.ph), h = high.v != 0.0f ? gain (lfo.ph + (double) high.v) : a, ar = side.v != 0.0f ? gain (lfo.ph + (double) side.v) : a, hr = high.v != 0.0f || side.v != 0.0f ? gain (lfo.ph + (double) side.v + (double) high.v) : a;
            float m0, h0, m1, h1; band[0].process (hi[0], m0, h0); band[1].process (hi[1], m1, h1);
            for (int q = 0; q < 2; ++q) { double x, y; low[q].process (lo[q], band[q].a1, band[q].a2, band[q].a3, x, y); lo[q] = (float) (2.0 * (x + y) - (double) lo[q]); }      // the bass takes the same turn of phase, so the three parts add up flat
            b.l[i] = lo[0] + a * m0 + h * h0; b.r[i] = lo[1] + ar * m1 + hr * h1; depth.next(); shape.next(); side.next(); high.next(); lfo.next();
        }
    }
private:
    static constexpr int kSteps = 32; static double hard (double shape) noexcept { return 0.01 + 12.0 * shape * shape; }
    double sr = 48000; int count = 0; float power[kSteps + 1] {}; FxSplit split; Lr4 band[2]; Tpt2 low[2]; FxLfo lfo; FxSlide depth, shape, side, high;
};
}
