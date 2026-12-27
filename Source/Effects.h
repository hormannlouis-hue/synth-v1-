#pragma once
#include "DcBlock.h"
#include "FxDirt.h"
// Effects behind the voice sum (stage 2): waveshaper distortion with 2x oversampling and tempo-synced echo.
// Real-time rules as everywhere: allocation only in prepare(); all state changes per sample or on the global 16-sample grid,
// so the output does not depend on the host's block size. Nothing here has been heard in FL Studio.
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace wts
{
// ------------------------------------------------------------------ distortion
// Modes: 0 soft (tanh), 1 hard (smooth high-order clip), 2 fold (sine wavefolder). All symmetric -> no DC from the shaper itself;
// a 5 Hz DC blocker follows anyway. The shaper runs at 2x the sample rate (own halfband FIR from juce::dsp::Oversampling),
// which has a fixed latency the processor reports to the host. drive = 0 passes the signal through unshaped.
class Distortion
{
public:
    static constexpr int kMaxBlock = 512;

    // Antiderivatives for ADAA: tanh -> log cosh (numerically safe form), sin(pi u / 2) -> -2/pi cos(pi u / 2)
    static float anti (int mode, float u) noexcept
    {
        if (mode == 2) return -0.63661977f * std::cos (u * 1.5707963f);
        const float a = std::abs (u); return a + std::log1p (std::exp (-2.0f * a)) - 0.6931472f;
    }

    static float shape (int mode, float u) noexcept
    {
        switch (mode)
        {
            case 1:  { const float a = std::abs (u), a2 = a * a, a4 = a2 * a2; return u / std::pow (1.0f + a4 * a2, 1.0f / 6.0f); }
            case 2:  return std::sin (u * 1.5707963f);
            case 3: case 4: case 5: case 6: case 7: case 8: return (float) DirtCurve::shape (mode - 3, (double) u);      // tube, tape, diode, sine folder, rectifier, zero crossing ("drive_ext")
            default: return std::tanh (u);
        }
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        os2 = std::make_unique<juce::dsp::Oversampling<float>> (1, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
        os4 = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
        os2->initProcessing ((size_t) kMaxBlock);
        os4->initProcessing ((size_t) kMaxBlock);
        // Both paths report the same latency to the host: the 2x path (Soft, Hard) is delayed by the difference.
        lat4 = (int) std::ceil (os4->getLatencyInSamples());
        pad2 = std::max (0, lat4 - (int) std::ceil (os2->getLatencyInSamples()));
        driveCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * sr)));
        toneCoef = (float) (1.0 - std::exp (-1.0 / (0.010 * sr)));
        envRel = (float) std::exp (-1.0 / (0.2 * sr)); msCoef = (float) (1.0 - std::exp (-1.0 / (0.05 * sr)));
        dc.prepare (sr);                                      // shared 10 Hz blocker
        reset();
    }
    void reset() noexcept
    {
        if (os2) os2->reset();
        if (os4) os4->reset();
        driveCur = baseCur = envIn = msIn = 0.0f; tone1 = tone2 = 0.0f; toneLog = std::log2 (toneTarget); dc.reset(); padBuf.fill (0.0f); padPos = 0; lastFold = false; st = {}; stX = {}; curMode = -1; curAa = xfAa = 0; xfLeft = 0; startedPath = false;
    }
    float latencySamples() const noexcept { return os4 ? (float) lat4 : 0.0f; }
    // Tone: 12 dB/oct low-pass in front of the shaper (takes the fizz off before it is distorted); >= 19 kHz = off (bit-identical).
    void setTone (float hz) noexcept { toneTarget = std::max (200.0f, std::min (hz, 20000.0f)); }
    // Character (Sound-Plan Paket 1): aa 0 = oversampling only (Fold 4x), 1 = first-order ADAA (Parker, Zavalishin, Le Bivic, DAFx 2016; own
    // implementation) at 2x also for Fold; bias 0..1 = asymmetry (even harmonics, DC removed statically and by the blocker); fb 0..0.8 = tanh-limited
    // feedback of the previous shaper output into its input (vocal fold timbre); comp 0..1 = auto-gain: wet * drive^(-0.5*comp).
    void setCharacter (int aa, float bias, float fb, float comp) noexcept
    { aaMode = aa > 0 ? 1 : 0; biasAmt = std::max (0.0f, std::min (bias, 1.0f)); fbAmt = std::max (0.0f, std::min (fb, 0.8f)); compAmt = std::max (0.0f, std::min (comp, 1.0f)); }
    // modes 9 and 10: two drawn curves, owned by whoever changes them. A curve that is in use never changes: the new one is made in the other place, and the mode goes over to that
    void setDrawn (const DrawnCurve* two) noexcept { drawn = two; }
    int fading() const noexcept { return xfLeft; }                       // samples until the last change of the mode is through
    float shapeOf (int mode, float u) const noexcept { return mode >= 9 ? (float) drawn[mode - 9].shape ((double) u) : shape (mode, u); }
    float latencySamples2x() const noexcept { return os2 ? os2->getLatencyInSamples() : 0.0f; }   // for the tests

    // Soft/Hard run at 2x, Fold (aliases badly) at 4x. force: 0 = automatic by mode, 1 = no oversampling, 2 = 2x, 4 = 4x
    // (1/2/4 only for the aliasing comparison in the tests; forced paths other than the automatic one are not latency-compensated).
    // driveMod (optional, per sample): added to the drive (clamped 0..1), the matrix target "distortion drive"
    void process (float* x, int n, float drive, int mode, int force = 0, const float* driveMod = nullptr) noexcept
    {
        // dist_aa moves Fold between its 4x and its 2x path, so there it is a change like that of the mode; Soft keeps its path and switches at once.
        // Mode change (Neon review part B): crossfade old and new mode over ~10 ms instead of switching hard. Same oversampling path: both shapers run on
        // the same up-sampled signal; different paths (Fold at 4x <-> Soft/Hard at 2x): both oversamplers run and their outputs are blended.
        if (force == 0)
        {
            if (curMode >= 0 && (mode != curMode || (aaMode != curAa && mode == 2)))
            { xfMode = curMode; xfAa = curAa; xfLeft = xfTotal = std::max (1, (int) (0.01 * sr)); stX = st; st = {}; startedPath = false; }
            curMode = mode; curAa = aaMode;
        }
        const bool xfOn0 = force == 0 && xfLeft > 0;
        auto foldOf = [&] (int md) { return md == 2 && aaMode == 0; };
        const bool foldNew = foldOf (mode);
        const int factor = force != 0 ? force : (foldNew ? 4 : 2);
        const bool fold = factor == 4;
        if (force == 0 && ! xfOn0 && fold != lastFold) { (fold ? os4 : os2)->reset(); padBuf.fill (0.0f); padPos = 0; lastFold = fold; }   // first call / path change without crossfade
        while (n > 0)
        {
            const int m = std::min (n, kMaxBlock);
            if (toneTarget < 19000.0f || toneLog < 14.2f)           // per-sample smoothed cutoff (log domain): independent of the block size
                for (int i = 0; i < m; ++i)
                {
                    toneLog += (std::log2 (toneTarget) - toneLog) * toneCoef;
                    if (toneLog >= 14.2f && toneTarget >= 19000.0f) { tone1 = tone2 = 0.0f; break; }   // reached "off"
                    const float gg = std::tan (3.14159265f * std::min (std::exp2 (toneLog), (float) (0.45 * sr)) / (float) sr), a = gg / (1.0f + gg);
                    float v = (x[i] - tone1) * a; const float y1 = v + tone1; tone1 = y1 + v; v = (y1 - tone2) * a; const float y2 = v + tone2; tone2 = y2 + v;
                    x[i] = y2;
                }
            float g[kMaxBlock], w[kMaxBlock], gc[kMaxBlock], tw[kMaxBlock];
            for (int i = 0; i < m; ++i)
            {
                driveCur += ((driveMod != nullptr ? std::min (1.0f, std::max (0.0f, drive + driveMod[i])) : drive) - driveCur) * driveCoef;
                g[i] = 1.0f + 9.0f * driveCur; gc[i] = compAmt > 0.0f ? std::pow (g[i], -0.5f * compAmt) : 1.0f;
                w[i] = wetOf (driveCur);                                   // wet amount, smoothstep: 0 below drive ~0
                baseCur += (drive - baseCur) * driveCoef;                  // the drive without the modulation
                envIn = std::max (std::abs (x[i]), envIn * envRel); msIn += (x[i] * x[i] - msIn) * msCoef;     // level in front of the shaper: peak (instant attack, 200 ms release) and mean square (50 ms)
                if (driveCur > baseCur + 1.0e-5f) gc[i] *= modGuard (mode, std::max (0.5f * envIn, std::sqrt (2.0f * msIn)), w[i], g[i], gc[i]);   // sine-equivalent amplitude; half the peak while the mean is still building up
                const float u = xfLeft > 0 ? 1.0f - (float) (xfLeft - i) / (float) xfTotal : 1.0f;     // weight of the new mode
                tw[i] = u <= 0.0f ? 0.0f : u >= 1.0f ? 1.0f : u * u * (3.0f - 2.0f * u);
            }
            const bool xf = force == 0 && xfLeft > 0;
            if (factor > 1)
            {
                const bool foldOld = xfMode == 2 && xfAa == 0;
                const bool crossPath = xf && foldOld != foldNew;
                float oldOut[kMaxBlock];
                if (crossPath)
                {
                    if (! startedPath) { (foldNew ? os4 : os2)->reset(); if (! foldNew) { padBuf.fill (0.0f); padPos = 0; } startedPath = true; lastFold = foldNew; }
                    std::copy (x, x + m, oldOut);
                    runPath (foldOld, xfMode, oldOut, m, g, gc, w, stX, nullptr, 0, nullptr, force, xfAa);
                }
                runPath (fold, mode, x, m, g, gc, w, st, xf && ! crossPath ? tw : nullptr, xfMode, xf && ! crossPath ? &stX : nullptr, force, aaMode);
                if (crossPath) for (int i = 0; i < m; ++i) if (tw[i] < 1.0f) x[i] = oldOut[i] + (x[i] - oldOut[i]) * tw[i];
            }
            else
                for (int i = 0; i < m; ++i) x[i] = x[i] + (shape (mode, x[i] * g[i] + 0.6f * biasAmt) - (biasAmt > 0.0f ? shape (mode, 0.6f * biasAmt) : 0.0f) - x[i]) * w[i];
            for (int i = 0; i < m; ++i) x[i] = (float) dc.process ((double) x[i]);
            if (xf) { xfLeft = std::max (0, xfLeft - m); }
            x += m; n -= m; if (driveMod != nullptr) driveMod += m;
        }
    }

