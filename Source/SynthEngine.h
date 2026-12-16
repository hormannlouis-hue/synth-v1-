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
    int   voiceMode = 0;       // 0 poly, 1 mono (retriggers), 2 legato (overlapping notes glide, envelopes keep running)
    float glideSec = 0.0f;     // portamento time constant (mono/legato only); 0 = off
    int   unison = 1;          // 1..kMaxUnison oscillators per voice, summed with 1/sqrt(N)
    float detuneCents = 0.0f;  // unison spread: outermost oscillators are +-detune cents
    float subLevel = 0.0f;     // 0..1 sub oscillator level (0 = off, bit-identical to no sub)
    int   subWave = 0;         // 0 sine, 1 square (PolyBLEP)
    int   subOctDown = 1;      // 1 or 2 octaves below the voice pitch
    bool  subBypass = false;   // true: sub goes to the separate sub output (the host/processor mixes it behind the distortion)
    int   lfoDest = 0;         // 0 off, 1 cutoff (+-2 oct at depth 1), 2 pitch (+-2 semitones), 3 wavetable position (+-0.5)
    int   lfoShape = 0;        // 0 sine, 1 triangle, 2 square, 3 saw down
    float lfoHz = 2.0f;        // already resolved from free rate or tempo sync by the caller
    float lfoDepth = 0.0f;     // 0..1
    float accentAmt = 0.0f;    // 0..1 (default off: otherwise every hard-played key would open the filter): notes played with velocity >= kAccentVel open the cutoff by accentAmt * 3 octaves (accent filter, 303 style)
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
    static constexpr int kMaxUnison = 4;
    static constexpr float kAccentVel = 112.0f / 127.0f;   // sequencer accent = velocity 120; bass 100, stabs 80, normal melody 88
    static constexpr int kMaxHeld = 16;
    static constexpr float kVoiceGain = 0.3f;
    // Stage 1b level control (all unheard; each can be switched off on its own):
    static constexpr float kResComp = 0.5f;           // LP/HP output * sqrt(k/sqrt2) = 1/sqrt(Q/Q0) (Q0 = 0.707); 0 = off, 1 = full square-root rule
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
        pitchBend = bendSm = bendCur = bendPrev = 0.0f;
        lfoPhase = 0.0; lfoSm = 0.0f; lfoAmtCut = lfoAmtPit = lfoAmtWt = 0.0f; lfoCutOct = 0.0f; lfoWtPrev = 0.0f; subLevelCur = target.subLevel; subWaveCur = (float) target.subWave;
        envOctCur = target.filterEnvOct;
        driveCur = target.drive;
        nHeld = 0; detuneCur = target.detuneCents;
        sustainPedal = false;
        dcX = dcY = 0.0;
    }

    void setParams (const Params& p) noexcept { target = p; }

    void lfoRestart() noexcept { lfoPhase = 0.0; lfoSm = 0.0f; }   // transport start; the phase otherwise free-runs on the control grid

    // subOut: optional buffer of >= num samples. With params.subBypass the sub oscillators are written there instead of into `out`
    // (and `out` stays free of them); otherwise they are mixed into `out` and subOut is cleared.
    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num, float* subOut = nullptr) noexcept
    {
        if (num <= 0 || out.getNumChannels() == 0)
        {
            // Hosts may send MIDI with numSamples == 0 (transport stop, FL "reset"): never drop it.
            for (const auto meta : midi) handleMidi (meta.data, meta.numBytes);
            return;
        }
        float* left = out.getWritePointer (0, start);
        juce::FloatVectorOperations::clear (left, num);
        if (subOut != nullptr) juce::FloatVectorOperations::clear (subOut, num);
        float* const subSep = (subOut != nullptr && target.subBypass) ? subOut : nullptr;

        int pos = 0;
        for (const auto meta : midi)
        {
            const int t = juce::jlimit (0, num, meta.samplePosition);
            if (t > pos) { renderChunk (left + pos, subSep != nullptr ? subSep + pos : nullptr, t - pos); pos = t; }
            handleMidi (meta.data, meta.numBytes);
        }
        if (num > pos) renderChunk (left + pos, subSep != nullptr ? subSep + pos : nullptr, num - pos);

        for (int i = 0; i < num; ++i) left[i] = softClip (left[i]);   // output can never exceed +-1

        for (int ch = 1; ch < out.getNumChannels(); ++ch)
            juce::FloatVectorOperations::copy (out.getWritePointer (ch, start), left, num);
    }

