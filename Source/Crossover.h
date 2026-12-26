#pragma once
// Linkwitz-Riley 4th order (two cascaded 2nd-order Butterworth, TPT/Cytomic state-variable form, own implementation after
// Zavalishin's "The Art of VA Filter Design" / Simper's SVF notes; no third-party code). lo + hi sum flat in magnitude (allpass).
// Used (a) in the engine as the side high-pass (everything below the crossover is mono) and (b) in the processor to split off the
// dry bass band that bypasses the distortion. State in double; coefficients change only on the 16-sample grid (block-size independent).
#include <cmath>
#include <algorithm>
#include "Simd.h"

namespace wts
{
struct Tpt2
{
    double ic1 = 0.0, ic2 = 0.0;
    // returns lowpass (lp) and highpass (hp) of a 2nd-order Butterworth (Q = 1/sqrt2)
    inline void process (double x, double a1, double a2, double a3, double& lp, double& hp) noexcept
    {
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
        lp = v2; hp = x - 1.41421356237 * v1 - v2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0; }
};

struct Lr4
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;
    Tpt2 s[4];                                   // [0],[1]: low-pass cascade; [2],[3]: high-pass cascade
    void setFreq (double hz, double sr) noexcept
    {
        const double g = std::tan (3.14159265358979 * std::min (std::max (hz, 5.0), 0.45 * sr) / sr);
        a1 = 1.0 / (1.0 + g * (g + 1.41421356237)); a2 = g * a1; a3 = g * a2;
    }
    void reset() noexcept { for (auto& t : s) t.reset(); }
    inline void process (float x, float& lo, float& hi) noexcept
    {
        double l1, h1, l2, h2, dump;
        s[0].process ((double) x, a1, a2, a3, l1, dump);  s[1].process (l1, a1, a2, a3, l2, dump);
        s[2].process ((double) x, a1, a2, a3, dump, h1);  s[3].process (h1, a1, a2, a3, dump, h2);
        lo = (float) l2; hi = (float) h2;
    }
};

// Left and right through the same Tpt2, both at a time (the same bits)
struct Tpt2Pair
{
    double ic1[2] {}, ic2[2] {};
    void process (D2 x, D2 a1, D2 a2, D2 a3, D2& lp, D2& hp) noexcept
    {
        const D2 i1 = D2::load (ic1), i2 = D2::load (ic2), v3 = x - i2, v1 = a1 * i1 + a2 * v3, v2 = i2 + a2 * i1 + a3 * v3;
        (v1 + v1 - i1).store (ic1); (v2 + v2 - i2).store (ic2); lp = v2; hp = x - D2::all (1.41421356237) * v1 - v2;
    }
};
}
