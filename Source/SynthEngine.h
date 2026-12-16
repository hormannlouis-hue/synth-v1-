#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Wavetable.h"
#include "SvfFilter.h"
#include "Adsr.h"
#include <array>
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
    float drive = 0.0f;        // 0..1 tanh saturation of the voice sum; 0 = bypassed (bit-identical to no stage)
    EnvParams amp;             // 5 ms / 300 ms / 0.7 / 200 ms
    EnvParams flt { 0.001f, 0.4f, 0.2f, 0.3f };
};

// Real-time safe: no allocation, no locks after construction. All control values update on a
// fixed global 16-sample grid, so output is independent of the host's block size.
class SynthEngine
{
public:
    static constexpr int kControlPeriod = 16;
    static constexpr int kNumVoices = 8;
    static constexpr float kVoiceGain = 0.3f;
    // Stage 1b level control (all unheard; each can be switched off on its own):
    static constexpr float kResComp = 1.0f;           // LP/HP output * sqrt(k/sqrt2) = 1/sqrt(Q/Q0) (Q0 = 0.707); 0 = off, 1 = full square-root rule
    static constexpr bool  kDcBlock = true;           // 1-pole DC blocker behind the voice sum
    static constexpr double kDcHz = 5.0;
    static constexpr double kCutoffSmoothSec = 0.012; // cutoff glides multiplicatively (log domain) over ~12 ms

