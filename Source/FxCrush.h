#pragma once
// One channel of "fewer bits, lower rate" with little aliasing (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.4.2), shared by the bit crusher and the digital echo. Own code.
// Quantiser: first-order antiderivative antialiasing with a closed formula. Rate: hold with a two-point polynomial step, the steps lie between the samples. Delay 1.5 samples.
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace wts
{
struct CrushCore
{
    double x1 = 0, f1 = 0, q1 = 0, wasQ = 0; float held = 0, y1 = 0; double ph = 0; uint32_t seed = 1;
    void reset (uint32_t s = 1) noexcept { x1 = f1 = q1 = wasQ = ph = 0; held = y1 = 0; seed = s * 2654435761u | 1u; }
    float noise() noexcept { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) ((double) seed / 4294967296.0) - 0.5f; }
    // Q = 2^(bits - 1); step = rate / sample rate, 1 or more = no hold; dither 0..1 of two steps (triangular); fine 0..1: with many bits the steps need no antialiasing, without it the highest notes stay bright
    float run (float in, double Q, double step, float dither, float fine = 0.0f) noexcept
    {
        double x = in; if (dither > 0.0f) x += (double) (dither * (noise() + noise())) / Q;
        if (Q != wasQ) { wasQ = Q; const double k = std::floor (Q * x1 + 0.5); f1 = k * (Q * x1 - 0.5 * k) / (Q * Q); }      // the last integral has to belong to the same number of steps: the small difference of two curves over a small d would be a huge peak
        const double k = std::floor (Q * x + 0.5), F = k * (Q * x - 0.5 * k) / (Q * Q), d = x - x1;
        double y = std::abs (d) > 1.0e-7 ? (F - f1) / d : std::floor (Q * 0.5 * (x + x1) + 0.5) / Q; x1 = x; f1 = F; if (fine > 0.0f) y += (double) fine * (k / Q - y);
        float out;
        if (step >= 1.0) { out = y1; y1 = (float) y; held = (float) y; ph = 0.0; }
        else
        {
            ph += step; out = y1; y1 = held;
            if (ph >= 1.0)
            {
                ph -= 1.0; const double t = std::min (1.0, ph / step), now = y + t * (q1 - y), jump = now - (double) held, u = 1.0 - t;
                out += (float) (0.5 * t * t * jump); y1 = (float) (now - 0.5 * u * u * jump); held = (float) now;
            }
        }
        q1 = y; return out;
    }
};
}
