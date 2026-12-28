#pragma once
// Oscillators that modulate each other (docs/Hybrid-Plan.md, section 13). The phase of the note runs on as if nothing were there; what the modulation adds to it is kept beside it (dev), so sync,
// the shapers and everything else that hangs on the note keep their footing. Everything runs at the doubled rate; the tables are read at the mip level of the highest momentary frequency.
#include "CoreParams3.h"
#include "ExtFilter.h"
#include "FilterFm.h"
#include "Wavetable.h"

namespace wts::ofm
{
inline constexpr int kHalf = 32, kCopies = 7, kPoints = 128;
inline constexpr double kHub = 8.0, kOctaves = 4.0, kPeak = 1.4142135623730951;      // depth 1: +-8 times the note, +-4 octaves; a table (rms 0.5) is made as strong as the sine
inline constexpr double kSquare = 0.70710678118654752;                              // a square as strong as the sine
inline constexpr double kDarkest = 1.0 / 64.0;                                       // a table that modulates keeps 32 partials at most: its mean over a cycle is found with kPoints reads

// sin (2 pi x) for x in 0..1, to 1e-9 and the same on every machine
inline double sineOf (double x) noexcept
{
    const double s = 0.5 - x, a = s < 0.0 ? -s : s, b = a - 0.25, w = 6.283185307179586 * (0.25 - (b < 0.0 ? -b : b)), q = w * w;
    const double y = w * (1.0 + q * (-1.0 / 6 + q * (1.0 / 120 + q * (-1.0 / 5040 + q * (1.0 / 362880 + q * (-1.0 / 39916800 + q / 6227020800.0)))))); return s < 0.0 ? -y : y;
}
// The momentary frequency against the note, before it is put back in tune. m: the modulator, +-1 for a sine
inline double lawOf (int kind, double depth, double m) noexcept
{
    if (kind == okExp) return ffm::exp2Of (kOctaves * depth * m);
    const double f = 1.0 + kHub * depth * m; return kind == okClamped && f < 0.0 ? 0.0 : f;
}
// The clamped law over one step from a to b, in a straight line between them: the corner falls between two values, and taken at the values alone it leaves false tones (-58 dB at C6)
inline double clampedOver (double depth, double a, double b) noexcept
{
    const double p = 1.0 + kHub * depth * a, q = 1.0 + kHub * depth * b; if (p >= 0.0 && q >= 0.0) return 0.5 * (p + q); if (p <= 0.0 && q <= 0.0) return 0.0;
    const double up = p > q ? p : q; return 0.5 * up * up / (p > q ? p - q : q - p);
}
// How far the mean frequency lies above the note, and the highest one
struct Cycle { double mean = 1.0, top = 1.0; };
inline Cycle cycleOfSine (int kind, double depth) noexcept
{
    if (kind == okExp) { const double x = 0.5 * kOctaves * depth * 0.6931471805599453, q = x * x; double t = 1.0, sum = 1.0; for (int k = 1; k < 16; ++k) { t *= q / (double) (k * k); sum += t; } return { sum, std::exp2 (kOctaves * depth) }; }
    const double h = kHub * depth; if (kind == okThrough || h <= 1.0) return { 1.0, 1.0 + h };
    const double a = std::asin (1.0 / h); return { (3.141592653589793 + 2.0 * a + 2.0 * h * std::cos (a)) / 6.283185307179586, 1.0 + h };
}
template <typename Fn> inline Cycle cycleOf (int kind, double depth, Fn wave, double stride = 0.0) noexcept      // wave: a modulator by its phase. stride: how far it goes in one half sample, for the clamped law, which follows chords of that length
{
    double sum = 0.0, top = 0.0;
    if (kind == okClamped && stride > 0.0) { for (int k = 0; k < kPoints; ++k) { const double p = (double) k / (double) kPoints, a = wave (p), b = wave (WavetableSet::wrapUp (p + stride)); sum += clampedOver (depth, a, b); top = std::max (top, 1.0 + kHub * depth * a); } return { sum / (double) kPoints, std::max (1.0, top) }; }
    if (kind == okClamped) { double a = wave (0.0); const double first = a; for (int k = 1; k <= kPoints; ++k) { const double b = k < kPoints ? wave ((double) k / (double) kPoints) : first; sum += clampedOver (depth, a, b); top = std::max (top, 1.0 + kHub * depth * b); a = b; } return { sum / (double) kPoints, std::max (1.0, top) }; }
    for (int k = 0; k < kPoints; ++k) { const double f = lawOf (kind, depth, wave (((double) k + 0.5) / (double) kPoints)); sum += f; top = std::max (top, std::abs (f)); }
    return { kind == okThrough ? 1.0 : sum / (double) kPoints, top };      // a table has no offset: what the sum shows is rounding
}

// The sub between sine and square: both sides of the edge taken by themselves
inline Cycle cycleOfSub (int kind, double depth, double square) noexcept
{
    double sum = 0.0, top = 0.0; for (int k = 0; k < kPoints; ++k) { const double p = ((double) k + 0.5) / (double) kPoints, f = lawOf (kind, depth, (1.0 - square) * sineOf (p) + kSquare * square * (p < 0.5 ? 1.0 : -1.0)); sum += f; top = std::max (top, std::abs (f)); }
    return { kind == okThrough ? 1.0 : sum / (double) kPoints, top };
}

// Noise has no cycle: the mean of a normal distribution (rms 0.5, as strong as the sine)
inline constexpr double kLoudest = 1.5;      // where the noise ends
inline Cycle cycleOfNoise (int kind, double depth) noexcept
{
    const double top = std::abs (lawOf (kind, depth, kLoudest)); if (kind == okThrough || depth <= 0.0) return { 1.0, top };
    if (kind == okExp) { const double s = kOctaves * depth * 0.6931471805599453 * kSquare; return { std::exp (0.5 * s * s), top }; }
    const double s = kHub * depth * kSquare, z = 1.0 / s; return { 0.5 * std::erfc (-z * 0.70710678118654752) + s * 0.3989422804014327 * std::exp (-0.5 * z * z), top };
}

// What holds for a voice and a tick. Everything runs in straight lines from its start; places count in samples
struct Set
{
    bool on = false, measured = false; int kind = 0, source = 0; double d = 0, dS = 0, back = 1, backS = 0, ratio = 1, ratioS = 0, top = 1, ends[2] { 1, 1 }, sub = 0; WavetableSet::Mip mip { 0, 1.0f };      // back: 1 / mean, or the level of the amplitude modulation. top: the highest speed against the note, ends: at both ends of the tick
};
struct Osc
{
    double dev[kCopies] {}, own[kCopies] {}, was[kCopies] {}, round = 0, sum = 0, found = 0, last = 0, before = 0; int count = 0, rounds = 0; double low[2] {}; uint32_t rng = 1; bool heard = false;      // last: what the clamped law heard before. was: the factor of the step before, for a sync that falls into a step
    void reset (uint32_t seed, int o) noexcept { *this = {}; rng = (seed + 0x51ED27u * (uint32_t) (o + 1)) * 2654435761u | 1u; }
    void forget() noexcept { round = sum = found = 0.0; count = rounds = 0; heard = false; }      // the mean belongs to one source and kind
    // The mean over the cycles of a modulator that is modulated itself. Its table does not tell it, so it is measured: round after round, the first one runs without
    // A turn ends inside a step: what belongs to it and what to the next one is told apart along a straight line, or the mean would jitter with the place of the step
    void hear (double x, double step) noexcept
    {
        const double lean = count > 0 || rounds > 0 ? x - before : 0.0; before = x; ++count; round += step; if (round < 1.0) { sum += x * step; return; }
        const double over = std::min (step, round - 1.0), part = step > 0.0 ? over / step : 0.0, rest = step - over; sum += rest * (x - 0.5 * lean * part);
        round -= std::floor (round); rounds = std::min (rounds + 1, 16); found += (sum - found) / (double) rounds; sum = over * (x + 0.5 * lean * (1.0 - part)); count = 1;
    }
};
// Oscillator 1 through filter 1 and back, as an offset of its phase. A filter of its own beside the one that is heard, because this one has to run half sample by half sample together with the
// oscillator: the half-band filters of a detour would sit in the loop.
struct Loop
{
    struct Corner { double g = 0.1, k = 1.0, less = 1.0, soft = 1.0; ext::Coefs ext; };      // less: part of what resonance adds is taken back, or a depth that hums at one setting would shred the tone at the next. soft: two low-passes behind a filter that lets the top through (1 = none): what is steep there would turn the loop upon itself
    ext::State state; Corner was, now; double s1 = 0, s2 = 0, y1 = 0, y2 = 0, low1 = 0, low2 = 0; bool fresh = true;
    void reset() noexcept { *this = {}; }
    double back (double place) const noexcept { const double less = was.less + (now.less - was.less) * place / (double) ext::kRun; return ext::fastTanh (0.5 * less * (y1 + y2)); }      // the mean of two: a loop with a delay of one step would otherwise find a tone at half the rate
    // One half sample; place: of the tick, 0 to 15.5
    void hear (int kind, int mode, float* comb, int mask, double sr2, double x, double place) noexcept
    {
        double y;
        if (kind == 0)
        {
            const double t = place / (double) ext::kRun, g = was.g + (now.g - was.g) * t, k = was.k + (now.k - was.k) * t, a1 = 1.0 / (1.0 + g * (g + k)), v3 = x - s2, v1 = a1 * (s1 + g * v3), v2 = s2 + g * v1;
            s1 = Svf::stateSat (k * (2.0 * v1 - s1)) / k; s2 = 2.0 * v2 - s2; y = mode == 1 ? x - k * v1 - v2 : mode == 2 ? k * v1 : v2; if (! (std::abs (s1) < 1.0e6 && std::abs (s2) < 1.0e6)) s1 = s2 = y = 0.0;
        }
        else { float io = (float) x; ext::Runner::run (kind, state, was.ext, now.ext, comb, mask, sr2, &io, &io, (int) place, 1); y = std::isfinite (io) ? (double) io : 0.0; }
        const double c = was.soft + (now.soft - was.soft) * place / (double) ext::kRun; low1 += c * (y - low1); low2 += c * (low1 - low2); y = low2; y2 = y1; y1 = y;
    }
};
struct Voice
{
    Osc osc[2]; Loop loop;
    void reset (uint32_t seed) noexcept { for (int o = 0; o < 2; ++o) osc[o].reset (seed, o); loop.reset(); }
};

// The factors of one stretch, n half samples from place `first` on. What the frequency adds to the note (0 = nothing), or the gain of the amplitude modulation.
struct Run
{
    const Set* set = nullptr; Osc* osc = nullptr; int n = 0; double first = 0.0; bool own = true;      // own: every copy has a sine of its own, otherwise all of them hear x
    double x[kHalf + 1], to[kHalf], turn[kHalf]; const double* square = nullptr; double high = 0.0;          // turn: steps of the source, for the measured mean. square: +-1 with rounded edges, `high` tall, on top of x
    explicit operator bool() const noexcept { return set != nullptr; }
    bool gain() const noexcept { return set != nullptr && set->kind == okAmp; }
    // The factors of copy u, whose steps are `steps`
    const double* of (int u, const double* steps) noexcept
    {
        const Set& s = *set; if (own) { double p = osc->own[u]; for (int j = 0; j < n; ++j) { x[j] = sineOf (p); p = WavetableSet::wrapUp (p + steps[j] * (s.ratio + s.ratioS * (first + 0.5 * (double) j))); } osc->own[u] = p; x[n] = sineOf (p); }
        else if (u > 0) return to;
        const bool bends = s.kind == okClamped; if (bends && ! own) { if (! osc->heard) { osc->heard = true; osc->last = x[0]; } for (int j = n; j > 0; --j) x[j] = x[j - 1]; x[0] = osc->last; osc->last = x[n]; }
        auto law = [&] (double d, int j, double by) { return bends ? clampedOver (d, x[j] + by, x[j + 1] + by) : lawOf (s.kind, d, x[j] + by); };
        for (int j = 0; j < n; ++j)
        {
            const double t = first + 0.5 * (double) j, d = s.d + s.dS * t, back = s.back + s.backS * t;
            if (s.kind == okAmp) { to[j] = (1.0 + d * (square != nullptr ? x[j] + high * square[j] : x[j])) * back; continue; }
            double f; if (square == nullptr) f = law (d, j, 0.0);
            else { const double up = law (d, j, high), down = law (d, j, -high); f = 0.5 * (up + down) + 0.5 * (up - down) * square[j]; }      // in a straight line between the two halves: the rounded edges leave the mean alone
            f *= back; if (! s.measured) { to[j] = f - 1.0; continue; }
            if (s.kind == okThrough) to[j] = f - (osc->rounds > 0 ? osc->found : 1.0); else to[j] = (osc->rounds > 0 ? f / std::max (0.05, osc->found) : f) - 1.0;
            osc->hear (f, turn[j]);
        }
        return to;
    }
};
// A sync in the middle of a step of h, `left` of it before the wrap: how far the slave goes before and behind it. f: the factor of this step, was: of the one before
inline double beforeWrap (double f, double was, double left, double h) noexcept { const double q = h > 0.0 ? left / h : 0.0; return left * (f - 0.5 * (f - was) * (1.0 - q)); }
inline double behindWrap (double f, double was, double left, double h) noexcept { const double q = h > 0.0 ? left / h : 0.0; return (h - left) * (f + 0.5 * (f - was) * q); }
inline double moved (double dev, double by) noexcept { dev += by; return dev >= 0.0 && dev < 1.0 ? dev : WavetableSet::wrapped (dev); }
}
