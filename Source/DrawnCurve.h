#pragma once
// Curves drawn by hand as shaping curves: curve 1 or 2 of the page "Bewegung" read from left to right as input -1 to 1. Used by the drive ("Eigene Kennlinie") and by the shapers of the oscillators.
#include "Motion.h"
#include <algorithm>
#include <cmath>

namespace wts
{
// Flat beyond both ends. Straight pieces with their exact area.
struct DrawnCurve
{
    static constexpr int kPieces = 256; double y[kPieces + 1] {}, area[kPieces + 1] {};
    template <typename Fn> void make (Fn at) noexcept { for (int k = 0; k <= kPieces; ++k) { y[k] = (double) at ((float) k / (float) kPieces); area[k] = k == 0 ? 0.0 : area[k - 1] + (y[k - 1] + y[k]) / (double) kPieces; } }
    double shape (double u) const noexcept { const double p = std::min ((double) kPieces, std::max (0.0, 0.5 * (u + 1.0) * kPieces)); const int k = std::min (kPieces - 1, (int) p); return y[k] + (p - k) * (y[k + 1] - y[k]); }
    double anti (double u) const noexcept
    {
        if (u <= -1.0) return y[0] * (u + 1.0); if (u >= 1.0) return area[kPieces] + y[kPieces] * (u - 1.0);
        const double p = 0.5 * (u + 1.0) * kPieces; const int k = std::min (kPieces - 1, (int) p); const double t = p - k; return area[k] + (2.0 / kPieces) * t * (y[k] + 0.5 * t * (y[k + 1] - y[k]));
    }
    double mean (double u, double u1) const noexcept { const double d = u - u1; return std::abs (d) > 1.0e-5 ? (anti (u) - anti (u1)) / d : shape (0.5 * (u + u1)); }      // over the step from u1 to u
};
inline bool sameCurve (const CurveShape& a, const CurveShape& b) noexcept { return a.n == b.n && std::equal (a.x, a.x + kCurvePoints, b.x) && std::equal (a.y, a.y + kCurvePoints, b.y) && std::equal (a.bend, a.bend + kCurvePoints, b.bend); }

// One of them that may be redrawn while it sounds: over every control tick a straight line from `was` to `now`, which runs after the drawing
struct DrawnMove
{
    DrawnCurve now, was; double to[DrawnCurve::kPieces + 1] {}; CurveShape of; bool ready = false, moves = false; int serial = 0;      // serial: another one whenever `now` is
    void forget() noexcept { ready = false; moves = false; }
    void step (const CurveShape& want, double coef) noexcept      // once per control tick
    {
        constexpr int N = DrawnCurve::kPieces; if (! ready) { of = want; ready = true; now.make ([&want] (float p) { return want.at (p); }); std::copy (now.y, now.y + N + 1, to); moves = false; ++serial; return; }
        if (! sameCurve (want, of)) { of = want; for (int k = 0; k <= N; ++k) to[k] = (double) want.at ((float) k / (float) N); }
        else if (! moves) return;
        was = now; double far = 0.0; for (int k = 0; k <= N; ++k) far = std::max (far, std::abs (to[k] - now.y[k])); if (far == 0.0) { moves = false; return; }
        ++serial; moves = true; const double c = far < 1.0e-4 ? 1.0 : coef; for (int k = 0; k <= N; ++k) { now.y[k] = c == 1.0 ? to[k] : now.y[k] + (to[k] - now.y[k]) * c; now.area[k] = k == 0 ? 0.0 : now.area[k - 1] + (now.y[k - 1] + now.y[k]) / (double) N; }
    }
    double mean (double u, double u1, double t) const noexcept { const double y = now.mean (u, u1); return moves ? was.mean (u, u1) + (y - was.mean (u, u1)) * t : y; }
};
}
