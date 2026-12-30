#pragma once
#include <cmath>

namespace wts
{
// One DC blocker for the whole plugin (Neon review part B): y[n] = x[n] - x[n-1] + R*y[n-1], R = 1 - 2*pi*fc/fs, double precision.
// Engine and distortion both use it at kDcBlockHz so that the corner is the same everywhere.
struct DcBlocker
{
    static constexpr double kDcBlockHz = 10.0;
    double r = 0.999, x1 = 0.0, y1 = 0.0;
    void prepare (double sampleRate, double hz = kDcBlockHz) noexcept { r = 1.0 - 6.283185307179586 * hz / sampleRate; }
    void reset() noexcept { x1 = y1 = 0.0; }
    double process (double x) noexcept { const double y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
};
}
