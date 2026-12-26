#pragma once
#include <cmath>
#include <algorithm>
#include <limits>

namespace wts
{
// Second filter of the voice (Paket 2). Two characters, both own implementations in the TPT / zero-delay form (one-pole building
// blocks solved without a unit delay in the loop), with a fast tanh for the saturation and a pre-filter drive:
//   Ladder    : four cascaded one-pole low-pass stages with global feedback (4-pole, -24 dB/oct). The resonance loses level
//               (no compensation), self-oscillates near res = 1.
//   SallenKey : two one-pole low-pass stages, feedback through a one-pole high-pass of the second stage (2-pole, -12 dB/oct,
//               the Sallen-Key / "35" family); no loss of base level with resonance, edgier.
// State in double. Always bounded: saturation sits inside the loop.
//   LadderV2 / SallenKeyV2 (core rebuild, docs/Messung-Kern.md): the two types above squash the signal at the input (drive only makes them louder)
//   and flatten their own resonance. The new ones run at half level inside (headroom, made up at the output), so the resonance can stand 24 dB
//   above the passband; the drive is a level-matched saturation in front of the loop, first-order antiderivative anti-aliased.
class Filter2
{
public:
    enum Type { Off = 0, Ladder = 1, SallenKey = 2, LadderV2 = 3, SallenKeyV2 = 4 };

    static double fastTanh (double x) noexcept          // rational approximation, |error| < 0.003, odd, bounded by 1
    {
        if (x > 3.0) return 1.0; if (x < -3.0) return -1.0;
        const double x2 = x * x;
        return x * (27.0 + x2) / (27.0 + 9.0 * x2);
    }

    double biasAdd = 0.0;       // timbre drift: slow wander of the saturation bias (types 3 and 4), its offset is taken out again
    void reset() noexcept { for (auto& v : s) v = 0.0; hp = 0.0; satP = 0.0; dcX = dcY = 0.0; }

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
        preNorm = std::sqrt ((1.0 + pre * pre / 22.4) / (1.0 + 1.0 / 22.4)) / pre;    // v2 types: fitted to the measured gain of the saturation, level within about +-1 dB over the whole drive range
        // v2: the last tenth of the resonance control. Below 0.9 nothing changes; above, the loop may go into self-oscillation, but the swing it can build up shrinks,
        // so the level rises by at most 4 dB from 0.9 to 1 (docs/Messung-Kern-2.md, section 2)
        const double top = std::max (0.0, 10.0 * (r - 0.9));
        kLadderV2 = 4.1 * r - top * kLadderTop; ladderOut = (1.0 - top * (1.0 - kLadderOut)) / kHeadroom;
        clipC = top > 0.0 ? 1.0 / (1.0 + (1.0 / kClipTop - 1.0) * top) : 1.0; clipInv = 1.0 / clipC;
        dcR = 1.0 - 2.0 * 3.14159265358979323846 * 10.0 / sr;
    }

    void copyCoefficients (const Filter2& o) noexcept
    {
        G = o.G; r = o.r; kLadder = o.kLadder; inGain = o.inGain; kSk = o.kSk; pre = o.pre; preNorm = o.preNorm; kLadderV2 = o.kLadderV2; ladderOut = o.ladderOut; clipC = o.clipC; clipInv = o.clipInv; dcR = o.dcR;
    }

