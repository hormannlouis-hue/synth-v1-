#pragma once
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

    static float shape (int mode, float u) noexcept
    {
        switch (mode)
        {
            case 1:  { const float a = std::abs (u), a2 = a * a, a4 = a2 * a2; return u / std::pow (1.0f + a4 * a2, 1.0f / 6.0f); }
            case 2:  return std::sin (u * 1.5707963f);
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
        dcR = 1.0 - 6.283185307179586 * 5.0 / sr;
        reset();
    }
    void reset() noexcept
    {
        if (os2) os2->reset();
        if (os4) os4->reset();
        driveCur = 0.0f; tone1 = tone2 = 0.0f; toneLog = std::log2 (toneTarget); dcX = dcY = 0.0; padBuf.fill (0.0f); padPos = 0; lastFold = false;
    }
    float latencySamples() const noexcept { return os4 ? (float) lat4 : 0.0f; }
    // Tone: 12 dB/oct low-pass in front of the shaper (takes the fizz off before it is distorted); >= 19 kHz = off (bit-identical).
    void setTone (float hz) noexcept { toneTarget = std::max (200.0f, std::min (hz, 20000.0f)); }
    float latencySamples2x() const noexcept { return os2 ? os2->getLatencyInSamples() : 0.0f; }   // for the tests

    // Soft/Hard run at 2x, Fold (aliases badly) at 4x. force: 0 = automatic by mode, 1 = no oversampling, 2 = 2x, 4 = 4x
    // (1/2/4 only for the aliasing comparison in the tests; forced paths other than the automatic one are not latency-compensated).
    void process (float* x, int n, float drive, int mode, int force = 0) noexcept
    {
        const int factor = force != 0 ? force : (mode == 2 ? 4 : 2);
        const bool fold = factor == 4;
        if (force == 0 && fold != lastFold) { (fold ? os4 : os2)->reset(); padBuf.fill (0.0f); padPos = 0; lastFold = fold; }   // switching paths: start from clean filter state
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
            float g[kMaxBlock], w[kMaxBlock];
            for (int i = 0; i < m; ++i)
            {
                driveCur += (drive - driveCur) * driveCoef;
                g[i] = 1.0f + 9.0f * driveCur;
                const float t = std::min (1.0f, driveCur / 0.03f);
                w[i] = t * t * (3.0f - 2.0f * t);                          // wet amount, smoothstep: 0 below drive ~0
            }
            if (factor > 1)
            {
                float* ch[1] = { x };
                juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) m);
                auto& o = fold ? *os4 : *os2;
                auto up = o.processSamplesUp (blk);
                float* u = up.getChannelPointer (0);
                const int sh = fold ? 2 : 1;
                for (int j = 0; j < (m << sh); ++j)
                {
                    const int i = j >> sh; const float in = u[j];
                    u[j] = in + (shape (mode, in * g[i]) - in) * w[i];
                }
                o.processSamplesDown (blk);
                if (! fold && pad2 > 0 && force == 0)                       // equalise latency with the 4x path
                    for (int i = 0; i < m; ++i) { const float in = x[i]; x[i] = padBuf[(size_t) padPos]; padBuf[(size_t) padPos] = in; padPos = (padPos + 1) % pad2; }
            }
            else
                for (int i = 0; i < m; ++i) x[i] = x[i] + (shape (mode, x[i] * g[i]) - x[i]) * w[i];
            for (int i = 0; i < m; ++i)
            {
                const double in = (double) x[i], y = in - dcX + dcR * dcY;
                dcX = in; dcY = y; x[i] = (float) y;
            }
            x += m; n -= m;
        }
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
    double sr = 44100.0, dcR = 0.999, dcX = 0.0, dcY = 0.0;
    float driveCoef = 0.005f, driveCur = 0.0f;
    int lat4 = 0, pad2 = 0, padPos = 0; bool lastFold = false;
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
};

class Echo
{
public:
    static constexpr double kMaxSeconds = 4.0;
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
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0; counter = 0; lpState = hpState = 0.0f;
        mixCur = 0.0f; fbCur = target.feedback; lpCur = target.lpHz; hpCur = target.hpHz; timeCur = target.timeSec * (float) sr;
        updateCoefs();
    }
    void setParams (const EchoParams& p) noexcept { target = p; }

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

    void process (float* x, int n) noexcept
    {
        const float maxDelay = (float) (kMaxSeconds * sr) - 4.0f;
        for (int i = 0; i < n; ++i)
        {
            if (counter == 0) gridUpdate();
            counter = (counter + 1) % kGrid;
            const float tgt = std::min (std::max (target.timeSec * (float) sr, 4.0f), maxDelay);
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
            x[i] = in + d * mixCur;
        }
    }

private:
    void gridUpdate() noexcept
    {
        const float c = 1.0f - std::exp (-(float) kGrid / (0.01f * (float) sr));    // ~10 ms parameter smoothing
        mixCur += (target.mix - mixCur) * c; if (target.mix == 0.0f && mixCur < 1.0e-6f) mixCur = 0.0f;
        fbCur += (std::min (target.feedback, 0.95f) - fbCur) * c;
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
    int counter = 0;
};

// Tempo-sync divisions in beats (quarter notes); index 0 = free time.
inline constexpr float kEchoBeats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f };
// LFO tempo sync: length of one LFO cycle in quarter notes (index 0 = free running in Hz)
inline constexpr float kLfoBeats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f, 8.0f };
inline constexpr int kNumLfoSyncs = (int) (sizeof (kLfoBeats) / sizeof (kLfoBeats[0]));
inline float lfoHzFor (int sync, float freeHz, double bpm) noexcept
{
    const float beats = (sync > 0 && sync < kNumLfoSyncs) ? kLfoBeats[sync] : 0.0f;
    return beats > 0.0f ? (float) (bpm / 60.0) / beats : freeHz;
}
inline constexpr int kNumEchoSyncs = (int) (sizeof (kEchoBeats) / sizeof (kEchoBeats[0]));
}
