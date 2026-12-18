#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Wavetable.h"
#include "SvfFilter.h"
#include "Adsr.h"
#include "Crossover.h"
#include "DynSmooth.h"
#include "Filter2.h"
#include <array>
#include <atomic>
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
    int   unison = 1;          // 1..kMaxUnison (7) oscillators per voice, summed with 1/sqrt(N)
    float detuneCents = 0.0f;  // unison spread: outermost oscillators are +-detune cents
    float subLevel = 0.0f;     // 0..1 sub oscillator level (0 = off, bit-identical to no sub)
    int   subWave = 0;         // 0 sine, 1 square (PolyBLEP)
    int   subOctDown = 1;      // 1 or 2 octaves below the voice pitch
    bool  subBypass = false;   // true: sub goes to the separate sub output (the host/processor mixes it behind the distortion)
    int   lfoDest = 0;         // 0 off, 1 cutoff (+-2 oct at depth 1), 2 pitch (+-2 semitones), 3 wavetable position (+-0.5)
    int   lfoShape = 0;        // 0 sine, 1 triangle, 2 square, 3 saw down
    float lfoHz = 2.0f;        // already resolved from free rate or tempo sync by the caller
    float lfoDepth = 0.0f;     // 0..1
    float stereoSpread = 0.0f; // 0..1: unison oscillators panned evenly (constant power); 0 = mono path, bit-identical to before
    float pitchEnvSemis = 0.0f; // pitch envelope: starts this many semitones above the note and decays exponentially to it (808 drop)
    float pitchEnvMs = 60.0f;   // time constant of that decay
    float xoverHz = 150.0f;    // mono below this: the side signal passes an LR4 high-pass at this frequency (replaces the old 200 Hz one-pole pair)
    float subPhase = 0.0f;     // 0..1: start phase of the sub oscillator at note-on (0..360 degrees)
    bool  fundRemove = false;  // main oscillator without partial 1 (the sub then carries the fundamental)
    float accentAmt = 0.0f;    // 0..1 (default off: otherwise every hard-played key would open the filter): notes played with velocity >= kAccentVel open the cutoff by accentAmt * 3 octaves (accent filter, 303 style)
    // Paket 2 oscillator extras (all 0 / 1 = off and then bit-identical to before)
    float warpAmt = 0.0f;      // 0..1 phase warp (bend/PWM): breakpoint w = 0.5 - 0.45*amt
    float pmDepth = 0.0f;      // 0..1 phase modulation of the main oscillator by a sine (peak deviation depth*0.5 cycle)
    int   pmRatio = 0;         // modulator : carrier = 1:1, 2:1, 3:2
    float syncRatio = 1.0f;    // 1 = off; 1..4 hard sync, slave frequency = master * ratio (band-limited with a PolyBLEP step correction)
    float ringMix = 0.0f;      // 0..1 ring modulation by a sine at ringRatio * f0
    int   ringRatio = 0;       // ring carrier ratio: 0.5, 1.5, 2, 3
    float clickLevel = 0.0f;   // 0..1 noise burst at note-on (after the filter)
    float clickMs = 12.0f;     // burst decay time constant (5..25 ms)
    bool  clickPink = false;   // false white, true pink
    // Paket 2 unison character (all 0 = off, bit-identical to before)
    float uniShape = 0.0f;     // 0..1: asymmetric, nonlinear detune spacing; fine at small detune values; louder centre voice
    bool  uniRandPhase = false; // random start phase per oscillator and note (deterministic hash, same at every block size)
    float uniWtSpread = 0.0f;  // 0..1: wavetable position offset per oscillator (+-0.15 at 1)
    float driftCents = 0.0f;   // 0..6: slow independent pitch drift per oscillator (cents)
    float varAmt = 0.0f;       // 0..1: per-note cutoff variance (+-0.15 octave)
    // Paket 2 second filter (after the SVF; Off = bit-identical to before)
    int   f2Type = 0;          // 0 off, 1 ladder (4-pole), 2 Sallen-Key (2-pole)
    float f2Hz = 1200.0f;      // cutoff
    float f2Res = 0.3f;        // 0..1
    float f2Drive = 0.0f;      // 0..1 pre-filter drive
    float f2EnvOct = 0.0f;     // octaves added by the filter envelope (bipolar)
    float f2Key = 0.0f;        // 0..1 key tracking (1 = cutoff follows the note 1:1 around C3)
    float f2AccMem = 0.0f;     // 0..1 accent memory: repeated accents open the cutoff further (leaky integrator, ~250 ms)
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
    static constexpr int kMaxUnison = 7;
    static constexpr float kAccentVel = 112.0f / 127.0f;   // sequencer accent = velocity 120; bass 100, stabs 80, normal melody 88
    static constexpr int kMaxHeld = 16;
    static constexpr float kVoiceGain = 0.3f;
    // Stage 1b level control (all unheard; each can be switched off on its own):
    static constexpr float kResComp = 0.5f;           // LP/HP output * sqrt(k/sqrt2) = 1/sqrt(Q/Q0) (Q0 = 0.707); 0 = off, 1 = full square-root rule
    static constexpr bool  kDcBlock = true;           // 1-pole DC blocker behind the voice sum
    static constexpr double kDcHz = 5.0;
    static constexpr double kCutoffSmoothSec = 0.012; // cutoff glides multiplicatively (log domain) over ~12 ms (fixed one-pole, used when kDynSmooth is false)
    static constexpr bool   kDynSmooth = true;        // Paket 1: Cytomic dynamic smoothing for the cutoff (log2 domain) instead of the fixed one-pole
    static constexpr double kDynBaseHz = 4.0, kDynSens = 0.2;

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
        xoverCur = target.xoverHz; sideLr.setFreq (xoverCur, sr);
        fastCoef = (float) std::exp (-6.9078 / (0.003 * sr));                                // steal fade
        accMemDecay = (float) std::exp (-(double) kControlPeriod / (0.25 * sr));
        velCoef = (float) (1.0 - std::exp (-1.0 / (0.0025 * sr)));                           // 2.5 ms velocity smoothing
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices) v = {};
        ageCounter = 0;
        countdown = 0;
        wtCur = wtBase = wtNext = target.wtPos;
        cutoffLog2Cur = std::log2 (std::max (target.cutoffHz, 10.0f)); cutDyn.setup (kDynBaseHz, kDynSens, sr / (double) kControlPeriod); cutDyn.setState ((double) cutoffLog2Cur);
        resCur = target.resonance;
        pitchBend = bendSm = bendCur = bendPrev = 0.0f;
        lfoPhase = 0.0; lfoSm = 0.0f; lfoAmtCut = lfoAmtPit = lfoAmtWt = 0.0f; lfoCutOct = 0.0f; lfoWtPrev = 0.0f; subLevelCur = target.subLevel; subWaveCur = (float) target.subWave;
        warpCur = target.warpAmt; pmCur = target.pmDepth; syncCur = target.syncRatio; ringCur = target.ringMix; clickCur = target.clickLevel;
        envOctCur = target.filterEnvOct;
        driveCur = target.drive;
        nHeld = 0; detuneCur = target.detuneCents; accMemCur = 0.0f;
        sustainPedal = false;
        dcX = dcY = dcXr = dcYr = 0.0; spreadCur = target.stereoSpread; sideLr.reset(); xoverCur = target.xoverHz;
    }

    void setParams (const Params& p) noexcept { target = p; }

    void lfoRestart() noexcept { lfoPhase = 0.0; lfoSm = 0.0f; }   // transport start; the phase otherwise free-runs on the control grid

    // subOut: optional buffer of >= num samples. With params.subBypass the sub oscillators are written there instead of into `out`
    // (and `out` stays free of them); otherwise they are mixed into `out` and subOut is cleared.
    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num, float* subOut = nullptr, float* gateOut = nullptr) noexcept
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
        float* right = out.getNumChannels() > 1 ? out.getWritePointer (1, start) : nullptr;
        if (right != nullptr) juce::FloatVectorOperations::clear (right, num);

        int pos = 0;
        for (const auto meta : midi)
        {
            const int t = juce::jlimit (0, num, meta.samplePosition);
            if (t > pos) { if (gateOut != nullptr) fillGate (gateOut + pos, t - pos); renderChunk (left + pos, right != nullptr ? right + pos : nullptr, subSep != nullptr ? subSep + pos : nullptr, t - pos); pos = t; }
            handleMidi (meta.data, meta.numBytes);
        }
        if (num > pos && gateOut != nullptr) fillGate (gateOut + pos, num - pos);
        if (num > pos) renderChunk (left + pos, right != nullptr ? right + pos : nullptr, subSep != nullptr ? subSep + pos : nullptr, num - pos);

        for (int i = 0; i < num; ++i) left[i] = softClip (left[i]);   // output can never exceed +-1
        if (right != nullptr) for (int i = 0; i < num; ++i) right[i] = softClip (right[i]);
        for (int ch = 2; ch < out.getNumChannels(); ++ch)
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
        float  pitchCur = 0.0f, pitchPrev = 0.0f;       // sounding pitch in semitones incl. pitch envelope
        float  pitchGl = 0.0f, penv = 0.0f;             // glide state (without envelope) and pitch envelope offset in semitones
        bool   stereoOn = false;
        double uphase[kMaxUnison - 1] {};
        uint32_t seed = 1u; float varOct = 0.0f; double driftT = 0.0;
        double sph[kMaxUnison] {}, mph[kMaxUnison] {}, rph[kMaxUnison] {}; float sdel[kMaxUnison] {};   // sync slave / PM modulator / ring carrier phases, pending sync step
        uint32_t clickRng = 1u; int clickAge = 1 << 30; float pk0 = 0, pk1 = 0, pk2 = 0;          // note-on noise burst: generator state, age in samples, pink filter
        unsigned age = 0;
        Adsr   ampEnv, fltEnv;
        Filter2 f2, f2R; int f2Type = 0;
        Svf    filter, filterR;                          // filterR only runs while the voice is in the stereo-unison path
    };

    static float hashF (uint32_t seed, uint32_t a, uint32_t b) noexcept     // deterministic float in [0,1)
    {
        uint32_t x = seed ^ (a * 0x9E3779B1u) ^ (b * 0x85EBCA77u); x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
        return (float) (x >> 8) * (1.0f / 16777216.0f);
    }
    double startPhase (const Voice& v, int u) const noexcept { return target.uniRandPhase ? (double) hashF (v.seed, (uint32_t) u, 9u) : (u == 0 ? 0.0 : 0.2137 * u); }

    void resetOscExtras (Voice& v) noexcept
    {
        for (int u = 0; u < kMaxUnison; ++u) { v.sph[u] = 0.0; v.mph[u] = 0.0; v.rph[u] = 0.0; v.sdel[u] = 0.0f; }
        v.seed = (uint32_t) (ageCounter * 2246822519u + 3266489917u); v.driftT = 0.0;
        v.varOct = target.varAmt > 0.0f ? 0.15f * target.varAmt * (2.0f * hashF (v.seed, 77u, 5u) - 1.0f) : 0.0f;
        v.clickAge = 0; v.clickRng = 0x9E3779B9u ^ (uint32_t) (ageCounter * 2654435761u + 12345u);
        v.pk0 = v.pk1 = v.pk2 = 0.0f;
    }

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
        const double oct = (double) cutoffLog2Cur + (double) lfoCutOct + (double) (v.accentCur * target.accentAmt * 3.0f) + (double) envOctCur * (double) v.fltEnv.value() + (double) v.varOct;
        v.filter.setCoefficients (std::exp2 (oct), resonanceToDamping (resCur), sr);
        v.filterR.setCoefficients (std::exp2 (oct), resonanceToDamping (resCur), sr);
        if (target.f2Type != v.f2Type) { v.f2.reset(); v.f2R.reset(); v.f2Type = target.f2Type; }
        if (v.f2Type != 0)
        {
            const double o2 = (double) std::log2 (std::max (target.f2Hz, 10.0f)) + (double) target.f2EnvOct * (double) v.fltEnv.value()
                              + (double) target.f2Key * ((double) (v.pitchGl - 48.0f) / 12.0) + (double) (accMemCur * target.f2AccMem * 3.0f);
            v.f2.setCoefficients (std::exp2 (o2), target.f2Res, target.f2Drive, sr); v.f2R.setCoefficients (std::exp2 (o2), target.f2Res, target.f2Drive, sr);
        }
    }

    // --- note allocation -------------------------------------------------------------
    void beginNote (Voice& v, int note, float vel, bool fresh) noexcept
    {
        v.note = note; v.velocity = vel; v.accent = vel >= kAccentVel ? 1.0f : 0.0f; v.gate = true; v.pending = false; v.active = true; v.sustained = false;
        v.age = ++ageCounter;
        if (v.accent > 0.5f) accMemCur += 0.45f * (1.0f - accMemCur);        // accent memory charges with every accented note
        v.pitchGl = (float) note; v.penv = target.pitchEnvSemis; v.pitchCur = v.pitchPrev = (float) note + v.penv;
        if (fresh) { v.accentCur = v.accent; resetOscExtras (v); v.phase = startPhase (v, 0); v.subPhase = (double) target.subPhase; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = startPhase (v, u + 1); v.filter.reset(); v.filterR.reset(); v.f2.reset(); v.f2R.reset(); v.stereoOn = false; v.ampEnv.reset(); v.fltEnv.reset(); v.velSmooth = vel; }   // otherwise velSmooth ramps (no click on same-key retrigger)
        v.ampEnv.clearFast();
        v.ampEnv.gateOn(); v.fltEnv.gateOn();
        setFilter (v);
    }

    // Stolen voice has faded to (almost) silence: start the queued note. The amp envelope
    // keeps its tiny current value, so there is no discontinuity.
    void beginPending (Voice& v) noexcept
    {
        resetOscExtras (v); v.phase = startPhase (v, 0); v.subPhase = (double) target.subPhase; for (int u = 0; u < kMaxUnison - 1; ++u) v.uphase[u] = startPhase (v, u + 1);
        v.filter.reset(); v.filterR.reset(); v.f2.reset(); v.f2R.reset(); v.stereoOn = false; v.fltEnv.reset();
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
            const float oldPitch = v.pitchGl;
            beginNote (v, note, vel, ! wasSounding);
            if (wasSounding && target.glideSec > 0.0005f) { v.pitchGl = oldPitch; v.pitchCur = v.pitchPrev = oldPitch + v.penv; }   // glide from where we are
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

    // 1 while at least one key is held (a voice with its gate on); constant between MIDI events. Used for the echo wet ducking.
    void fillGate (float* g, int n) const noexcept { float v = 0.0f; for (auto& x : voices) if (x.active && x.gate) v = 1.0f; for (int i = 0; i < n; ++i) g[i] = v; }

    void renderChunk (float* dst, float* dstR, float* sub, int n) noexcept
    {
        while (n > 0)
        {
            if (countdown == 0) startTick();
            const int m = juce::jmin (n, countdown);
            for (auto& v : voices) renderVoice (v, dst, dstR, sub, m, kControlPeriod - countdown);
            if constexpr (kDcBlock)
                for (int i = 0; i < m; ++i)
                {
                    const double x = (double) dst[i], y = x - dcX + dcR * dcY;
                    dcX = x; dcY = y; dst[i] = (float) y;
                    if (dstR != nullptr) { const double xr = (double) dstR[i], yr = xr - dcXr + dcR * dcYr; dcXr = xr; dcYr = yr; dstR[i] = (float) yr; }
                }
            if (driveCur > 1.0e-4f)                                   // stateless per-sample shaper, gain constant within a tick
            {
                const float g = 1.0f + 9.0f * driveCur;
                for (int i = 0; i < m; ++i) { dst[i] = std::tanh (g * dst[i]); if (dstR != nullptr) dstR[i] = std::tanh (g * dstR[i]); }
            }
            if (dstR != nullptr)                                      // mid/side: the side signal loses everything below ~150 Hz, so the bass is mono
                for (int i = 0; i < m; ++i)                           // (L == R gives side == 0 exactly: the mono path stays bit-identical)
                {
                    const float mid = 0.5f * (dst[i] + dstR[i]), sd = 0.5f * (dst[i] - dstR[i]);
                    float lo, y;
                    sideLr.process (sd, lo, y);                       // LR4 high-pass on the side signal
                    dst[i] = mid + y; dstR[i] = mid - y;
                }
            dst += m; if (dstR != nullptr) dstR += m; if (sub != nullptr) sub += m; n -= m; countdown -= m;
            if (countdown == 0) endTick();
        }
    }

    void startTick() noexcept
    {
        xoverCur += (target.xoverHz - xoverCur) * smoothCoef; sideLr.setFreq (xoverCur, sr);   // crossover frequency glides on the control grid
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
        warpCur += (target.warpAmt - warpCur) * smoothCoef; pmCur += (target.pmDepth - pmCur) * smoothCoef;
        syncCur += (target.syncRatio - syncCur) * smoothCoef; ringCur += (target.ringMix - ringCur) * smoothCoef;
        clickCur = target.clickLevel;
        wtBase = std::min (1.0f, std::max (0.0f, wtCur + lfoWtPrev));
        wtNext = wtCur + (target.wtPos - wtCur) * smoothCoef;
        wtEnd  = std::min (1.0f, std::max (0.0f, wtNext + lfoWtNow));
        wtStep = (wtEnd - wtBase) / (float) kControlPeriod;
        lfoWtPrev = lfoWtNow;
        if constexpr (kDynSmooth) cutoffLog2Cur = (float) cutDyn.next ((double) std::log2 (std::max (target.cutoffHz, 10.0f)));
        else cutoffLog2Cur += (std::log2 (std::max (target.cutoffHz, 10.0f)) - cutoffLog2Cur) * cutoffCoef;
        resCur        += (target.resonance - resCur) * smoothCoef;
        envOctCur     += (target.filterEnvOct - envOctCur) * smoothCoef;   // depth and bend glide like the other controls
        bendPrev       = bendCur;
        bendSm        += (pitchBend - bendSm) * smoothCoef;
        bendCur        = bendSm + lfoPit;
        driveCur      += (target.drive - driveCur) * smoothCoef;
        detuneCur     += (target.detuneCents - detuneCur) * smoothCoef;
        accMemCur     *= accMemDecay;
        unisonCur = std::max (1, std::min (target.unison, kMaxUnison));
        spreadCur += (target.stereoSpread - spreadCur) * smoothCoef;
        penvDecay = (float) std::exp (-(double) kControlPeriod / ((double) std::max (0.002f, target.pitchEnvMs * 0.001f) * sr));
        for (int u = 0; u < unisonCur; ++u)
        {
            const float pos = unisonCur > 1 ? 2.0f * (float) u / (float) (unisonCur - 1) - 1.0f : 0.0f;
            const float th = 0.78539816f * (1.0f + spreadCur * pos);               // 0 = hard left ... pi/2 = hard right, constant power
            gL[u] = 1.41421356f * std::cos (th); gR[u] = 1.41421356f * std::sin (th);
        }
        for (int u = 0; u < unisonCur; ++u)
        {
            const float pos = unisonCur > 1 ? 2.0f * (float) u / (float) (unisonCur - 1) - 1.0f : 0.0f;
            if (target.uniShape > 1.0e-4f)
            {
                const float sh = target.uniShape, ap = std::abs (pos);
                const float eff = detuneCur * (1.0f + sh * (detuneCur / 100.0f - 1.0f));          // fine at small values, same maximum (100 ct)
                const float pp = (pos < 0.0f ? -1.0f : 1.0f) * std::pow (ap, 1.0f + sh) * (pos > 0.0f ? 1.0f + 0.25f * sh : 1.0f - 0.25f * sh);
                uRatio[u] = (double) std::exp2 (pp * eff / 1200.0f);
                uW[u] = 1.0f + 0.6f * sh * (1.0f - ap);
            }
            else { uRatio[u] = (double) std::exp2 (pos * detuneCur / 1200.0f); uW[u] = 1.0f; }
            uPos[u] = pos;
        }
        if (target.uniShape > 1.0e-4f && unisonCur > 1) { float s2 = 0; for (int u = 0; u < unisonCur; ++u) s2 += uW[u] * uW[u]; const float k = std::sqrt ((float) unisonCur / s2); for (int u = 0; u < unisonCur; ++u) uW[u] *= k; }
        if (unisonCur == 1) uW[0] = 1.0f;
        const float glideTick = target.glideSec > 0.0005f ? (float) (1.0 - std::exp (-(double) kControlPeriod / ((double) target.glideSec * sr))) : 1.0f;
        for (auto& v : voices)
        {
            v.pitchPrev = v.pitchCur; v.driftT += (double) kControlPeriod / sr;
            v.pitchGl = (target.voiceMode == 0 || glideTick >= 1.0f) ? (float) v.note : v.pitchGl + ((float) v.note - v.pitchGl) * glideTick;
            v.pitchCur = v.pitchGl + v.penv;
            v.penv *= penvDecay;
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

    void renderVoice (Voice& v, float* dst, float* dstR, float* sub, int m, int tickPos) noexcept
    {
        if (! v.active) return;
        switch (target.filterMode)
        {
            case 1:  voiceLoop<Svf::Highpass> (v, dst, dstR, sub, m, tickPos); break;
            case 2:  voiceLoop<Svf::Bandpass> (v, dst, dstR, sub, m, tickPos); break;
            default: voiceLoop<Svf::Lowpass>  (v, dst, dstR, sub, m, tickPos); break;
        }
        v.filter.sanitize(); if (v.stereoOn) v.filterR.sanitize();
    }

    double incrementFor (const Voice& v, float pitch, float bend) const noexcept
    {
        return (double) midiToHz (pitch + 2.0f * bend) / sr;
    }

    template <Svf::Mode M>
    void voiceLoop (Voice& v, float* dst, float* dstR, float* sub, int m, int tickPos) noexcept
    {
        // Phase increment ramps linearly over the control tick (previous -> current pitch/bend): no pitch stairs, and still a pure
        // function of the tick grid, so block-size independent. Mip levels are chosen per tick from the tick's end increment.
        const int U = unisonCur;
        const WavetableSet& wavetables = activeWavetables();
        const double pmRatioV = target.pmRatio == 1 ? 2.0 : (target.pmRatio == 2 ? 1.5 : 1.0);
        static constexpr double kRingRatios[4] { 0.5, 1.5, 2.0, 3.0 };
        const double ringRatioV = kRingRatios[std::min (3, std::max (0, target.ringRatio))];
        double driftMul[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }; float wtOff[kMaxUnison] {};
        bool warpOn = false, pmOn = false, syncOn = false, ringOn = false; double slope = 1.0;
        double incA = 0, incB = 0, incStep = 0; bool mute[kMaxUnison] {}; WavetableSet::Mip mip[kMaxUnison] {};
        const bool stereo = U > 1 && dstR != nullptr && spreadCur > 1.0e-4f;
        auto setupTick = [&]
        {
            if (stereo && ! v.stereoOn) { v.filterR = v.filter; v.f2R = v.f2; v.stereoOn = true; }
            else if (! stereo) v.stereoOn = false;
            incA = incrementFor (v, v.pitchPrev, bendPrev); incB = incrementFor (v, v.pitchCur, bendCur);
            incStep = (incB - incA) / (double) kControlPeriod;
            // warp / PM / sync stretch the phase: the table must be band-limited for the steepest slope (no oversampling needed this way)
            warpOn = warpCur > 1.0e-4f; pmOn = pmCur > 1.0e-4f; syncOn = syncCur > 1.0001f; ringOn = ringCur > 1.0e-4f;
            const double warpW = 0.5 - 0.45 * (double) warpCur;
            slope = (warpOn ? 0.5 / warpW : 1.0) * (syncOn ? (double) syncCur : 1.0) * (pmOn ? 1.0 + 3.14159265 * (double) pmCur * pmRatioV : 1.0);
            for (int u = 0; u < U; ++u)
            {
                double dm = 1.0;
                if (target.driftCents > 1.0e-4f)
                {
                    const double t = v.driftT, c = target.driftCents;
                    const double a = 0.6 * std::sin (6.283185307179586 * ((0.23 + 0.17 * hashF (v.seed, (uint32_t) u, 1u)) * t + hashF (v.seed, (uint32_t) u, 2u)));
                    const double b = 0.4 * std::sin (6.283185307179586 * ((0.71 + 0.40 * hashF (v.seed, (uint32_t) u, 3u)) * t + hashF (v.seed, (uint32_t) u, 4u)));
                    dm = std::exp2 (c * (a + b) / 1200.0);
                }
                driftMul[u] = dm;
                wtOff[u] = target.uniWtSpread > 1.0e-4f ? 0.15f * target.uniWtSpread * uPos[u] : 0.0f;
                const double ib = incB * (U > 1 ? uRatio[u] : 1.0) * dm; mip[u] = wavetables.mipFor (ib * slope); mute[u] = ib >= 0.5;
            }
        };
        setupTick();
        const float resGain = (kResComp > 0.0f && M != Svf::Bandpass)
            ? (float) std::pow (resonanceToDamping (resCur) / 1.41421356, 0.5 * (double) kResComp) : 1.0f;   // constant within a tick
        const bool subOn = subLevelCur > 1.0e-5f;
        const double subRatio = target.subOctDown >= 2 ? 0.25 : (target.subOctDown == 1 ? 0.5 : 1.0);
        const float subLvl = subLevelCur * kVoiceGain * 0.9f;
        const float subW = std::min (1.0f, std::max (0.0f, subWaveCur));
        const bool nf = target.fundRemove;
        const int clickSamples = std::max (1, (int) (0.001 * (double) std::max (5.0f, std::min (25.0f, target.clickMs)) * sr));   // burst length = clickMs; it decays by 60 dB over that time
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
            const bool extras = warpOn || pmOn || syncOn || ringOn;
            // one oscillator with the Paket 2 extras: p = master phase (advanced by the caller), dI = its increment
            auto readExtras = [&] (int u, double p, double dI, float& out) noexcept
            {
                const double sp = syncOn ? v.sph[u] - std::floor (v.sph[u]) : p;
                double rp = sp;
                if (warpOn) { const double w = 0.5 - 0.45 * (double) warpCur; rp = rp < w ? 0.5 * rp / w : 0.5 + 0.5 * (rp - w) / (1.0 - w); }
                if (pmOn)   { rp += 0.5 * (double) pmCur * std::sin (6.283185307179586 * v.mph[u]); rp -= std::floor (rp); }
                float val = wavetables.readMorphMip (rp, wt + wtOff[u], mip[u], nf);
                if (ringOn) { const float rm = (float) std::sin (6.283185307179586 * v.rph[u]); val = val * (1.0f - ringCur) + ringCur * 1.4142f * val * rm; }
                if (syncOn)
                {
                    if (p + dI >= 1.0)                                    // wrap ahead: slave restarts; step = (value after) - (value without reset)
                    {
                        const double pNew = p + dI - 1.0;
                        auto at = [&] (double q) { q -= std::floor (q); if (warpOn) { const double w = 0.5 - 0.45 * (double) warpCur; q = q < w ? 0.5 * q / w : 0.5 + 0.5 * (q - w) / (1.0 - w); } return wavetables.readMorphMip (q, wt + wtOff[u], mip[u], nf); };
                        v.sdel[u] = at (pNew * (double) syncCur) - at (v.sph[u] + dI * (double) syncCur);
                        val += 0.5f * v.sdel[u] * polyBlep (p, dI);
                    }
                    else if (p < dI) val += 0.5f * v.sdel[u] * polyBlep (p, dI);
                }
                out = val;
            };
            auto advanceExtras = [&] (int u, double dI, bool wrapped, double pNew) noexcept
            {
                if (syncOn) { if (wrapped) v.sph[u] = pNew * (double) syncCur; else v.sph[u] += dI * (double) syncCur; v.sph[u] -= std::floor (v.sph[u]); }
                if (pmOn) { v.mph[u] += dI * pmRatioV; v.mph[u] -= std::floor (v.mph[u]); }
                if (ringOn) { v.rph[u] += dI * ringRatioV; v.rph[u] -= std::floor (v.rph[u]); }
            };
            float osc = 0.0f;
            if (! mute[0]) { if (extras) readExtras (0, v.phase, inc * (U > 1 ? uRatio[0] : 1.0) * driftMul[0], osc); else osc = wavetables.readMorphMip (v.phase, wt + wtOff[0], mip[0], nf); }
            float oscR = 0.0f;
            osc *= uW[0];
            if (stereo) { oscR = osc * gR[0]; osc *= gL[0]; }
            {
                const double d0 = inc * (U > 1 ? uRatio[0] : 1.0) * driftMul[0]; const double pOld = v.phase;
                v.phase += d0; v.phase -= std::floor (v.phase);   // stays in [0,1) even for inc >= 1
                if (extras) advanceExtras (0, d0, v.phase < pOld, v.phase);
            }
            if (U > 1)
            {
                for (int u = 1; u < U; ++u)
                {
                    double& ph = v.uphase[u - 1];
                    if (! mute[u])
                    {
                        float o;
                        if (extras) readExtras (u, ph, inc * uRatio[u] * driftMul[u], o); else o = wavetables.readMorphMip (ph, wt + wtOff[u], mip[u], nf);
                        o *= uW[u];
                        if (stereo) { osc += o * gL[u]; oscR += o * gR[u]; } else osc += o;
                    }
                    { const double du = inc * uRatio[u] * driftMul[u]; const double pOld = ph; ph += du; ph -= std::floor (ph); if (extras) advanceExtras (u, du, ph < pOld, ph); }
                }
                osc *= uniGain; oscR *= uniGain;
            }
            v.velSmooth += (v.velocity - v.velSmooth) * velCoef;
            const float vg = amp * v.velSmooth * kVoiceGain * resGain;
            const auto f2t = (Filter2::Type) v.f2Type;
            const float fl = (f2t == Filter2::Off ? v.filter.template process<M> (osc) : v.f2.process (f2t, v.filter.template process<M> (osc))) * vg;                                      // OSC -> FILTER -> VCA
            dst[i] += fl;
            if (clickCur > 1.0e-4f && v.clickAge < clickSamples)       // note-on noise burst, after the filter, shaped by the velocity only
            {
                v.clickRng = v.clickRng * 1664525u + 1013904223u;
                float nz = (float) (int32_t) v.clickRng * (1.0f / 2147483648.0f);
                if (target.clickPink) { v.pk0 = 0.99765f * v.pk0 + nz * 0.0990460f; v.pk1 = 0.96300f * v.pk1 + nz * 0.2965164f; v.pk2 = 0.57000f * v.pk2 + nz * 1.0526913f; nz = 0.25f * (v.pk0 + v.pk1 + v.pk2 + nz * 0.1848f); }
                const float cx = nz * clickCur * kVoiceGain * v.velSmooth * std::exp (-6.9078f * (float) v.clickAge / (float) clickSamples);
                dst[i] += cx; if (dstR != nullptr) dstR[i] += cx;
                ++v.clickAge;
            }
            if (dstR != nullptr) dstR[i] += stereo ? (f2t == Filter2::Off ? v.filterR.template process<M> (oscR) : v.f2R.process (f2t, v.filterR.template process<M> (oscR))) * vg : fl;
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
                { const float sx = sv * (amp * v.velSmooth * subLvl); if (sub != nullptr) sub[i] += sx; else { dst[i] += sx; if (dstR != nullptr) dstR[i] += sx; } }
                v.subPhase += inc * subRatio; v.subPhase -= std::floor (v.subPhase);
            }
        }
    }

    // Two wavetable sets: the audio thread reads the active one; a table change is built into the spare one on the message thread
    // (never in the audio thread) and published by flipping the index. Index 0 starts as the classic set.
    WavetableSet wtSets[2] { WavetableSet (true), WavetableSet (false) };
    struct ActiveIdx   // copyable atomic (engines are copied by value in the tests)
    {
        std::atomic<int> v { 0 };
        ActiveIdx() = default;
        ActiveIdx (const ActiveIdx& o) : v (o.v.load()) {}
        ActiveIdx& operator= (const ActiveIdx& o) { v.store (o.v.load()); return *this; }
    };
    ActiveIdx wtActiveIdx;
public:
    const WavetableSet& activeWavetables() const noexcept { return wtSets[wtActiveIdx.v.load (std::memory_order_acquire)]; }
    WavetableSet& spareWavetables() noexcept { return wtSets[1 - wtActiveIdx.v.load (std::memory_order_acquire)]; }
    void publishSpareWavetables() noexcept { wtActiveIdx.v.store (1 - wtActiveIdx.v.load (std::memory_order_relaxed), std::memory_order_release); }
private:
    Params target;
    AdsrCoefs ampCoef, fltCoef;
    std::array<Voice, kNumVoices> voices;
    unsigned ageCounter = 0;
    bool sustainPedal = false;
    double sr = 44100.0;
    float accMemDecay = 0.99f, accMemCur = 0.0f, warpCur = 0.0f, pmCur = 0.0f, syncCur = 1.0f, ringCur = 0.0f, clickCur = 0.0f;
    float wtBase = 0.667f, wtNext = 0.667f, wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f, bendSm = 0.0f, bendCur = 0.0f, bendPrev = 0.0f, wtEnd = 0.667f, lfoSm = 0.0f, lfoAmtCut = 0.0f, lfoAmtPit = 0.0f, lfoAmtWt = 0.0f, lfoCutOct = 0.0f, lfoPit = 0.0f, lfoWtNow = 0.0f, lfoWtPrev = 0.0f, subLevelCur = 0.0f, subWaveCur = 0.0f, envOctCur = 3.0f, driveCur = 0.0f,
          cutoffLog2Cur = 13.5f, resCur = 0.2f, smoothCoef = 0.07f, cutoffCoef = 0.05f, fastCoef = 0.95f, velCoef = 0.009f;
    struct Held { int note; float vel; };
    Held held[kMaxHeld] {}; int nHeld = 0;
    float uW[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }, uPos[kMaxUnison] {};
    int unisonCur = 1; double uRatio[kMaxUnison] { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 }; float detuneCur = 0.0f;
    float spreadCur = 0.0f, penvDecay = 1.0f, gL[kMaxUnison] {}, gR[kMaxUnison] {}, xoverCur = 150.0f; Lr4 sideLr; DynSmooth cutDyn;
    double dcXr = 0.0, dcYr = 0.0;
    double dcR = 0.999, dcX = 0.0, dcY = 0.0, lfoPhase = 0.0;
    int countdown = 0;
};
}
