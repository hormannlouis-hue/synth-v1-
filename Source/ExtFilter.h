#pragma once
// Further filter kinds for both filters of a voice (docs/Hybrid-Plan.md, 4.3). Both channels of a voice run side by side in one D2; a mono voice feeds both lanes the same,
// so nothing has to be copied when it turns stereo. Coefficients are made once per control tick and run in straight lines to the next one.
#include "HybridParams.h"
#include "Simd.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace wts::ext
{
inline constexpr int kRun = 16, kCoefs = 10, kMaxStages = 48, kPhaserStages = 12;
inline constexpr double kPi = 3.14159265358979323846;
inline constexpr bool isComb (int kind) noexcept { return kind == fkCombBright || kind == fkCombHollow; }

inline double fastTanh (double x) noexcept { x = x < -3.0 ? -3.0 : (x > 3.0 ? 3.0 : x); return x * (27.0 + x * x) / (27.0 + 9.0 * x * x); }
inline D2 fastTanh (D2 x) noexcept { x = D2::clamp (x, -3.0, 3.0); const D2 q = x * x; return x * (D2::all (27.0) + q) / (D2::all (27.0) + D2::all (9.0) * q); }

// What a kind makes of cutoff (as log2 of Hz), resonance and Var (both 0..1); key: the note with bend and glide
struct Coefs { double c[kCoefs] {}; int stages = 0; };

struct VowelData { static constexpr double F[5][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } },      // a e i o u
                                           G[5][3] { { 1, .5, .25 }, { 1, .45, .3 }, { 1, .25, .2 }, { 1, .55, .1 }, { 1, .3, .08 } }; };
// The diode ladder: loop gain at which it starts to sing, and where it does (against the corner of one stage)
inline constexpr double kDiodeSing = 18.3877, kDiodePlace = 1.195227;

// Length of a comb that rings at f. The low-pass and the offset filter in the loop turn the phase: that much is taken off. A tone that dies away is turned less than a steady one: r is the size of what
// is left of it from one sample to the next, and two rounds find it (the loop as a whole must come out as 1 for a tone that decays by r per sample).
inline double combDelay (double f, double c, double dcC, double feedback, double sr, bool hollow) noexcept
{
    const double om = 2.0 * kPi * f / sr, co = std::cos (om), si = std::sin (om), q = 1.0 - dcC, whole = (hollow ? 0.5 : 1.0) * sr / f; double length = whole, r = 1.0;
    for (int round = 0; round < 3; ++round)
    {
        double turn[3], size2[3]; const double b[3] { (1.0 - c) / r, 1.0 / r, q / r };      // 1 - b z^-1 at the tone, for the low-pass, the zero and the pole of the offset filter
        for (int k = 0; k < 3; ++k) { const double x = 1.0 - b[k] * co, y = b[k] * si; turn[k] = std::atan2 (y, x); size2[k] = x * x + y * y; }
        length = std::max (3.0, whole + (turn[1] - turn[2] - turn[0]) / om);
        if (round < 2) r = std::max (0.5, std::exp (0.5 * std::log (feedback * feedback * c * c * q * q * size2[1] / (size2[0] * size2[2])) / length));
    }
    return length;
}

