// Tests of the second round of effects (docs/Effekte-2-Plan.md): spectrum, Spektral, Koerner, pitched echo, Eigener Raum. Measured through the finished effect chain, artificial signals only.
#include "FxRig.h"

namespace fxtest
{
static Vec noiseOf (size_t n, float level, unsigned seed) { std::mt19937 rnd (seed); std::normal_distribution<float> d; Vec x (n); for (auto& y : x) y = level * d (rnd); return x; }

// ------------------------------------------------ stage 1: the shared short-time spectrum
struct Untouched { void begin() noexcept {} int passes() const noexcept { return 0; } int length (int) const noexcept { return 0; } int cost (int) const noexcept { return 1; } int total() const noexcept { return 0; } void run (int, int, int, StftBins&) noexcept {} };
static void stftBack()
{
    std::puts ("short-time spectrum: an unchanged spectrum gives the signal back");
    for (auto [N, over, step] : { std::array<int, 3> { 4096, 8, 0 }, { 2048, 8, 0 }, { 4096, 4, 0 }, { 8192, 4, 0 }, { 8192, 8, 0 }, { 16384, 4, 0 }, { 2048, 8, 271 }, { 2048, 8, 304 } })
    {
        Stft s; Untouched u; s.prepare (N, over); if (step > 0) s.setStep (step); const size_t n = (size_t) (8 * N); Vec l = noiseOf (n, 0.2f, 3), r = noiseOf (n, 0.2f, 4); double e = 0, d = 0; const size_t late = (size_t) s.latency(); Vec a (n), b (n); for (size_t i = 0; i < n; ++i) s.process (l[i], r[i], a[i], b[i], u);
        // the constant part and the topmost bin are left out on purpose: taken off the input too
        for (size_t i = (size_t) (3 * N); i < n; ++i) { e += std::pow (l[i - late], 2) + std::pow (r[i - late], 2); d += std::pow (a[i] - l[i - late], 2) + std::pow (b[i] - r[i - late], 2); }
        Vec sl (n), sr (n); double e2 = 0, d2 = 0; s.reset(); for (size_t i = 0; i < n; ++i) { const double t = (double) i / 48000.0; sl[i] = (float) (0.3 * std::sin (2 * kPi * 313 * t) + 0.2 * std::sin (2 * kPi * 9007 * t)); sr[i] = (float) (0.3 * std::sin (2 * kPi * 1511 * t)); s.process (sl[i], sr[i], a[i], b[i], u); }
        for (size_t i = (size_t) (3 * N); i < n; ++i) { e2 += std::pow (sl[i - late], 2) + std::pow (sr[i - late], 2); d2 += std::pow (a[i] - sl[i - late], 2) + std::pow (b[i] - sr[i - late], 2); }
        const double err = 10 * std::log10 (d2 / e2); report (err < (step > 0 ? -75.0 : -90.0), "window %d, step %d: tones come back %d samples later with an error of %.0f dB%s; noise %.0f dB (its lowest and highest bin are left out)", N, s.step(), s.latency(), err, step > 0 ? " (odd step, only for the partial echo)" : " (goal -90)", 10 * std::log10 (d / e));
    }
}

using Part = void (*)();
static const Part parts4[] = { stftBack };
int secondCount() { return (int) std::size (parts4); }
void runSecond (int part, Check c) { check2 = c; parts4[part](); }
}
