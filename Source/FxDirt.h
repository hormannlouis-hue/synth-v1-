#pragma once
// Dirt: 3-band distortion and bit crusher (docs/Neon_WT-Synth_Effekt-Architektur.pdf 3.4.1 and 3.4.2). Own code, no JUCE, no latency in the dry way.
// Curves and antiderivatives after Parker, Zavalishin, Le Bivic (DAFx 2016) and Bilbao et al. (IEEE SPL 2017); the characters of the distortion (Effects.h) use the same ones.
#include "FxModule.h"
#include "FxCrush.h"
#include "DcBlock.h"

namespace wts
{
// 0 = tube (asymmetric), 1 = tape (arctan), 2 = diode (hard on one side, soft on the other). With Hybrid 3: 3 = sine folder, deeper than the mode "Fold", 4 = rectifier (everything an octave up),
// 5 = zero crossing (a gap around silence: quiet notes crumble), 6 and 7 = drawn (DrawnCurve)
struct DirtCurve
{
    static constexpr double kBias = 0.35, kGap = 0.2;
    static double logCosh (double u) noexcept { const double a = std::abs (u); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531; }
    static double shape (int kind, double u) noexcept
    {
        if (kind == 0) return std::tanh (u + kBias) - 0.33637554434019447;
        if (kind == 1) return 0.63661977236758134 * std::atan (1.5707963267948966 * u);
        if (kind == 3) return 0.8 * std::sin (2.5 * u);
        if (kind == 4) return std::tanh (std::abs (u));
        if (kind == 5) return 1.25 * (std::tanh (u) - kGap * std::tanh (u / kGap));
        return u >= 0.0 ? std::tanh (1.5 * u) / 1.5 : u / (1.0 - u);
    }
    static double anti (int kind, double u) noexcept
    {
        if (kind == 0) { const double a = std::abs (u + kBias); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531 - u * 0.33637554434019447; }
        if (kind == 1) { const double w = 1.5707963267948966 * u; return 0.63661977236758134 * u * std::atan (w) - 0.20264236728467555 * std::log1p (w * w); }
        if (kind == 3) return -0.32 * std::cos (2.5 * u);
        if (kind == 4) return u < 0.0 ? -logCosh (u) : logCosh (u);
        if (kind == 5) return 1.25 * (logCosh (u) - kGap * kGap * logCosh (u / kGap));
        return u >= 0.0 ? (1.5 * u + std::log1p (std::exp (-3.0 * u)) - 0.69314718055994531) / 2.25 : -u - std::log1p (-u);
    }
};
// A curve drawn by hand ("Eigene Kennlinie": curve 2 of the page "Bewegung" read from left to right as input -1 to 1), flat beyond both ends. Straight pieces with their exact area.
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
};
struct DirtShaper      // first-order antiderivative antialiasing, half a sample late
{
    double u1 = 0, f1 = 0; int kind = -1;
    double run (int k, double u, const DrawnCurve* drawn = nullptr) noexcept      // drawn: the two that kinds 6 and 7 stand for
    {
        auto area = [&] (double x) { return k >= 6 ? drawn[k - 6].anti (x) : DirtCurve::anti (k, x); };
        if (k != kind) { kind = k; f1 = area (u1); }
        const double F = area (u), d = u - u1, m = 0.5 * (u + u1), y = std::abs (d) > 1.0e-5 ? (F - f1) / d : k >= 6 ? drawn[k - 6].shape (m) : DirtCurve::shape (k, m); u1 = u; f1 = F; return y;
    }
};