inline void make (Coefs& o, int kind, double oct, double res, double var, double key, double sr) noexcept
{
    res = std::min (1.0, std::max (0.0, res)); var = std::min (1.0, std::max (0.0, var)); double* c = o.c;
    auto limited = [sr] (double f) { return std::min (0.45 * sr, std::max (16.0, f)); }; auto tanOf = [&] (double f) { return std::tan (kPi * limited (f) / sr); };
    const double f = kind == fkCombBright || kind == fkCombHollow || kind == fkSampler || kind == fkRing ? 0.0 : std::exp2 (oct);
    switch (kind)
    {
        case fkNotch: { const double w = std::exp2 (var); c[0] = tanOf (f / w); c[1] = tanOf (f * w); c[2] = 2.0 * std::pow (0.025, res); break; }      // two notches, up to two octaves apart
        case fkBell:  { const double a = std::pow (10.0, 0.45 * res); c[0] = tanOf (f); c[1] = 0.125 * std::pow (26.0, var) / a; c[2] = c[1] * (a * a - 1.0); c[3] = std::pow (a, -0.5); break; }      // up to 18 dB, a part of it taken off the whole
        case fkLow24: case fkHigh24: case fkBand24: c[0] = tanOf (f); c[1] = 1.8478 * std::pow (0.6, res); c[2] = 0.7654 * std::pow (0.02, res); c[3] = 3.0 * var * var; c[4] = (1.0 + 0.4 * c[3]) * 1.6 * std::pow (c[2], 0.35); c[5] = 1.0 + 0.25 * c[3]; break;
        case fkMorph: c[0] = tanOf (f); c[1] = 1.41421356 * std::pow (0.015, res); c[2] = std::min (1.0, 2.0 - 2.0 * var); c[3] = std::min (1.0, 2.0 * var); break;
        case fkCombBright: case fkCombHollow:
        {
            const double hz = std::min (0.3 * sr, std::max (16.0, 440.0 * std::exp2 ((key + 48.0 * (var - 0.5) - 69.0) / 12.0)));
            c[1] = oct >= 14.25 ? 1.0 : std::max (0.02, 1.0 - std::exp (-2.0 * kPi * std::exp2 (oct) / sr)); c[3] = 1.0 - std::exp (-2.0 * kPi * 6.11 / sr);
            const double fb = std::min (0.9996, std::pow (10.0, -3.0 / (hz * 0.02 * std::pow (1000.0, res)))); c[0] = combDelay (hz, c[1], c[3], fb, sr, kind == fkCombHollow);      // rings for 20 ms to 20 s
            c[2] = kind == fkCombHollow ? -fb : fb; c[4] = std::pow (1.0 - fb * fb, 0.143); break;
        }
        case fkDiffusor: { const double w = 2.0 * kPi * limited (f) / sr, al = std::sin (w) / std::pow (6.0, res), a0 = 1.0 + al; c[0] = -2.0 * std::cos (w) / a0; c[1] = (1.0 - al) / a0; o.stages = 4 + (int) std::lround (44.0 * var); break; }
        case fkVowel:
        {
            const double v = 4.0 * var, q = 2.0 * std::pow (10.0, res); const int k = std::min (3, (int) v); const double t = v - k, shift = std::min (1.0, std::max (-1.0, oct - 9.965784284662087)), up = 1.134 * std::sqrt (q);
            for (int j = 0; j < 3; ++j) { using V = VowelData; c[j] = tanOf (V::F[k][j] * std::pow (V::F[k + 1][j] / V::F[k][j], t) * std::exp2 (shift)); c[3 + j] = up * (V::G[k][j] * (1.0 - t) + V::G[k + 1][j] * t); } c[6] = 1.0 / q; break;
        }
        case fkDiode: { const double pre = 0.5 * std::exp2 (5.0 * var), k = kDiodeSing * 1.2 * res; c[0] = tanOf (f) / kDiodePlace; c[1] = k; c[2] = pre * (1.0 + 0.3 * k); c[3] = std::sqrt (1.0 + 0.25 * pre * pre) / pre; break; }
        case fkPhaser: { const double t = tanOf (f); c[0] = (t - 1.0) / (t + 1.0); c[1] = 0.93 * res; c[2] = 1.0 - 0.5 * c[1]; o.stages = 2 * (1 + (int) std::lround (5.0 * var)); break; }
        case fkSampler:
        {
            const double u = std::min (1.0, std::max (0.0, (oct - 4.321928094887363) / 9.965784284662087)); c[0] = u >= 0.9999 ? 1.0 : 500.0 / sr * std::pow (sr / 500.0, u);
            c[1] = res <= 0.0 ? 0.0 : std::exp2 (-15.0 + 14.5 * res); c[2] = var * var; break;
        }
        case fkRing: c[0] = std::min (0.45, std::exp2 (oct + var * ((key - 60.0) / 12.0 - 1.9342)) / sr); c[1] = res; break;      // Var 1: 1 kHz stands for the note itself
        default: break;
    }
}