private:
    static float wetOf (float drive) noexcept { const float t = std::min (1.0f, drive / 0.03f); return t * t * (3.0f - 2.0f * t); }
    // Drive added by the modulation matrix (macro "Grit"): a quiet signal sits in the linear part of the curve and would get up to 9x louder.
    // From the input level a this estimates how much louder the modulated setting is than the unmodulated one and holds that at +3 dB
    // (saturation adds up to 3 dB of RMS on top, so the loudness rise stays at about 6 dB). Signals that already saturate are left alone.
    float modGuard (int mode, float a, float wMod, float gMod, float gcMod) const noexcept
    {
        constexpr float kMaxRise = 1.41254f;                               // +3 dB
        a = std::max (a, 1.0e-5f);
        auto peakOut = [&] (float u) { return mode == 2 ? std::sin (std::min (u, 1.0f) * 1.5707963f) : std::abs (shapeOf (mode, u)); };
        const float wb = wetOf (baseCur), gb = 1.0f + 9.0f * baseCur, gcb = compAmt > 0.0f ? std::pow (gb, -0.5f * compAmt) : 1.0f;
        const float base = a * (1.0f - wb) + peakOut (gb * a) * gcb * wb, mod = a * (1.0f - wMod) + peakOut (gMod * a) * gcMod * wMod;
        return mod > kMaxRise * base ? kMaxRise * base / mod : 1.0f;
    }
    struct PathState { float argPrev = 0.0f, yPrev = 0.0f; DirtShaper dirt; };
    // One oversampled shaper pass over m samples, in place. blendW != nullptr: the old mode (oldMode, state stOld) runs alongside on the same
    // up-sampled signal and the wet signals are blended with blendW (weight of the new mode).
    void runPath (bool fold, int mode, float* x, int m, const float* g, const float* gc, const float* w, PathState& stA, const float* blendW, int oldMode, PathState* stOld, int force, int aaOn) noexcept
    {
        float* ch[1] = { x };
        juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) m);
        auto& o = fold ? *os4 : *os2;
        auto up = o.processSamplesUp (blk);
        float* u = up.getChannelPointer (0);
        const int sh = fold ? 2 : 1;
        const float b0 = 0.6f * biasAmt; auto zeroOf = [&] (int md) { return b0 != 0.0f || md >= 9 ? shapeOf (md, b0) : 0.0f; };
        const float zeroNew = zeroOf (mode), zeroOld = stOld != nullptr ? zeroOf (oldMode) : 0.0f;      // what the shaper makes of silence, the same for the whole run
        auto one = [&] (int md, PathState& s2, float in, float gi, float gci, float sb) noexcept
        {
            const bool adaa = aaOn == 1 && md != 1 && force == 0;       // Hard has no closed-form antiderivative here: oversampling only (the editor shows this)
            const float arg = in * gi + b0 + fbAmt * s2.yPrev;
            float y;
            if (md >= 3) y = (float) s2.dirt.run (md - 3, (double) arg, drawn);                    // always with antialiasing
            else if (adaa)
            {
                const float d = arg - s2.argPrev;
                y = std::abs (d) > 1.0e-4f ? (anti (md, arg) - anti (md, s2.argPrev)) / d : shape (md, 0.5f * (arg + s2.argPrev));
            }
            else y = shape (md, arg);
            s2.argPrev = arg; s2.yPrev = y;
            return (y - sb) * gci;
        };
        for (int j = 0; j < (m << sh); ++j)
        {
            const int i = j >> sh; const float in = u[j];
            float wet = one (mode, stA, in, g[i], gc[i], zeroNew);
            if (blendW != nullptr && stOld != nullptr && blendW[i] < 1.0f) { const float wo = one (oldMode, *stOld, in, g[i], gc[i], zeroOld); wet = wo + (wet - wo) * blendW[i]; }
            u[j] = in + (wet - in) * w[i];
        }
        o.processSamplesDown (blk);
        if (! fold && pad2 > 0 && force == 0)                       // equalise latency with the 4x path
            for (int i = 0; i < m; ++i) { const float in = x[i]; x[i] = padBuf[(size_t) padPos]; padBuf[(size_t) padPos] = in; padPos = (padPos + 1) % pad2; }
    }
    std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
    double sr = 44100.0; wts::DcBlocker dc;
    float driveCoef = 0.005f, driveCur = 0.0f, baseCur = 0.0f, envIn = 0.0f, envRel = 0.9999f, msIn = 0.0f, msCoef = 0.0004f;
    int lat4 = 0, pad2 = 0, padPos = 0; bool lastFold = false, startedPath = false;
    int curMode = -1, xfMode = 0, xfLeft = 0, xfTotal = 1; int curAa = 0, xfAa = 0; PathState st, stX;
    const DrawnCurve* drawn = nullptr; int aaMode = 0; float biasAmt = 0.0f, fbAmt = 0.0f, compAmt = 0.0f;
    float toneTarget = 20000.0f, toneLog = 14.288f, toneCoef = 0.002f, tone1 = 0.0f, tone2 = 0.0f;
    std::array<float, 128> padBuf {};
};

