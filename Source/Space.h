#pragma once
// Stereo "space" stage (Paket 2): allpass disperser and chorus, both only above the crossover (LR4 split, the band below stays untouched
// and mono). Own implementations. Chorus: two short modulated delays per channel with opposite LFO phases (Juno-style principle:
// slow triangle LFO, wet mixed with dry). Disperser: cascade of first-order allpasses with different corner frequencies on L and R
// (decorrelates the channels without a delay, hence no Haas effect).
#include "Crossover.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace wts
{
class Space
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (size_t) (0.03 * sr) + 8; for (auto& b : buf) b.assign (size, 0.0f);
        reset();
    }
    void reset() noexcept
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        wpos = 0; lfoPh = 0.0; fastPh = 0.0; count = 0; hzCur = hzTarget; cmCur = 0.0f; dispCur = 0.0f;
        xl.reset(); xr.reset(); xl.setFreq (hzCur, sr); xr.setFreq (hzCur, sr);
        for (auto& z : apL) z = 0.0; for (auto& z : apR) z = 0.0;
        fadePos = 0.0f; wasActive = false; seenOff = false;
    }
    void startAtFullMix() noexcept { snap = true; }        // the chain fades the whole stage in
    bool isActive (int mode, float disp) const noexcept { return mode != 0 || disp > 1.0e-3f; }

    // l/r: in place; r may be nullptr (mono host: only the left chain runs). mode: 0 off, 1 I, 2 II, 3 I+II (9.75 Hz vibrato), 4 Ensemble (slow 3-phase).
    void process (float* l, float* r, int n, int mode, float mix, float disp, float xoverHz, const float* mixMod = nullptr) noexcept
    {
        const bool whole = ! (xoverHz > 0.0f); if (! whole) hzTarget = xoverHz;      // 0 Hz: no split, everything goes through the stage
        // Switching the stage on or off is a ~5 ms crossfade against the untouched input (the LR4 split shifts the phase, so a hard switch jumps).
        // The very first block after reset() has nothing to fade from and starts at full level.
        const bool want = isActive (mode, disp);
        if (! want && ! wasActive) { seenOff = true; return; }
        if (want && ! wasActive) { const bool midStream = seenOff; reset(); wasActive = true; fadePos = midStream ? -2.0f : 1.0f; }   // mid-stream: 10 ms warm-up first (longest chorus delay), so the delayed copy does not start with a step
        if (want) { lastMode = mode; lastDisp = disp; }
        else { mode = lastMode; disp = lastDisp; }                                       // fading out: keep the last sound
        const float fadeStep = (float) (1.0 / (0.005 * sr)) * (want ? 1.0f : -1.0f);
        const double rate1 = mode == 1 ? 0.513 : (mode == 2 ? 0.863 : (mode == 4 ? 0.55 : 9.75));               // Hz
        const double depthMs = mode == 3 ? 0.5 : 1.75, centreMs = 3.5;
        const double dInc = rate1 / sr;
        const float xoCoef = (float) (1.0 - std::exp (-16.0 / (0.0065 * sr))), mixCoef = (float) (1.0 - std::exp (-16.0 / (0.01 * sr)));   // per 16-sample grid step; 0.05 at 48 kHz as before, now sample-rate independent (Neon review)
        const double a[6] { fc (250.0), fc (600.0), fc (1400.0), fc (3200.0), fc (6500.0), fc (11000.0) };
        const double b[6] { fc (330.0), fc (800.0), fc (1900.0), fc (4300.0), fc (8200.0), fc (13000.0) };
        for (int i = 0; i < n; ++i)
        {
            if (! want && fadePos <= 0.0f) { wasActive = false; seenOff = true; break; }     // faded out: the rest of the block stays as it came in
            const float inL = l[i], inR = r != nullptr ? r[i] : 0.0f;
            if (count == 0) { hzCur += (hzTarget - hzCur) * xoCoef; xl.setFreq (hzCur, sr); xr.setFreq (hzCur, sr); const float tm = std::min (1.0f, std::max (0.0f, mix + (mixMod != nullptr ? mixMod[i] : 0.0f))); if (snap) { cmCur = tm; dispCur = disp; snap = false; } cmCur += (tm - cmCur) * mixCoef; dispCur += (disp - dispCur) * mixCoef; }
            count = (count + 1) & 15;
            float lo, hiL, hiR = 0.0f, loR = 0.0f;
            if (whole) { lo = 0.0f; hiL = l[i]; if (r != nullptr) hiR = r[i]; }
            else { xl.process (l[i], lo, hiL); if (r != nullptr) xr.process (r[i], loR, hiR); }
            float hl = hiL, hr = hiR;
            const float cm = cmCur, dsp = dispCur;
            if (dsp > 1.0e-3f)                                                          // dispersion: allpass chain, wet = disp
            {
                double xl2 = hiL, xr2 = hiR;
                for (int k = 0; k < 6; ++k)
                {
                    { const double y = a[k] * xl2 + apL[k]; apL[k] = xl2 - a[k] * y; xl2 = y; }
                    if (r != nullptr) { const double y = b[k] * xr2 + apR[k]; apR[k] = xr2 - b[k] * y; xr2 = y; }
                }
                hl = hiL + dsp * ((float) xl2 - hiL); hr = r != nullptr ? hiR + dsp * ((float) xr2 - hiR) : 0.0f;
            }
            if (mode != 0)
            {
                buf[0][wpos] = hl; if (r != nullptr) buf[1][wpos] = hr;
                const double ph = lfoPh;
                float wl, wr = 0.0f;
                if (mode == 4)      // ensemble: three taps per channel, 120 degrees apart on a slow sine (centre 7 ms, +-2.5 ms) plus a small fast one (+-0.25 ms, ~6 Hz); R is offset by 60 degrees
                {
                    constexpr double twoPi = 6.283185307179586;
                    const double fastS = std::sin (twoPi * fastPh);
                    wl = 0.0f;
                    for (int k = 0; k < 3; ++k) wl += readDelay (0, (7.0 + 2.5 * std::sin (twoPi * (ph + k / 3.0)) + 0.25 * fastS) * 0.001 * sr);
                    wl *= (1.0f / 3.0f);
                    if (r != nullptr) { for (int k = 0; k < 3; ++k) wr += readDelay (1, (7.0 + 2.5 * std::sin (twoPi * (ph + k / 3.0 + 1.0 / 6.0)) + 0.25 * fastS) * 0.001 * sr); wr *= (1.0f / 3.0f); }
                    fastPh += 6.1 / sr; fastPh -= std::floor (fastPh);
                }
                else
                {
                    const double tl = tri (ph), tr = tri (ph + 0.5);
                    wl = readDelay (0, (centreMs + depthMs * tl) * 0.001 * sr); wr = r != nullptr ? readDelay (1, (centreMs + depthMs * tr) * 0.001 * sr) : 0.0f;
                }
                hl = hl * (1.0f - 0.5f * cm) + wl * (0.5f * cm); hr = hr * (1.0f - 0.5f * cm) + wr * (0.5f * cm);
                lfoPh += dInc; lfoPh -= std::floor (lfoPh);
                if (++wpos >= size) wpos = 0;
            }
            l[i] = lo + hl;
            if (r != nullptr) r[i] = loR + hr;
            if (fadePos < 1.0f || fadeStep < 0.0f)
            {
                fadePos = std::min (1.0f, fadePos + fadeStep);
                const float c = std::max (0.0f, fadePos), w = c * c * (3.0f - 2.0f * c);
                l[i] = inL + (l[i] - inL) * w;
                if (r != nullptr) r[i] = inR + (r[i] - inR) * w;
            }
        }
    }

