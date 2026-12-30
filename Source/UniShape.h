#pragma once
// How the copies of a unison lie (Hybrid 5b, docs/Hybrid-Plan.md 14.2): where between the two outermost ones the others sit, how strong the outer ones are, and on which side. Pure functions, no state.
// Copies are counted from the lowest (0) to the highest (U - 1). A place is -1 .. 1, the outermost copies are at the full detune.
#include "CoreParams3.h"
#include <cmath>

namespace wts::uni
{
struct Weights { float a[7] { 1, 1, 1, 1, 1, 1, 1 }, s[7] {}; bool moves = false; float at (int u, int k) const noexcept { return moves ? a[u] + s[u] * (float) k : a[u]; } };      // level of every copy over a control tick
inline double evenly (int u, int U) noexcept { return U > 1 ? 2.0 * (double) u / (double) (U - 1) - 1.0 : 0.0; }
// "Super": two copies close to the middle, two half way, the two sides a little different, so that the pairs do not beat together
inline double curveAt (int kind, double p) noexcept
{
    const double a = std::abs (p); double y = a;
    if (kind == ucSuper) { static constexpr double at[2][4] { { 0.0, 0.178, 0.572, 1.0 }, { 0.0, 0.185, 0.553, 1.0 } }; const double* t = at[p < 0.0 ? 0 : 1]; const double x = std::min (2.999999, 3.0 * a); const int i = (int) x; y = a >= 1.0 ? 1.0 : t[i] + (t[i + 1] - t[i]) * (x - i); }
    else if (kind == ucInner) y = a * a;
    else if (kind == ucOuter) y = std::sqrt (a);
    return p < 0.0 ? -y : y;
}
// The places of all copies. dice (u): 0 .. 1 for "Zufall": every copy somewhere in its own stretch, the mean stays in the middle, so the note is in tune. paired: both sides mirror each other
template <typename Dice> inline void placesOf (int kind, int U, bool paired, double* out, Dice&& dice) noexcept
{
    if (U < 2) { out[0] = 0.0; return; }
    if (kind == ucRandom) { double sum = 0.0; for (int u = 0; u < U; ++u) sum += out[u] = 2.0 * ((double) u + dice (u)) / (double) U - 1.0; for (int u = 0; u < U; ++u) out[u] = std::min (1.0, std::max (-1.0, out[u] - sum / (double) U)); }
    else for (int u = 0; u < U; ++u) out[u] = curveAt (kind, evenly (u, U));
    if (paired) for (int u = 0; u < U / 2; ++u) { const double half = 0.5 * (out[U - 1 - u] - out[u]); out[u] = -half; out[U - 1 - u] = half; }
    if (paired && (U & 1) != 0) out[U / 2] = 0.0;
}
// Which side every copy sits on, -1 .. 1. As before: the low ones left, the high ones right. Balanced: the two copies of a pair still face each other, but the outermost pair stands the other way round than
// the pairs further in, and as far out as makes the pitches on either side cancel (place, weight: where the copies lie and their power). As wide on the whole as before. A single pair (2 or 3 copies) has nothing to
// cancel it and stays as it is.
inline void sidesOf (int U, bool balanced, float spread, const double* place, const double* weight, double* out) noexcept
{
    for (int u = 0; u < U; ++u) out[u] = evenly (u, U); const int pairs = U / 2; if (! balanced || pairs < 2) return;
    double outer = 0.0, rest = 0.0, wide = 0.0; for (int u = 0; u < pairs; ++u) { const double pull = std::abs (place[U - 1 - u] - place[u]) * (weight[u] + weight[U - 1 - u]); (u == 0 ? outer : rest) += pull; wide += out[u] * out[u]; }
    const double turn = 1.5707963 * std::max (0.02, (double) spread), ratio = std::max (0.1, std::min (outer, rest) / std::max (1.0e-9, std::max (outer, rest))); auto against = [&] (double q) { return std::asin (std::min (1.0, ratio * std::sin (turn * q))) / turn; };      // the power on a side goes with the sine of the place
    auto width = [&] (double q) { const double h = against (q), a = outer > rest ? h : q, b = outer > rest ? q : h; return a * a + (double) (pairs - 1) * b * b; };
    const double k = std::min (1.0, std::sqrt (wide / width (1.0))), light = k, heavy = against (k), q0 = outer > rest ? heavy : light, q = outer > rest ? light : heavy;
    for (int u = 0; u < pairs; ++u) { const double side = u == 0 ? -q0 : q; out[u] = side; out[U - 1 - u] = -side; } if ((U & 1) != 0) out[pairs] = 0.0;
}
// Level of the outer copies against the middle one(s): b = 1 all as in `base`, 0 the middle alone; on the way the copies in between are stronger than the outermost. The power stays (sum: exponent of the sum, 2 = copies that know nothing of each other)
inline void blended (float b, int U, const float* base, float* out, float sum = 2.0f) noexcept
{
    if (b >= 1.0f || U < 3) { for (int u = 0; u < U; ++u) out[u] = base[u]; return; }
    const float inner = (U & 1) != 0 ? 0.0f : 1.0f / (float) (U - 1); b = std::max (0.0f, b); float before = 0.0f, after = 0.0f; auto power = [sum] (float x) { return sum == 2.0f ? x * x : std::pow (x, sum); };
    for (int u = 0; u < U; ++u) { const float a = (std::abs ((float) evenly (u, U)) - inner) / (1.0f - inner); out[u] = base[u] * (a <= 1.0e-4f ? 1.0f : b * (1.0f + (1.0f - a) * (1.0f - b))); before += power (base[u]); after += power (out[u]); }
    const float g = sum == 2.0f ? std::sqrt (before / after) : std::pow (before / after, 1.0f / sum); for (int u = 0; u < U; ++u) out[u] *= g;
}
}