struct State
{
    double z[2 * 2 * kMaxStages] {}, phase = 0.0, last[2] {}, hold[2] {}; int now = 0, then = 0, combAt = 0, combFilled = 0; float fade = 1.0f; uint32_t rng = 1; bool fresh = true;
    void reset (uint32_t seed) noexcept { *this = {}; rng = seed * 2654435761u | 1u; }
};

// One stretch of a tick: l and r (r may be l: mono) from place `first` of the tick. comb: memory of size mask + 1 pairs.
class Runner
{
public:
    static void run (int kind, State& s, const Coefs& a, const Coefs& b, float* comb, int mask, double sr, float* l, float* r, int first, int n) noexcept
    {
        Ramp c (a, b, first);
        D2 x[kRun]; for (int i = 0; i < n; ++i) x[i] = D2::of ((double) l[i], (double) r[i]);
        switch (kind)
        {
            case fkNotch:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { v = v - D2::all (q[2]) * band (z, q[0], q[2], v); return v - D2::all (q[2]) * band (z + 2, q[1], q[2], v); }); break;
            case fkBell:   svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { return D2::all (q[3]) * (v + D2::all (q[2]) * band (z, q[0], q[1], v)); }); break;
            case fkLow24:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; hot (z, q[0], q[1], q[3], v, lo); D2 out; hot (z + 2, q[0], q[2], q[3], lo, out); return out; }); break;
            case fkHigh24: svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; D2 bd = hot (z, q[0], q[1], q[3], v, lo); v = v - D2::all (q[1]) * bd - lo; bd = hot (z + 2, q[0], q[2], q[3], v, lo); return D2::all (q[5]) * (v - D2::all (q[2]) * bd - lo); }); break;
            case fkBand24: svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; v = D2::all (q[1]) * hot (z, q[0], q[1], q[3], v, lo); return D2::all (q[4]) * hot (z + 2, q[0], q[2], q[3], v, lo); }); break;
            case fkMorph:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 lo; const D2 bd = both (z, q[0], q[1], v, lo); return D2::all (q[2]) * lo + D2::all (q[3]) * (v - D2::all (q[1]) * bd - lo); }); break;
            case fkCombBright: case fkCombHollow: combs (s, c, comb, mask, x, n); break;
            case fkDiffusor: chain (s, c, b.stages, sr, x, first, n, false); break;
            case fkPhaser:   chain (s, c, b.stages, sr, x, first, n, true); break;
            case fkVowel:  svfs (s, c, x, n, [] (const double* q, D2 v, D2* z) { D2 out = D2::all (0.05) * v; for (int j = 0; j < 3; ++j) { const double k = q[6] / (1.0 + 0.5 * j); out = out + D2::all (k * q[3 + j]) * band (z + 2 * j, q[j], k, v); } return out; }); break;
            case fkDiode:  diode (s, c, x, n); break;
            case fkSampler: sampler (s, c, x, n); break;
            case fkRing:   ring (s, c, x, n); break;
            default: break;
        }
        s.fresh = false;
        if (r != l) for (int i = 0; i < n; ++i) { l[i] = (float) x[i].low(); r[i] = (float) x[i].high(); } else for (int i = 0; i < n; ++i) l[i] = (float) x[i].low();
    }