private:
    double fc (double hz) const noexcept { const double t = std::tan (3.14159265358979 * std::min (hz, 0.45 * sr) / sr); return (t - 1.0) / (t + 1.0); }
    static double tri (double p) noexcept { p -= std::floor (p); return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
    float readDelay (int ch, double delaySamples) const noexcept
    {
        double rp = (double) wpos - delaySamples; while (rp < 0.0) rp += (double) size;
        const size_t i1 = (size_t) rp % size; const float f = (float) (rp - std::floor (rp));
        const auto& b = buf[ch];
        const float p0 = b[(i1 + size - 1) % size], p1 = b[i1], p2 = b[(i1 + 1) % size], p3 = b[(i1 + 2) % size];
        const float c1 = 0.5f * (p2 - p0), c2 = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3, c3 = 0.5f * (p3 - p0) + 1.5f * (p1 - p2);
        return ((c3 * f + c2) * f + c1) * f + p1;
    }
    std::vector<float> buf[2];
    size_t size = 0, wpos = 0;
    double sr = 44100.0, lfoPh = 0.0, fastPh = 0.0, apL[6] {}, apR[6] {};
    float hzCur = 150.0f, hzTarget = 150.0f, cmCur = 0.0f, dispCur = 0.0f; int count = 0; bool wasActive = false, seenOff = false, snap = false; float fadePos = 0.0f, lastDisp = 0.0f; int lastMode = 0;
    Lr4 xl, xr;
};
}