    float process (Type t, float xin) noexcept
    {
        if (t == Off) return xin;
        if (t == LadderV2) return (float) processLadderV2 ((double) xin);
        if (t == SallenKeyV2) return (float) processSallenKeyV2 ((double) xin);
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
    friend class VoiceFilterBank;                  // the same filter for two channels at once (VoiceFilter.h)
    static constexpr double kHeadroom = 0.5;       // v2: level inside the loop
    static constexpr double kSatV = 2.0;           // v2: knee of the input saturation
    static constexpr double kStageV = 2.0;         // v2 ladder: knee of the four stages

    // V * (tanh (pre x / V + bias) - tanh (bias)) * level match, averaged over the step from the last sample (first-order ADAA)
    double driveV2 (double x, double bias) noexcept
    {
        const double p = pre * x / kSatV, z = p + bias, z1 = satP + bias, dz = z - z1, F = fastTanhInt (z), F1 = z1 == satZ ? satF : fastTanhInt (z1);      // z1 is the z of the last sample unless the bias has moved
        const double y = std::abs (dz) < 1.0e-4 ? fastTanh (0.5 * (z + z1)) : (F - F1) / dz;
        satP = p; satZ = z; satF = F;
        return kSatV * (y - fastTanh (bias)) * preNorm;
    }

    double processLadderV2 (double xin) noexcept
    {
        const double x = kHeadroom * driveV2 (xin, biasAdd), k = kLadderV2;
        const double G2 = G * G, G4 = G2 * G2, one = 1.0 - G;
        const double S = G2 * G * one * s[0] + G2 * one * s[1] + G * one * s[2] + one * s[3];
        const double u = (x * inGain - k * S) / (1.0 + k * G4);
        double in = kStageV * fastTanh (u / kStageV);
        for (int i = 0; i < 4; ++i)
        {
            const double v = (in - s[i]) * G; const double y = v + s[i]; s[i] = y + v;
            in = (i < 3) ? kStageV * fastTanh (y / kStageV) : y;
        }
        return in * ladderOut;
    }

    // Two one-pole stages, the feedback is the high-pass of the output through an asymmetric clipper (own derivation: the clipper sits in the
    // delay-free loop, solved with two Newton steps from the previous output). Small-signal gain of the clipper is 1.
    double processSallenKeyV2 (double xin) noexcept
    {
        double d = driveV2 (xin, kSkBias + biasAdd);                                       // biased saturation: even harmonics; the offset it makes is taken out here
        dcY = d - dcX + dcR * dcY; dcX = d; d = dcY;
        const double x = kHeadroom * d, k = 2.05 * r, one = 1.0 - G;
        const double v1 = (x - s[0]) * G; const double y1 = v1 + s[0]; s[0] = y1 + v1;
        double y2 = s[1] + G * (y1 - s[1]), dv = 0.0;
        const double base = G * y1 + one * s[1];
        for (int it = 0; it < 2; ++it)
        {
            const double z = (clipInv * one * (y2 - s[2]) + kClipA) / kClipD;
            double f, df;
            if (std::abs (z) >= 3.0) { f = z > 0.0 ? 1.0 : -1.0; df = 0.0; }
            else { const double z2 = z * z, q = 3.0 + z2, t9 = 9.0 - z2; f = z * (27.0 + z2) / (27.0 + 9.0 * z2); df = t9 * t9 / (9.0 * q * q); }
            dv = clipC * kClipD * (f - kClipF0) / kClipS0;
            const double slope = df / kClipS0 * one;
            y2 -= (y2 - base - G * k * dv) / (1.0 - G * k * slope);
        }
        const double z = (clipInv * one * (y2 - s[2]) + kClipA) / kClipD;
        dv = clipC * kClipD * (fastTanh (z) - kClipF0) / kClipS0;
        const double v2 = (y1 + k * dv - s[1]) * G;
        const double y = v2 + s[1]; s[1] = y + v2;
        const double v3 = (y - s[2]) * G; s[2] = (v3 + s[2]) + v3;
        return y / kHeadroom;
    }

    static constexpr double kLadderTop = 0.05, kLadderOut = 0.8, kClipTop = 0.19;      // v2 at resonance 1: ladder: loop gain 4.05 instead of 4.1 and 2 dB less output; Sallen-Key: the feedback clipper holds 19 % of its swing
    static constexpr double kSkBias = 0.15;
    static constexpr double kClipD = 2.5, kClipA = 0.30;
    static constexpr double kClipU = kClipA / kClipD;
    static constexpr double kClipF0 = kClipU * (27.0 + kClipU * kClipU) / (27.0 + 9.0 * kClipU * kClipU);
    static constexpr double kClipS0 = (9.0 - kClipU * kClipU) * (9.0 - kClipU * kClipU) / (9.0 * (3.0 + kClipU * kClipU) * (3.0 + kClipU * kClipU));

    double satZ = std::numeric_limits<double>::quiet_NaN(), satF = 0.0;      // last argument and value of the antiderivative (a pure function, so it never goes stale)
    double satP = 0.0, dcX = 0.0, dcY = 0.0, dcR = 0.9987, preNorm = 1.0;
    double s[4] {}, hp = 0.0, G = 0.1, r = 0.0, kLadder = 0.0, kSk = 0.0, pre = 1.0, inGain = 1.0, kLadderV2 = 0.0, ladderOut = 2.0, clipC = 1.0, clipInv = 1.0;
};
}