// Twice the rate and back with two chains of allpasses (elliptic half band, formulas of Valenzuela and Constantinides 1983): turns the phase of the highest notes a little, no delay
struct FxHalf
{
    static constexpr int kN = 10; double c[kN] {}, x[kN] {}, y[kN] {};
    void prepare() noexcept
    {
        const double pi = 3.14159265358979, t = std::tan ((1.0 - 2.0 * 0.0225) * pi / 4.0), k = t * t, w = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - w) / (1.0 + w), e4 = e * e * e * e, q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4))); const int N = 2 * kN + 1;
        for (int i = 1; i <= kN; ++i)
        {
            double a = 0, b = 0; for (int m = 0; m < 8; ++m) a += (m & 1 ? -1.0 : 1.0) * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * i * pi / N); for (int m = 1; m < 8; ++m) b += (m & 1 ? -1.0 : 1.0) * std::pow (q, m * m) * std::cos (2.0 * m * i * pi / N);
            const double s = a * std::pow (q, 0.25) / (b + 0.5), ww = s * s, z = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww); c[i - 1] = (1.0 - z) / (1.0 + z);
        }
        reset();
    }
    void reset() noexcept { for (int i = 0; i < kN; ++i) x[i] = y[i] = 0; }
    double branch (int odd, double v) noexcept { for (int i = odd; i < kN; i += 2) { const double o = c[i] * (v - y[i]) + x[i]; x[i] = v; y[i] = o; v = o; } return v; }
    void up (double v, double& a, double& b) noexcept { a = branch (0, v); b = branch (1, v); }
    double down (double a, double b) noexcept { return 0.5 * (branch (0, b) + branch (1, a)); }
};

struct MultiDriveParams { float lo = 0, mid = 0.35f, hi = 0.25f, f1 = 150, f2 = 2500, mix = 0; };
class MultiDrive
{
public:
    void prepare (double s) noexcept { sr = s; for (auto& c : ch) { c.up.prepare(); c.down.prepare(); c.diff.prepare(); c.dc.prepare (sr); } reset(); }
    void reset() noexcept
    {
        count = 0; set1 = set2 = -1; for (auto* f : { &f1[0], &f1[1], &f2[0], &f2[1] }) f->reset(); mix.reset(); for (auto& d : drv) d.reset();
        for (auto& c : ch) { c.up.reset(); c.down.reset(); c.diff.reset(); c.a.reset(); c.b.reset(); c.ap.reset(); c.dc.reset(); for (auto& s : c.s) s = {}; for (auto& x : c.last) x = 0; }
    }
    void process (float* l, float* r, int n, const MultiDriveParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                const float k = fxCoef (0.012, sr, 16), s = fxCoef (0.008, sr, 16); mix.to (p.mix, s); drv[0].to (p.lo, s); drv[1].to (p.mid, s); drv[2].to (p.hi, s);
                const float x = f1[1].step (f1[0].step (std::log2 (p.f1), k), k), y = f2[1].step (f2[0].step (std::log2 (p.f2), k), k); if (x != set1) { set1 = x; for (auto& c : ch) c.a.setFreq (std::exp2 (x), 2.0 * sr); } if (y != set2) { set2 = y; for (auto& c : ch) c.b.setFreq (std::exp2 (y), 2.0 * sr); }
            }
            count = (count + 1) & 15; double g[3], gc[3], w[3]; for (int k = 0; k < 3; ++k) { const double d = std::max (0.0f, drv[k].v); g[k] = 1.0 + 9.0 * d; gc[k] = 1.0 / std::sqrt (g[k]); w[k] = fxSmoothstep ((float) d / 0.03f) * (double) mix.v; drv[k].next(); }
            mix.next();
            for (int q = 0; q < 2; ++q)
            {
                Ch& c = ch[q]; float& io = q == 0 ? l[i] : r[i]; double s[2], add[2] { 0, 0 }; c.up.up (io, s[0], s[1]);
                for (int j = 0; j < 2; ++j)
                {
                    float lo, hi, m, h; c.a.process ((float) s[j], lo, hi); c.b.process (hi, m, h); double x, y; c.ap.process (lo, c.b.a1, c.b.a2, c.b.a3, x, y); const double b[3] { 2.0 * (x + y) - (double) lo, m, h };
                    s[j] = b[0] + b[1] + b[2];
                    if (w[0] > 0.0) add[j] += w[0] * (gc[0] * DirtCurve::shape (1, g[0] * b[0]) - b[0]);
                    for (int k = 1; k < 3; ++k) { DirtShaper& t = c.s[k]; if (w[k] > 0.0) add[j] += w[k] * (gc[k] * t.run (k == 1 ? 0 : 2, g[k] * b[k]) - 0.5 * (b[k] + c.last[k])); else { t.u1 = g[k] * b[k]; t.kind = -1; } c.last[k] = b[k]; }
                }
                // the clean sum and what the distortion adds come down together; only the added part loses its direct current
                const double clean = c.down.down (s[0], s[1]); io = (float) (clean + c.dc.process (c.diff.down (add[0], add[1])));
            }
        }
    }