// Fixed integer delay (<= 127 samples), used to keep the sub oscillator aligned with the oversampled distortion path.
class SampleDelay
{
public:
    void setDelay (int d) noexcept { len = std::max (0, std::min (d, 127)); reset(); }
    void reset() noexcept { buf.fill (0.0f); pos = 0; }
    void process (float* x, int n) noexcept
    {
        if (len == 0) return;
        for (int i = 0; i < n; ++i) { const float in = x[i]; x[i] = buf[(size_t) pos]; buf[(size_t) pos] = in; pos = (pos + 1) % len; }
    }
private:
    std::array<float, 128> buf {}; int len = 0, pos = 0;
};

// ------------------------------------------------------------------ echo
struct EchoParams
{
    float mix = 0.0f;          // wet level 0..1 (dry stays at 1)
    float timeSec = 0.3f;      // delay time
    float feedback = 0.35f;    // 0..0.95
    float lpHz = 5000.0f;      // low-pass in the feedback path
    float hpHz = 100.0f;       // high-pass in the feedback path
    float timeScale = 1.0f;    // stereo offset: this channel's delay time = timeSec * timeScale (1 = unchanged)
};

class Echo
{
public:
    static constexpr double kMaxSeconds = 8.0;
    static constexpr int kGrid = 16;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (size_t) (kMaxSeconds * sr) + 8;
        buf.assign (size, 0.0f);
        timeCoef = (float) (1.0 - std::exp (-1.0 / (0.03 * sr)));
        reset();
    }
    void reset() noexcept
    {
        std::fill (buf.begin(), buf.end(), 0.0f); restart();
    }
    std::vector<float>& line() noexcept { return buf; }
    void restart() noexcept            // everything but the delay line itself
    {
        w = 0; counter = 0; lpState = hpState = 0.0f;
        mixCur = 0.0f; fbCur = target.feedback; lpCur = target.lpHz; hpCur = target.hpHz; timeCur = target.timeSec * target.timeScale * (float) sr;
        updateCoefs();
    }
    void setParams (const EchoParams& p) noexcept { target = p; }
    void startAtFullMix() noexcept { snap = true; }        // the chain fades the whole effect in, so its own stepwise glide of the mix is not wanted

    // Cubic (Catmull-Rom) read `delay` samples behind the write head.
    float readCubic (float delay) const noexcept
    {
        const float pos = (float) w - delay;
        const float fl = std::floor (pos);
        const float f = pos - fl;
        long i = (long) fl;
        const long n = (long) size;
        auto at = [&] (long k) { k %= n; if (k < 0) k += n; return buf[(size_t) k]; };
        const float p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2);
        const float c1 = 0.5f * (p2 - p0), c2 = p0 - 2.5f * p1 + 2.0f * p2 - 0.5f * p3, c3 = 0.5f * (p3 - p0) + 1.5f * (p1 - p2);
        return ((c3 * f + c2) * f + c1) * f + p1;
    }

    // duck (optional, per sample, 0..1): gain on the wet signal only (wet ducking while a note is active)
    // mixMod / fbMod (optional, per sample): added to the echo send and the feedback at each grid update (matrix target "echo send")
    void process (float* x, int n, const float* duck = nullptr, const float* mixMod = nullptr, const float* fbMod = nullptr, const float* timeMod = nullptr) noexcept
    {
        const float maxDelay = (float) (kMaxSeconds * sr) - 4.0f;
        for (int i = 0; i < n; ++i)
        {
            if (counter == 0) gridUpdate (mixMod != nullptr ? mixMod[i] : 0.0f, fbMod != nullptr ? fbMod[i] : 0.0f);
            counter = (counter + 1) % kGrid;
            const float tgt = std::min (std::max (target.timeSec * target.timeScale * (timeMod != nullptr && timeMod[i] != 0.0f ? std::exp2 (timeMod[i]) : 1.0f) * (float) sr, 4.0f), maxDelay);   // timeMod in octaves (matrix target "echo time")
            timeCur += (tgt - timeCur) * timeCoef;
            const float d = readCubic (timeCur);
            // feedback path: low-pass, then high-pass, then a soft limit so it can never run away
            lpState += lpA * (d - lpState);
            const float lp = lpState;
            hpState += hpA * (lp - hpState);
            const float fbSig = lp - hpState;
            const float in = x[i];
            buf[w] = in + std::tanh (fbSig * fbCur);
            if (++w == size) w = 0;
            x[i] = in + d * mixCur * (duck != nullptr ? duck[i] : 1.0f);
        }
    }

    // Ping-pong: the (mono-summed) input enters the left line only; each line's filtered feedback feeds the OTHER line, so the repeats
    // alternate L, R, L, ... Both objects must have the same parameters; they are advanced together, one sample at a time.
    static void processPingPong (Echo& a, Echo& b, float* l, float* r, int n, const float* duck = nullptr, const float* mixMod = nullptr, const float* fbMod = nullptr, const float* timeMod = nullptr) noexcept
    {
        const float maxDelay = (float) (kMaxSeconds * a.sr) - 4.0f;
        for (int i = 0; i < n; ++i)
        {
            if (a.counter == 0) { a.gridUpdate (mixMod != nullptr ? mixMod[i] : 0.0f, fbMod != nullptr ? fbMod[i] : 0.0f); b.gridUpdate (mixMod != nullptr ? mixMod[i] : 0.0f, fbMod != nullptr ? fbMod[i] : 0.0f); }
            a.counter = (a.counter + 1) % kGrid; b.counter = a.counter;
            const float tm = timeMod != nullptr && timeMod[i] != 0.0f ? std::exp2 (timeMod[i]) : 1.0f;
            Echo* e[2] = { &a, &b }; float d[2], fb[2];
            for (int k = 0; k < 2; ++k)
            {
                Echo& x = *e[k];
                const float tgt = std::min (std::max (x.target.timeSec * x.target.timeScale * tm * (float) x.sr, 4.0f), maxDelay);
                x.timeCur += (tgt - x.timeCur) * x.timeCoef;
                d[k] = x.readCubic (x.timeCur);
                x.lpState += x.lpA * (d[k] - x.lpState); x.hpState += x.hpA * (x.lpState - x.hpState);
                fb[k] = x.lpState - x.hpState;
            }
            const float in = 0.5f * (l[i] + r[i]), dk = duck != nullptr ? duck[i] : 1.0f;
            a.buf[a.w] = in + std::tanh (fb[1] * a.fbCur);
            b.buf[b.w] = std::tanh (fb[0] * b.fbCur);
            if (++a.w == a.size) a.w = 0; if (++b.w == b.size) b.w = 0;
            l[i] += d[0] * a.mixCur * dk; r[i] += d[1] * b.mixCur * dk;
        }
    }

