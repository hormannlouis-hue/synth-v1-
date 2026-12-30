#pragma once
// Artificial signals for the tests of the second engine (the ones of the prototype, Tools/spektral_prototyp/test_kunstsignale.py, plus a plucked string).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace art
{
inline constexpr double kFs = 48000.0, kTurn = 6.283185307179586;
struct Noise { uint32_t s = 12345; double u() { s = s * 1664525u + 1013904223u; return (double) (int32_t) s / 2147483648.0; } double n() { double x = 0; for (int i = 0; i < 12; ++i) x += u(); return 0.5 * x; } };      // n(): nearly normal, rms 1
inline void bandPass (std::vector<double>& x, double f1, double f2) { for (int pass = 0; pass < 2; ++pass) { double lp = 0, hp = 0; const double a = 1 - std::exp (-kTurn * f1 / kFs), b = 1 - std::exp (-kTurn * f2 / kFs); for (double& v : x) { hp += a * (v - hp); lp += b * (v - hp - lp); v = lp; } } }

// The signals of the prototype (test_kunstsignale.py), noise from an own generator
inline std::vector<float> artVoice (double seconds = 3.0, double f0 = 140.0)
{
    const int n = (int) (seconds * kFs); std::vector<double> v ((size_t) n, 0.0), z ((size_t) n); Noise r; double ph = 0, top = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kFs, f = f0 * std::exp2 (0.25 / 12 * std::sin (kTurn * 5.2 * t)), mix = t / seconds; ph += f / kFs;
        const double F[4][3] { { 800 - 350 * mix, 90, 1.0 }, { 1150 - 350 * mix, 110, 0.6 }, { 2900 - 70 * mix, 170, 0.25 }, { 3500, 220, 0.12 } };
        for (int k = 1; k < 150 && k * f < 22000; ++k) { double a = 0; for (auto& q : F) a += q[2] * std::sqrt (q[1] * q[1] / ((k * f - q[0]) * (k * f - q[0]) + q[1] * q[1])); v[(size_t) i] += a / std::pow (k, 0.8) * std::sin (kTurn * std::fmod (k * ph, 1.0)); }
        top = std::max (top, std::abs (v[(size_t) i])); z[(size_t) i] = r.n();
    }
    bandPass (z, 1500, 9000); double e = 0; for (double q : z) e += q * q; const double g = 0.55 * 0.03 / std::sqrt (e / n);
    std::vector<float> x ((size_t) n); for (int i = 0; i < n; ++i) { const double t = i / kFs; x[(size_t) i] = (float) ((v[(size_t) i] / top + g * z[(size_t) i]) * std::min (1.0, t / 0.04) * std::max (0.0, std::min (1.0, (seconds - t) / 0.1))); }
    return x;
}
inline std::vector<float> artGlass (double seconds = 3.0)
{
    const double P[5][3] { { 1210, 1, 0.9 }, { 2790, 0.6, 0.6 }, { 4915, 0.4, 0.4 }, { 7480, 0.3, 0.25 }, { 10350, 0.15, 0.15 } }; const int n = (int) (seconds * kFs); std::vector<float> x ((size_t) n); Noise r;
    for (int i = 0; i < n; ++i) { const double t = i / kFs; double y = 0; for (int k = 0; k < 5; ++k) y += P[k][1] * std::exp (-t / P[k][2]) * std::sin (kTurn * P[k][0] * t + k); x[(size_t) i] = (float) (y + r.n() * std::exp (-t / 0.004) * 0.6); }
    return x;
}
// A plucked string: partials that die away faster the higher they are, a short knock at the start
inline std::vector<float> artPluck (double f0 = 196.0, double seconds = 2.5)
{
    const int n = (int) (seconds * kFs); std::vector<float> x ((size_t) n); Noise r; double top = 0;
    for (int i = 0; i < n; ++i) { const double t = i / kFs; double y = 0; for (int k = 1; k * f0 < 9000; ++k) y += std::sin (0.6 * k) / k * std::exp (-t * (1.2 + 0.5 * k)) * std::sin (kTurn * k * f0 * t); y = y * std::min (1.0, t / 0.002) + 0.35 * r.n() * std::exp (-t / 0.006); x[(size_t) i] = (float) y; top = std::max (top, std::abs (y)); }
    return x;
}
}