private:
    struct Ch { FxHalf up, down, diff; Lr4 a, b; Tpt2 ap; DirtShaper s[3]; double last[3] {}; DcBlocker dc; };
    double sr = 48000; int count = 0; float set1 = -1, set2 = -1; Ch ch[2]; FxSlide mix, drv[3]; FxGlide f1[2], f2[2];
};

struct CrusherParams { float mix = 0, bits = 16, rate = 48000, dither = 0.3f, bassHz = 150; bool cleanBass = true; const float *rateMod = nullptr, *bitsMod = nullptr; };
class Crusher
{
public:
    void prepare (double s) noexcept { sr = s; split.prepare (s); rel = std::exp (-1.0 / (0.05 * sr)); reset(); }
    void reset() noexcept { count = 0; split.reset(); core[0].reset (1); core[1].reset (2); mix.reset(); clean.reset(); bits.reset(); rate.reset(); env = 0; }
    void process (float* l, float* r, int n, const CrusherParams& p) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            if (count == 0)
            {
                const float k = fxCoef (0.01, sr, 16); split.tick (p.bassHz); const float s = fxCoef (0.006, sr, 16); mix.to (p.mix, s); clean.to (p.cleanBass ? 1.0f : 0.0f, s);
                // matrix: +-1 = the whole travel of the knob on its log scale, the rate over 5 octaves, the bits over 3 (16 to 2)
                const float b = bits.step (std::min (16.0f, std::max (2.0f, p.bits * std::exp2 (p.bitsMod != nullptr ? 3.0f * p.bitsMod[i] : 0.0f))), k), f = rate.step (std::log2 (std::min (48000.0f, std::max (500.0f, p.rate * std::exp2 (p.rateMod != nullptr ? 5.0f * p.rateMod[i] : 0.0f)))), k);
                Q = std::exp2 ((double) b - 1.0); fine = fxSmoothstep ((b - 10.0f) / 4.0f); step = f > 15.545f ? 1.0 : std::min (1.0, (double) std::exp2 (f) / sr); dith = p.dither;
            }
            count = (count + 1) & 15; float loL, loR, hiL, hiR; split.process (l[i], r[i], loL, loR, hiL, hiR);
            env = std::max ((double) std::max (std::abs (l[i]), std::abs (r[i])), env * rel); const float d = dith * (float) std::min (1.0, env * 1.0e4);      // no noise in pauses
            const float c = clean.v, inL = hiL + (1.0f - c) * loL, inR = hiR + (1.0f - c) * loR, wL = core[0].run (inL, Q, step, d, fine) + c * loL, wR = core[1].run (inR, Q, step, d, fine) + c * loR;
            const float dL = loL + hiL, dR = loR + hiR; l[i] = dL + mix.v * (wL - dL); r[i] = dR + mix.v * (wR - dR); mix.next(); clean.next();
        }
    }
private:
    double sr = 48000, Q = 32768, step = 1, env = 0, rel = 0.999; float dith = 0, fine = 0; int count = 0; FxSplit split; CrushCore core[2]; FxSlide mix, clean; FxGlide bits, rate;
};
}