private:
    void gridUpdate (float mixAdd, float fbAdd) noexcept
    {
        const float c = 1.0f - std::exp (-(float) kGrid / (0.01f * (float) sr));    // ~10 ms parameter smoothing
        const float tMix = std::max (0.0f, target.mix + mixAdd);
        if (snap) { mixCur = tMix; snap = false; }
        mixCur += (tMix - mixCur) * c; if (tMix == 0.0f && mixCur < 1.0e-6f) mixCur = 0.0f;
        fbCur += (std::max (0.0f, std::min (target.feedback + fbAdd, 0.95f)) - fbCur) * c;
        lpCur += (target.lpHz - lpCur) * c; hpCur += (target.hpHz - hpCur) * c;
        updateCoefs();
    }
    void updateCoefs() noexcept
    {
        lpA = 1.0f - std::exp (-6.2831853f * std::min (lpCur, 0.45f * (float) sr) / (float) sr);
        hpA = 1.0f - std::exp (-6.2831853f * std::max (hpCur, 5.0f) / (float) sr);   // hpState = one-pole low-pass of the signal; x - lp = high-pass
    }

    std::vector<float> buf; size_t size = 1, w = 0;
    double sr = 44100.0;
    EchoParams target;
    float timeCoef = 0.001f, timeCur = 1000.0f, mixCur = 0.0f, fbCur = 0.35f, lpCur = 5000.0f, hpCur = 100.0f, lpA = 0.5f, hpA = 0.01f, lpState = 0.0f, hpState = 0.0f;
    int counter = 0; bool snap = false;
};

// Tempo-sync divisions in beats (quarter notes); index 0 = free time.
inline constexpr float kEchoBeats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f };
// LFO tempo sync: length of one LFO cycle in quarter notes (index 0 = free running in Hz)
inline constexpr float kLfoBeats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
inline constexpr int kNumLfoSyncs = (int) (sizeof (kLfoBeats) / sizeof (kLfoBeats[0]));
inline float lfoHzFor (int sync, float freeHz, double bpm) noexcept
{
    const float beats = (sync > 0 && sync < kNumLfoSyncs) ? kLfoBeats[sync] : 0.0f;
    return beats > 0.0f ? (float) (bpm / 60.0) / beats : freeHz;
}
inline constexpr int kNumEchoSyncs = (int) (sizeof (kEchoBeats) / sizeof (kEchoBeats[0]));
}