private:
    // The coefficients of one sample after the other, each from its place in the tick: added up they would depend on where a block ends
    struct Ramp
    {
        double c[kCoefs], a[kCoefs], d[kCoefs]; int at; bool still;
        Ramp (const Coefs& from, const Coefs& to, int first) noexcept : at (first), still (std::equal (std::begin (from.c), std::end (from.c), std::begin (to.c)))
        {
            for (int k = 0; k < kCoefs; ++k) { a[k] = from.c[k]; d[k] = (to.c[k] - from.c[k]) * (1.0 / (double) kRun); c[k] = a[k] + d[k] * (double) first; }
        }
        double operator[] (int k) const noexcept { return c[k]; }
        void next() noexcept { if (still) return; const double t = (double) ++at; for (int k = 0; k < kCoefs; ++k) c[k] = a[k] + d[k] * t; }
    };
    // state variable filter, trapezoidal: band and low-pass
    static D2 both (D2* z, double g, double k, D2 x, D2& low) noexcept
    {
        const double a1 = 1.0 / (1.0 + g * (g + k)); const D2 G = D2::all (g), v3 = x - z[1], v1 = D2::all (a1) * (z[0] + G * v3), v2 = z[1] + G * v1;
        z[0] = v1 + v1 - z[0]; z[1] = v2 + v2 - z[1]; low = v2; return v1;
    }
    static D2 band (D2* z, double g, double k, D2 x) noexcept { D2 low; return both (z, g, k, x, low); }
    static D2 hot (D2* z, double g, double k, double heat, D2 x, D2& low) noexcept       // the band state runs into a soft limit
    {
        D2 v1 = both (z, g, k, x, low); if (heat <= 0.0) return v1;
        const D2 h = D2::all (heat) * z[0]; z[0] = z[0] / (D2::all (1.0) + h * h * D2::all (0.1)); return v1;
    }
    template <typename Fn> static void svfs (State& s, Ramp& c, D2* x, int n, Fn f) noexcept
    {
        D2 z[6]; for (int k = 0; k < 6; ++k) z[k] = D2::load (s.z + 2 * k);
        for (int i = 0; i < n; ++i) { x[i] = f (c.c, x[i], z); c.next(); }
        for (int k = 0; k < 6; ++k) z[k].store (s.z + 2 * k);
    }
    static void combs (State& s, Ramp& c, float* b, int mask, D2* x, int n) noexcept
    {
        D2 lp = D2::load (s.z), dc = D2::load (s.z + 2); int w = s.combAt, filled = s.combFilled;
        for (int i = 0; i < n; ++i)
        {
            const double D = std::min (c[0], (double) mask - 4.0); const int k = (int) D; const D2 q = D2::all (D - (double) k);
            auto at = [&] (int j) { return j <= filled ? D2::fromFloats (b + 2 * ((w - j) & mask)) : D2::all (0.0); };                       // what was not written since the note began is silence: nothing to clear
            const D2 y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2), two = D2::all (2.0), three = D2::all (3.0);
            const D2 y = y1 + D2::all (0.5) * q * (y2 - y0 + q * (two * y0 - D2::all (5.0) * y1 + D2::all (4.0) * y2 - y3 + q * (three * (y1 - y2) + y3 - y0)));
            lp = lp + D2::all (c[1]) * (y - lp); dc = dc + D2::all (c[3]) * (lp - dc);
            const D2 o = x[i] + fastTanh (D2::all (c[2]) * (lp - dc)); o.toFloats (b + 2 * w); w = (w + 1) & mask; filled = std::min (filled + 1, mask); x[i] = D2::all (c[4]) * o; c.next();
        }
        lp.store (s.z); dc.store (s.z + 2); s.combAt = w; s.combFilled = filled;
    }
    // Diffusor (all-passes of the second order) and phaser (first order, with feedback): another number of stages fades in over 5 ms
    static void chain (State& s, Ramp& c, int want, double sr, D2* x, int first, int n, bool phaser) noexcept
    {
        if (s.fresh) { s.now = s.then = want; s.fade = 1.0f; }
        else if (first == 0 && s.fade >= 1.0f && want != s.then) { s.now = s.then; s.then = want; s.fade = 0.0f; for (int k = 4 * s.now; k < 4 * s.then; ++k) s.z[k] = 0.0; }
        const float inc = (float) (1.0 / (0.005 * sr)); D2 fb = D2::load (s.last);
        for (int i = 0; i < n; ++i)
        {
            const bool fades = s.fade < 1.0f; const int few = fades ? std::min (s.now, s.then) : s.then, many = fades ? std::max (s.now, s.then) : s.then;
            const D2 in = phaser ? x[i] + fastTanh (D2::all (c[1]) * fb) : x[i], a1 = D2::all (c[0]), a2 = D2::all (c[1]); D2 y = in, mid = in; double* z = s.z;
            for (int k = 0; k < many; ++k, z += 4)
            {
                const D2 z1 = D2::load (z);
                if (phaser) { const D2 o = a1 * y + z1; (y - a1 * o).store (z); y = o; }
                else { const D2 z2 = D2::load (z + 2), o = a2 * y + z1; (a1 * (y - o) + z2).store (z); (y - a2 * o).store (z + 2); y = o; }
                if (k + 1 == few) mid = y;
            }
            if (fades) { const D2 t = D2::all ((double) s.fade); const D2 from = s.now == few ? mid : y, to = s.then == few ? mid : y; y = from + t * (to - from); s.fade = std::min (1.0f, s.fade + inc); }
            if (phaser) { fb = y; x[i] = D2::all (0.5 * c[2]) * (in + y); } else x[i] = y;
            c.next();
        }
        fb.store (s.last);
    }
    // Four one-pole stages that load each other, as diodes in a row do; solved without a delay in the loop
    static void diode (State& s, Ramp& c, D2* x, int n) noexcept
    {
        D2 z[4]; for (int k = 0; k < 4; ++k) z[k] = D2::load (s.z + 2 * k); double g = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, q1 = 0, q2 = 0, q3 = 0, q4 = 0, loop = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i == 0 || ! c.still) { g = c[0]; q4 = 1.0 / (1.0 + g); b4 = g * q4; q3 = 1.0 / (1.0 + 2.0 * g - g * b4); b3 = g * q3; q2 = 1.0 / (1.0 + 2.0 * g - g * b3); b2 = g * q2; q1 = 1.0 / (1.0 + 2.0 * g - g * b2); b1 = g * q1; const double b = b1 * b2 * b3 * b4; loop = 1.0 / (1.0 + c[1] * b); }
            const D2 G = D2::all (g), a4 = z[3] * D2::all (q4), a3 = (z[2] + G * a4) * D2::all (q3), a2 = (z[1] + G * a3) * D2::all (q2), a1 = (z[0] + G * a2) * D2::all (q1);
            const D2 rest = a4 + D2::all (b4) * (a3 + D2::all (b3) * (a2 + D2::all (b2) * a1)), in = D2::all (c[2]) * x[i];
            const D2 u = fastTanh ((in - D2::all (c[1]) * rest) * D2::all (loop));                                                              // the saturation sits in the loop
            const D2 y1 = a1 + D2::all (b1) * u, y2 = a2 + D2::all (b2) * y1, y3 = a3 + D2::all (b3) * y2, y4 = a4 + D2::all (b4) * y3;
            z[0] = y1 + y1 - z[0]; z[1] = y2 + y2 - z[1]; z[2] = y3 + y3 - z[2]; z[3] = y4 + y4 - z[3]; x[i] = D2::all (c[3] * (1.0 + c[1]) / (1.0 + 0.3 * c[1])) * y4; c.next();
        }
        for (int k = 0; k < 4; ++k) z[k].store (s.z + 2 * k);
    }
    static void sampler (State& s, Ramp& c, D2* x, int n) noexcept
    {
        D2 last = D2::load (s.last), hold = D2::load (s.hold); if (s.fresh) s.phase = 1.0;
        for (int i = 0; i < n; ++i)
        {
            s.phase += c[0];
            if (s.phase >= 1.0)
            {
                s.phase = std::min (s.phase - 1.0, 0.999999); const D2 t = D2::all (std::min (1.0, s.phase / c[0])); hold = x[i] + t * (last - x[i]);      // the value where the clock ticks, between two samples
                if (c[2] > 0.0) { s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5; s.phase -= c[2] * (double) (s.rng >> 8) / 16777216.0; }
            }
            last = x[i]; x[i] = c[1] > 0.0 ? ((hold / D2::all (c[1])).abs() + D2::all (0.5)).whole().withSignOf (hold) * D2::all (c[1]) : hold; c.next();
        }
        last.store (s.last); hold.store (s.hold);
    }
    static void ring (State& s, Ramp& c, D2* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { x[i] = x[i] * D2::all (1.0 - c[1] + 1.41421356 * c[1] * std::sin (2.0 * kPi * s.phase)); s.phase += c[0]; s.phase -= std::floor (s.phase); c.next(); }
    }
};