private:
    struct Voice
    {
        double phase = 0.0, subPhase = 0.0;
        bool   active = false, gate = false, pending = false, sustained = false, pendingSustained = false;
        int    note = -1, pendingNote = -1;
        float  velocity = 0.0f, velSmooth = 0.0f, pendingVel = 0.0f;
        float  accent = 0.0f, accentCur = 0.0f;         // accent flag of the sounding note (0/1) and its smoothed value
        float  pitchCur = 0.0f, pitchPrev = 0.0f;       // sounding pitch in semitones (glides towards `note` in mono/legato)
        double uphase[kMaxUnison - 1] {};
        unsigned age = 0;
        Adsr   ampEnv, fltEnv;
        Svf    filter;
    };

    // Band-limiting residual for a step at phase 0 (t in [0,1), dt = phase increment): two-sample parabola.
    static float polyBlep (double t, double dt) noexcept
    {
        if (t < dt)        { const double x = t / dt;        return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt)  { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }

    static float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    void setFilter (Voice& v) noexcept
    {
        const double oct = (double) cutoffLog2Cur + (double) lfoCutOct + (double) (v.accentCur * target.accentAmt * 3.0f) + (double) envOctCur * (double) v.fltEnv.value();
        v.filter.setCoefficients (std::exp2 (oct), resonanceToDamping (resCur), sr);
    }

    // --- note allocation -------------------------------------------------------------
    void beginNote (Voice& v, int note, float vel, bool fresh) noexcept
    {
        v.note = note; v.velocity = vel; v.accent = vel >= kAccentVel ? 1.0f : 0.0f; v.gate = true; v.pending = false; v.active = true; v.sustained = false;
        v.age = ++ageCounter;
        v.pitchCur = v.pitchPrev = (float) note;
        if (fresh) { v.accentCur = v.accent; v.phase = 0.0; v.subPhase = 0.0; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = 0.2137 * (u + 1); v.filter.reset(); v.ampEnv.reset(); v.fltEnv.reset(); v.velSmooth = vel; }   // otherwise velSmooth ramps (no click on same-key retrigger)
        v.ampEnv.clearFast();
        v.ampEnv.gateOn(); v.fltEnv.gateOn();
        setFilter (v);
    }

    // Stolen voice has faded to (almost) silence: start the queued note. The amp envelope
    // keeps its tiny current value, so there is no discontinuity.
    void beginPending (Voice& v) noexcept
    {
        v.phase = 0.0; v.subPhase = 0.0; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = 0.2137 * (u + 1);
        v.filter.reset(); v.fltEnv.reset();
        beginNote (v, v.pendingNote, v.pendingVel, false);
        v.velSmooth = v.velocity;                           // voice is silent here, no ramp needed
        if (v.pendingSustained) { v.sustained = true; v.pendingSustained = false; }   // key was released while pedal down
    }

    // --- mono / legato with a note stack --------------------------------------------------
    void removeHeld (int note) noexcept
    {
        for (int i = 0; i < nHeld; ++i)
            if (held[i].note == note) { for (int j = i; j < nHeld - 1; ++j) held[j] = held[j + 1]; --nHeld; return; }
    }

    void takeNote (Voice& v, int note, float vel, bool retrigger) noexcept
    {
        v.pending = false; v.pendingSustained = false;
        if (retrigger || ! (v.active && v.gate))
        {
            const bool wasSounding = v.active;
            const float oldPitch = v.pitchCur;
            beginNote (v, note, vel, ! wasSounding);
            if (wasSounding && target.glideSec > 0.0005f) v.pitchCur = v.pitchPrev = oldPitch;   // glide from where we are
        }
        else { v.note = note; v.velocity = vel; v.accent = vel >= kAccentVel ? 1.0f : 0.0f; v.age = ++ageCounter; v.sustained = false; }        // legato: envelopes keep running
    }

    void monoNoteOn (int note, float vel) noexcept
    {
        removeHeld (note);
        if (nHeld == kMaxHeld) { for (int j = 0; j < nHeld - 1; ++j) held[j] = held[j + 1]; --nHeld; }
        held[nHeld++] = { note, vel };
        takeNote (voices[0], note, vel, target.voiceMode == 1);
    }

    void monoNoteOff (int note) noexcept
    {
        removeHeld (note);
        Voice& v = voices[0];
        if (! v.active || v.note != note || ! v.gate || v.sustained) return;      // a held key that is not sounding: nothing to do
        if (sustainPedal) { v.sustained = true; return; }
        if (nHeld > 0) takeNote (v, held[nHeld - 1].note, held[nHeld - 1].vel, target.voiceMode == 1);   // back to the previous key
        else releaseVoice (v);
    }

    void noteOn (int note, float vel) noexcept
    {
        if (target.voiceMode != 0) { monoNoteOn (note, vel); return; }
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
        if (target.voiceMode != 0) { monoNoteOff (note); return; }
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
                nHeld = 0;
                for (auto& v : voices)
                {
                    v.pending = false; v.pendingSustained = false;
                    releaseVoice (v);
                    if (d[1] == 120) v.ampEnv.fastRelease();
                }
            }
        }
    }

    void renderChunk (float* dst, float* sub, int n) noexcept
    {
        while (n > 0)
        {
            if (countdown == 0) startTick();
            const int m = juce::jmin (n, countdown);
            for (auto& v : voices) renderVoice (v, dst, sub, m, kControlPeriod - countdown);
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
            dst += m; if (sub != nullptr) sub += m; n -= m; countdown -= m;
            if (countdown == 0) endTick();
        }
    }

    void startTick() noexcept
    {
        // LFO (global, on the control grid; each destination's amount is smoothed so switching the destination does not click)
        {
            lfoPhase += (double) target.lfoHz * kControlPeriod / sr; lfoPhase -= std::floor (lfoPhase);
            const float p = (float) lfoPhase;
            float L;
            switch (target.lfoShape)
            {
                case 1:  L = p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f); break;
                case 2:  L = p < 0.5f ? 1.0f : -1.0f; break;
                case 3:  L = 1.0f - 2.0f * p; break;
                default: L = std::sin (6.28318530718f * p); break;
            }
            lfoSm += (L - lfoSm) * smoothCoef;
            const float dep = std::max (0.0f, std::min (target.lfoDepth, 1.0f));
            lfoAmtCut += ((target.lfoDest == 1 ? dep : 0.0f) - lfoAmtCut) * smoothCoef;
            lfoAmtPit += ((target.lfoDest == 2 ? dep : 0.0f) - lfoAmtPit) * smoothCoef;
            lfoAmtWt  += ((target.lfoDest == 3 ? dep : 0.0f) - lfoAmtWt)  * smoothCoef;
            lfoCutOct = 2.0f * lfoSm * lfoAmtCut;
            lfoPit = lfoSm * lfoAmtPit;                    // in bend units (1.0 = 2 semitones)
            lfoWtNow = 0.5f * lfoSm * lfoAmtWt;
        }
        subLevelCur += (target.subLevel - subLevelCur) * smoothCoef;
        subWaveCur  += ((float) target.subWave - subWaveCur) * smoothCoef;
        wtBase = std::min (1.0f, std::max (0.0f, wtCur + lfoWtPrev));
        wtNext = wtCur + (target.wtPos - wtCur) * smoothCoef;
        wtEnd  = std::min (1.0f, std::max (0.0f, wtNext + lfoWtNow));
        wtStep = (wtEnd - wtBase) / (float) kControlPeriod;
        lfoWtPrev = lfoWtNow;
        cutoffLog2Cur += (std::log2 (std::max (target.cutoffHz, 10.0f)) - cutoffLog2Cur) * cutoffCoef;
        resCur        += (target.resonance - resCur) * smoothCoef;
        envOctCur     += (target.filterEnvOct - envOctCur) * smoothCoef;   // depth and bend glide like the other controls
        bendPrev       = bendCur;
        bendSm        += (pitchBend - bendSm) * smoothCoef;
        bendCur        = bendSm + lfoPit;
        driveCur      += (target.drive - driveCur) * smoothCoef;
        detuneCur     += (target.detuneCents - detuneCur) * smoothCoef;
        unisonCur = std::max (1, std::min (target.unison, kMaxUnison));
        for (int u = 0; u < unisonCur; ++u)
        {
            const float pos = unisonCur > 1 ? 2.0f * (float) u / (float) (unisonCur - 1) - 1.0f : 0.0f;
            uRatio[u] = (double) std::exp2 (pos * detuneCur / 1200.0f);
        }
        const float glideTick = target.glideSec > 0.0005f ? (float) (1.0 - std::exp (-(double) kControlPeriod / ((double) target.glideSec * sr))) : 1.0f;
        for (auto& v : voices)
        {
            v.pitchPrev = v.pitchCur;
            v.pitchCur = (target.voiceMode == 0 || glideTick >= 1.0f) ? (float) v.note : v.pitchCur + ((float) v.note - v.pitchCur) * glideTick;
        }
        ampCoef = AdsrCoefs::make (target.amp, sr);
        fltCoef = AdsrCoefs::make (target.flt, sr);
        for (auto& v : voices) if (v.active) { v.accentCur += (v.accent - v.accentCur) * smoothCoef; setFilter (v); }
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

    void renderVoice (Voice& v, float* dst, float* sub, int m, int tickPos) noexcept
    {
        if (! v.active) return;
        switch (target.filterMode)
        {
            case 1:  voiceLoop<Svf::Highpass> (v, dst, sub, m, tickPos); break;
            case 2:  voiceLoop<Svf::Bandpass> (v, dst, sub, m, tickPos); break;
            default: voiceLoop<Svf::Lowpass>  (v, dst, sub, m, tickPos); break;
        }
        v.filter.sanitize();
    }

    double incrementFor (const Voice& v, float pitch, float bend) const noexcept
    {
        return (double) midiToHz (pitch + 2.0f * bend) / sr;
    }

    template <Svf::Mode M>
    void voiceLoop (Voice& v, float* dst, float* sub, int m, int tickPos) noexcept
    {
        // Phase increment ramps linearly over the control tick (previous -> current pitch/bend): no pitch stairs, and still a pure
        // function of the tick grid, so block-size independent. Mip levels are chosen per tick from the tick's end increment.
        const int U = unisonCur;
        double incA = 0, incB = 0, incStep = 0; bool mute[kMaxUnison] {}; WavetableSet::Mip mip[kMaxUnison] {};
        auto setupTick = [&]
        {
            incA = incrementFor (v, v.pitchPrev, bendPrev); incB = incrementFor (v, v.pitchCur, bendCur);
            incStep = (incB - incA) / (double) kControlPeriod;
            for (int u = 0; u < U; ++u) { const double ib = incB * (U > 1 ? uRatio[u] : 1.0); mip[u] = wavetables.mipFor (ib); mute[u] = ib >= 0.5; }
        };
        setupTick();
        const float resGain = (kResComp > 0.0f && M != Svf::Bandpass)
            ? (float) std::pow (resonanceToDamping (resCur) / 1.41421356, 0.5 * (double) kResComp) : 1.0f;   // constant within a tick
        const bool subOn = subLevelCur > 1.0e-5f;
        const double subRatio = target.subOctDown >= 2 ? 0.25 : 0.5;
        const float subLvl = subLevelCur * kVoiceGain * 0.9f;
        const float subW = std::min (1.0f, std::max (0.0f, subWaveCur));
        const float uniGain = U > 1 ? 1.0f / std::sqrt ((float) U) : 1.0f;                                    // equal-power sum of N oscillators
        for (int i = 0; i < m; ++i)
        {
            const float wt  = wtBase + wtStep * (float) (tickPos + i);   // chunk-independent
            const float amp = v.ampEnv.next (ampCoef, fastCoef);
            v.fltEnv.next (fltCoef, fastCoef);
            if (v.pending && amp < 1.0e-4f)                               // stolen voice is silent: start new note
            {
                beginPending (v);
                setupTick();
            }
            const double inc = incA + incStep * (double) (tickPos + i);
            float osc = mute[0] ? 0.0f : wavetables.readMorphMip (v.phase, wt, mip[0]);
            v.phase += inc * (U > 1 ? uRatio[0] : 1.0); v.phase -= std::floor (v.phase);   // stays in [0,1) even for inc >= 1
            if (U > 1)
            {
                for (int u = 1; u < U; ++u)
                {
                    double& ph = v.uphase[u - 1];
                    if (! mute[u]) osc += wavetables.readMorphMip (ph, wt, mip[u]);
                    ph += inc * uRatio[u]; ph -= std::floor (ph);
                }
                osc *= uniGain;
            }
            v.velSmooth += (v.velocity - v.velSmooth) * velCoef;
            dst[i] += v.filter.template process<M> (osc) * (amp * v.velSmooth * kVoiceGain * resGain);   // OSC -> FILTER -> VCA
            if (subOn)                                                  // sub: after the filter, own level, mono, shaped by the amp envelope only
            {
                const double dt = std::min (0.45, inc * subRatio);
                const double ph = v.subPhase;
                float sv = subW < 1.0f ? std::sin (6.283185307179586 * ph) : 0.0f;
                if (subW > 0.0f)
                {
                    float sq = ph < 0.5 ? 1.0f : -1.0f;
                    sq += polyBlep (ph, dt) - polyBlep (ph + 0.5 - std::floor (ph + 0.5), dt);
                    sv = sv * (1.0f - subW) + 0.7071f * sq * subW;
                }
                (sub != nullptr ? sub : dst)[i] += sv * (amp * v.velSmooth * subLvl);
                v.subPhase += inc * subRatio; v.subPhase -= std::floor (v.subPhase);
            }
        }
    }

    WavetableSet wavetables;
    Params target;
    AdsrCoefs ampCoef, fltCoef;
    std::array<Voice, kNumVoices> voices;
    unsigned ageCounter = 0;
    bool sustainPedal = false;
    double sr = 44100.0;
    float wtBase = 0.667f, wtNext = 0.667f, wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f, bendSm = 0.0f, bendCur = 0.0f, bendPrev = 0.0f, wtEnd = 0.667f, lfoSm = 0.0f, lfoAmtCut = 0.0f, lfoAmtPit = 0.0f, lfoAmtWt = 0.0f, lfoCutOct = 0.0f, lfoPit = 0.0f, lfoWtNow = 0.0f, lfoWtPrev = 0.0f, subLevelCur = 0.0f, subWaveCur = 0.0f, envOctCur = 3.0f, driveCur = 0.0f,
          cutoffLog2Cur = 13.5f, resCur = 0.2f, smoothCoef = 0.07f, cutoffCoef = 0.05f, fastCoef = 0.95f, velCoef = 0.009f;
    struct Held { int note; float vel; };
    Held held[kMaxHeld] {}; int nHeld = 0;
    int unisonCur = 1; double uRatio[kMaxUnison] { 1.0, 1.0, 1.0, 1.0 }; float detuneCur = 0.0f;
    double dcR = 0.999, dcX = 0.0, dcY = 0.0, lfoPhase = 0.0;
    int countdown = 0;
};
}