    // Linear below 0.8, smooth knee up to a hard ceiling of 1.0 (tames resonance peaks).
    static float softClip (float x) noexcept
    {
        if (! std::isfinite (x)) return 0.0f;                          // never pass NaN/inf on to the host
        const float a = std::abs (x);
        if (a <= 0.8f) return x;
        const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f);
        return x < 0.0f ? -y : y;
    }

    // Read-only introspection for tests: is `note` currently sounding (not merely queued behind a steal)?
    bool isNoteSounding (int note) const noexcept { for (auto& v : voices) if (v.active && ! v.pending && v.note == note) return true; return false; }

    int activeVoices() const noexcept { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        smoothCoef = (float) (1.0 - std::exp (-(double) kControlPeriod / (0.005 * sr)));   // ~5 ms
        cutoffCoef = (float) (1.0 - std::exp (-(double) kControlPeriod / (kCutoffSmoothSec * sr)));
        dcR = 1.0 - 6.283185307179586 * kDcHz / sr;
        fastCoef = (float) std::exp (-6.9078 / (0.003 * sr));                                // steal fade
        velCoef = (float) (1.0 - std::exp (-1.0 / (0.0025 * sr)));                           // 2.5 ms velocity smoothing
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices) v = {};
        ageCounter = 0;
        countdown = 0;
        wtCur = wtBase = wtNext = target.wtPos;
        cutoffLog2Cur = std::log2 (std::max (target.cutoffHz, 10.0f));
        resCur = target.resonance;
        pitchBend = bendCur = bendPrev = 0.0f;
        envOctCur = target.filterEnvOct;
        driveCur = target.drive;
        sustainPedal = false;
        dcX = dcY = 0.0;
    }

    void setParams (const Params& p) noexcept { target = p; }

    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num) noexcept
    {
        if (num <= 0 || out.getNumChannels() == 0)
        {
            // Hosts may send MIDI with numSamples == 0 (transport stop, FL "reset"): never drop it.
            for (const auto meta : midi) handleMidi (meta.data, meta.numBytes);
            return;
        }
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
        bool   active = false, gate = false, pending = false, sustained = false, pendingSustained = false;
        int    note = -1, pendingNote = -1;
        float  velocity = 0.0f, velSmooth = 0.0f, pendingVel = 0.0f;
        unsigned age = 0;
        Adsr   ampEnv, fltEnv;
        Svf    filter;
    };

    static float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    void setFilter (Voice& v) noexcept
    {
        const double oct = (double) cutoffLog2Cur + (double) envOctCur * (double) v.fltEnv.value();
        v.filter.setCoefficients (std::exp2 (oct), resonanceToDamping (resCur), sr);
    }

    // --- note allocation -------------------------------------------------------------
    void beginNote (Voice& v, int note, float vel, bool fresh) noexcept
    {
        v.note = note; v.velocity = vel; v.gate = true; v.pending = false; v.active = true; v.sustained = false;
        v.age = ++ageCounter;
        if (fresh) { v.phase = 0.0; v.filter.reset(); v.ampEnv.reset(); v.fltEnv.reset(); v.velSmooth = vel; }   // otherwise velSmooth ramps (no click on same-key retrigger)
        v.ampEnv.clearFast();
        v.ampEnv.gateOn(); v.fltEnv.gateOn();
        setFilter (v);
    }

    // Stolen voice has faded to (almost) silence: start the queued note. The amp envelope
    // keeps its tiny current value, so there is no discontinuity.
    void beginPending (Voice& v) noexcept
    {
        v.phase = 0.0; v.filter.reset(); v.fltEnv.reset();
        beginNote (v, v.pendingNote, v.pendingVel, false);
        v.velSmooth = v.velocity;                           // voice is silent here, no ramp needed
        if (v.pendingSustained) { v.sustained = true; v.pendingSustained = false; }   // key was released while pedal down
    }

    void noteOn (int note, float vel) noexcept
    {
        for (auto& v : voices)                                    // same key again: retrigger in place
            if (v.active && ! v.pending && v.note == note) { beginNote (v, note, vel, false); return; }
        for (auto& v : voices)                                    // free voice
            if (! v.active) { beginNote (v, note, vel, true); return; }

        Voice* victim = nullptr;                                  // steal: quietest releasing voice,
        for (auto& v : voices)                                    // else oldest held voice
            if (! v.pending && ! v.gate && (victim == nullptr || v.ampEnv.value() < victim->ampEnv.value()))
                victim = &v;
        if (victim == nullptr)
            for (auto& v : voices)
                if (! v.pending && (victim == nullptr || v.age < victim->age)) victim = &v;
        if (victim == nullptr)                                    // everything already waiting: replace oldest request
            for (auto& v : voices)
                if (victim == nullptr || v.age < victim->age) victim = &v;

        victim->pendingNote = note; victim->pendingVel = vel; victim->pendingSustained = false;
        victim->age = ++ageCounter;                               // newest request: the next salvo note takes another slot
        if (! victim->pending)
        {
            victim->pending = true; victim->gate = false;
            victim->ampEnv.fastRelease(); victim->fltEnv.gateOff();
        }
    }

    void releaseVoice (Voice& v) noexcept
    {
        v.gate = false; v.sustained = false;
        v.ampEnv.gateOff(); v.fltEnv.gateOff();
    }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices)
        {
            if (v.pending && v.pendingNote == note)
            {
                if (sustainPedal) v.pendingSustained = true;               // pedal keeps it: sounds once the slot is free
                else v.pending = false;                                    // released before it ever sounded
            }
            if (v.active && v.gate && ! v.sustained && v.note == note)
            {
                if (sustainPedal) v.sustained = true;                      // hold until pedal up
                else releaseVoice (v);
            }
        }
    }

    void setSustainPedal (bool down) noexcept
    {
        sustainPedal = down;
        if (! down)
            for (auto& v : voices)
            {
                if (v.sustained) releaseVoice (v);
                if (v.pending && v.pendingSustained) { v.pending = false; v.pendingSustained = false; }   // key was already up
            }
    }

    void handleMidi (const juce::uint8* d, int n) noexcept
    {
        if (n < 1) return;
        const int type = d[0] & 0xF0;
        if (type == 0x90 && n >= 3 && d[2] > 0)
            noteOn (d[1], (float) d[2] / 127.0f);
        else if ((type == 0x80 || type == 0x90) && n >= 2)
            noteOff (d[1]);
        else if (type == 0xE0 && n >= 3)
            pitchBend = ((float) (d[1] | (d[2] << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && n >= 3)
        {
            if (d[1] == 64)  setSustainPedal (d[2] >= 64);
            else if (d[1] == 121) { pitchBend = 0.0f; setSustainPedal (false); }          // reset all controllers
            else if (d[1] == 120 || d[1] == 123)                                           // all sound / all notes off
            {
                for (auto& v : voices)
                {
                    v.pending = false; v.pendingSustained = false;
                    releaseVoice (v);
                    if (d[1] == 120) v.ampEnv.fastRelease();
                }
            }
        }
    }

    void renderChunk (float* dst, int n) noexcept
    {
        while (n > 0)
        {
            if (countdown == 0) startTick();
            const int m = juce::jmin (n, countdown);
            for (auto& v : voices) renderVoice (v, dst, m, kControlPeriod - countdown);
            if constexpr (kDcBlock)
                for (int i = 0; i < m; ++i)
                {
                    const double x = (double) dst[i], y = x - dcX + dcR * dcY;
                    dcX = x; dcY = y; dst[i] = (float) y;
                }
            if (driveCur > 1.0e-4f)                                   // stateless per-sample shaper, gain constant within a tick
            {
                const float g = 1.0f + 9.0f * driveCur;
                for (int i = 0; i < m; ++i) dst[i] = std::tanh (g * dst[i]);
            }
            dst += m; n -= m; countdown -= m;
            if (countdown == 0) endTick();
        }
    }

    void startTick() noexcept
    {
        wtBase = wtCur;
        wtNext = wtCur + (target.wtPos - wtCur) * smoothCoef;
        wtStep = (wtNext - wtBase) / (float) kControlPeriod;
        cutoffLog2Cur += (std::log2 (std::max (target.cutoffHz, 10.0f)) - cutoffLog2Cur) * cutoffCoef;
        resCur        += (target.resonance - resCur) * smoothCoef;
        envOctCur     += (target.filterEnvOct - envOctCur) * smoothCoef;   // depth and bend glide like the other controls
        bendPrev       = bendCur;
        bendCur       += (pitchBend - bendCur) * smoothCoef;
        driveCur      += (target.drive - driveCur) * smoothCoef;
        ampCoef = AdsrCoefs::make (target.amp, sr);
        fltCoef = AdsrCoefs::make (target.flt, sr);
        for (auto& v : voices) if (v.active) setFilter (v);
        countdown = kControlPeriod;
    }

    void endTick() noexcept
    {
        wtCur = wtNext;
        // Retire only on the global control grid: independent of host block size.
        for (auto& v : voices)
            if (v.active && ! v.pending && v.ampEnv.isIdle())      // VCA is after the filter: idle env == silent voice
                v.active = false;
    }

    void renderVoice (Voice& v, float* dst, int m, int tickPos) noexcept
    {
        if (! v.active) return;
        switch (target.filterMode)
        {
            case 1:  voiceLoop<Svf::Highpass> (v, dst, m, tickPos); break;
            case 2:  voiceLoop<Svf::Bandpass> (v, dst, m, tickPos); break;
            default: voiceLoop<Svf::Lowpass>  (v, dst, m, tickPos); break;
        }
        v.filter.sanitize();
    }

    double incrementFor (const Voice& v, float bend) const noexcept
    {
        return (double) midiToHz ((float) v.note + 2.0f * bend) / sr;
    }

    template <Svf::Mode M>
    void voiceLoop (Voice& v, float* dst, int m, int tickPos) noexcept
    {
        // Phase increment ramps linearly over the control tick (bendPrev -> bendCur): no pitch stairs, and still a pure function
        // of the tick grid, so block-size independent. Mip levels are chosen per tick from the tick's end increment.
        double incA = incrementFor (v, bendPrev), incB = incrementFor (v, bendCur);
        WavetableSet::Mip mip = wavetables.mipFor (incB);
        bool mute = incB >= 0.5;                                          // fundamental at/above Nyquist: nothing to play
        double incStep = (incB - incA) / (double) kControlPeriod;
        const float resGain = (kResComp > 0.0f && M != Svf::Bandpass)
            ? (float) std::pow (resonanceToDamping (resCur) / 1.41421356, 0.5 * (double) kResComp) : 1.0f;   // constant within a tick
        for (int i = 0; i < m; ++i)
        {
            const float wt  = wtBase + wtStep * (float) (tickPos + i);   // chunk-independent
            const float amp = v.ampEnv.next (ampCoef, fastCoef);
            v.fltEnv.next (fltCoef, fastCoef);
            if (v.pending && amp < 1.0e-4f)                               // stolen voice is silent: start new note
            {
                beginPending (v);
                incA = incrementFor (v, bendPrev); incB = incrementFor (v, bendCur);
                incStep = (incB - incA) / (double) kControlPeriod;
                mip = wavetables.mipFor (incB);
                mute = incB >= 0.5;
            }
            const float osc = mute ? 0.0f : wavetables.readMorphMip (v.phase, wt, mip);
            v.velSmooth += (v.velocity - v.velSmooth) * velCoef;
            dst[i] += v.filter.template process<M> (osc) * (amp * v.velSmooth * kVoiceGain * resGain);   // OSC -> FILTER -> VCA
            v.phase += (incA + incStep * (double) (tickPos + i)); v.phase -= std::floor (v.phase);                  // stays in [0,1) even for inc >= 1
        }
    }

    WavetableSet wavetables;
    Params target;
    AdsrCoefs ampCoef, fltCoef;
    std::array<Voice, kNumVoices> voices;
    unsigned ageCounter = 0;
    bool sustainPedal = false;
    double sr = 44100.0;
    float wtBase = 0.667f, wtNext = 0.667f, wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f, bendCur = 0.0f, bendPrev = 0.0f, envOctCur = 3.0f, driveCur = 0.0f,
          cutoffLog2Cur = 13.5f, resCur = 0.2f, smoothCoef = 0.07f, cutoffCoef = 0.05f, fastCoef = 0.95f, velCoef = 0.009f;
    double dcR = 0.999, dcX = 0.0, dcY = 0.0;
    int countdown = 0;
};
}