// Answer of a kind to a small steady tone: for the picture, and for the tests to compare with. The sampler and the ring have none (they make new tones).
inline std::complex<double> answer (int kind, const Coefs& o, double hz, double sr) noexcept
{
    using C = std::complex<double>; const double* c = o.c; const double om = 2.0 * kPi * hz / sr, t = std::tan (0.5 * om); const C j (0.0, 1.0), one (1.0, 0.0), zi = std::polar (1.0, -om);
    auto den = [&] (double g, double k) { const double w = t / g; return C (1.0 - w * w, k * w); }; auto bnd = [&] (double g, double k) { return j * (t / g) / den (g, k); };
    switch (kind)
    {
        case fkNotch: return (one - c[2] * bnd (c[0], c[2])) * (one - c[2] * bnd (c[1], c[2]));
        case fkBell:  return c[3] * (one + c[2] * bnd (c[0], c[1]));
        case fkLow24: return one / (den (c[0], c[1]) * den (c[0], c[2]));
        case fkHigh24: { const double w = t / c[0]; return C (c[5] * w * w * w * w, 0.0) / (den (c[0], c[1]) * den (c[0], c[2])); }
        case fkBand24: return c[1] * c[4] * bnd (c[0], c[1]) * bnd (c[0], c[2]);
        case fkMorph: { const double w = t / c[0]; return C (c[2] - c[3] * w * w, 0.0) / den (c[0], c[1]); }
        case fkCombBright: case fkCombHollow: { const C lp = c[1] / (one - (1.0 - c[1]) * zi), hp = (1.0 - c[3]) * (one - zi) / (one - (1.0 - c[3]) * zi); return c[4] / (one - c[2] * std::polar (1.0, -om * c[0]) * lp * hp); }
        case fkDiffusor: { const C a = (c[1] + c[0] * zi + zi * zi) / (one + c[0] * zi + c[1] * zi * zi); return std::pow (a, o.stages); }
        case fkPhaser: { const C a = std::pow ((c[0] + zi) / (one + c[0] * zi), o.stages), in = one / (one - c[1] * zi * a); return 0.5 * c[2] * in * (one + a); }
        case fkVowel: { C y = 0.05; for (int i = 0; i < 3; ++i) { const double k = c[6] / (1.0 + 0.5 * i); y += k * c[3 + i] * bnd (c[i], k); } return y; }
        case fkDiode: { const C w = j * (t / c[0]), y4 = one / (one + w), y3 = one / (2.0 + w - y4), y2 = one / (2.0 + w - y3), y1 = one / (2.0 + w - y2), h = y1 * y2 * y3 * y4; return c[2] * c[3] * (1.0 + c[1]) / (1.0 + 0.3 * c[1]) * h / (one + c[1] * h); }
        default: return one;
    }
}
// Delay in seconds, for the picture of the diffusor
inline double lateness (const Coefs& o, double hz, double sr) noexcept { Coefs one = o; one.stages = 1; const double h = 0.001 * hz; return (double) o.stages * std::arg (answer (fkDiffusor, one, hz - h, sr) / answer (fkDiffusor, one, hz + h, sr)) / (4.0 * kPi * h); }
}
