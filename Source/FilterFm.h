#pragma once
// An oscillator moves the corner of filter 1 sample by sample (docs/Hybrid-Plan.md, 6.5 A): up to three octaves up and down, exponential, one corner per voice and half sample.
// Doubled rate, because the moving corner makes sidebands without end: at 48 kHz they would fold back at -34 dB for a sine at C6. The half-band filters are those of the drive per note,
// so the sound comes drive::kLate samples late and whatever else belongs to the voice waits as long.
#include "NoteDrive.h"
#include "SvfFilter.h"

namespace wts::ffm
{
inline constexpr int kRun = drive::kRun, kTaps = drive::kTaps, kPast = 2 * kTaps - 1; inline constexpr double kOctaves = 3.0;

// 2^x and tan x, close enough (1e-7 and 1e-3 of the value over the range used) and the same on every machine
inline double exp2Of (double x) noexcept
{
    if (! std::isfinite (x)) return 0.0;
    x = std::min (1000.0, std::max (-1000.0, x));
    const double f = std::floor (x), t = (x - f) * 0.6931471805599453; const double y = 1.0 + t * (1.0 + t * (1.0 / 2 + t * (1.0 / 6 + t * (1.0 / 24 + t * (1.0 / 120 + t * (1.0 / 720 + t * (1.0 / 5040 + t / 40320)))))));
    const uint64_t bits = (uint64_t) (1023 + (int64_t) f) << 52; double p; std::memcpy (&p, &bits, sizeof p); return y * p;
}
inline double tanOf (double x) noexcept { const double y = x * x; return x * (945.0 + y * (y - 105.0)) / (945.0 + y * (15.0 * y - 420.0)); }

struct Side      // left or right
{
    float in[kPast] {}, shaped[2 * kPast] {}; double s1 = 0.0, s2 = 0.0;
    bool sane() const noexcept { return std::abs (s1) < 1.0e6 && std::abs (s2) < 1.0e6; }
    // g: tan of half the corner angle for every half sample
    template <Svf::Mode M> void run (const drive::HalfBand& h, const double* g, double k, float* io, int n) noexcept
    {
        float x[2 * kRun], w[2 * kPast + 2 * kRun]; drive::doubled (h, in, io, x, n); std::memcpy (w, shaped, sizeof shaped); float* f = w + 2 * kPast;
        for (int j = 0; j < 2 * n; ++j)
        {
            const double a1 = 1.0 / (1.0 + g[j] * (g[j] + k)), v3 = (double) x[j] - s2, v1 = a1 * (s1 + g[j] * v3), v2 = s2 + g[j] * v1;
            s1 = Svf::stateSat (k * (2.0 * v1 - s1)) / k; s2 = 2.0 * v2 - s2;
            f[j] = (float) (M == Svf::Lowpass ? v2 : M == Svf::Bandpass ? k * v1 : (double) x[j] - k * v1 - v2);
        }
        std::memcpy (shaped, w + 2 * n, sizeof shaped); drive::halved (h, w, io, n);
        if (! sane()) *this = {};
    }
};

struct Voice
{
    Side side[2]; drive::Late late[12]; float source[kPast] {}; double phase = 0.0, round[2] {};      // late: noise and samples behind the filters (left, right), click, sub, what enters filter 2 only (left, right), sends to way A and B (left, right)
    void reset() noexcept { *this = {}; }
    void restart() noexcept { const double p = phase; reset(); phase = p; }
    // The corner of every half sample. It bends towards 20 kHz instead of running into a wall, and the source is rounded off at 5 kHz: at the doubled rate a saw at C6 leaves -49 dB of
    // foreign tones without the second and -130 dB with it (calculated without the half-band filters). oct: log2 of the corner in Hz; from: the source, +-1 is +-3 octaves at depth 1; depth runs in a straight line over the tick
    void corners (const drive::HalfBand& h, double depth, double depthS, double oct, double sr, const float* from, int first, int n, double* g) noexcept
    {
        float m[2 * kRun]; drive::doubled (h, source, from, m, n);
        const double base = oct + std::log2 (3.14159265358979323846 / (2.0 * sr)), low = 3.14159265358979323846 * 10.0 / (2.0 * sr), top = 3.14159265358979323846 * std::min (0.45, 20000.0 / (2.0 * sr)), roundG = std::tan (3.14159265358979323846 * 5000.0 / (2.0 * sr)), roundA = 1.0 / (1.0 + roundG * (roundG + 1.41421356));
        for (int j = 0; j < 2 * n; ++j)
        {
            const double v3 = (double) m[j] - round[1], v1 = roundA * (round[0] + roundG * v3), v2 = round[1] + roundG * v1; round[0] = 2.0 * v1 - round[0]; round[1] = 2.0 * v2 - round[1];
            const double d = depth + depthS * ((double) first + 0.5 * (double) j), w = std::max (low, exp2Of (base + kOctaves * d * v2)); g[j] = tanOf (w * top / std::sqrt (top * top + w * w));
        }
        if (first + n == kRun) for (double& v : round) if (! std::isfinite (v) || std::abs (v) > 1.0e6 || std::abs (v) < 1.0e-15) v = 0.0;
    }
};
}
