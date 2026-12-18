#pragma once
// Dynamic smoothing after Andrew Simper (Cytomic, "Dynamic Smoothing Using Self Modulating Filter", 2014; own implementation from the
// published equations): two cascaded one-pole low-passes whose coefficient grows with the speed of the signal (|band| = |low1 - low2|).
// Slow changes (7-bit MIDI CC staircases) are smoothed hard, fast sweeps and big jumps pass almost unsmoothed.
// Runs on the engine's 16-sample control grid (block-size independent); never prepared or reset on a block-size change.
#include <cmath>
#include <algorithm>

namespace wts
{
struct DynSmooth
{
    double g0 = 0.01, sens = 0.5, low1 = 0.0, low2 = 0.0;
    // tickRate = control ticks per second (sampleRate / 16)
    void setup (double baseHz, double sensitivity, double tickRate) noexcept
    {
        g0 = 2.0 * std::tan (3.14159265358979 * baseHz / tickRate); sens = sensitivity;
        if (g0 > 1.0) g0 = 1.0;
    }
    void setState (double v) noexcept { low1 = low2 = v; }
    inline double next (double in) noexcept
    {
        const double band = low1 - low2;
        const double g = std::min (1.0, g0 + sens * std::abs (band));
        low1 += g * (in - low1);
        low2 += g * (low1 - low2);
        return low2;
    }
};
}
