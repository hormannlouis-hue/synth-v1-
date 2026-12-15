#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Wavetable.h"
#include <cmath>

namespace wts
{
struct Params
{
    float wtPos = 0.667f;   // 0..1 morph across frames
};

// Real-time safe: no allocation, no locks after construction. Control values are
// updated on a fixed global 32-sample grid so output is independent of host block size.
class SynthEngine
{
public:
    static constexpr int kControlPeriod = 32;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        voice = {};
        countdown = 0;
        wtCur = target.wtPos;
        pitchBend = 0.0f;
    }

    void setParams (const Params& p) noexcept { target = p; }

    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num) noexcept
    {
        if (num <= 0 || out.getNumChannels() == 0) return;
        float* left = out.getWritePointer (0, start);
        juce::FloatVectorOperations::clear (left, num);

        int pos = 0;
        for (const auto meta : midi)
        {
            const int t = juce::jlimit (0, num, meta.samplePosition);
            if (t > pos) { renderChunk (left + pos, t - pos); pos = t; }
            handleMidi (meta.data, meta.numBytes);
        }
        if (num > pos) renderChunk (left + pos, num - pos);

        for (int ch = 1; ch < out.getNumChannels(); ++ch)
            juce::FloatVectorOperations::copy (out.getWritePointer (ch, start), left, num);
    }

private:
    struct Voice
    {
        double phase = 0.0;
        float  fade = 0.0f;       // temporary declick gain (replaced by ADSR in step 4)
        bool   gate = false, active = false;
        int    note = -1;
        float  velocity = 0.0f;
    };

    static float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    void handleMidi (const juce::uint8* d, int n) noexcept
    {
        if (n < 1) return;
        const int type = d[0] & 0xF0;
        if (type == 0x90 && n >= 3 && d[2] > 0)
        {
            voice.note = d[1]; voice.velocity = (float) d[2] / 127.0f;
            voice.gate = true; voice.active = true; voice.phase = 0.0;   // deterministic retrigger
        }
        else if ((type == 0x80 || (type == 0x90 && n >= 3)) && n >= 2)
        {
            if (voice.note == d[1]) voice.gate = false;
        }
        else if (type == 0xE0 && n >= 3)
            pitchBend = ((float) (d[1] | (d[2] << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && n >= 3 && (d[1] == 120 || d[1] == 123))
            voice.gate = false;
    }

    void renderChunk (float* dst, int n) noexcept
    {
        while (n > 0)
        {
            if (countdown == 0)
            {
                const float next = wtCur + (target.wtPos - wtCur) * smoothCoef;
                wtStep = (next - wtCur) / (float) kControlPeriod;
                countdown = kControlPeriod;
            }
            const int m = juce::jmin (n, countdown);
            renderVoice (dst, m);
            dst += m; n -= m; countdown -= m;
        }
    }

    void renderVoice (float* dst, int m) noexcept
    {
        float wt = wtCur;
        if (voice.active)
        {
            const double inc = (double) midiToHz ((float) voice.note + 2.0f * pitchBend) / sr;
            const int level = wavetables.levelForIncrement (inc);
            const float fadeStep = (float) (1.0 / (0.003 * sr));
            for (int i = 0; i < m; ++i)
            {
                voice.fade = voice.gate ? juce::jmin (1.0f, voice.fade + fadeStep)
                                        : juce::jmax (0.0f, voice.fade - fadeStep);
                dst[i] += wavetables.readMorph (voice.phase, wt, level) * voice.fade * voice.velocity * 0.5f;
                voice.phase += inc; if (voice.phase >= 1.0) voice.phase -= 1.0;
                wt += wtStep;
            }
            if (! voice.gate && voice.fade <= 0.0f) voice.active = false;
        }
        else wt += wtStep * (float) m;
        wtCur = wt;
    }

    WavetableSet wavetables;
    Params target;
    Voice voice;
    double sr = 44100.0;
    float wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f;
    float smoothCoef = 0.2f;     // per 32-sample control tick (~ 5 ms at 44.1 kHz)
    int countdown = 0;
};
}
