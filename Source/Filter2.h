#pragma once
#include <cmath>
#include <algorithm>

namespace wts
{
// Second filter of the voice (Paket 2). Two characters, both own implementations in the TPT / zero-delay form (one-pole building
// blocks solved without a unit delay in the loop), with a fast tanh for the saturation and a pre-filter drive:
//   Ladder    : four cascaded one-pole low-pass stages with global feedback (4-pole, -24 dB/oct). The resonance loses level
//               (no compensation), self-oscillates near res = 1.
//   SallenKey : two one-pole low-pass stages, feedback through a one-pole high-pass of the second stage (2-pole, -12 dB/oct,
//               the Sallen-Key / "35" family); no loss of base level with resonance, edgier.
// State in double. Always bounded: saturation sits inside the loop.
class Filter2
{
public:
    enum Type { Off = 0, Ladder = 1, SallenKey = 2 };

    static double fastTanh (double x) noexcept          // rational approximation, |error| < 0.003, odd, bounded by 1
    {
        if (x > 3.0) return 1.0; if (x < -3.0) return -1.0;
        const double x2 = x * x;
        return x * (27.0 + x2) / (27.0 + 9.0 * x2);
    }

    void reset() noexcept { for (auto& v : s) v = 0.0; hp = 0.0; }

    // antiderivative of fastTanh (for ADAA): x^2/18 + 4/3 ln (3 + x^2) inside |x| <= 3, linear outside
    static double fastTanhInt (double x) noexcept
    {
        const double a = std::abs (x);
        if (a > 3.0) return a - 3.0 + 0.5 + (4.0 / 3.0) * std::log (12.0);
        return x * x / 18.0 + (4.0 / 3.0) * std::log (3.0 + x * x);
    }

    // hz: cutoff, res01: 0..1, drive01: 0..1 (pre-filter gain 1 .. 8), comp01: ladder only, how much of the passband loss by resonance is made up (0 = as before)
    void setCoefficients (double hz, double res01, double drive01, double sr, double comp01 = 0.0) noexcept
    {
        hz = std::min (std::max (hz, 10.0), 0.45 * sr);
        const double g = std::tan (3.14159265358979323846 * hz / sr);
        G = g / (1.0 + g);
        r = std::min (std::max (res01, 0.0), 1.0);
        kLadder = 4.05 * r;                                // 4.0 is the linear self-oscillation point of a four-pole loop
        inGain = 1.0 + std::min (std::max (comp01, 0.0), 1.0) * kLadder;      // 1 + k would cancel the DC loss 1 / (1 + k) completely
        kSk = 2.0 * r;                                    // measured: this loop starts to self-oscillate at k = 2 (tanh bounds it)
        pre = 1.0 + 7.0 * std::min (std::max (drive01, 0.0), 1.0);
    }

    float process (Type t, float xin) noexcept
    {
        if (t == Off) return xin;
        const double x = fastTanh (pre * (double) xin) / (pre > 1.0 ? std::sqrt (pre) : 1.0);   // input saturation, level partly restored
        if (t == Ladder)
        {
            // y4 = G^4 u + S (linear part), u = x - k * y4  ->  u = (x - k S) / (1 + k G^4)
            const double G2 = G * G, G4 = G2 * G2, one = 1.0 - G;
            const double S = G2 * G * one * s[0] + G2 * one * s[1] + G * one * s[2] + one * s[3];
            double u = (x * inGain - kLadder * S) / (1.0 + kLadder * G4);
            double in = fastTanh (u);
            for (int i = 0; i < 4; ++i)
            {
                const double v = (in - s[i]) * G; const double y = v + s[i]; s[i] = y + v;
                in = (i < 3) ? fastTanh (y) : y;
            }
            return (float) in;
        }
        // Sallen-Key: stage 1 low-pass, stage 2 low-pass with feedback from a high-pass of its own output
        {
            const double v1 = (x - s[0]) * G; const double y1 = v1 + s[0]; s[0] = y1 + v1;
            const double a = G * (1.0 - G) * kSk;
            // y2 = G (y1 + k (1-G)(y2 - hpState) - s1) + s1  (high-pass = (1-G)(y2 - s2h))
            double y2 = (G * y1 + (1.0 - G) * s[1] - G * kSk * (1.0 - G) * s[2]) / (1.0 - a);
            y2 = fastTanh (y2);
            const double v2 = (y1 + kSk * (1.0 - G) * (y2 - s[2]) - s[1]) * G;          // stage 2 update with the solved loop signal
            s[1] = (v2 + s[1]) + v2;
            const double v3 = (y2 - s[2]) * G; s[2] = (v3 + s[2]) + v3;                    // one-pole inside the high-pass path
            return (float) y2;
        }
    }

private:
    double s[4] {}, hp = 0.0, G = 0.1, r = 0.0, kLadder = 0.0, kSk = 0.0, pre = 1.0, inGain = 1.0;
};
}
