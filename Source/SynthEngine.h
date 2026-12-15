#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Wavetable.h"
#include "SvfFilter.h"
#include "Adsr.h"
#include <cmath>

namespace wts
{
struct Params
{
    float wtPos = 0.667f;      // 0..1 morph across frames
    int   filterMode = 0;      // 0 LP, 1 HP, 2 BP
    float cutoffHz = 12000.0f;
    float resonance = 0.2f;    // 0..1
    float filterEnvOct = 3.0f; // filter envelope depth in octaves (bipolar)
    EnvParams amp;             // 5 ms / 300 ms / 0.7 / 200 ms
    EnvParams flt { 0.001f, 0.4f, 0.2f, 0.3f };
};

// Real-time safe: no allocation, no locks after construction. All control values update on a
// fixed global 16-sample grid, so output is independent of the host's block size.
class SynthEngine
{
public:
    static constexpr int kControlPeriod = 16;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        smoothCoef = (float) (1.0 - std::exp (-(double) kControlPeriod / (0.005 * sr)));   // ~5 ms
        fastCoef = (float) std::exp (-6.9078 / (0.003 * sr));                                // steal fade
        reset();
    }

    void reset() noexcept
    {
        voice = {};
        countdown = 0;
        wtCur = wtBase = wtNext = target.wtPos;
        cutoffLog2Cur = std::log2 (std::max (target.cutoffHz, 10.0f));
        resCur = target.resonance;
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

        for (int i = 0; i < num; ++i) left[i] = softClip (left[i]);   // output can never exceed +-1

        for (int ch = 1; ch < out.getNumChannels(); ++ch)
            juce::FloatVectorOperations::copy (out.getWritePointer (ch, start), left, num);
    }

private:
    struct Voice
    {
        double phase = 0.0;
        bool   active = false;
        int    note = -1;
        float  velocity = 0.0f;
        Adsr   ampEnv, fltEnv;
        Svf    filter;
    };

    // Linear below 0.8, smooth knee up to a hard ceiling of 1.0 (tames resonance peaks).
    static float softClip (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 0.8f) return x;
        const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f);
        return x < 0.0f ? -y : y;
    }

    static float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    void setFilter (Voice& v) noexcept
    {
        const double oct = (double) cutoffLog2Cur + (double) target.filterEnvOct * (double) v.fltEnv.value();
        v.filter.setCoefficients (std::exp2 (oct), resonanceToDamping (resCur), sr);
    }

    void handleMidi (const juce::uint8* d, int n) noexcept
    {
        if (n < 1) return;
        const int type = d[0] & 0xF0;
        if (type == 0x90 && n >= 3 && d[2] > 0)
        {
            voice.note = d[1]; voice.velocity = (float) d[2] / 127.0f;
            voice.active = true; voice.phase = 0.0;
            voice.filter.reset();                       // deterministic retrigger
            voice.ampEnv.clearFast(); voice.ampEnv.gateOn(); voice.fltEnv.gateOn();
            setFilter (voice);
        }
        else if ((type == 0x80 || type == 0x90) && n >= 2)
        {
            if (voice.active && voice.note == d[1]) { voice.ampEnv.gateOff(); voice.fltEnv.gateOff(); }
        }
        else if (type == 0xE0 && n >= 3)
            pitchBend = ((float) (d[1] | (d[2] << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && n >= 3 && (d[1] == 120 || d[1] == 123))
        {
            voice.ampEnv.gateOff(); voice.fltEnv.gateOff();
            if (d[1] == 120) voice.ampEnv.fastRelease();
        }
    }

    void renderChunk (float* dst, int n) noexcept
    {
        while (n > 0)
        {
            if (countdown == 0) startTick();
            const int m = juce::jmin (n, countdown);
            renderVoice (dst, m, kControlPeriod - countdown);
            dst += m; n -= m; countdown -= m;
            if (countdown == 0) endTick();
        }
    }

    void startTick() noexcept
    {
        wtBase = wtCur;
        wtNext = wtCur + (target.wtPos - wtCur) * smoothCoef;
        wtStep = (wtNext - wtBase) / (float) kControlPeriod;
        cutoffLog2Cur += (std::log2 (std::max (target.cutoffHz, 10.0f)) - cutoffLog2Cur) * smoothCoef;
        resCur        += (target.resonance - resCur) * smoothCoef;
        ampCoef = AdsrCoefs::make (target.amp, sr);
        fltCoef = AdsrCoefs::make (target.flt, sr);
        if (voice.active) setFilter (voice);
        countdown = kControlPeriod;
    }

    void endTick() noexcept
    {
        wtCur = wtNext;
        // Retire only on the global control grid: independent of host block size.
        if (voice.active && voice.ampEnv.isIdle() && voice.filter.isQuiet())
            voice.active = false;
    }

    void renderVoice (float* dst, int m, int tickPos) noexcept
    {
        if (! voice.active) return;
        const double inc = (double) midiToHz ((float) voice.note + 2.0f * pitchBend) / sr;
        const int level = wavetables.levelForIncrement (inc);
        switch (target.filterMode)
        {
            case 1:  voiceLoop<Svf::Highpass> (dst, m, tickPos, inc, level); break;
            case 2:  voiceLoop<Svf::Bandpass> (dst, m, tickPos, inc, level); break;
            default: voiceLoop<Svf::Lowpass>  (dst, m, tickPos, inc, level); break;
        }
        voice.filter.sanitize();
    }

    template <Svf::Mode M>
    void voiceLoop (float* dst, int m, int tickPos, double inc, int level) noexcept
    {
        for (int i = 0; i < m; ++i)
        {
            const float wt  = wtBase + wtStep * (float) (tickPos + i);   // chunk-independent
            const float amp = voice.ampEnv.next (ampCoef, fastCoef);
            voice.fltEnv.next (fltCoef, fastCoef);
            const float osc = wavetables.readMorph (voice.phase, wt, level);
            dst[i] += voice.filter.template process<M> (osc * amp * voice.velocity * 0.5f);
            voice.phase += inc; if (voice.phase >= 1.0) voice.phase -= 1.0;
        }
    }

    WavetableSet wavetables;
    Params target;
    AdsrCoefs ampCoef, fltCoef;
    Voice voice;
    double sr = 44100.0;
    float wtBase = 0.667f, wtNext = 0.667f, wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f,
          cutoffLog2Cur = 13.5f, resCur = 0.2f, smoothCoef = 0.07f, fastCoef = 0.95f;
    int countdown = 0;
};
}
