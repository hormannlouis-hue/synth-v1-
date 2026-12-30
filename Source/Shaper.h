#pragma once
#include "Curves.h"
#include "DrawnCurve.h"
#include "HybridParams.h"
#include "Wavetable.h"

namespace wts::shaper
{
// Two shapers per oscillator (Hybrid 1, docs/Hybrid-Plan.md section 4.1). Kinds 1 to 9 bend the phase the table is read with, 10 to 13 shape the value that was read, 14 and 15 are
// one-pole filters that follow the note. Amount 0 is the original for every kind. All of it runs at twice the rate; the tables are read as dark as the steepest place of the phase
// curve asks for, and the shaping curves are averaged over each step (Curves.h).
inline constexpr int kRun = WavetableSet::kRun, kMaxTracks = 4;      // "mirror" reads twice: up to four reads with two of them
inline bool isParts (int k) noexcept { return k == wkOdd || k == wkEven; }      // the wave and itself half a turn on: their difference holds the odd partials, their sum the even ones
inline bool isPhase (int k) noexcept { return (k >= wkBendIn && k <= wkReorder) || isParts (k); }
inline bool isDrawn (int k) noexcept { return k == wkCurve1 || k == wkCurve2; }
inline bool isLive (int k) noexcept { return isDrawn (k) || k == wkLevels || isParts (k); }      // their level match is worked out while they sound
inline bool isForm (int k) noexcept { return (k >= wkSineFold && k <= wkHard) || k == wkLevels || isDrawn (k); }
inline bool isMatched (int k) noexcept { return isForm (k) || isParts (k); }      // kept as loud as the original
inline bool isDouble (int k) noexcept { return k == wkMirror || isParts (k); }      // reads twice
inline bool isTone (int k) noexcept { return k == wkDark || k == wkBright; }

inline double levelsOf (double a) noexcept { return std::exp2 (6.0 * (1.0 - a)); }      // "Pegelstufen": steps from 0 to 1, 64 down to one
inline double driveOf (int kind, double a) noexcept { return kind == wkTube || kind == wkHard ? 1.0 + 11.0 * a : 1.0 + 8.0 * a; }
inline constexpr double kTubeBias = 0.3;
inline double stairAt (double u) noexcept { return std::floor (u) + 0.5; }
inline double stair (double x, double x1) noexcept      // mean of the stairs over the step
{
    const double d = x - x1, k = std::floor (x), k1 = std::floor (x1); if (k == k1 || std::abs (d) < 1.0e-9) return k + 0.5; return (k * k - k1 * k1 + (2.0 * k + 1.0) * (x - k) - (2.0 * k1 + 1.0) * (x1 - k1)) * 0.5 / d;
}
// one value through a shaping kind: at rest (for the tables below)
inline double formAt (int kind, double u) noexcept { return kind == wkSineFold ? curve::sinTurn (u * (1.0 / 6.283185307179586)) : kind == wkTriFold ? curve::triangleAt (u) : kind == wkTube ? curve::tubeAt (u + kTubeBias) : curve::clip (u, 1.0); }

// How loud a shaping kind makes a wave and how much DC it adds (WavetableSet::measureForms): level match and mean at amounts 0, 1/16 .. 1. The level as log2 of a gain at C2, C3 .. C6,
// because the ear hears the new partials of a high note louder.
struct Trim { double gain = 1.0, mean = 0.0; };
inline Trim trimOf (const WavetableSet& set, int kind, double a, float pos, double hz) noexcept
{
    if (a <= 0.0 || set.numFrames < 2) return {};
    pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f; const float fp = pos * (float) (set.numFrames - 1); const int f = std::min ((int) fp, set.numFrames - 2); const double w = (double) (fp - (float) f);
    const double x = a * 16.0; const int i = std::min (15, (int) x); const double t = x - (double) i, o = std::min (4.0, std::max (0.0, std::log2 (hz * (1.0 / 65.406)))); const int p = std::min (3, (int) o); const double r = o - (double) p;
    auto at = [&] (int frame, int k) { const float* q = set.formTrim (frame, kind - wkSineFold) + k; constexpr int N = WavetableSet::kFormNotes + 1; return (double) q[N * i] + t * (double) (q[N * i + N] - q[N * i]); };
    auto mix = [&] (int k) { return at (f, k) + w * (at (f + 1, k) - at (f, k)); };
    const double lo = mix (p); return { std::exp2 (lo + r * (mix (p + 1) - lo)), mix (WavetableSet::kFormNotes) };
}
// The same for a pulse of width w (two levels, `height` apart)
inline Trim pulseTrim (int kind, double a, double w, double height) noexcept
{
    if (a <= 0.0) return {};
    const double g = driveOf (kind, a), hi = formAt (kind, g * height * w), lo = formAt (kind, g * height * (w - 1.0)); return { std::min (4.0, height / std::max (1.0e-3, std::abs (hi - lo))), hi * (1.0 - w) + lo * w };
}

inline constexpr int kTrimPoints = 128;
// The same for a curve drawn by hand, for the steps and for the odd or even partials: 128 points of the wave as it is read at this pitch go through it, and both are weighed as the ear does (4 dB more above 1.7 kHz, less below 38 Hz).
// wave (i): the points; c: the curve of a drawn kind
template <typename Wave> inline Trim liveTrim (int kind, const DrawnCurve* c, double a, double hz, Wave&& wave) noexcept
{
    if (a <= 0.0) return {}; constexpr int P = kTrimPoints; double x[P], y[P], mx = 0.0, mean = 0.0; const double n = levelsOf (a);
    for (int i = 0; i < P; ++i) { x[i] = wave (i); mx += x[i] / P; }
    if (isParts (kind)) { const double part = kind == wkOdd ? -0.5 * a : 0.5 * a; for (int i = 0; i < P; ++i) y[i] = (1.0 - 0.5 * a) * x[i] + part * x[(i + P / 2) % P]; }
    else for (int i = 0; i < P; ++i) y[i] = c != nullptr ? c->shape (x[i]) : stairAt (n * x[i]) / n;
    for (double v : y) mean += v / P;
    const double k = -std::expm1 (-6.283185307179586 * 1682.0 / (P * hz)), h = -std::expm1 (-6.283185307179586 * 38.1 / (P * hz)); double st[2][3] {}, power[2] { 1.0e-9, 1.0e-9 };
    for (int i = 0; i < P; ++i) { y[i] -= mean; if (c != nullptr) y[i] = (1.0 - a) * x[i] + a * y[i]; x[i] -= mx; if (c != nullptr) y[i] -= (1.0 - a) * mx; }
    for (int i = -P; i < P; ++i) for (int s = 0; s < 2; ++s)
    {
        const double u = (s == 0 ? x : y)[(i + P) % P]; double* q = st[s]; q[0] += k * (u - q[0]); double v = 1.585 * u - 0.585 * q[0]; q[1] += h * (v - q[1]); v -= q[1]; q[2] += h * (v - q[2]); v -= q[2]; if (i >= 0) power[s] += v * v;
    }
    return { std::min (4.0, std::sqrt (power[0] / power[1])), mean };
}
inline Trim liveTrim (int kind, const DrawnCurve* c, const WavetableSet& set, double a, float pos, double hz) noexcept
{
    if (set.numFrames < 2) return {}; pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f; const float fp = pos * (float) (set.numFrames - 1); const int f = std::min ((int) fp, set.numFrames - 2); const float w = fp - (float) f;
    int level = 0; while (level < WavetableSet::kNumLevels - 1 && (double) set.maxHarmonics[(size_t) level] > 20000.0 / hz) ++level; const float *p = set.table (f, level), *q = set.table (f + 1, level); constexpr int D = WavetableSet::kFrameSize / kTrimPoints;
    return liveTrim (kind, c, a, hz, [&] (int i) { return (double) (p[i * D] + w * (q[i * D] - p[i * D])); });
}

// A short pulse of a high note would be narrower than a sample: the amount ends where the curve is a quarter of a cycle per sample steep
// The bends have a corner at both ends of the curve. A steady note stays clear of trouble with it, one that is modulated may run many times as fast for a moment (top): from there on the corner is made flatter.
inline double amountWithin (int kind, double a, double inc, double top = 1.0) noexcept      // inc: cycles per sample
{
    inc *= top; if (top > 1.0 && (kind == wkBendIn || kind == wkBendOut)) { const double q = 0.085 / std::max (1.0e-9, inc); return std::min (a, 0.5 * q * q * q); }
    if (kind != wkPulse && kind != wkSkew && kind != wkSync) return a;
    const double s = std::max (1.0, 0.25 / std::max (1.0e-9, inc)); return std::min (a, kind == wkPulse ? (1.0 - 1.0 / s) / 0.95 : (kind == wkSkew ? (0.5 - 0.5 / s) / 0.48 : (s - 1.0) / 7.0));
}

// Above C5 a strong FM (order Hybrid 5b) drives the corners of a shaper so fast that false tones would come within 50 dB of the note: the amount ends earlier there, the later the slower the phase runs at its
// fastest (inc * top, cycles per sample). Measured at D5, A5, E6 and C7 with the saw for every kind. turns: through zero, the phase runs backwards too and meets every corner three times. deep: 0 .. 1, how much
// FM; it fades in with that and from C4 to C5. "Umklappen", "Phasentreppe" and "Pegelstufen" are rough on purpose and stay. "Nur gerade" would leave nothing where only the first partial is read.
inline double underFm (int kind, double a, double inc, double top, bool turns, double deep) noexcept
{
    const double x = inc * top; if (a <= 0.0 || top <= 1.0 || inc <= 0.00545) return a; double from = 1.0, power = 1.0, most = 1.0;      // the amount ends at most * (from / x) ^ power
    switch (kind)
    {
        case wkPulse:   if (turns) { most = 0.21; from = 0.0415; power = 8.0; } else { most = 0.24; from = 0.0467; } break;
        case wkSkew:    if (! turns) return a; most = 0.25; from = 1.0; power = 0.0; break;
        case wkMirror:  if (x < 0.17) { most = 0.23; from = 0.05; power = 0.45; } else { most = 0.08; from = 0.2475; power = 2.3; } break;
        case wkSync:    if (! turns) return a; from = 0.05; power = 6.0; break;
        case wkReorder: from = 0.25; power = 2.5; break;
        case wkSineFold: from = 0.25; power = 2.6; break;
        case wkTriFold: from = 0.1; power = 0.8; break;
        case wkTube:    from = 0.3; power = 2.6; break;
        case wkHard:    from = 0.21; power = 3.1; break;
        case wkEven:    from = 0.12; power = 0.7; break;
        case wkCurve1: case wkCurve2: from = 0.22; power = 2.6; break;
        default: return a;
    }
    const double end = most * std::pow (from / x, power); if (end >= 1.0) return a; const double share = std::min (1.0, deep * (1.0 / 0.3)) * std::min (1.0, std::log2 (inc * (1.0 / 0.00545))); return std::min (a, std::pow (end, share));
}

// Windowed sync: the window closes first (amount 0 to 1/24), only then the wave runs faster and catches up with 1 + 7a at 1/12. Both at once would let the jump of a hard sync through, loudest at the smallest amounts.
inline double syncFactor (double a) noexcept { return a >= 1.0 / 12.0 ? 1.0 + 7.0 * a : 1.0 + 14.0 * std::max (0.0, a - 1.0 / 24.0); }

// Steepest place of a phase curve
inline double slopeOf (int kind, double a) noexcept
{
    switch (kind)
    {
        case wkBendIn: case wkBendOut: { const double k = std::max (1.0e-3, 5.0 * a); return k / (1.0 - std::exp (-k)); }
        case wkPulse:   return 1.0 / (1.0 - 0.95 * a);
        case wkSkew:    return 0.5 / (0.5 - 0.48 * a);
        case wkSync:    return syncFactor (a);
        case wkReorder: return 1.0 + 2.0106193 * a;
        default:        return 1.0;
    }
}

// What a kind needs to know at one amount
struct Coefs { double c0, c1, c2, c3; };      // without start values: a run holds 64 of them and is made for every stretch, shapers or not
inline Coefs coefsOf (int kind, double a, double inc, double gain, double mean) noexcept      // inc: cycles per step at the doubled rate (only for the kinds that follow the note)
{
    switch (kind)
    {
        case wkBendIn:  { const double k = std::max (1.0e-3, 5.0 * a); return { k, 0.5 / curve::expm1Of (k), 0 }; }
        case wkBendOut: { const double k = -std::max (1.0e-3, 5.0 * a); return { k, 0.5 / curve::expm1Of (k), 0 }; }
        case wkPulse:   return { 1.0 / (1.0 - 0.95 * a), 0, 0 };
        case wkSkew:    { const double m = 0.5 - 0.48 * a; return { m, 0.5 / m, 0.5 / (1.0 - m) }; }
        case wkMirror:  return { a, 0, 0 };
        case wkOdd:     return { (1.0 - 0.5 * a) * gain, -0.5 * a * gain, 0 };
        case wkEven:    return { (1.0 - 0.5 * a) * gain, 0.5 * a * gain, 0 };
        case wkLevels:  { const double mix = std::min (1.0, 10.0 * a), n = levelsOf (a); return { n, mix * gain / n, 1.0 - mix, mean * n }; }
        case wkCurve1: case wkCurve2: return { 1.0, a * gain, (1.0 - a) * gain, mean };
        case wkFlip:    return { 1.0 - a, 0, 0 };
        case wkSteps:   { const double n = std::exp2 (8.0 - 6.5 * a); return { n, std::min (1.0, 10.0 * a) / n, 0 }; }
        case wkSync:    return { syncFactor (a), 0.5 * std::min (1.0, 24.0 * a), 0 };
        case wkReorder: return { 0.16 * a, 0.08 * a, 0 };
        case wkSineFold: case wkTriFold: case wkTube: case wkHard: { const double mix = std::min (1.0, 10.0 * a); return { driveOf (kind, a), mix * gain, 1.0 - mix, mean }; }
        case wkDark:    { const double mix = std::min (1.0, 10.0 * a); return { -curve::expm1Of (-std::min (5.0, 6.283185307179586 * inc * std::exp2 (6.0 * (1.0 - a)))), mix, 0 }; }
        case wkBright:  return { -curve::expm1Of (-std::min (5.0, 6.283185307179586 * inc * 4.0)), 2.0 * a, 0 };
        default:        return {};
    }
}

// One phase through one kind; p within [0, 1). g: factor of what will be read there.
template <int K> inline double bent (double p, const Coefs& c, double& g) noexcept
{
    if constexpr (K == wkBendIn || K == wkBendOut)
    {
        const bool second = p >= 0.5; const double x = second ? 2.0 - 2.0 * p : 2.0 * p, e = c.c1 * curve::expm1Of (c.c0 * x); const double q = second ? 1.0 - e : e; return q >= 1.0 ? 0.0 : q;
    }
    else if constexpr (K == wkPulse) { const double q = p * c.c0; return q >= 1.0 ? 0.0 : q; }
    else if constexpr (K == wkSkew) { const double q = p < c.c0 ? p * c.c1 : 0.5 + (p - c.c0) * c.c2; return q >= 1.0 ? 0.0 : q; }
    else if constexpr (K == wkFlip) { const double s = 64.0 * std::min (p - c.c0, 1.0 - p); g *= 1.0 - 2.0 * std::max (0.0, std::min (1.0, s)); return p; }
    else if constexpr (K == wkSteps) { const double x = p * c.c0; return p - (x - (double) (int) x) * c.c1; }
    else if constexpr (K == wkSync) { g *= 1.0 - c.c1 * (1.0 - curve::cosTurn (0.5 * p * p * p)); const double q = p * c.c0; return q - (double) (int) q; }
    else if constexpr (K == wkReorder) { const double q = p + c.c0 * curve::sinTurn (p) + c.c1 * curve::sinTurn (2.0 * p), r = q < 0.0 ? q + 1.0 : q; return r >= 1.0 ? r - 1.0 : r; }
    else return p;
}
// Two half steps (one sample) at a time, for the kinds with a curve in them
template <int K> inline constexpr bool kPaired = K == wkBendIn || K == wkBendOut || K == wkReorder || K == wkSync;
template <int K> inline D2 bentPair (D2 p, D2 c0, D2 c1, D2& g) noexcept
{
    const D2 one = D2::all (1.0), half = D2::all (0.5);
    if constexpr (K == wkSync) { g = g * (one - c1 * (one - curve::sinTurn (half * p * p * p + D2::all (0.25)))); const D2 q = p * c0; return q - q.whole(); }
    else if constexpr (K == wkReorder) { const D2 q = p + c0 * curve::sinTurn (p) + c1 * curve::sinTurn (p + p) + one; return q - q.whole(); }
    else { const D2 e = c1 * curve::expm1Of (c0 * (one - (one - p - p).abs())), q = half + (half - e).withSignOf (p - half); return q - q.whole(); }
}
inline double there (double p) noexcept { const double q = p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p; return q >= 1.0 ? 0.0 : q; }      // there and back
inline double halfOn (double p) noexcept { return p < 0.5 ? p + 0.5 : p - 0.5; }
template <typename F> inline void withPhase (int kind, F&& f) noexcept
{
    switch (kind)
    {
        case wkBendIn:  f (std::integral_constant<int, wkBendIn>()); break;    case wkBendOut: f (std::integral_constant<int, wkBendOut>()); break;
        case wkPulse:   f (std::integral_constant<int, wkPulse>()); break;     case wkSkew:    f (std::integral_constant<int, wkSkew>()); break;
        case wkFlip:    f (std::integral_constant<int, wkFlip>()); break;      case wkSteps:   f (std::integral_constant<int, wkSteps>()); break;
        case wkSync:    f (std::integral_constant<int, wkSync>()); break;      case wkReorder: f (std::integral_constant<int, wkReorder>()); break;
        default: break;
    }
}
template <typename F> inline void withForm (int kind, F&& f) noexcept
{
    switch (kind)
    {
        case wkSineFold: f ([] (double x, double x1) { return curve::sine (x, x1); }, 0.0); break;
        case wkTriFold:  f ([] (double x, double x1) { return curve::triangle (x, x1); }, 0.0); break;
        case wkTube:     f ([] (double x, double x1) { return curve::tube (x, x1); }, kTubeBias); break;
        case wkHard:     f ([] (double x, double x1) { return curve::hard (x, x1); }, 0.0); break;
        case wkLevels:   f ([] (double x, double x1) { return stair (x, x1); }, 0.0); break;
        default: break;
    }
}

struct Pair { int kind[2] { 0, 0 }; bool any() const noexcept { return (kind[0] | kind[1]) != 0; } bool phases() const noexcept { return isPhase (kind[0]) || isPhase (kind[1]); } };
inline int tracksOf (const Pair& k) noexcept { return (isDouble (k.kind[0]) ? 2 : 1) * (isDouble (k.kind[1]) ? 2 : 1); }
inline void slopesOf (const Pair& k, const double* a, double* slope) noexcept      // steepest place of every read
{
    int n = 1; slope[0] = 1.0;
    for (int s = 0; s < 2; ++s)
    {
        if (isDouble (k.kind[s])) { for (int t = 0; t < n; ++t) slope[n + t] = (k.kind[s] == wkMirror ? 2.0 : 1.0) * slope[t]; n *= 2; }
        else { const double x = slopeOf (k.kind[s], a[s]); for (int t = 0; t < n; ++t) slope[t] *= x; }
    }
}

// Both shapers of one oscillator over a control tick: kinds, amounts and level match, all of them straight lines over its 16 samples
struct Line { double a = 0, aS = 0, gain = 1.0, gainS = 0, mean = 0, meanS = 0; };
struct Set { Pair k; bool on = false; Line line[2]; bool fund = false; double fundG = 0, fundGS = 0; const DrawnMove* drawn[2] {}; };      // fund: take the fundamental out, by how much

// Coefficients of a run of half steps, the same for all oscillators of a unison
struct Run
{
    Pair k; int n = 0; const DrawnMove* drawn[2] {}; double at = 0; Coefs c[2][kRun];      // at: place in the tick, for a curve that is being redrawn
    void prepare (const Set& set, const double* inc, int first, int samples, double top = 1.0) noexcept      // inc: cycles per sample; first: place in the tick; top: how much faster than that a modulated phase runs at most
    {
        k = set.k; n = 2 * samples; drawn[0] = set.drawn[0]; drawn[1] = set.drawn[1]; at = (double) first;
        for (int s = 0; s < 2; ++s)
        {
            const int kind = k.kind[s]; if (kind == 0) continue; const Line& l = set.line[s]; const bool still = l.aS == 0.0 && l.gainS == 0.0 && l.meanS == 0.0 && ! isTone (kind);
            for (int i = 0; i < samples; ++i) { const double t = (double) (first + i); c[s][2 * i] = c[s][2 * i + 1] = still && i > 0 ? c[s][0] : coefsOf (kind, l.a + l.aS * t, top == 1.0 ? 0.5 * inc[i] : std::min (0.24, 0.5 * top * inc[i]), l.gain + l.gainS * t, l.mean + l.meanS * t); }
        }
    }
};
// The fundamental of one oscillator, found from its own phase (o_fund): the wave times cosine and sine, averaged over the last four quarters of a turn, so that every other partial
// averages out exactly. Every quarter a new pair of numbers, reached in a straight line over the next quarter. High notes average for 2 ms on top.
struct Fund
{
    double sumC[4] {}, sumS[4] {}, c = 0, s = 0, toC = 0, toS = 0, dC = 0, dS = 0, lastC = 0, lastS = 0; int at = -1, left = 0, seen = 0;
    void seed (double a, double b) noexcept { c = toC = a; s = toS = b; dC = dS = 0.0; left = 0; }
    // p: phase (0..1) of the note, h: its step, x: the wave there, sr: steps per second. Returns the fundamental at this place.
    double step (double p, double h, double x, double sr) noexcept
    {
        const double co = curve::cosTurn (p), si = curve::sinTurn (p), yc = x * co, ys = x * si; const int q = std::min (3, (int) (4.0 * p));
        if (at < 0) at = q;
        else if (q == at) { sumC[q] += 0.5 * h * (yc + lastC); sumS[q] += 0.5 * h * (ys + lastS); }
        else
        {
            const double f = std::min (1.0, std::max (0.0, (p - 0.25 * (double) q) / h)), mc = yc + (lastC - yc) * f, ms = ys + (lastS - ys) * f;      // the part of this step behind the border, the values at the border
            sumC[at] += 0.5 * h * (1.0 - f) * (lastC + mc); sumS[at] += 0.5 * h * (1.0 - f) * (lastS + ms);
            if (++seen > 4)      // the first quarter was not a whole one
            {
                seen = 5; const double k = std::min (1.0, 0.25 / (h * sr * 0.002)); auto calm = [] (double v) { return std::abs (v) < 1.0e-15 ? 0.0 : v; };
                toC = calm (toC + k * (2.0 * (sumC[0] + sumC[1] + sumC[2] + sumC[3]) - toC)); toS = calm (toS + k * (2.0 * (sumS[0] + sumS[1] + sumS[2] + sumS[3]) - toS));
                left = std::max (1, (int) (0.25 / h)); dC = (toC - c) / (double) left; dS = (toS - s) / (double) left;
            }
            sumC[q] = 0.5 * h * f * (mc + yc); sumS[q] = 0.5 * h * f * (ms + ys); at = q;
        }
        lastC = yc; lastS = ys;
        if (left > 0) { c += dC; s += dS; if (--left == 0) { c = toC; s = toS; } }
        return c * co + s * si;
    }
};
struct Memory { double u[2] { 0, 0 }, lp[2] { 0, 0 }; Fund fund; };      // of one oscillator: last argument of a curve, state of a filter

// q[0][..]: phases; writes the phases and the factors of all reads
inline int bendRun (const Run& r, double (*q)[kRun], double (*g)[kRun]) noexcept
{
    int tracks = 1; const int n = r.n; for (int j = 0; j < n; ++j) g[0][j] = 1.0;
    for (int s = 0; s < 2; ++s)
    {
        const int kind = r.k.kind[s]; const Coefs* c = r.c[s];
        if (kind == wkMirror)
        {
            for (int t = 0; t < tracks; ++t) for (int j = 0; j < n; ++j) { q[tracks + t][j] = there (q[t][j]); g[tracks + t][j] = g[t][j] * c[j].c0; g[t][j] *= 1.0 - c[j].c0; }
            tracks *= 2;
        }
        else if (isParts (kind))
        {
            for (int t = 0; t < tracks; ++t) for (int j = 0; j < n; ++j) { q[tracks + t][j] = halfOn (q[t][j]); g[tracks + t][j] = g[t][j] * c[j].c1; g[t][j] *= c[j].c0; }
            tracks *= 2;
        }
        else withPhase (kind, [&] (auto K)
        {
            constexpr int k = decltype (K)::value;
            for (int t = 0; t < tracks; ++t)
            {
                double *p = q[t], *w = g[t];
                if constexpr (kPaired<k>) for (int j = 0; j < n; j += 2) { D2 f = D2::load (w + j); bentPair<k> (D2::load (p + j), D2::of (c[j].c0, c[j + 1].c0), D2::of (c[j].c1, c[j + 1].c1), f).store (p + j); if constexpr (k == wkSync) f.store (w + j); }
                else for (int j = 0; j < n; ++j) p[j] = bent<k> (p[j], c[j], w[j]);
            }
        });
    }
    return tracks;
}
inline void formRun (const Run& r, Memory& m, float* x) noexcept
{
    const int n = r.n;
    for (int s = 0; s < 2; ++s)
        if (isDrawn (r.k.kind[s]))
        {
            if (r.drawn[s] == nullptr) continue; const Coefs* c = r.c[s]; double was = m.u[s];
            for (int j = 0; j < n; ++j) { const double u = (double) x[j], y = r.drawn[s]->mean (u, was, (r.at + 0.5 * (double) (j + 1)) / 16.0); was = u; x[j] = (float) (c[j].c2 * u + c[j].c1 * (y - c[j].c3)); }
            m.u[s] = was;
        }
        else withForm (r.k.kind[s], [&] (auto f, double bias)
        {
            // whole runs of doubles side by side, so that the compiler makes vector code of the curve
            const Coefs* c = r.c[s]; double u[kRun + 1], y[kRun], dry[kRun]; u[0] = m.u[s]; for (int j = 0; j < n; ++j) { dry[j] = (double) x[j]; u[j + 1] = c[j].c0 * dry[j] + bias; }
            if (r.k.kind[s] == wkSineFold && (n & 1) == 0) for (int j = 0; j < n; j += 2) curve::sine (D2::load (u + j + 1), D2::load (u + j)).store (y + j);
            else for (int j = 0; j < n; ++j) y[j] = f (u[j + 1], u[j]);
            for (int j = 0; j < n; ++j) x[j] = (float) (c[j].c2 * dry[j] + c[j].c1 * (y[j] - c[j].c3));
            m.u[s] = u[n];
        });
    for (int s = 0; s < 2; ++s)
    {
        const int kind = r.k.kind[s]; const Coefs* c = r.c[s]; if (! isTone (kind)) continue; double lp = m.lp[s];
        if (kind == wkDark) for (int j = 0; j < n; ++j) { lp += c[j].c0 * ((double) x[j] - lp); x[j] = (float) ((double) x[j] + c[j].c1 * (lp - (double) x[j])); }
        else for (int j = 0; j < n; ++j) { lp += c[j].c0 * ((double) x[j] - lp); x[j] = (float) ((double) x[j] + c[j].c1 * ((double) x[j] - lp)); }
        m.lp[s] = std::abs (lp) < 1.0e-15 ? 0.0 : lp;
    }
}
// One half step at a time, for the synced oscillators. read (phase, track): the table
template <typename Read> inline float bendOne (const Run& r, int j, double p, Read&& read) noexcept
{
    double q[kMaxTracks] { p }, g[kMaxTracks] { 1.0 }; int tracks = 1;
    for (int s = 0; s < 2; ++s)
    {
        const int kind = r.k.kind[s]; const Coefs& c = r.c[s][j];
        if (kind == wkMirror) { for (int t = 0; t < tracks; ++t) { q[tracks + t] = there (q[t]); g[tracks + t] = g[t] * c.c0; g[t] *= 1.0 - c.c0; } tracks *= 2; }
        else if (isParts (kind)) { for (int t = 0; t < tracks; ++t) { q[tracks + t] = halfOn (q[t]); g[tracks + t] = g[t] * c.c1; g[t] *= c.c0; } tracks *= 2; }
        else withPhase (kind, [&] (auto K) { for (int t = 0; t < tracks; ++t) q[t] = bent<decltype (K)::value> (q[t], c, g[t]); });
    }
    double y = 0.0; for (int t = 0; t < tracks; ++t) y += g[t] * (double) read (q[t], t); return (float) y;
}
inline float formOne (const Run& r, int j, Memory& m, float x) noexcept
{
    Run one; one.k = r.k; one.n = 1; one.drawn[0] = r.drawn[0]; one.drawn[1] = r.drawn[1]; one.at = r.at + 0.5 * (double) j; one.c[0][0] = r.c[0][j]; one.c[1][0] = r.c[1][j]; formRun (one, m, &x); return x;
}
}
