#pragma once
#include "Simd.h"
#include <algorithm>
#include <cmath>

namespace wts::curve
{
// Shaping curves for the oscillators and for the distortion per note. Every curve comes as its mean over the step from the last argument to this one (first-order
// antiderivative anti-aliasing), written so that the difference of the two antiderivatives is taken by hand: nothing is lost for small steps, no threshold, no branch,
// no logarithm. Plain loops over these functions are turned into vector code by the compiler; every operation is an ordinary IEEE one, so the bits do not depend on that.

inline double clip (double x, double m) noexcept { return std::max (-m, std::min (m, x)); }

// sin (2 pi t) for |t| < 2^30, error below 1e-11
inline double sinTurn (double t) noexcept
{
    t -= (double) (int) (t + (t < 0.0 ? -0.5 : 0.5));
    t = std::min (t, 0.5 - t); t = std::max (t, -0.5 - t);
    const double y = 6.283185307179586 * t, z = y * y;
    return y * (1.0 + z * (-1.0 / 6.0 + z * (1.0 / 120.0 + z * (-1.0 / 5040.0 + z * (1.0 / 362880.0 + z * (-1.0 / 39916800.0 + z * (1.0 / 6227020800.0 + z * (-1.0 / 1307674368000.0))))))));
}
inline double cosTurn (double t) noexcept { return sinTurn (t + 0.25); }

// exp (x) - 1 for |x| <= 5, relative error below 2e-8
inline double expm1Of (double x) noexcept
{
    const double y = 0.125 * x;
    double e = y * (1.0 + y * (0.5 + y * (1.0 / 6.0 + y * (1.0 / 24.0 + y * (1.0 / 120.0 + y * (1.0 / 720.0 + y * (1.0 / 5040.0 + y * (1.0 / 40320.0 + y * (1.0 / 362880.0)))))))));
    e = e * (e + 2.0); e = e * (e + 2.0); return e * (e + 2.0);
}

// Two at a time, the same polynomials
inline D2 sinTurn (D2 t) noexcept
{
    const D2 half = D2::all (0.5); t = t - (t + half.withSignOf (t)).whole(); t = t.atMost (half - t); t = t.atLeast (D2::all (-0.5) - t);
    const D2 y = D2::all (6.283185307179586) * t, z = y * y; auto c = [] (double x) { return D2::all (x); };
    return y * (c (1.0) + z * (c (-1.0 / 6.0) + z * (c (1.0 / 120.0) + z * (c (-1.0 / 5040.0) + z * (c (1.0 / 362880.0) + z * (c (-1.0 / 39916800.0) + z * (c (1.0 / 6227020800.0) + z * c (-1.0 / 1307674368000.0))))))));
}
inline D2 expm1Of (D2 x) noexcept
{
    const D2 y = D2::all (0.125) * x, two = D2::all (2.0); auto c = [] (double q) { return D2::all (q); };
    D2 e = y * (c (1.0) + y * (c (0.5) + y * (c (1.0 / 6.0) + y * (c (1.0 / 24.0) + y * (c (1.0 / 120.0) + y * (c (1.0 / 720.0) + y * (c (1.0 / 5040.0) + y * (c (1.0 / 40320.0) + y * c (1.0 / 362880.0)))))))));
    e = e * (e + two); e = e * (e + two); return e * (e + two);
}

// a step of the argument that can be divided by
inline double stepOf (double x, double x1) noexcept { const double d = x - x1; return std::abs (d) < 1.0e-9 ? 1.0e-9 : d; }

// sine: mean of sin between x1 and x = sin (middle) * sinc (half the step)
inline double sine (double x, double x1) noexcept
{
    constexpr double turn = 1.0 / 6.283185307179586;
    const double h = 0.5 * stepOf (x, x1);
    return sinTurn (0.5 * (x + x1) * turn) * sinTurn (h * turn) / h;
}

inline D2 sine (D2 x, D2 x1) noexcept
{
    const D2 turn = D2::all (1.0 / 6.283185307179586), least = D2::all (1.0e-9), d0 = x - x1, h = D2::all (0.5) * D2::absBelow (d0, 1.0e-9, least, d0);
    return sinTurn (D2::all (0.5) * (x + x1) * turn) * sinTurn (h * turn) / h;
}

// triangle with the period and height of the sine
inline double triangleInt (double x) noexcept { const double q = x * (1.0 / 6.283185307179586) + 0.25, n = (double) (int) q, f0 = q - n, f = f0 < 0.0 ? f0 + 1.0 : f0, u = f - 0.5; return 6.283185307179586 * (f < 0.5 ? 2.0 * f * f - f : u - 2.0 * u * u); }
inline double triangleAt (double x) noexcept { const double q = x * (1.0 / 6.283185307179586) + 0.25, n = (double) (int) q, f0 = q - n, f = f0 < 0.0 ? f0 + 1.0 : f0; return 1.0 - 4.0 * std::abs (f - 0.5); }
inline double triangle (double x, double x1) noexcept
{
    const double d = x - x1; const bool still = std::abs (d) < 1.0e-6;
    return still ? triangleAt (0.5 * (x + x1)) : (triangleInt (x) - triangleInt (x1)) / d;
}

// tube: Filter2::fastTanh, x (27 + x^2) / (27 + 9 x^2) up to 3, then 1. Antiderivative x^2 / 18 + 4/3 ln (3 + x^2); the difference of the logarithms is 2 atanh (r).
inline double tubeAt (double x) noexcept { const double c = clip (x, 3.0), q = c * c; return c * (27.0 + q) / (27.0 + 9.0 * q); }
inline double tubeCore (double c, double c1) noexcept      // both within +-3
{
    const double s = c + c1, q = 6.0 + c * c + c1 * c1, r = (c - c1) * s / q, z = r * r;                                  // z <= 0.36
    return s * (1.0 / 18.0) + (8.0 / 3.0) * s / q * (1155.0 + z * (-1190.0 + z * 231.0)) / (1155.0 + z * (-1575.0 + z * (525.0 - 25.0 * z)));
}
inline double tube (double x, double x1) noexcept
{
    const double d = stepOf (x, x1), c = clip (x, 3.0), c1 = clip (x1, 3.0), over = (std::abs (x) - std::abs (c)) - (std::abs (x1) - std::abs (c1)), in = std::abs (x - x1) < 1.0e-9 ? 1.0 : (c - c1) / d;
    const double y = in * tubeCore (c, c1) + over / d;
    return std::abs (x - x1) < 1.0e-9 ? tubeAt (x) : y;
}

// hard clipping at +-1
inline double hard (double x, double x1) noexcept
{
    const double d = stepOf (x, x1), c = clip (x, 1.0), c1 = clip (x1, 1.0), over = (std::abs (x) - std::abs (c)) - (std::abs (x1) - std::abs (c1));
    return std::abs (x - x1) < 1.0e-9 ? c : ((c - c1) * 0.5 * (c + c1) + over) / d;
}

// tape: x / sqrt (1 + x^2), a wide knee
inline double soft (double x, double x1) noexcept { return (x + x1) / (std::sqrt (1.0 + x * x) + std::sqrt (1.0 + x1 * x1)); }

// diode: the tube curve upwards, downwards the same curve at 0.35 of the height (slope 1 on both sides)
inline double diode (double x, double x1) noexcept
{
    constexpr double low = 0.35, up = 1.0 / low;
    const double p = std::max (x, 0.0), p1 = std::max (x1, 0.0), n = std::min (x, 0.0), n1 = std::min (x1, 0.0), d = stepOf (x, x1);
    const bool still = std::abs (x - x1) < 1.0e-9; const double a = tube (p, p1), b = tube (n * up, n1 * up);
    return still ? (x > 0.0 ? tubeAt (x) : low * tubeAt (x * up)) : (a * (p - p1) + low * b * (n - n1)) / d;
}
}
