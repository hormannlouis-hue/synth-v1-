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
        os = std::make_unique<juce::dsp::Oversampling<float>> (1, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
        os->initProcessing ((size_t) kMaxBlock);
        driveCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * sr)));
        dcR = 1.0 - 6.283185307179586 * 5.0 / sr;
        reset();
    }
    void reset() noexcept { if (os) os->reset(); driveCur = 0.0f; dcX = dcY = 0.0; }
    float latencySamples() const noexcept { return os ? os->getLatencyInSamples() : 0.0f; }

    // oversampled = false is only for the aliasing comparison in the tests.
    void process (float* x, int n, float drive, int mode, bool oversampled = true) noexcept
    {
        while (n > 0)
        {
            const int m = std::min (n, kMaxBlock);
            float g[kMaxBlock], w[kMaxBlock];
            for (int i = 0; i < m; ++i)
            {
                driveCur += (drive - driveCur) * driveCoef;
                g[i] = 1.0f + 9.0f * driveCur;
                const float t = std::min (1.0f, driveCur / 0.03f);
                w[i] = t * t * (3.0f - 2.0f * t);                          // wet amount, smoothstep: 0 below drive ~0
            }
            if (oversampled)
            {
                float* ch[1] = { x };
                juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) m);
                auto up = os->processSamplesUp (blk);
                float* u = up.getChannelPointer (0);
                for (int j = 0; j < 2 * m; ++j)
                {
                    const int i = j >> 1; const float in = u[j];
                    u[j] = in + (shape (mode, in * g[i]) - in) * w[i];
                }
                os->processSamplesDown (blk);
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
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    double sr = 44100.0, dcR = 0.999, dcX = 0.0, dcY = 0.0;
    float driveCoef = 0.005f, driveCur = 0.0f;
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
inline constexpr int kNumEchoSyncs = (int) (sizeof (kEchoBeats) / sizeof (kEchoBeats[0]));
}
