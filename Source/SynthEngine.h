#pragma once
#include "FxParams.h"
#include "WayParams.h"
#include "DcBlock.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include "Shaper.h"
#include "FilterFm.h"
#include "UniShape.h"
#include "OscFm.h"
#include "NoteDrive.h"
#include "ExtFilter.h"
#include "Wavetable.h"
#include "SvfFilter.h"
#include "Adsr.h"
#include "Crossover.h"
#include "DynSmooth.h"
#include "Filter2.h"
#include "VoiceFilter.h"
#include "Motion.h"
#include "PlayMoves.h"
#include "SpectralVoice.h"
#include "KornVoice.h"
#include "MelodyEcho.h"
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <type_traits>

namespace wts
{
// Paket 3 modulation matrix. Sources: 0 off, 1 filter env, 2 mod env (AD), 3 LFO 1, 4 LFO 2, 5 velocity, 6 key (-1..1 over C1..C5), 7 random per note (-1..1),
// 8 mod wheel, 9 macro Grit, 10 macro Motion. Targets: 0 off, 1 pitch (12 semitones per unit), 2 wavetable position (0.5), 3 warp+PM depth (1), 4 unison detune (50 ct),
// 5 sub level (1), 6 click level (1), 7 cutoff (4 oct), 8 resonance (1), 9 pre-drive of filter 2 (1), 10 distortion drive (1), 11 echo send + feedback (1 / 0.5), 12 LFO 1 rate (2 oct).
struct ModSlot { int src = 0; int dst = 0; int via = 0; float depth = 0.0f, bend = 0.0f; int map = 0; };      // bend and map: connections 17 to 24 only
// Sources 11 aftertouch, 12 LFO 3, 13 / 14 envelope 3 / 4, 15 / 16 curve 1 / 2, 17 steps. Targets 13..21 sync, filter 2 cutoff / resonance, warp, PM, amp, pan, echo time, space mix;
// 22..25 oscillator 2 level, pitch, position, pulse width; 26 width (1), 27..29 oscillator 3 level (1), pitch (12 semitones), position (0.5), 30 all PM depths (times 1 + x), 31 timbre drift (1), 32 reverb time (2 oct).
// 33 oscillator 1 level (1); second engine ("recording", SpectralVoice.h): 34 level (1), 35 pitch (12 semitones), 36 position (1), 37 tempo (2), 38 tone / breath (1), 39 formant (12 semitones),
// 40 formant follows key (1), 41 natural pitch movement (1), 42 width (1), 43 stretch (0.2), 44 even / odd (2), 45 tilt (6 dB/oct), 46 sound A -> B (1).
// Sources from 18 on, connections 17 to 24 and the targets 85 and 88 to 91: Source/PlayParams.h.
inline constexpr int kNumModTargets = 88, kOldModTargets = 64, kPlModTargets = kNumModTargets + 4, kAllModTargets = kEndC6Targets;      // kNumModTargets: up to Hybrid 3; behind them the moving points of the curves, then the targets of CoreParams2.h and CoreParams3.h

// Controls of the second engine (one instance per voice, no unison). Level 0 = off: no work at all, bit-identical.
struct SpectralParams
{
    enum Value { level, semi, pos, tempo, tone, formant, track, nature, width, stretch, evenOdd, tilt, morph, kNumValues };
    float v[kNumValues] { 0.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };      // in the order of the matrix targets 34..46; semi contains the fine tuning
    bool  post = false;        // behind the filters (envelope and velocity only) instead of in front of filter 1
    int   mode = 0;            // 0 the better model, 1 harmonic, 2 free
    bool  saving = false;      // at most 64 partials
    static constexpr float kScale[kNumValues] { 1.0f, 12.0f, 1.0f, 2.0f, 1.0f, 12.0f, 1.0f, 1.0f, 1.0f, 0.2f, 2.0f, 6.0f, 1.0f };       // matrix depth 1 moves the control by this much
    static constexpr float kLow[kNumValues] { 0.0f, -60.0f, 0.0f, -4.0f, 0.0f, -24.0f, 0.0f, 0.0f, 0.0f, 0.8f, -1.0f, -12.0f, 0.0f }, kHigh[kNumValues] { 1.0f, 60.0f, 1.0f, 4.0f, 1.0f, 24.0f, 1.0f, 1.0f, 1.0f, 1.4f, 1.0f, 12.0f, 1.0f };
};

struct Params
{
    HyValues hy;               // Hybrid 1 (Source/HybridParams.h)
    KoValues ko;               // Hybrid 2 (Source/KornParams.h)
    WaValues wa;               // Hybrid 3 (Source/WayParams.h): the engine reads what feeds the ways, the filter FM and uni_low
    PlValues pl;               // Hybrid 4 (Source/PlayParams.h)
    C5Values c5;               // Hybrid 5a (Source/CoreParams2.h)
    PzValues pz;               // corners of the filter kind "Pol/Nullstelle" (Source/MorphParams.h)
    C6Values c6;               // Hybrid 5b (Source/CoreParams3.h)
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
    int   attackCurve = 0;     // 0 analog (convex), 1 S-curve; both envelopes
    int   fltAttackCurve = 0;  // filter envelope: 0 as attackCurve, 1 analog, 2 S-curve
    float envDecayShape = 0.0f;   // -1..1, both envelopes (Adsr.h); 0 = exponential
    int   phaseMode = 0;       // oscillator phase at note-on: 0 as before (uniRandPhase), 1 reset to phaseAngle, 2 random, 3 free-running
    float phaseAngle = 0.0f;   // in cycles, only with phaseMode 1
    float timbreDrift = 0.0f;  // 0..1: slow aperiodic wander of the timbre of every voice (docs/Messung-Kern-2.md, section 1): both oscillators, their balance and detune, a closed filter
    float timbreRate = 0.5f;   // 0..1: speed of that wander, 0.5 = corners at 0.4 and 1.6 Hz, 0 = six times slower, 1 = six times faster
    int   fltEnvStep = 16;     // how often the filter follows its envelope (samples): 16 = control grid as before, 2 = flt_env_fine; must divide 16
    float velAmp = 1.0f;       // velocity sensitivity of the amplitude: 0 = every note equally loud, 1 = linear (as before)
    bool  lfo2Voice = false;   // LFO 2 runs per voice (restarts at note-on)
    int   bendRange = 0;       // pitch-bend wheel range: 0 = +-2 st, 1 = +-7 st, 2 = +-12 st
    float sideMonoHz = 150.0f; // roadmap 1c: side high-pass (bass mono) corner, own control; 0 (< 20) = off, full stereo down to the bottom
    float xoverHz = 150.0f;    // (processor only: distortion split + space band) // mono below this: the side signal passes an LR4 high-pass at this frequency (replaces the old 200 Hz one-pole pair)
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
    bool  oscOs = true;        // 2x oversampling of the oscillator extras (warp/PM/sync/ring) with a half-band decimator; off = the plain path (A/B)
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
    int   f2Type = 0;          // 0 off, 1 ladder (4-pole), 2 Sallen-Key (2-pole), 3 ladder v2, 4 Sallen-Key v2 (core rebuild, Filter2.h)
    float f2Hz = 1200.0f;      // cutoff
    float f2Res = 0.3f;        // 0..1
    float f2Drive = 0.0f;      // 0..1 pre-filter drive
    float f2EnvOct = 0.0f;     // octaves added by the filter envelope (bipolar)
    float f2Key = 0.0f;        // 0..1 key tracking (1 = cutoff follows the note 1:1 around C3)
    float f2AccMem = 0.0f;     // 0..1 accent memory: repeated accents open the cutoff further (leaky integrator, ~250 ms)
    // Paket 3 modulation (all neutral = bit-identical to before)
    ModSlot slots[kNumModSlots];
    float modVelCut = 0.0f;    // fixed connections: velocity -> cutoff (octaves at velocity 1)
    float modKeyCut = 0.0f;    // key -> cutoff (octaves per 2 octaves above/below C3.. at +-1)
    float modEnvPitch = 0.0f;  // mod envelope -> pitch (semitones)
    float modLfo1Cut = 0.0f;   // LFO 1 -> cutoff (octaves)
    float menvAttackMs = 2.0f, menvDecayMs = 200.0f;   // mod envelope (AD)
    bool  lfo1Retrig = false;  // LFO 1 restarts per note (own phase per voice) instead of free-running globally
    float lfo2Hz = 1.0f;       // LFO 2 (global, free): smooth random or sample & hold
    int   lfo2Shape = 0;       // 0 smooth random, 1 sample & hold
    float macroGrit = 0.0f, macroMotion = 0.0f;   // 0..1 macro knobs (sources 9 and 10)
    // Round 4 (M04), all neutral = bit-identical. Delay/fade act per voice (age since its note-on); one-shot, phase and unipolar belong to LFO 1
    float lfo1DelayMs = 0.0f, lfo1FadeMs = 0.0f, lfo2DelayMs = 0.0f, lfo2FadeMs = 0.0f;
    bool  lfo1Oneshot = false, lfo1Uni = false;   // one-shot: one cycle per note, then hold; unipolar: 0..1 instead of -1..1
    float lfo1Phase = 0.0f;    // 0..1 start phase of the per-voice LFO 1 (retrigger or one-shot)
    // Round 4 (M03), all neutral = bit-identical: continuous noise in front of filter 1, and the note-on click optionally in front of the filters too
    float noiseLevel = 0.0f;   // 0..1 (1 = about as loud as the saw oscillator)
    float noiseColor = 0.0f;   // 0 white .. 1 pink (same level)
    float noiseHp = 20.0f;     // one-pole high-pass of the noise in Hz; <= 20 = off
    bool  clickPre = false;    // click before filter 1 (then filtered and shaped by the amp envelope)
    bool  noisePost = false;   // noise behind the filters (amp envelope and velocity only) instead of in front of filter 1, where a low-pass takes it away again
    // Round 4 (M01), neutral = bit-identical
    int   driftMode = 0;       // 0: two slow sines per oscillator, restarted with every note (as before); 1: slow random walk per voice and oscillator that runs on across notes
    float voiceVar = 0.0f;     // 0..1: extra per-note variance: filter 2 cutoff +-0.12 oct, decay times +-8 %, pitch +-3 ct, pan +-0.12, wavetable position +-0.03
    // Round 4 (M02), neutral = bit-identical
    float f2Comp = 0.0f;       // ladder passband compensation 0..1
    float preSat = 0.0f;       // 0..1 per-voice saturation in front of filter 1: fastTanh (x * (1 + 3 amt)) / sqrt (1 + 3 amt), faded in over the first 0.1
    float svfResComp = 0.5f;   // 0..1 how much of the level rise by resonance filter 1 takes back (0.5 = the fixed value before the core rebuild)
    // Oscillator 2 (core rebuild step 2): one instance per voice, no unison of its own, in front of filter 1. Level 0 = off, bit-identical.
    float osc2Level = 0.0f, osc2Pos = 2.0f / 3.0f, osc2Semi = 0.0f, osc2Fine = 0.0f;   // level 0..1 (1 = as loud as oscillator 1), wavetable position, semitones +-24, cents +-100
    float osc2Phase = 0.0f, osc2Pw = 0.5f;     // start phase in cycles against oscillator 1; pulse width 0.05..0.95 (only with osc2Pulse)
    bool  osc2Pulse = true;                    // difference of two reads offset by the pulse width: a saw table becomes a band-limited pulse
    int   osc2Route = 0;                       // 0 mix, 1 phase-modulates oscillator 1, 2 ring modulation, 3 mix with hard sync to oscillator 1
    // Oscillator 2 unison and the stereo image (docs/Messung-Motor-3.md, section 1); all neutral = bit-identical
    int   osc2Unison = 1;      // 1..kMaxUnison2, equal-power sum
    float osc2Detune = 0.0f, osc2Spread = 0.0f, osc2Pan = 0.0f;   // cents (outermost), 0..1 (only in the mix routes), -1..1
    float voiceWidth = 0.0f;   // 0..1: width of the whole voice. Fills the side up to a wanted share, so a sound that is wide already does not get wider than that
    float voiceSpread = 0.0f;  // 0..1: the voices of a chord spread over the panorama (a single note stays in the centre)
    // Oscillator 3 (docs/Messung-Motor-3.md, section 2): one lean instance per voice, a table or tuned noise; level 0 = off, bit-identical
    float osc3Level = 0.0f, osc3Pos = 0.0f, osc3Semi = 0.0f, osc3Fine = 0.0f;   // position = colour of the noise (dark .. white)
    bool  osc3Noise = false;
    int   osc3Route = 0;       // 0 mix, 1 phase-modulates oscillator 1, 2 phase-modulates oscillator 2 (which may modulate oscillator 1: a chain)
    float pmEnvAmt = 0.0f, pmEnvAttackMs = 0.0f, pmEnvDecayMs = 600.0f;         // envelope of all phase modulation depths (built-in sine, oscillator 2, oscillator 3): depth * (1 - amt + amt * env)
    // Movement sources (Motion.h; docs/Messung-Motor-3.md, section 3): heard only through a matrix slot
    MoverClock newClock[kNumNewLfos + 1];      // LFO 4 to 6, the drawn path
    MoverClock moverClock[kNumMovers];         // 0 LFO 3, 1 / 2 curves, 3 steps (its beats = length of one step)
    int   lfo3Shape = 0; float lfo3Phase = 0.0f, lfo3FadeMs = 0.0f;
    CurveShape curve[2]; float curveLoop[2] { 0.0f, 0.0f };     // per note only: from here on the curve repeats after the first pass
    StepShape steps;
    float osc1Level = 1.0f;    // 1 = as ever; 0 = oscillator 1 silent (its phases run on, sync and the others keep working)
    SpectralParams spc;
    EnvParams env3 { 0.01f, 0.5f, 0.0f, 0.3f }, env4 { 0.5f, 1.0f, 1.0f, 1.0f };
    bool  preSatAdaa = true;   // first-order antiderivative anti-aliasing (not a plugin parameter; off only in the measurement)
    // Round 4 (M05), all neutral = bit-identical
    int   monoPrio = 0;        // mono/legato: 0 last key, 1 lowest, 2 highest of the held keys
    int   glideMode = 0;       // 0 constant time (exponential, time constant = glide), 1 constant rate (12 semitones per glide time), 2 linear (arrives after glide time)
    bool  glideFingered = false, polyGlide = false;   // fingered: glide only while another key is held; polyGlide: poly voices glide from the last played note
    EnvParams amp;             // 5 ms / 300 ms / 0.7 / 200 ms
    EnvParams flt { 0.001f, 0.4f, 0.2f, 0.3f };
};

// Costly pure functions whose argument mostly stays what it was one control tick ago. Asked for the same argument again they give the value they have:
// the same bits as computing it anew, so nothing here ever has to be thrown away - unless the function itself depends on something else (then see where it is used).
template <typename T> struct Once
{
    T x = std::numeric_limits<T>::quiet_NaN(), y {};
    template <typename F> T operator() (T in, F&& f) { if (! (in == x)) { y = f (in); x = in; } return y; }
};
template <int N> struct Inputs      // several arguments: changed() is true when one of them is not the one of the last call
{
    float in[N]; bool any = false;
    template <typename... A> bool changed (A... a) noexcept
    {
        static_assert (sizeof... (A) == N); const float now[N] { (float) a... }; bool same = any;
        for (int k = 0; k < N; ++k) { same = same && in[k] == now[k]; in[k] = now[k]; }
        any = true; return ! same;
    }
};

// Real-time safe: no allocation, no locks after construction. All control values update on a
// fixed global 16-sample grid, so output is independent of the host's block size.
class SynthEngine
{
public:
    static constexpr int kControlPeriod = 16;
    static constexpr int kNumVoices = 16;
    static constexpr int kEchoVoices = 8, kAllVoices = kNumVoices + kEchoVoices;      // the melody echo has voices of its own: it never takes a played one
    static constexpr int kMaxUnison = 7, kMaxUnison2 = 5;
    static constexpr float kWidthAngle = 0.525f;    // rotation at width 1: side / mid = tan = -4.8 dB before the bass-mono filter and the voice filters
    static constexpr float kWidthMake = 1.5f;       // most the side may be raised to make up for what the bass-mono filter takes out of low notes
    static constexpr float kWidthPos = 0.06f;       // table position: oscillator 1 up, oscillator 2 down by this much at width 1
    // 2x oversampling of the oscillator extras: half-band FIR decimator (Kaiser window), kOsTaps taps, centre tap at kOsC (odd, so the end taps are non-zero)
    static constexpr int kOsTaps = 31, kOsC = (kOsTaps - 1) / 2, kOsHist = 64, kOsK = (kOsC + 1) / 2;   // group delay kOsC / 2 samples of the output rate
    static constexpr double kOsKaiserBeta = 7.0;
    static constexpr float kAccentVel = 112.0f / 127.0f;   // sequencer accent = velocity 120; bass 100, stabs 80, normal melody 88
    static constexpr int kMaxHeld = 16;
    static constexpr float kVoiceGain = 0.3f;
    static constexpr float kKornGain = 2.0f;        // the raw sounds stand at the same level as the models
    static constexpr float kSpectralGain = 2.0f;    // the models are stored at rms 0.25: level 1 = as loud as oscillator 1
    static constexpr float kTimbreDb = 5.0f;        // wanted rms movement of the partial levels at timbre_drift 1 (docs/Messung-Kern-2.md, section 1)
    static constexpr float kTimbrePitch = 0.01f, kTimbreFine2 = 0.015f;   // semitones per unit of the walk: the note +-2 ct, oscillator 2 against it +-3 ct (as a modulator half of that)
    static constexpr float kTimbreBalance = 0.16f, kTimbreDepth = 0.25f, kTimbreWidth = 0.03f;   // per unit of the walk: balance of the oscillators (radians), depth of oscillator 2 as a modulator (relative), pulse width
    static constexpr float kTimbreCut = 0.2f;       // octaves per unit of the walk
    static constexpr float kTimbrePos = 0.15f;      // the morph position wanders by at most twice this (walks reach +-2)
    static constexpr float kTimbreCurve = 0.7f;     // strength = control ^ 0.7: a quarter of the way is already 38 % of the movement
    static float unitOf (float x) noexcept { return std::min (1.0f, std::max (0.0f, x)); }
    static float timbreStrength (float x) noexcept { return x > 0.0f ? std::pow (std::min (1.0f, x), kTimbreCurve) : 0.0f; }
    static constexpr float kPulseGain = 0.6f;       // oscillator 2 pulse: a square (width 0.5) gets rms 0.5 like the other tables
    // Stage 1b level control (all unheard; each can be switched off on its own):
    static constexpr float kResComp = 0.5f;           // default of Params::svfResComp (parameter svf_res_comp): LP/HP output * sqrt(k/sqrt2) = 1/sqrt(Q/Q0) (Q0 = 0.707); 0 = off, 1 = full square-root rule
    static constexpr bool  kDcBlock = true;           // 1-pole DC blocker behind the voice sum
    static constexpr double kDcHz = wts::DcBlocker::kDcBlockHz;   // shared 10 Hz (was 5 Hz, Neon review part B)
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

    // For the display only: how far the matrix moves each target right now (raw sums, as heard by the voice that was started last)
    void readMoves (float* sums) const noexcept
    {
        const Voice* last = nullptr;
        for (auto& v : voices) if (v.active && (last == nullptr || v.age > last->age)) last = &v;
        for (int t = modTop; t < kAllModTargets; ++t) sums[t] = 0.0f;
        accumulate (last, sums);
    }
    // The present value of every source for the newest note (kNumModSources values), for the small pictures on the source chips. Reads only.
    void readPointMods (float* out) const noexcept      // the values of the bound curve points as the newest note hears them, for the picture of the curve
    {
        const Voice* last = nullptr; for (auto& v : voices) if (v.active && (last == nullptr || v.age > last->age)) last = &v;
        for (int k = 0; k < moves::kMaxPointMods; ++k) out[k] = k >= pointMods.n ? 0.0f : last != nullptr ? last->pm[k] : pointSharedPm[k];
    }
    void readSources (float* out) const noexcept
    {
        const Voice* last = nullptr;
        for (auto& v : voices) if (v.active && (last == nullptr || v.age > last->age)) last = &v;
        out[0] = 0.0f; for (int s = 1; s < kNumModSources; ++s) out[s] = srcValue (s, last, true, 0);
    }
    // Second engine: two sounds (A and B). As with the wavetables the audio thread reads the active one of a pair, the other one is filled off the audio thread.
    // nullptr / empty = nothing loaded. Several writers exclude each other in the processor.
    void setSound (int slot, const spec::Sound* s)
    {
        auto& idx = spcIdx[slot].v; const int spare = idx.load() == 0 ? 1 : 0;
        if (s == nullptr || s->zones.empty()) { idx.store (-1); return; }
        while (spcRead[slot].v.load() == spare) std::this_thread::sleep_for (std::chrono::microseconds (100));
        spcSets[slot][spare] = *s; idx.store (spare);
    }
    const spec::Sound* sound (int slot) const noexcept { const int k = spcIdx[slot].v.load(); return k < 0 ? nullptr : &spcSets[slot][k]; }      // for the thread that calls setSound
    double soundSeconds() const noexcept      // for the display: where the voice that was started last is in the recording, -1 = none
    {
        const Voice* last = nullptr; for (auto& v : voices) if (v.active && v.spcLive && (last == nullptr || v.age > last->age)) last = &v;
        return last != nullptr ? spcVoices[(size_t) (last - &voices[0])].seconds() : -1.0;
    }
    // Source "Körner": the sound itself, two places again. Nothing is copied and nobody waits: the audio thread takes a new sound over at a control tick, once nothing reads the old one any more.
    // What it might still read stays in `rawKept`. Several writers exclude each other in the processor.
    void setRaw (int slot, std::shared_ptr<const korn::RawSound> sound, std::vector<float> cuts)
    {
        std::unique_ptr<const korn::RawSlot> s; if (sound != nullptr && ! sound->zones.empty()) s = std::make_unique<const korn::RawSlot> (korn::RawSlot { std::move (sound), std::move (cuts) });
        const korn::RawSlot* const p = s.get(); if (s != nullptr) rawKept[slot].push_back (std::move (s)); rawNext[slot].store (p); tidyRaw (slot);
    }
    void tidyRaw (int slot)      // lets go of what the audio thread has given back
    {
        const korn::RawSlot* const p = rawNext[slot].load(); auto& kept = rawKept[slot]; if (kept.empty()) return; const korn::RawSlot *const wanted = rawWait[slot].load(), *const read = rawNow[slot].load();      // in this order: the audio thread fills `now` before it empties `wait`
        kept.erase (std::remove_if (kept.begin(), kept.end(), [&] (auto& k) { return k.get() != p && k.get() != wanted && k.get() != read; }), kept.end());
    }
    const korn::RawSlot* raw (int slot) const noexcept { return rawNext[slot].load(); }      // for the thread that calls setRaw
    int kornPlaces (int slot, float* at, float* loud, int most) const noexcept      // for the display: what the voice that was started last reads in one sound
    {
        const Voice* last = nullptr; for (auto& v : voices) if (v.active && v.kornLive && (last == nullptr || v.age > last->age)) last = &v;
        return last != nullptr ? kornVoices[(size_t) (last - &voices[0])].places (slot, at, loud, most) : 0;
    }
    // The own line and the own tables as LFO shapes: made off the audio thread, taken over at a control tick. Nobody waits and nothing is copied; what the audio thread may still read stays in `movesKept`.
    // Several writers exclude each other in the processor.
    void setMoves (std::shared_ptr<const moves::Set> s)
    {
        const moves::Set* const p = s.get(); movesKept.push_back (std::move (s)); movesNext.store (p); const moves::Set* const read = movesNow.load();      // in this order: the reader says what it takes and then looks whether that is still wanted
        movesKept.erase (std::remove_if (movesKept.begin(), movesKept.end(), [&] (auto& k) { return k.get() != p && k.get() != read; }), movesKept.end());
    }
    const moves::Set* moveSet() const noexcept { return movesNext.load(); }      // for the thread that calls setMoves
    static constexpr int kNumMore = 9;      // the movements of Hybrid 4 in one row: chaos 1 X, 1 Y, 2 X, 2 Y, LFO 4 to 6, path X, path Y
    void readMore (float* out) const noexcept { const Voice* last = nullptr; for (auto& v : voices) if (v.active && (last == nullptr || v.age > last->age)) last = &v; for (int i = 0; i < kNumMore; ++i) out[i] = last != nullptr ? last->more[i] : moreOut[i]; }      // for the display
    int activeGrains() const noexcept { int n = 0; for (int i = 0; i < kAllVoices; ++i) { const Voice& v = i < kNumVoices ? voices[i] : echoVoices[i - kNumVoices]; if (v.active && v.kornLive) n += kornVoices[(size_t) i].grains(); } return n; }      // for tests
    int activeVoices() const noexcept { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

    void prepare (double sampleRate) noexcept;

    float osK[kOsK] {}; float osCentre = 0.5f;

    void countNotesFrom (unsigned n) noexcept { ageCounter = n; }      // after reset(): the notes get the random phases of the nth note and later ones (only for the level probe)
    void reset() noexcept;

    // Everything kept per control tick (see Tick) is made anew at its next use. The engine calls it when something changed; the tests call it to compare.
    void forgetTicks() noexcept { if (++tickSerial == 0) tickSerial = 1; }      // 0 is taken, also after four billion of them

    void setParams (const Params& p) noexcept
    {
        static_assert (std::is_trivially_copyable_v<Params>);
        if (std::memcmp (&target, &p, sizeof (Params)) == 0) return;      // may miss that two values are equal, never that they differ
        target = p; forgetTicks();
    }
    void setMelodyEcho (const MelodyEchoParams& p) noexcept { if (echoPar.on && ! p.on) clearEchoes (true); echoPar = p; }
    // Stop, a jump of the song position, "all notes off": nothing that is still to come sounds any more
    void clearEchoes (bool quick) noexcept
    {
        echoes.clear(); for (auto& v : echoVoices) if (v.active) { v.pending = false; releaseVoice (v); if (quick) v.ampEnv.fastRelease(); }
    }
    int activeEchoes() const noexcept { int n = 0; for (auto& v : echoVoices) n += v.active ? 1 : 0; return n; }      // for tests
    float echoPitch (int k) const noexcept { return echoVoices[(size_t) k].active ? echoVoices[(size_t) k].pitchCur : -1.0f; }

    // Position of the host at the start of the next block, once per block before render(). Kept as whole samples (like the sequencer), so the movement does not depend on
    // how a host cuts its blocks. While the host stands still the beat runs on at its tempo; the first note after a rest of two beats then starts the movement at its beginning.
    void setTransport (bool playing, double ppq, double bpm) noexcept
    {
        samplesPerBeat = 60.0 * sr / std::min (999.0, std::max (5.0, bpm)); transportOn = playing;
        if (playing) { transportAt = std::floor (ppq * samplesPerBeat + 0.5); transportClock = sampleClock; }
    }

    void lfoRestart() noexcept { lfoPhase = 0.0; lfoSm = 0.0f; for (auto& x : moverPos) x = 0.0; restartMore(); }   // transport start; the phase otherwise free-runs on the control grid

    // subOut: optional buffer of >= num samples. With params.subBypass the sub oscillators are written there instead of into `out`
    // (and `out` stays free of them); otherwise they are mixed into `out` and subOut is cleared.
    // Per-sample additive modulation of the global effects (constant within a 16-sample tick, so block-size independent): the processor adds
    // drive[i] to the distortion drive and echoMix[i] / echoFb[i] to the echo send and feedback. echoUsed is set when any echo value was non-zero.
    struct WayOut { float *l[2] {}, *r[2] {}; bool used[2] {}; };      // what goes to the ways A and B; a way that is not used is not written
    struct FxModOut { float* drive = nullptr; float* echoMix = nullptr; float* echoFb = nullptr; bool echoUsed = false; float* echoTime = nullptr; float* spaceMix = nullptr; float* reverbTime = nullptr; float* const* more = nullptr; /* kNumFxMod buffers */ /* those behind kNumOldFxMod only with moreUsed */ float *melodyL = nullptr, *melodyR = nullptr; ChordEvent* chord = nullptr; int chordMax = 0, chordEvents = 0; int* starts = nullptr; int startMax = 0, startEvents = 0; int* offs = nullptr; int offMax = 0, offEvents = 0; bool moreUsed = false; WayOut* ways = nullptr; };      // offs: all notes off / all sound off      // melody: the answers of the melody echo; chord: every change of the held keys

    void render (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, int start, int num, float* subOut = nullptr, float* gateOut = nullptr, FxModOut* fx = nullptr) noexcept;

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
        uint32_t seed = 1u; float varOct = 0.0f; double driftT = 0.0; struct Thrown { double at[kMaxUnison] {}; uint32_t seed = 0; int U = 0; bool paired = false; }; Thrown thrown[2];      // unison "Zufall": the places of this note
        float osH[kMaxUnison][kOsHist] {}; unsigned osW = 0; bool osLive = false;                  // 2x oversampling: input history per oscillator (96 kHz samples), write index, history valid
        double sph[kMaxUnison] {}, mph[kMaxUnison] {}, rph[kMaxUnison] {}; float sdel[kMaxUnison] {};   // sync slave / PM modulator / ring carrier phases, pending sync step
        double ph2[kMaxUnison2] {}; float sdel2[kMaxUnison2] {}, os2H[2][kOsHist] {}; bool sync2Was = false, os2Live = false;                 // oscillator 2 per unison oscillator: phase, pending sync step; 2x history (left or mono, right)
        struct DrawnKept      // level match of a drawn curve as last worked out
        {
            double a = -1.0, inc = 0.0; float pos = 0.0f, w = 0.0f, share = 0.0f; int curve = 0, tables = 0; shaper::Trim trim;
            bool of (double a_, double inc_, float pos_, float w_, float share_, int curve_, int tables_) const noexcept { return a == a_ && inc == inc_ && pos == pos_ && w == w_ && share == share_ && curve == curve_ && tables == tables_; }
            void keep (double a_, double inc_, float pos_, float w_, float share_, int curve_, int tables_, const shaper::Trim& t) noexcept { a = a_; inc = inc_; pos = pos_; w = w_; share = share_; curve = curve_; tables = tables_; trim = t; }
        } drawnKept[4];
        shaper::Memory shMem1[kMaxUnison], shMem2[kMaxUnison2]; int shKind[4] {}; bool fundWas[2] {}, shUsed = false; bool shLate1 = false, shLate2 = false, osFill = false, os2Fill = false, fresh = true;      // shapers: last arguments and filters, their kinds; the doubled rate runs because of them; its history has to be filled
        double ph3 = 0.0; uint32_t rng3 = 1u; float lp3 = 0.0f, lp3b = 0.0f, nz3 = 0.0f, pmEnv = 0.0f, pmEnvPrev = 0.0f; bool pmDecay = false;      // oscillator 3: phase, noise state; envelope of the PM depths
        double apX[3] {}, apY[3] {}; int panSlot = 0;                                             // width: all-pass chain of the side signal; place in the panorama of a chord
        uint32_t clickRng = 1u; int clickAge = 1 << 30; float pk0 = 0, pk1 = 0, pk2 = 0;          // note-on noise burst: generator state, age in samples, pink filter
        unsigned age = 0;
        Adsr   ampEnv, fltEnv;
        Filter2 f2, f2R; int f2Type = 0;
        struct VMod { float pitch = 0, wt = 0, warp = 0, detune = 0, sub = 0, click = 0, cut = 0, res = 0, pre = 0, sync = 0, f2cut = 0, f2res = 0, warpOnly = 0, pmOnly = 0, amp = 0, pan = 0, o2lvl = 0, o2pit = 0, o2pos = 0, o2pw = 0, width = 0, o3lvl = 0, o3pit = 0, o3pos = 0, pmAll = 0, drift = 0, o1lvl = 0, spc[SpectralParams::kNumValues] {}, hy[kNumHyMod] {}, ko[kNumKoMod] {}, fm = 0, fltDec = 0, pt[4] {}, c5[kNumC5Mod] {}, c6[kNumC6Mod] {}; } mod, modPrev;   // Paket 3: this tick's modulation of the voice (modPrev = last tick, for ramps)
        float pm[moves::kMaxPointMods] {};      // bound curve points: source times depth
        double mvPos[kNumMovers] {}; float mv[kNumMovers] {}, lfo3Fade = 1.0f; Adsr env3, env4;       // movement sources of this note
        float more[kNumMore] {}, moreFade[kNumNewLfos] { 1.0f, 1.0f, 1.0f }; double morePos[kNumNewLfos + 1] {}; moves::Orbit orbit[kNumChaos]; int orbitKind[kNumChaos] { -1, -1 }; unsigned count = 0;      // chaos, LFO 4 to 6, path of this note; which note it is
        float zone[kNumZones] { 1, 1, 1, 1, 1, 1 }, zoneWas[kNumZones] { 1, 1, 1, 1, 1, 1 }; bool zoned = false;      // share of each source for this key and stroke
        float mapSm[kNewModSlots] {};                     // connections 17 to 24: the source behind its map, without the edges of the steps
        float polyAt = 0.0f, polyAtSm = 0.0f;             // polyphonic aftertouch of the key this voice plays (raw and smoothed)
        float lfo2Ph = 0.0f, lfo2A = 0.0f, lfo2B = 0.0f, lfo2Out = 0.0f; uint32_t lfo2Rng = 1u; float lfoFade1 = 1.0f, lfoFade2 = 1.0f, lfo1Fix = 0.0f; double lfoRun = 0.0; int lfoAge = 0; float glideStep = 0.0f; int glideNote = -1, pendingFrom = -1; uint32_t noiseRng = 1u, noiseRng2 = 2u; float npk[2][3] {}, nhp[2] {}; double satX[2] {}, satF[2] {}; bool syncWasOn = false; bool spcLive = false, kornLive = false, kornReady = false;
        float varF2 = 0.0f, varPitch = 0.0f, varPan = 0.0f, varWt = 0.0f, decAmpExp = 1.0f, decFltExp = 1.0f, effAmp = 1.0f, effFlt = 1.0f, ampDec = 0.0f, fltDec = 0.0f, ampShR = 0.0f, fltShR = 0.0f, envAtFilter = -1.0f;   /* M01 voice variance */
        float dampFor = -1.0f, menv = 0.0f; double damp = 0.0;
        // what the last tick worked out (see Once); a new voice and another sample rate start without
        double f2Oct = 10.0; float f2ResE = 0.0f; double svfFor = std::numeric_limits<double>::quiet_NaN(), f2For = std::numeric_limits<double>::quiet_NaN(); Inputs<3> f2In; Once<float> hzOf; Once<double> o2RatioOf, o3RatioOf, spcRatioOf; Inputs<6> varDecIn; Inputs<2> resGainIn; float resGain = 1.0f;
 bool menvDecay = false; float lfoPh = 0.0f, lfoSm = 0.0f, rnd = 0.0f, keyVal = 0.0f, resEff = 0.0f, accMem = 0.0f;
        Svf    filter, filterR;                          // filterR only runs while the voice is in the stereo-unison path
    };

    static float hashF (uint32_t seed, uint32_t a, uint32_t b) noexcept     // deterministic float in [0,1)
    {
        uint32_t x = seed ^ (a * 0x9E3779B1u) ^ (b * 0x85EBCA77u); x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
        return (float) (x >> 8) * (1.0f / 16777216.0f);
    }
    double startPhase (const Voice& v, int u) const noexcept;
    double legacyPhase (const Voice& v, int u) const noexcept { return target.uniRandPhase ? (double) hashF (v.seed, (uint32_t) u, 9u) : (u == 0 ? 0.0 : 0.2137 * u); }

    double startPhase2 (const Voice& v, int u) const noexcept { const double p = startPhase (v, target.phaseMode >= 2 || (u > 0 && target.uniRandPhase) ? kMaxUnison + u : u) + (double) target.osc2Phase; return p - std::floor (p); }
    void startOsc2 (Voice& v) const noexcept { for (int u = 0; u < kMaxUnison2; ++u) v.ph2[u] = startPhase2 (v, u); v.ph3 = startPhase (v, target.phaseMode >= 2 ? kMaxUnison + kMaxUnison2 : 0); }

    // Panorama of a chord: every sounding voice holds one of these places, a new note takes the first free one (a line of single notes stays in the centre)
    static constexpr float kPanPlaces[16] { 0.0f, -0.8f, 0.8f, -0.4f, 0.4f, -1.0f, 1.0f, -0.6f, 0.6f, -0.2f, 0.2f, -0.9f, 0.9f, -0.5f, 0.5f, 0.7f };
    int freePanSlot (const Voice& me) const noexcept
    {
        if (isEcho (me)) return 0;                                   // an answer has a place of its own
        unsigned used = 0; for (auto& v : voices) if (&v != &me && v.active) used |= 1u << v.panSlot;
        int k = 0; while (k < kNumVoices - 1 && (used & (1u << k)) != 0) ++k; return k;
    }

    void resetOscExtras (Voice& v) noexcept;

    static void setVarDecay (Voice& v, const AdsrCoefs& a, const AdsrCoefs& f) noexcept
    {
        if (! v.varDecIn.changed (a.decay, f.decay, a.shaped ? a.shapeR : -1.0f, f.shaped ? f.shapeR : -1.0f, v.effAmp, v.effFlt)) return;
        v.ampDec = std::pow (a.decay, v.effAmp); v.fltDec = std::pow (f.decay, v.effFlt);
        v.ampShR = a.shaped ? 1.0f - std::pow (1.0f - a.shapeR, v.effAmp) : 0.0f; v.fltShR = f.shaped ? 1.0f - std::pow (1.0f - f.shapeR, v.effFlt) : 0.0f;
    }
    // The decay times of a voice: its own variance, its sound card and what the matrix does to the filter (target 85, two octaves of time)
    void findDecays (Voice& v, bool starting) const noexcept
    {
        const float a = v.effAmp, f = v.effFlt; v.effAmp = v.decAmpExp; v.effFlt = v.decFltExp;
        if (kartenCur > 0.0f) { const float t = 1.0f / (1.0f + (moves::kCards[indexOf (v) & 7].decay - 1.0f) * kartenCur); v.effAmp *= t; v.effFlt *= t; }
        if (v.mod.fltDec != 0.0f) v.effFlt *= std::exp2 (-2.0f * std::min (1.5f, std::max (-1.5f, v.mod.fltDec)));
        if (starting && (a != v.effAmp || f != v.effFlt)) setVarDecay (v, AdsrCoefs::make (target.amp, sr, target.envDecayShape), AdsrCoefs::make (target.flt, sr, target.envDecayShape));
    }

    // M01 free drift: white noise through two one-pole low-passes (0.15 and 1.5 Hz) on the control grid, scaled to unit variance and soft-limited;
    // the result has about the same rms (0.51) and peak (1) per cent of drift_cents as the two sines of the old mode.
    void advanceDrift (int from, int to) noexcept
    {
        for (int vi = from; vi < to; ++vi)
            for (int u = 0; u < kMaxUnison; ++u)
            {
                driftX[vi][u] += driftA * (randBipolar (driftRng[vi][u]) - driftX[vi][u]);
                driftY[vi][u] += driftB * (driftX[vi][u] - driftY[vi][u]);
                driftW[vi][u] = std::tanh (0.6776f * driftY[vi][u] * driftNorm);
            }
    }

    // Timbre drift: walks per voice of their own, rms 1, limited to about +-2. Two one-pole low-passes, corners 0.4 and 1.6 Hz at timbre_rate 0.5.
    enum TimbreWalk { twPos, twRipple, twBias, twPitch, twPos2, twRipple2, twBalance, twDetune2, twCutoff, kNumTimbreWalks };
    void advanceTimbre (int from, int to) noexcept;
    void setTimbreRate (float rate) noexcept
    {
        tdRate = rate; const double f = rate == 0.5f ? 1.0 : std::exp2 (5.169925 * ((double) rate - 0.5));      // 6^(-1..1)
        const double fT = sr / (double) kControlPeriod, a = 1.0 - std::exp (-6.283185307179586 * 0.4 * f / fT), b = 1.0 - std::exp (-6.283185307179586 * 1.6 * f / fT), p = 1.0 - a, q = 1.0 - b;
        tdA = (float) a; tdB = (float) b; tdNorm = (float) (1.0 / std::sqrt ((1.0 / 3.0) * a * a * b * b * (1.0 + p * q) / ((1.0 - p * p) * (1.0 - q * q) * (1.0 - p * q))));
    }
    void resetTimbre() noexcept
    {
        setTimbreRate (target.timbreRate);
        for (int vi = 0; vi < kAllVoices; ++vi)
            for (int k = 0; k < kNumTimbreWalks; ++k)
            {
                tdRng[vi][k] = 0x3C6EF372u ^ (uint32_t) ((vi * kNumTimbreWalks + k + 1) * 0x9E3779B1u); float z = 0.0f; for (int n = 0; n < 12; ++n) z += randBipolar (tdRng[vi][k]);
                tdX[vi][k] = tdY[vi][k] = 0.5f * z / tdNorm; tdPrev[vi][k] = tdW[vi][k] = 2.0f * std::tanh (0.6f * tdY[vi][k] * tdNorm);
            }
    }
    // Strength of the walks for one voice: the control plus the matrix target "timbre drift" (without a route exactly the control)
    static float driftWith (float strength, float mod) noexcept { return mod == 0.0f ? strength : timbreStrength (unitOf (std::pow (strength, 1.0f / kTimbreCurve) + mod)); }
    float driftNow (const Voice& v) const noexcept { return driftWith (tdCur, v.mod.drift); }
    float driftWas (const Voice& v) const noexcept { return driftWith (tdPrevAmt, v.modPrev.drift); }
    // The closed filter breathes: up to +-0.4 octaves at full strength, nothing from 8 kHz on (an open filter has nothing to move).
    double timbreCutoff (const Voice& v, double oct) const noexcept
    {
        const float td = driftNow (v); if (td <= 0.0f) return 0.0;
        return (double) (kTimbreCut * td * tdW[indexOf (v)][twCutoff]) * std::min (1.0, std::max (0.0, 0.5 * (12.965784 - oct)));
    }

    void resetDrift() noexcept;

    // Band-limiting residual for a step at phase 0 (t in [0,1), dt = phase increment): two-sample parabola.
    static float polyBlep (double t, double dt) noexcept
    {
        if (t < dt)        { const double x = t / dt;        return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt)  { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }

    static float midiToHz (float note) noexcept { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    // --- Paket 3 modulation matrix (everything evaluated on the 16-sample grid or at note-on: block-size independent) ---------
    static float lfoShapeValue (int shape, float p) noexcept
    {
        switch (shape)
        {
            case 1:  return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
            case 2:  return p < 0.5f ? 1.0f : -1.0f;
            case 3:  return 1.0f - 2.0f * p;
            default: return std::sin (6.28318530718f * p);
        }
    }
    float randBipolar (uint32_t& st) noexcept { st = st * 1664525u + 1013904223u; return (float) (st >> 8) * (2.0f / 16777216.0f) - 1.0f; }

    // --- LFO shaping per voice (M04) ---------------------------------------------------------------------------------------------
    bool lfo1PerVoice() const noexcept { return target.lfo1Retrig || target.lfo1Oneshot; }
    float lfo1Start() const noexcept { const float p = target.lfo1Phase; return p > 0.0f && p < 1.0f ? p : 0.0f; }
    bool lfo1Shaped() const noexcept { return target.lfo1DelayMs > 0.0f || target.lfo1FadeMs > 0.0f || target.lfo1Oneshot || target.lfo1Uni || (lfo1PerVoice() && lfo1Start() > 0.0f); }
    float lfoGainAt (int ageTicks, float delayMs, float fadeMs) const noexcept   // 0 during the delay, smoothstep over the fade, then 1
    {
        if (delayMs <= 0.0f && fadeMs <= 0.0f) return 1.0f;
        const float ms = (float) ((double) ageTicks * kControlPeriod * 1000.0 / sr);
        if (ms < delayMs) return 0.0f;
        if (fadeMs <= 0.0f) return 1.0f;
        const float x = std::min (1.0f, (ms - delayMs) / fadeMs);
        return x * x * (3.0f - 2.0f * x);
    }
    void followFade (float& g, float to) const noexcept { g = to >= g ? to : g + (to - g) * smoothCoef; }   // downwards (retrigger of a sounding voice) is smoothed
    float lfo1Of (const Voice* v, bool withFade) const noexcept
    {
        float x = (v != nullptr && lfo1PerVoice()) ? v->lfoSm : lfoSm;
        if (target.lfo1Uni) x = 0.5f + 0.5f * x;
        return (v != nullptr && withFade) ? x * v->lfoFade1 : x;
    }

    // --- movement sources: LFO 3, curves, steps ---
    float moverOf (int m, const Voice* v) const noexcept { return target.moverClock[m].mode == 0 ? moverOut[m] : (v != nullptr ? v->mv[m] : moverHeld[m]); }
    float moverValue (int m, double pos, const Voice* v) const noexcept
    {
        const int mode = target.moverClock[m].mode; const bool once = v != nullptr && mode == 2;
        if (m == 0) return lfoValue (target.lfo3Shape, pos, target.lfo3Phase, once, v != nullptr ? v->seed : 0x2545F491u);
        if (m == 3) return stepValue (target.steps, pos, v != nullptr, once);
        const float loop = v != nullptr ? target.curveLoop[m - 1] : 0.0f; const float* const by = (v != nullptr ? v->mod.pt : pointShared) + 2 * (m - 1);      // where the matrix pushes the chosen point, one tick late
        if (pointMods.n > 0 && (curveBound >> (m - 1) & 1u) != 0) return curveValue (boundCurve (m - 1, v != nullptr ? v->pm : pointSharedPm, by), pos, once, loop);
        if (pointsRouted && (by[0] != 0.0f || by[1] != 0.0f)) return curveValue (moves::moved (target.curve[m - 1], target.pl.pick (m == 1 ? plPoint1 : plPoint2, kCurvePoints + 1), moves::kPointX * by[0], moves::kPointY * by[1]), pos, once, loop);
        return curveValue (target.curve[m - 1], pos, once, loop);
    }
    // Curve c with what is bound to its points (values from the tick before) and with the matrix on its chosen point
    CurveShape boundCurve (int c, const float* values, const float* by) const noexcept
    {
        moves::PointShift s;
        for (int k = 0; k < pointMods.n; ++k)
        {
            const auto& b = pointMods.m[k]; if (b.curve != c || b.point >= kCurvePoints) continue;
            if (b.axis == moves::paX) s.x[b.point] += moves::kPointX * values[k]; else if (b.axis == moves::paY) s.y[b.point] += moves::kPointY * values[k]; else s.bend[b.point] += moves::kPointBend * values[k];
        }
        const int own = target.pl.pick (c == 0 ? plPoint1 : plPoint2, kCurvePoints + 1) - 1;
        if (pointsRouted && own >= 0 && own < target.curve[c].count()) { s.x[own] += moves::kPointX * by[0]; s.y[own] += moves::kPointY * by[1]; }
        return moves::shifted (target.curve[c], s);
    }
    void takePointMods() noexcept      // a new set of bindings, taken over at a control tick
    {
        pointMods = moveSetNow->points; curveBound = 0; for (int k = 0; k < pointMods.n; ++k) curveBound |= 1u << pointMods.m[k].curve;
    }
    void evalPointMods (const Voice* v, float* out, bool withFade) const noexcept
    {
        for (int k = 0; k < pointMods.n; ++k) out[k] = pointMods.m[k].depth * srcValue (pointMods.m[k].src, v, withFade, 1000 + k);
    }
    double moverStep (int m) const noexcept      // cycles (steps) per control tick
    {
        const auto& c = target.moverClock[m];
        return c.beats > 0.0f ? (double) kControlPeriod / (samplesPerBeat * (double) c.beats) : (double) c.hz * kControlPeriod / sr;
    }
    double sharedPos (int m) const noexcept { const auto& c = target.moverClock[m]; return c.beats > 0.0f ? beatPos / (double) c.beats : moverPos[m]; }
    // --- the movements of Hybrid 4: chaos, LFO 4 to 6, drawn path. They cost nothing while no connection asks for them.
    bool ownMore (int i) const noexcept { return i < 4 ? target.pl.pick (i < 2 ? plCha1Voice : plCha2Voice, 2) != 0 : target.newClock[i < 7 ? i - 4 : kNumNewLfos].mode != 0; }      // per note
    static unsigned moreBit (int s) noexcept { return s >= srcChaos1X && s <= srcLfo6 ? 1u << (s - srcChaos1X) : s == srcPathX ? 1u << 7 : s == srcPathY ? 1u << 8 : 0u; }
    unsigned moreAsked() const noexcept { unsigned m = 0; for (int k = kOldModSlots; k < kNumModSlots; ++k) m |= moreBit (target.slots[k].src) | moreBit (target.slots[k].via); for (int k = 0; k < pointMods.n; ++k) m |= moreBit (pointMods.m[k].src); return m; }      // a note may come before the first control tick
    double newStep (int j) const noexcept { const auto& c = target.newClock[j]; return c.beats > 0.0f ? (double) kControlPeriod / (samplesPerBeat * (double) c.beats) : (double) c.hz * kControlPeriod / sr; }
    double newShared (int j) const noexcept { const auto& c = target.newClock[j]; return c.beats > 0.0f ? beatPos / (double) c.beats : newPos[j]; }
    const moves::Path& pathNow() const noexcept { const int form = target.pl.pick (plPathForm, kNumPathForms); return form == pfOwn ? moveSetNow->path : pathWorks[(size_t) form]; }
    void newValue (int j, double pos, const Voice* v, float* out) const noexcept      // LFO j (0 to 2) or the path (3); out: the row
    {
        const bool once = v != nullptr && target.newClock[j].mode == 2; if (j == kNumNewLfos) { pathNow().at (pos, once, out[7], out[8]); return; }
        out[4 + j] = moves::newLfo (target.pl.pick (plLfo4 + 6 * j, kNumNewLfoShapes), pos, target.pl[(size_t) (plLfo4 + 6 * j + 4)], once, moves::OrbitStarts::mix ((v != nullptr ? v->count : 0u) * 0x9E3779B1u + 0x51A3u * (uint32_t) (j + 1)), *moveSetNow);
    }
    int chaosKind (int c) const noexcept { return target.pl.pick (c == 0 ? plCha1Type : plCha2Type, kNumChaosKinds); }
    void turnOrbit (moves::Orbit& o, int& kind, int c, unsigned note, float* out, bool stay) const noexcept      // stay: only where it is
    {
        const int want = chaosKind (c); if (kind != want) { kind = want; o = orbitStarts.start (want, note, (uint32_t) c); stay = true; }
        if (! stay) o.run (want, (double) target.pl[(size_t) (c == 0 ? plCha1Rate : plCha2Rate)] * moves::kTurn[want] * kControlPeriod / sr);
        out[2 * c] = o.outX (want); out[2 * c + 1] = o.outY (want);
    }
    const moves::Set* takeMoves() noexcept { const moves::Set* p; do { p = movesNext.load(); movesNow.store (p); } while (p != movesNext.load()); return p != nullptr ? p : &movesNone; }      // from the second look on nobody gives it back
    void advanceMore() noexcept;      // what all notes share
    void advanceMore (Voice& v) noexcept
    {
        if (moreUsed == 0) return; float to[kNumMore] {};
        for (int c = 0; c < kNumChaos; ++c) if ((moreUsed >> 2 * c & 3u) != 0 && ownMore (2 * c)) turnOrbit (v.orbit[c], v.orbitKind[c], c, v.count, to, false);
        for (int j = 0; j <= kNumNewLfos; ++j) { v.morePos[j] += newStep (j); if ((moreUsed >> (4 + j) & (j < kNumNewLfos ? 1u : 3u)) != 0 && ownMore (4 + j)) newValue (j, v.morePos[j], &v, to); }
        for (int i = 0; i < kNumMore; ++i) if ((moreUsed >> i & 1u) != 0) v.more[i] = ownMore (i) ? v.more[i] + (to[i] - v.more[i]) * smoothCoef : moreOut[i];
        for (int j = 0; j < kNumNewLfos; ++j) followFade (v.moreFade[j], lfoGainAt (v.lfoAge, 0.0f, target.pl[(size_t) (plLfo4 + 6 * j + 5)]));
    }
    void startMore (Voice& v, bool silent) noexcept
    {
        for (int& k : v.orbitKind) k = -1; for (double& x : v.morePos) x = 0.0; const unsigned asked = moreUsed | moreAsked(); if (asked == 0) return; float to[kNumMore] {};
        for (int c = 0; c < kNumChaos; ++c) if ((asked >> 2 * c & 3u) != 0 && ownMore (2 * c)) turnOrbit (v.orbit[c], v.orbitKind[c], c, v.count, to, true);
        for (int j = 0; j <= kNumNewLfos; ++j) if ((asked >> (4 + j) & (j < kNumNewLfos ? 1u : 3u)) != 0 && ownMore (4 + j)) newValue (j, 0.0, &v, to);
        if (silent) for (int i = 0; i < kNumMore; ++i) v.more[i] = ownMore (i) ? to[i] : moreOut[i];
        if (silent) for (int j = 0; j < kNumNewLfos; ++j) v.moreFade[j] = lfoGainAt (0, 0.0f, target.pl[(size_t) (plLfo4 + 6 * j + 5)]);
    }
    void restartMore() noexcept { for (double& x : newPos) x = 0.0; for (int& k : orbitKind) k = -1; playedNotes = echoNotes = 0; }      // the song begins: whatever was exported once sounds the same again
    void advanceMovers (bool rewired) noexcept;      // start of a tick, before the matrix
    void startMoves (Voice& v, bool silent) noexcept;      // silent: the voice starts from nothing, so no value has to glide
    void advanceMoves (Voice& v) noexcept
    {
        for (int m = 0; m < kNumMovers; ++m)
        {
            v.mvPos[m] += moverStep (m);
            if ((moverUsed >> m & 1u) != 0 && target.moverClock[m].mode != 0) v.mv[m] += (moverValue (m, v.mvPos[m], &v) - v.mv[m]) * smoothCoef;
        }
        followFade (v.lfo3Fade, lfoGainAt (v.lfoAge, 0.0f, target.lfo3FadeMs));
        if (envUsed) { v.env3.next (env3Coef, 0.0f); v.env4.next (env4Coef, 0.0f); }
        advanceMore (v);
    }

    float srcValue (int s, const Voice* v, bool withFade = true, int slot = 0) const noexcept;      // slot: which connection asks (every one has dice of its own)
    static float diceOf (const Voice& v, int slot) noexcept { uint32_t b; std::memcpy (&b, &v.rnd, 4); return 2.0f * hashF (b, (uint32_t) slot, 41u) - 1.0f; }      // every connection (and its "via") throws its own
    // Bend and map of the connections 17 to 24 (k from 16). The map comes and goes within 12 ms and its value follows in 5 ms: a step or a threshold is no click.
    float bentSource (int n, int s, const Voice* v, bool withFade) const noexcept { return moves::bent (srcValue (s, v, withFade, kOldModSlots + n), bendNow[n], isBipolar (s)); }
    float mapOf (int kind, float x, bool twoSided) const noexcept { return moves::mapped (kind, x, twoSided, target.curve[0], target.curve[1]); }
    float slotSource (int k, int s, const Voice* v, bool withFade, bool leaving = false) const noexcept
    {
        if (k < kOldModSlots) return srcValue (s, v, withFade, k);
        const int n = k - kOldModSlots; const float x = bentSource (n, s, v, withFade); if (leaving) return fadeMapW[n] <= 0.0f ? x : x + (mapOf (fadeMap[n], x, isBipolar (s)) - x) * fadeMapW[n];      // the outgoing route keeps the map it had
        return mapW[n] <= 0.0f ? x : x + ((v != nullptr ? v->mapSm[n] : mapShared[n]) - x) * mapW[n];
    }
    void stepMaps() noexcept      // once per control tick
    {
        const float step = (float) ((double) kControlPeriod / (0.012 * sr)); mapsOn = 0;
        for (int n = 0; n < slotEnd - kOldModSlots; ++n)
        {
            const ModSlot& sl = target.slots[kOldModSlots + n]; bendNow[n] += (sl.bend - bendNow[n]) * smoothCoef; if (std::abs (sl.bend - bendNow[n]) < 1.0e-5f) bendNow[n] = sl.bend;
            mapFresh[n] = mapW[n] <= 0.0f; if (sl.map != smOff) mapKind[n] = sl.map; mapW[n] = sl.map != smOff ? std::min (1.0f, mapW[n] + step) : std::max (0.0f, mapW[n] - step); if (mapW[n] > 0.0f) mapsOn |= 1u << n;
        }
    }
    void followMaps (Voice* v, bool now) noexcept
    {
        for (int n = 0; n < kNewModSlots; ++n)
        {
            const int s = target.slots[kOldModSlots + n].src; if ((mapsOn >> n & 1u) == 0 || s <= 0 || s >= kNumModSources) continue;
            const float x = bentSource (n, s, v, true), y = mapOf (mapKind[n], x, isBipolar (s)); float& m = v != nullptr ? v->mapSm[n] : mapShared[n]; if (now) m = y; else { if (mapFresh[n]) m = x; m += (y - m) * smoothCoef; }
        }
    }
    bool isBipolar (int s) const noexcept { return s == 3 ? ! target.lfo1Uni : kBipolar[s]; }
    float viaScale (int s, const Voice* v, bool withFade, int slot) const noexcept
    {
        if (s <= 0) return 1.0f;
        const float x = srcValue (s, v, withFade, slot + kNumModSlots);
        return isBipolar (s) ? 0.5f + 0.5f * x : x;      // bipolar sources scale as 0..1
    }
    void accumulate (const Voice* v, float* acc, bool withFade = true) const noexcept;
    void evalVoiceMod (Voice& v) const noexcept;
    float lfoPitchFix (const Voice& v) const noexcept { return 2.0f * v.lfo1Fix * lfoAmtPit; }   // semitones (the global LFO pitch is in bend units of 2 st)
    void advanceVoiceMod (Voice& v) noexcept;
    static float depthOf (float x) noexcept { return std::min (2.0f, std::max (0.0f, 1.0f + x)); }
    static float ampGainOf (float a) noexcept { return a != 0.0f ? std::max (0.0f, 1.0f + a) : 1.0f; }
    static void panGainsOf (float pan, float& l, float& r) noexcept     // constant-power balance, centre = unity on both channels
    {
        if (pan == 0.0f) { l = r = 1.0f; return; }
        const float a = 0.78539816f * (1.0f + std::min (1.0f, std::max (-1.0f, pan)));
        l = 1.41421356f * std::cos (a); r = 1.41421356f * std::sin (a);
    }
    // Global targets (distortion drive, echo send and time, space mix, LFO 1 rate) have one value for the whole instrument. Global sources are
    // the same for every voice anyway; per-note sources are averaged over the sounding voices, weighted by their level (amp envelope x
    // velocity gain), so a new quiet note does not take over the effect of a held chord and nothing jumps when a note starts or ends.
    void accumulateGlobal (float* acc) const noexcept;
    void sharePointMods() noexcept;
    // Unison stack: the outermost copies (with two voices: the second one) go up, or the one in the middle goes down
    double stackGoal (int u) const noexcept
    {
        const int kind = target.hy.pick (hUniStack, kNumUniStacks), U = unisonCur, last = U - 1; if (kind == usOff || U < 2) return 1.0;
        constexpr double fifth = 1.4983070768766815; const bool outer = u == last || (u == 0 && U > 2);
        if (kind == usOctave) return outer ? 2.0 : 1.0;
        if (kind == usFifthOctave) return U < 5 ? (u == last ? 2.0 : (outer ? fifth : 1.0)) : (outer ? 2.0 : (u == 1 || u == last - 1 ? fifth : 1.0));
        return u == last / 2 ? (kind == usMiddle12 ? 0.5 : 0.25) : 1.0;
    }
    // A copy an octave up is as strong but sounds louder, most of all below C3: the ear's curve (ITU-R BS.1770) over a saw at C0, C1 .. C10, log2 of the power
    static double earAt (double hz) noexcept
    {
        static constexpr double curve[] { -1.51, -0.522, 0.273, 0.673, 0.87, 1.063, 1.354, 1.77, 1.822, 1.649, 1.329 }; const double x = std::min (9.999, std::max (0.0, std::log2 (std::max (16.36, hz) / 16.3516))); const int k = (int) x; return curve[k] + (curve[k + 1] - curve[k]) * (x - (double) k);
    }
    float stackLevel (double hz, const double* ratio, const uni::Weights& level) const noexcept
    {
        double with = 0, without = 0; const double here = std::exp2 (earAt (hz)); for (int u = 0; u < unisonCur; ++u) { const double w = (double) level.a[u] * level.a[u], r = ratio[u]; without += w * here; with += w * (r == 1.0 ? here : std::exp2 (earAt (hz * r))); }
        return (float) std::sqrt (without / with);
    }
    // Once a control tick. Another stack under a sounding note: the copies slide to their new places, an octave in 12 ms, and the level goes with them. True while something moves.
    bool stepStack() noexcept
    {
        const bool snap = stackFor != unisonCur, was = stackOn; bool moved = false; stackFor = unisonCur; stackOn = target.hy.pick (hUniStack, kNumUniStacks) != usOff && unisonCur > 1; if (! was && ! stackOn && ! snap) return false;
        const double step = std::exp2 ((double) kControlPeriod / (0.012 * sr));
        for (int u = 0; u < unisonCur; ++u)
        {
            const double goal = stackGoal (u), from = stackNow[u]; stackPrev[u] = snap ? goal : from; stackNow[u] = snap || from == goal ? goal : from < goal ? std::min (goal, from * step) : std::max (goal, from / step);
            moved = moved || snap || stackNow[u] != from; stackOn = stackOn || stackNow[u] != 1.0 || stackPrev[u] != 1.0;
        }
        return moved;
    }
    // Where the copies lie (Source/UniShape.h): the curve once a control tick, "Zufall" anew for every note; the sides glide when "Seiten ausgeglichen" is switched. True when something is different now.
    bool stepPlaces (int o, int U) noexcept
    {
        const int kind = target.c6.pick (o == 0 ? c6O1Crv : c6O2Crv, kNumUniCurves); const bool paired = target.c6[c6Sym] > 0.5f; if (kind == curveNow[o] && U == placedFor[o] && paired == pairedNow[o]) return false;
        curveNow[o] = kind; placedFor[o] = U; pairedNow[o] = paired; uni::placesOf (kind, U, paired, spot[o], [] (int) { return 0.5; }); return true;
    }
    bool stepSides (int o, int U) noexcept;
    // While the sides glide the copies wander in straight lines over the control tick: from gL, gR of the last one to those of this one
    float leftOf (int u, int k) const noexcept { return slides[0] ? was1[u][0] + (gL[u] - was1[u][0]) * (float) (k + 1) * (1.0f / (float) kControlPeriod) : gL[u]; }
    float rightOf (int u, int k) const noexcept { return slides[0] ? was1[u][1] + (gR[u] - was1[u][1]) * (float) (k + 1) * (1.0f / (float) kControlPeriod) : gR[u]; }
    float left2Of (int u, int k) const noexcept { return slides[1] ? was2[u][0] + (g2L[u] - was2[u][0]) * (float) (k + 1) * (1.0f / (float) kControlPeriod) : g2L[u]; }
    float right2Of (int u, int k) const noexcept { return slides[1] ? was2[u][1] + (g2R[u] - was2[u][1]) * (float) (k + 1) * (1.0f / (float) kControlPeriod) : g2R[u]; }
    // log2 of the ratio of a copy whose place is thrown anew for every note
    double thrownOct (Voice& v, int o, int u, double cents) const noexcept
    {
        const int U = placedFor[o]; Voice::Thrown& t = v.thrown[o]; if (t.U != U || t.paired != pairedNow[o] || t.seed != v.seed) { t.U = U; t.paired = pairedNow[o]; t.seed = v.seed; uni::placesOf (ucRandom, U, t.paired, t.at, [&] (int k) { return (double) hashF (v.seed, (uint32_t) (k + 8 * o), 23u); }); }
        return t.at[u] * cents / 1200.0;
    }
    // The weights of the copies over one control tick, with "Aussenkopien" as straight lines
    void setBlend (const Voice& v, uni::Weights& w, int o, int U, const float* base, float sum) const noexcept
    {
        auto unit = [] (float x) { return std::min (1.0f, std::max (0.0f, x)); }; const float a = unit (blendPrev[o] + v.modPrev.c6[cmO1Blend + o]), b = unit (blendCur[o] + v.mod.c6[cmO1Blend + o]);
        uni::blended (b, U, base, w.a, sum); w.moves = a != b && U > 2; if (! w.moves) return;
        float to[kMaxUnison]; for (int u = 0; u < U; ++u) to[u] = w.a[u]; uni::blended (a, U, base, w.a, sum); for (int u = 0; u < U; ++u) w.s[u] = (to[u] - w.a[u]) / (float) kControlPeriod;
    }
    double unisonRatio (int u, float cents) const noexcept { return stackOn ? spreadRatio (u, cents) * stackNow[u] : spreadRatio (u, cents); }
    double spreadRatio (int u, float cents) const noexcept;

    void setFilter (Voice& v) noexcept;

    // key tracking source: (note-48)/24 as before, but no longer clamped at +-1 (C1..C5): leads/bells above C5 keep tracking; +-3.5 = full MIDI range
    WTS_INLINE float pitchOf (int note) const noexcept { return target.pl[plTuning] < 1.0f ? (float) note : tunedPitch (note); }      // key -> semitones, in the tuning that is chosen
    float tunedPitch (int note) const noexcept
    {
        const int t = target.pl.pick (plTuning, kNumTunings); if (t == tnEqual) return (float) note;
        if (t == tnOwn) return moveSetNow->tuning != nullptr ? (*moveSetNow->tuning)[(size_t) std::min (127, std::max (0, note))] : (float) note;
        return moves::tuned (note, t, target.pl.pick (plTuningRoot, 12));
    }
    // --- zones: which keys and strokes a source answers to. The keys are a sharp border; over eight steps of the stroke one layer goes over into the next at equal power.
    static float zoneOf (const PlValues& pl, int source, int note, float vel) noexcept
    {
        const size_t at = (size_t) (plZone + 4 * source); float kl = pl[at], kh = pl[at + 1], lo = pl[at + 2], hi = pl[at + 3]; if (kl > kh) std::swap (kl, kh); if (lo > hi) std::swap (lo, hi);
        if ((float) note < kl || (float) note > kh) return 0.0f; const float v = 127.0f * vel, a = lo > 0.0f ? (v - lo + 4.5f) * 0.125f : 1.0f, b = hi < 127.0f ? (hi + 4.5f - v) * 0.125f : 1.0f, x = std::min (1.0f, std::max (0.0f, std::min (a, b))); return x >= 1.0f ? 1.0f : std::sqrt (x);
    }
    bool zonesSet() const noexcept { for (int k = 0; k < kNumZones; ++k) { const size_t at = (size_t) (plZone + 4 * k); if (target.pl[at] > 0.0f || target.pl[at + 1] < 127.0f || target.pl[at + 2] > 0.0f || target.pl[at + 3] < 127.0f) return true; } return false; }
    void stepZones (Voice& v, bool now) const noexcept
    {
        if (! zonesOn && ! v.zoned) return; bool any = false;
        for (int k = 0; k < kNumZones; ++k)
        {
            const float to = zonesOn ? zoneOf (target.pl, k, v.note, v.velocity) : 1.0f; v.zoneWas[k] = v.zone[k]; v.zone[k] += (to - v.zone[k]) * 0.5f * smoothCoef; if (now || std::abs (to - v.zone[k]) < 1.0e-4f) v.zone[k] = to; if (now) v.zoneWas[k] = to;
            any = any || v.zone[k] != 1.0f || v.zoneWas[k] != 1.0f;
        }
        v.zoned = any;
    }
    static float keyValOf (int note) noexcept { return std::min (3.5f, std::max (-3.5f, ((float) note - 48.0f) / 24.0f)); }

    // --- note allocation -------------------------------------------------------------
    void remakeTick (const Voice& v) noexcept { ticks[indexOf (v)].serial = 0; }      // the voice changed inside the tick (a note began)
    void beginNote (Voice& v, int note, float vel, bool fresh) noexcept;

    void startPmEnv (Voice& v) const noexcept { v.pmDecay = target.pmEnvAttackMs < 0.1f; v.pmEnv = v.pmEnvPrev = v.pmDecay ? 1.0f : 0.0f; }      // attack 0: the first sample is already bright

    // Stolen voice has faded to (almost) silence: start the queued note. The amp envelope
    // keeps its tiny current value, so there is no discontinuity.
    void beginPending (Voice& v) noexcept;

    // --- mono / legato with a note stack --------------------------------------------------
    void removeHeld (int note) noexcept
    {
        for (int i = 0; i < nHeld; ++i)
            if (held[i].note == note) { for (int j = i; j < nHeld - 1; ++j) held[j] = held[j + 1]; --nHeld; return; }
    }

    void glideFrom (Voice& v, float from) noexcept { remakeTick (v); v.pitchGl = from; v.pitchCur = v.pitchPrev = from + v.penv + v.varPitch; v.glideNote = -1; }
    void takeNote (Voice& v, int note, float vel, bool retrigger, bool glide) noexcept;      // glide: false only for "fingered" without a second held key

    int prioIndex() const noexcept      // which held key sounds (nHeld > 0)
    {
        int best = nHeld - 1;
        if (target.monoPrio != 0)
            for (int i = 0; i < nHeld; ++i)
                if (target.monoPrio == 1 ? held[i].note < held[best].note : held[i].note > held[best].note) best = i;
        return best;
    }
    void monoNoteOn (int note, float vel) noexcept
    {
        removeHeld (note);
        if (nHeld == kMaxHeld) { for (int j = 0; j < nHeld - 1; ++j) held[j] = held[j + 1]; --nHeld; }
        held[nHeld++] = { note, vel };
        const Held h = held[prioIndex()];
        Voice& v = voices[0];
        if (h.note != note && v.active && v.gate && ! v.sustained && v.note == h.note) return;      // the new key has no priority: the sounding one stays
        const unsigned was = playedNotes; takeNote (v, h.note, h.vel, target.voiceMode == 1, ! target.glideFingered || nHeld > 1); if (playedNotes == was) v.count = ++playedNotes;      // slurred: a new note all the same
    }

    void monoNoteOff (int note) noexcept
    {
        removeHeld (note);
        Voice& v = voices[0];
        if (! v.active || v.note != note || ! v.gate || v.sustained) return;      // a held key that is not sounding: nothing to do
        if (sustainPedal) { v.sustained = true; return; }
        if (nHeld > 0) { const Held h = held[prioIndex()]; takeNote (v, h.note, h.vel, target.voiceMode == 1, true); }   // back to the previous (or lowest/highest) held key
        else releaseVoice (v);
    }

    // poly glide: the note the next voice starts from (-1 = no glide). "Fingered": only while another key is held.
    int polyGlideSource (int note) const noexcept
    {
        if (! target.polyGlide || target.glideSec <= 0.0005f || lastPolyNote < 0 || lastPolyNote == note) return -1;
        if (target.glideFingered)
        {
            bool other = false;
            for (auto& v : voices) other = other || (v.active && ((v.gate && ! v.sustained && v.note != note) || (v.pending && v.pendingNote != note)));
            if (! other) return -1;
        }
        return lastPolyNote;
    }
    void noteOn (int note, float vel) noexcept;

    void releaseVoice (Voice& v) noexcept
    {
        v.gate = false; v.sustained = false;
        v.ampEnv.gateOff(); v.fltEnv.gateOff(); v.env3.gateOff(); v.env4.gateOff();
    }

    void noteOff (int note) noexcept;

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

    void handleMidi (const juce::uint8* d, int n) noexcept;

    // ------------------------------------------------ melody echo
    static constexpr float kEchoAttack = 0.008f;
    struct EchoSlot { EchoNote n, next; bool swap = false; float gl = 1, gr = 1, coef = 1, lpL = 0, lpR = 0; };      // side, level and low-pass of one answering voice
    int indexOf (const Voice& v) const noexcept { return isEcho (v) ? kNumVoices + (int) (&v - &echoVoices[0]) : (int) (&v - &voices[0]); }
    bool isEcho (const Voice& v) const noexcept { return ! std::less<const Voice*>() (&v, &echoVoices[0]) && std::less<const Voice*>() (&v, &echoVoices[0] + kEchoVoices); }
    bool echoesSound() const noexcept { for (auto& v : echoVoices) if (v.active) return true; return false; }
    struct EchoSeeds      // the answers draw their random numbers elsewhere: the played notes sound the same with and without them
    {
        SynthEngine& e; const bool on;
        EchoSeeds (SynthEngine& en, bool use) noexcept : e (en), on (use) { swap(); }
        ~EchoSeeds() { swap(); }
        void swap() noexcept { if (on) { std::swap (e.ageCounter, e.echoAge); std::swap (e.noteRng, e.echoRng); std::swap (e.playedNotes, e.echoNotes); } }
    };
    void placeEcho (EchoSlot& s) noexcept { panGainsOf (s.n.pan, s.gl, s.gr); s.gl *= s.n.level; s.gr *= s.n.level; s.coef = (float) (1.0 - std::exp (-6.283185307179586 * std::min (0.45, (double) s.n.lpHz / sr))); }
    void startEcho (const EchoNote& n) noexcept
    {
        const int count = std::min (kEchoVoices, std::max (1, echoPar.voices)); int k = -1;
        for (int i = 0; i < count; ++i) if (! echoVoices[(size_t) i].active) { k = i; break; }
        if (k >= 0) { const EchoSeeds own (*this, true); echoSlot[k] = {}; echoSlot[k].n = n; placeEcho (echoSlot[k]); beginNote (echoVoices[(size_t) k], n.note, n.vel, true); return; }
        for (int i = 0; i < count; ++i) { auto& v = echoVoices[(size_t) i]; if (! v.pending && ! v.gate && (k < 0 || v.ampEnv.value() * echoSlot[i].n.level < echoVoices[(size_t) k].ampEnv.value() * echoSlot[k].n.level)) k = i; }      // the quietest one that is dying away
        if (k < 0) for (int i = 0; i < count; ++i) if (! echoVoices[(size_t) i].pending && echoSlot[i].n.level < n.level && (k < 0 || echoSlot[i].n.level < echoSlot[k].n.level)) k = i;      // else one of a later, quieter echo; if there is none this echo stays silent
        if (k < 0) return;
        auto& v = echoVoices[(size_t) k]; echoSlot[k].next = n; v.pendingNote = n.note; v.pendingVel = n.vel; v.pendingSustained = false; v.pendingFrom = -1; v.pending = true; v.gate = false; v.ampEnv.fastRelease(); v.fltEnv.gateOff();
    }
    void tickEchoes() noexcept;
    void renderEchoes (float* l, float* r, int m) noexcept;

    // Where notes begin, for the frozen chord (effect "Spektral")
    static bool isStart (const juce::uint8* d, int n) noexcept { return n >= 3 && (d[0] & 0xF0) == 0x90 && d[2] > 0; }
    static bool isAllOff (const juce::uint8* d, int n) noexcept { return n >= 3 && (d[0] & 0xF0) == 0xB0 && (d[1] == 120 || d[1] == 123); }
    void reportOff (int at) noexcept { if (fxOut != nullptr && fxOut->offs != nullptr && fxOut->offEvents < fxOut->offMax) fxOut->offs[fxOut->offEvents++] = at; }
    void reportStart (int at) noexcept { if (fxOut != nullptr && fxOut->starts != nullptr && fxOut->startEvents < fxOut->startMax) fxOut->starts[fxOut->startEvents++] = at; }
    // The held keys for the chord reverb: the six played last
    void reportChord (int at) noexcept;

    // 1 while at least one key is held (a voice with its gate on); changes with MIDI events and where the waiting note of a stolen voice begins. Used for the echo wet ducking.
    void fillGate (float* g, int n) const noexcept { float v = 0.0f; for (auto& x : voices) if (x.active && x.gate) v = 1.0f; for (int i = 0; i < n; ++i) g[i] = v; }

    // A stretch ends where the first waiting note of a stolen voice begins (see renderSplit): two that begin inside one tick then get age, count and chance in the order of time, not of their voices.
    // The voices of the melody echo are taken over the same way.
    int untilStart (int m, bool hasRight) noexcept
    {
        auto look = [&] (Voice& v, bool right)
        {
            if (! v.active || ! v.pending) return;
            Adsr env = v.ampEnv; const Tick& tick = tickOf (v, right); for (int i = 0; i + 1 < m; ++i) if (env.next (tick.aCoef, fastCoef) < 1.0e-4f) m = i + 1;
        };
        for (auto& v : voices) look (v, hasRight);
        if (fxOut != nullptr && fxOut->melodyL != nullptr) for (auto& v : echoVoices) look (v, true);
        return m;
    }

    void renderChunk (float* dst, float* dstR, float* sub, int n, int off, float* gateOut) noexcept;

    void startTick() noexcept;

    void endTick() noexcept
    {
        wtCur = wtNext;
        // Retire only on the global control grid: independent of host block size.
        for (auto& v : voices)
            if (v.active && ! v.pending && v.ampEnv.isIdle())      // VCA is after the filter: idle env == silent voice
                v.active = false;
        for (auto& v : echoVoices) if (v.active && ! v.pending && v.ampEnv.isIdle()) v.active = false;
    }

    double incrementFor (const Voice& v, float pitch, float bend) const noexcept
    {
        return (double) midiToHz (pitch + 2.0f * bend) / sr;
    }

    // frequency factor of the pitch drift: `walk` = column of the free-running walks, `id` = hash index of the per-note sines
    double driftFactor (const Voice& v, int walk, uint32_t id) const noexcept;

    // one sample of the note-on burst noise (white or pink), shared by the pre- and post-filter position
    float clickNoise (Voice& v) const noexcept
    {
        v.clickRng = v.clickRng * 1664525u + 1013904223u;
        float nz = (float) (int32_t) v.clickRng * (1.0f / 2147483648.0f);
        if (target.clickPink) { v.pk0 = 0.99765f * v.pk0 + nz * 0.0990460f; v.pk1 = 0.96300f * v.pk1 + nz * 0.2965164f; v.pk2 = 0.57000f * v.pk2 + nz * 1.0526913f; nz = 0.25f * (v.pk0 + v.pk1 + v.pk2 + nz * 0.1848f); }
        return nz;
    }
    // one sample of the continuous noise, channel 0 or 1 (stereo unison: the right channel is mostly its own noise, correlation 0.7)
    float noiseSample (Voice& v, int ch) const noexcept;

    // Everything a voice needs for one tick: the ends of all ramps, the routes in use, the mip levels. It depends on nothing but the tick (setupTick), so a tick that is cut
    // into pieces by notes or by the host's blocks computes it once. `serial` says for which state of the engine it was made (see tickSerial); 0 = make it anew.
    struct Ripple { float a = 0.0f, s = 0.0f, g = 1.0f, gs = 0.0f; double ph = 0.0, phS = 0.0; };
    struct Image { float c1 = 1, s1 = 0, c2 = 1, s2 = 0, k = 0, n = 1; };      // width: rotation of the two oscillators against each other (cosine, sine), what is still missing comes from an all-pass of oscillator 1 as side signal
    struct Tick
    {
        bool zoned = false; float zA[kNumZones] {}, zB[kNumZones] {};
        unsigned serial = 0; bool hasRight = false;
        double driftMul[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }, uRat[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }; float wtOff[kMaxUnison] {};
        float abA = 0.0f, abS = 0.0f, nzL = 0.0f, nzS = 0.0f; bool nzOn = false; float syncV = 1.0f, ampA = 1.0f, ampStep = 0.0f, panLA = 1.0f, panRA = 1.0f, panLStep = 0.0f, panRStep = 0.0f, warpE = 0.0f, pmE = 0.0f, wtMA = 0.0f, wtMStep = 0.0f, resGain = 1.0f, compV = 1.0f, compVS = 0.0f, compF = 1.0f, compFS = 0.0f, subLvl = 0.0f, clickV = 0.0f; bool compOn = false, subOn = false;
        AdsrCoefs aCoef, fCoef; drive::Setting drv;
        bool panOn = false, warpOn = false, pmOn = false, syncOn = false, ringOn = false, osOn = false;
        // oscillator 2: everything ramps linearly over the tick (previous -> current value incl. matrix)
        bool o2On = false, o2Pm = false, o2Ring = false, o2Sync = false, o2Os = false; WavetableSet::Mip mip2 { 0, 1.0f };
        float o2L = 0, o2LS = 0, o2P = 0, o2PS = 0, o2W = 0.5f, o2WS = 0; double o2R = 1.0, o2RS = 0, o2Drift = 1.0;
        bool o3On = false, o3Pm1 = false, o3Pm2 = false; WavetableSet::Mip mip3 { 0, 1.0f };
        float o3L = 0, o3LS = 0, o3P = 0, o3PS = 0, o3A = 1.0f, o3AS = 0, o3G = 0, o3GS = 0, pmES = 0.0f; double o3R = 1.0, o3RS = 0;
        // timbre drift (everything ramps over the tick): `a + rip * partner` with a level match for both oscillators, gain of oscillator 1 (balance), saturation bias
        Ripple rip1, rip2; float bal1 = 1.0f, bal1S = 0.0f; bool ripOn = false; double satBias = 0.0;
        double incA = 0, incB = 0, incStep = 0; bool mute[kMaxUnison] {}; WavetableSet::Mip mip[kMaxUnison] {};
        float wdA = 0.0f, wdB = 0.0f, tdA_ = 0.0f, tdB_ = 0.0f;       // width and timbre drift with the matrix, start and end of the tick (a note that starts inside the block brings its own)
        bool widthOn = false, o2Stereo = false, spcWide = false, stereo = false;
        bool spcOn = false, o1Off = false, o1Scaled = false; float sL0 = 0.0f, sLS = 0.0f, o1L = 1.0f, o1LS = 0.0f; spec::Settings spcSet; double spcRatio = 1.0; bool kornOn = false; float kL0 = 0.0f, kLS = 0.0f;
        uni::Weights w1, w2;      // level of every copy, w2 with norm2 in it
        double o2U[kMaxUnison2] { 1, 1, 1, 1, 1 }; float norm2 = 1.0f;
        double fmD = 0.0, fmDS = 0.0, fmR = 1.0, fmRS = 0.0;                                    // filter FM: depth, sine against the note
        Image img, imgS; double apA[3] {};
        bool loopOn = false; float loopA = 0.0f, loopS = 0.0f;                                  // filter 1 acts back on oscillator 1
        ofm::Set fm[2];                                                                         // the oscillators modulate each other
        shaper::Set sh1, sh2; WavetableSet::Mip shMip1[kMaxUnison][shaper::kMaxTracks] {}, shMip2[shaper::kMaxTracks] {};      // shapers of both oscillators, mip level of every read
    };
    int modTop = kOldModTargets;      // end of the targets in use: the ones behind the old 64 cost nothing while no connection goes there
    Tick ticks[kAllVoices]; unsigned tickSerial = 1;
    // Per voice, from the last tick (see Once). `tables` stands for the content of the wavetables, the values depend on it.
    struct PanKept { float x = std::numeric_limits<float>::quiet_NaN(), l = 1.0f, r = 1.0f; void at (float pan, float& a, float& b) noexcept { if (! (pan == x)) { panGainsOf (pan, l, r); x = pan; } a = l; b = r; } };
    struct TimbreKept { Inputs<5> in; unsigned tables = 0; float pos = 0, rip = 0, g = 1; double ph = 0; };
    struct ImageKept { Inputs<6> in; double inc = -1.0, corner = -1.0, ap[3] {}; unsigned tables = 0; Image g; Once<double> allPass[3]; };
    PanKept pans[kAllVoices]; TimbreKept timbreKept[kAllVoices][2]; ImageKept imageKept[kAllVoices]; unsigned tableSerial = 1; Once<float> f2OctOf, cutOctOf, timbreOf, noiseHpOf;
    struct AdsrKept { Inputs<7> in; AdsrCoefs c; const AdsrCoefs& at (const EnvParams& e, double rate, float shape) noexcept { if (in.changed (e.attack, e.decay, e.sustain, e.release, e.hold, e.relShape, shape)) c = AdsrCoefs::make (e, rate, shape); return c; } };
    AdsrKept ampKept, echoKept, fltKept; Once<float> pmDecOf, menvDecOf, penvDecOf, glideOf; Inputs<2> spreadIn; Inputs<3> detuneIn; Inputs<5> spread2In;
    void forgetKept() noexcept      // the sample rate is part of these
    {
        ampKept = echoKept = fltKept = {}; pmDecOf = menvDecOf = penvDecOf = glideOf = noiseHpOf = {}; for (auto& i : imageKept) i = {};
    }
public:
    void forgetAll() noexcept      // for the tests: an engine that keeps nothing from tick to tick has to sound the same
    {
        forgetTicks(); forgetKept(); wiringKnown = false; f2OctOf = cutOctOf = timbreOf = {}; spreadIn = {}; detuneIn = {}; spread2In = {}; ++tableSerial; constexpr double none = std::numeric_limits<double>::quiet_NaN();
        for (auto& p : pans) p = {};
        auto drop = [] (Voice& v) { v.dampFor = -1.0f; v.svfFor = v.f2For = none; v.f2In = {}; v.hzOf = {}; v.o2RatioOf = v.o3RatioOf = v.spcRatioOf = {}; v.varDecIn = {}; v.resGainIn = {}; };
        for (auto& v : voices) drop (v); for (auto& v : echoVoices) drop (v);
    }
private:

    const Tick& tickOf (Voice& v, bool hasRight) noexcept
    {
        Tick& tick = ticks[indexOf (v)];
        if (tick.serial == tickSerial && tick.hasRight == hasRight) return tick;
        setRoutes (v, tick, hasRight); setupTick (v, tick); tick.serial = tickSerial; tick.hasRight = hasRight;
        return tick;
    }
    // Which stages run at all; a note that starts inside the stretch keeps those of the stretch
    void setRoutes (const Voice& v, Tick& tick, bool hasRight) const noexcept
    {
        tick.widthOn = hasRight && (widthPrev > 0.0f || widthCur > 0.0f || widthRouted); tick.o2Stereo = hasRight && o2Wide && (target.osc2Route == 0 || target.osc2Route == 3);
        const bool spcHere = pinnedA != nullptr || pinnedB != nullptr;
        tick.spcWide = hasRight && spcHere && (spcCur[SpectralParams::width] > 0.0f || spcWideRouted) && (spcCur[0] > 0.0f || spcPrevLevel > 0.0f || v.mod.spc[0] != 0.0f || v.modPrev.spc[0] != 0.0f);
        tick.stereo = hasRight && ((unisonCur > 1 && spreadCur > 1.0e-4f) || tick.widthOn || tick.o2Stereo || tick.spcWide || kornHeard);
        tick.norm2 = unison2Cur > 1 ? (target.osc2Route == 3 ? std::pow ((float) unison2Cur, -0.8f) : 1.0f / std::sqrt ((float) unison2Cur)) : 1.0f;      // synced copies share their period and add up more than free ones
    }

    // Phase increment ramps linearly over the control tick (previous -> current pitch/bend): no pitch stairs, and still a pure
    // function of the tick grid, so block-size independent. Mip levels are chosen per tick from the tick's end increment.
    WTS_INLINE WavetableSet::Mip softMip (const WavetableSet& t, double inc) const noexcept { auto m = t.mipFor (inc); m.soft = frameSoft; return m; }
    void setupTick (Voice& v, Tick& tick) noexcept;
    // ---- source "Körner" (order "Hybrid 2"). Knobs are taken over at the control tick only, so it does not matter where in a tick the host moves them.
    bool kornRests() const noexcept { return ! kornAny && kornCur == 0.0f && kornPrev == 0.0f && target.ko[koLevel] == 0.0f && ! kornRouted && rawNext[0].load() == rawNow[0].load() && rawNext[1].load() == rawNow[1].load(); }
    void stepKorn() noexcept;
    void kornTick (Voice& v, bool allowed) noexcept      // the voice for this tick: at the control tick, or when its note begins
    {
        korn::Voice& k = kornVoices[(size_t) indexOf (v)]; if (! v.kornLive) { k.start (v.seed ^ 0x6B6F726Eu); v.kornLive = true; } v.kornReady = true;
        const double add = (double) (kornShift + v.mod.ko[kmoPitch]), drift = driftFactor (v, 2, 29u);
        k.tick (kornNow, { v.mod.ko[kmoPos], v.mod.ko[kmoSize], v.mod.ko[kmoDens], v.mod.ko[kmoSpray] }, (double) midiToHz (v.pitchCur + 2.0f * bendCur) * std::exp2 (add / 12.0) * drift,
                std::exp2 (((double) (v.pitchCur - v.pitchGl + 2.0f * bendCur) + add) / 12.0) * drift, v.note, allowed);
    }
    // One stretch of it, at the level of the oscillators
    void kornVoice (Voice& v, const Tick& tick, float* l, float* r, int a, int b, int tickPos) noexcept
    {
        for (int i = a; i < b; ++i) l[i] = r[i] = 0.0f; kornVoices[(size_t) indexOf (v)].process (kornNow, l + a, r + a, b - a, tickPos + a);
        for (int i = a; i < b; ++i) { const float g = tick.kL0 + tick.kLS * (float) (tickPos + i); l[i] *= g; r[i] *= g; } if (! tick.stereo) for (int i = a; i < b; ++i) l[i] = 0.5f * (l[i] + r[i]);
    }

    // The steepest place of every read over the tick. At the doubled rate a slope of 2 is free: up to there the table stays as bright as without shapers.
    static void shaperSlopes (const shaper::Set& set, double* steep, double top = 1.0) noexcept      // half of the steepness is left to the doubled rate, unless the modulation (top: its highest speed) needs that room itself
    {
        double most[2]; for (int s = 0; s < 2; ++s) most[s] = std::max (set.line[s].a, set.line[s].a + (double) kControlPeriod * set.line[s].aS);
        shaper::slopesOf (set.k, most, steep); for (int t = 0; t < shaper::tracksOf (set.k); ++t) steep[t] = std::max (1.0, (1.0 - 0.5 / top) * steep[t]);
    }
    // How much steeper oscillator 2 is read than its own pitch (as in the choice of mip2)
    double o2Slope (const Tick& tick) const noexcept
    {
        return (tick.fm[1].on ? tick.fm[1].top : 1.0) * (tick.o2Pm ? 4.0 : 1.0) * (tick.o3Pm2 ? 1.0 + 3.14159265 * (double) std::max (tick.o3L, tick.o3L + 16.0f * tick.o3LS) * tick.o3R / std::max (0.01, tick.o2R) : 1.0);
    }
    // Kinds, amounts (knob, matrix, fade between two kinds) and level match of the four shapers
    auto trimBetween (int osc, const WavetableSet& table, int kind, double amount, float pos, double hz, float share) const noexcept
    {
        auto t = shaper::trimOf (table, kind, amount, pos, hz); if (osc != 0 || pinnedPair == nullptr) return t;
        const auto b = shaper::trimOf (pinnedPair->b, kind, amount, pos, hz); t.gain += (b.gain - t.gain) * share; t.mean += (b.mean - t.mean) * share; return t;
    }
    // A note starts without its fundamental: one turn of its wave, 64 to 256 points as the pitch asks, tells how strong it is and where it stands. The same for all copies, each from its own phase.
    void seedFund (Voice& v, const Tick& tick, int o) noexcept;
    WTS_INLINE void setupShapers (Voice& v, Tick& tick) noexcept      // the two lines that every voice runs; the work sits in makeShapers
    {
        tick.sh1.on = tick.sh2.on = tick.sh1.fund = tick.sh2.fund = false; if ((warpKind[0] | warpKind[1] | warpKind[2] | warpKind[3]) == 0 && ! fundOn[0] && ! fundOn[1]) { v.fundWas[0] = v.fundWas[1] = false; return; }
        makeShapers (v, tick);
    }
    void makeShapers (Voice& v, Tick& tick) noexcept;
    static constexpr int kOsLate = kOsC / 2; static constexpr double kPulseHeight = 1.0;      // 7 samples: with the phases ahead by that much a reading lands where it was; step of a pulse (rms 0.5 at half width)

    double pmRatio() const noexcept { return target.pmRatio == 1 ? 2.0 : (target.pmRatio == 2 ? 1.5 : 1.0); }

    // One stretch of a voice, up to 16 samples inside one tick. The stages run one after the other over the whole stretch: oscillators (sourceVoice), filters of all
    // voices together (filterVoices), output (gainVoice, mixVoice). What is added to the output is kept apart, because the order of the sums is part of the sound (rounding).
    struct Stretch
    {
        alignas (16) float io[2][kControlPeriod], vg[kControlPeriod];                    // in front of, later behind the filters (left or mono, right); voice gain
        alignas (16) float noise[2][kControlPeriod], spec[2][kControlPeriod], click[kControlPeriod], sub[kControlPeriod];
        bool hasNoise, hasSpec, hasClick, hasSub;
        alignas (16) float only2[2][kControlPeriod];                                     // ways: what goes to filter 2 without filter 1
        alignas (16) float toWay[2][2][kControlPeriod];                                  // what single sources send to the ways A and B of the effects [way][channel]
    };
    Stretch stretches[kAllVoices]; VoiceFilterBank filterBank;

    // ---- order "Hybrid 1": drive per note, further filters, ways. They run beside the old path (runFilters, gainVoice), which stays as it is while `waysOn` is false.
    struct WayState      // of one voice
    {
        drive::Channel drv[2]; drive::Late late[10];     // late: noise and samples behind the filters (left, right), click, sub, sends to way A and B (left, right)
        ext::State ext[2][2]; ext::Coefs extWas[2][2], extNow[2][2]; bool extFresh[2][2] { { true, true }, { true, true } };      // further filter kinds: [filter 1 or 2][side of the fade]
        drive::Channel drv2[2]; double satX[2] {}, satF[2] {}, apX[3] {}, apY[3] {};      // ways: drive and saturation of what goes to filter 2 only, width of oscillator 3 on its own
        void reset() noexcept { for (auto& d : drv) d.reset(); for (auto& l : late) l.reset(); for (auto& f : extFresh) f[0] = f[1] = true; for (double& x : apX) x = 0.0; for (double& x : apY) x = 0.0; resetOnly2(); }
        void resetOnly2() noexcept { for (auto& d : drv2) d.reset(); satX[0] = satX[1] = 0.0; satF[0] = satF[1] = Filter2::fastTanhInt (0.0); }
    };
    // Ways: how much of every source goes into filter 1 (and from there on, in series), into filter 2 only, and past both filters. They glide together within 12 ms.
    enum { bsO1, bsO2, bsO3, bsSpc, bsNoise, bsKorn, bsClick, kBusSources }; enum { btFirst, btSecond, btPast, kBusTargets };
    struct Buses
    {
        float g[kBusSources][kBusTargets] {}, series = 1.0f;
        bool operator== (const Buses& o) const noexcept { if (series != o.series) return false; for (int k = 0; k < kBusSources; ++k) for (int t = 0; t < kBusTargets; ++t) if (g[k][t] != o.g[k][t]) return false; return true; }
        static Buses between (const Buses& a, const Buses& b, float x) noexcept { if (x >= 1.0f) return b; const float w = x * x * (3.0f - 2.0f * x); Buses r; for (int k = 0; k < kBusSources; ++k) for (int t = 0; t < kBusTargets; ++t) r.g[k][t] = a.g[k][t] + (b.g[k][t] - a.g[k][t]) * w; r.series = a.series + (b.series - a.series) * w; return r; }
        bool second() const noexcept { for (auto& k : g) if (k[btSecond] != 0.0f) return true; return false; }
    };
    Buses busFrom, busTo, busPrev, busNow; float busT = 1.0f; bool busOn = false, only2On = false;
    Buses busesFor (bool ways) const noexcept
    {
        Buses b; const bool beside = ways && target.hy.pick (hFltRoute, kNumFilterRoutes) == 1; b.series = beside ? 0.0f : 1.0f; static constexpr HyP which[] { hWayO1, hWayO2, hWayO3, hWaySpc, hWayNoise };
        for (int k = 0; k < kBusSources; ++k)
        {
            int way = ways && k < bsKorn ? target.hy.pick (which[k], kNumSourceWays) : ways && k == bsKorn ? target.ko.pick (koWay, kNumSourceWays) : (int) wyAsBefore; if (way == wyAsBefore) way = (k == bsSpc && target.spc.post) || (k == bsNoise && target.noisePost) ? wyDirect : wyBoth;
            b.g[k][btFirst] = way == wyFilter1 || way == wyBoth ? 1.0f : 0.0f; b.g[k][btSecond] = way == wyFilter2 || (way == wyBoth && beside) ? 1.0f : 0.0f; b.g[k][btPast] = way == wyDirect ? 1.0f : 0.0f;      // in series what enters filter 1 goes on through filter 2
        }
        return b;
    }
    // Returns whether anything goes another way than before
    bool stepBuses (bool now, float step) noexcept;
    static float across (const Buses& a, const Buses& b, int source, int to, int i) noexcept { return a.g[source][to] + (b.g[source][to] - a.g[source][to]) * ((float) i / (float) kControlPeriod); }
    // Which kind a filter is, and what it was: another kind fades in over 5 ms, both run meanwhile
    struct ExtSlot
    {
        int kind[2] { 0, 0 }, side = 0; float fade = 1.0f, fadePrev = 1.0f;
        bool fading() const noexcept { return fade < 1.0f || fadePrev < 1.0f; }
        bool uses (int s) const noexcept { return s == side || fading(); }
        bool on() const noexcept { return kind[side] != 0 || (fading() && kind[1 - side] != 0); }
        bool usesOld() const noexcept { return kind[side] == 0 || (fading() && kind[1 - side] == 0); }
    };
    static constexpr int kExtThru = kNumFilterKinds; ExtSlot extSlots[2], subSlot; std::vector<float> combMem; int combMask = 0; float compGate = 0.0f, compGatePrev = 0.0f, extIn[kAllVoices][2][kControlPeriod] {}, extOut1[kAllVoices][2][kControlPeriod] {};
    // "Formwandler": Y and the corners of the set glide, so another set is a way there and no step
    ext::FormSet forms[2]; float formY[2] { 0.5f, 0.5f }; int formAt[2] { 0, 0 }; bool formRests[2] { false, false };
    // "Pol/Nullstelle": the corners glide like those of the sets
    ext::PzSet pz[2] { ext::pzSet (PzValues {}, 0), ext::pzSet (PzValues {}, 1) }; ext::PzSet pzTo = pz[0]; PzValues pzFor; bool pzRests = true;
    void stepPz (bool now) noexcept
    {
        const bool other = std::memcmp (pzFor.data(), target.pz.data(), sizeof (float) * (size_t) kNumPzParams) != 0; if (! now && pzRests && ! other) return;
        if (other) { pzFor = target.pz; for (int c = 0; c < kNumPzCorners; ++c) for (int q = 0; q < kNumPzValues; ++q) pzTo.v[c][q] = ext::pzTarget (q, pzFor[(size_t) (c * kNumPzValues + q)]); }
        double most = 0.0; for (auto& s : pz) for (int c = 0; c < kNumPzCorners; ++c) for (int q = 0; q < kNumPzValues; ++q) { double& x = s.v[c][q]; x += (pzTo.v[c][q] - x) * (now ? 1.0 : (double) smoothCoef); most = std::max (most, std::abs (pzTo.v[c][q] - x)); }
        pzRests = now || most < 1.0e-5; if (pzRests) for (auto& s : pz) std::memcpy (s.v, pzTo.v, sizeof pzTo.v);
    }
    void stepForms (bool now) noexcept
    {
        stepPz (now);
        for (int f = 0; f < 2; ++f)
        {
            const float y = target.c5[(size_t) (c5F1Y + f)]; const int set = target.c5.pick (c5F1Set + f, kNumFormSets); if (! now && formRests[f] && set == formAt[f] && y == formY[f]) continue;
            const ext::FormSet& to = ext::formSet (set); formY[f] = now ? y : formY[f] + (y - formY[f]) * smoothCoef; if (std::abs (y - formY[f]) < 1.0e-5f) formY[f] = y;
            double most = 0.0; for (int c = 0; c < 4; ++c) for (int b = 0; b < 3; ++b) for (int q = 0; q < 4; ++q) { double& x = forms[f].v[c][b][q]; x += (to.v[c][b][q] - x) * (now ? 1.0 : (double) smoothCoef); most = std::max (most, std::abs (to.v[c][b][q] - x)); }
            const uint32_t nextVer = forms[f].ver + 1u; if (now || most < 1.0e-5) forms[f] = to; forms[f].ver = nextVer; formAt[f] = set; formRests[f] = now || most < 1.0e-5;
        }
    }
    float* combOf (int voice, int slot) noexcept { return combMem.data() + (size_t) (2 * voice + slot) * 2 * (size_t) (combMask + 1); }
    std::vector<WayState> wayStates = std::vector<WayState> ((size_t) kAllVoices); drive::HalfBand halfBand;
    bool waysOn = false; int vsFill = 0, vsKind = 0, vsPlace = vpBetween; float vsGate = 0.0f, vsGatePrev = 0.0f, hpGate = 0.0f, hpGatePrev = 0.0f, hpFor = 0.0f, hpTo = 4.3219f, hpOct = 4.3219f, dcCoef8 = 0.001f; drive::Setting hpSet;

    // Knobs, gates and ways of the hybrid controls, once per control tick. While all of them are off and nothing moves, one more step would change nothing: a sound without them skips it.
    HyValues restFor; bool rests = false, restPost = false, restNoisePost = false; float restKornWay = 0.0f;
    bool hybridRests() const noexcept { return rests && ! sendOn && restKornWay == target.ko[koWay] && restPost == target.spc.post && restNoisePost == target.noisePost && std::memcmp (restFor.data(), target.hy.data(), sizeof (float) * (size_t) kNumHyParams) == 0; }
    void stepHybrid() noexcept;
    // Once per control tick: kind and place of the drive only change while it is silent; its 15 samples of delay fade in and out with it
    void stepWays (bool now) noexcept;
    // Coefficients of the further kinds for the end of this tick, once per tick after setFilter(). They depend on the voice as it stands there, so a note that begins makes its own.
    void makeExt (Voice& v, int slot, int side, ext::Coefs& to) noexcept
    {
        makeKind (v, slot, extSlots[slot].kind[side], sr, to);
    }
    void makeKind (const Voice& v, int slot, int kind, double rate, ext::Coefs& to) const noexcept
    {
        const double var = (double) (hyCur[slot == 0 ? hF1Var : hF2Var] + v.mod.hy[slot == 0 ? hmF1Var : hmF2Var]);
        ext::make (to, kind, slot == 0 ? v.svfFor : v.f2Oct, (double) (slot == 0 ? v.resEff : v.f2ResE), var, (double) v.pitchCur, rate, (double) (formY[slot] + v.mod.c5[cmF1Y + slot]), &forms[slot], &pz[slot]);
    }
    void stepExt (Voice& v) noexcept
    {
        WayState& w = wayStates[(size_t) indexOf (v)];
        for (int f = 0; f < 2; ++f) if (extSlots[f].on()) for (int k = 0; k < 2; ++k) if (extSlots[f].uses (k) && extSlots[f].kind[k] != 0 && ! w.extFresh[f][k]) { w.extWas[f][k] = w.extNow[f][k]; makeExt (v, f, k, w.extNow[f][k]); }
    }

    float powerOf1 (float pos, float share) const noexcept      // oscillator 1, also between two tables
    {
        const float a = pinned1->powerAt (pos); if (pinnedPair == nullptr) return a;
        const float x = std::min (1.0f, std::max (0.0f, pos)) * (float) (WavetableSet::kMaxFrames - 1); const int f = std::min ((int) x, WavetableSet::kMaxFrames - 2); const float w = x - (float) f, r = 1.0f - share;
        return r * r * a + share * share * pinnedPair->b.powerAt (pos) + 2.0f * r * share * (pinnedPair->cross[f] + (pinnedPair->cross[f + 1] - pinnedPair->cross[f]) * w);
    }
    // How strong the sources are with their knobs as they stand (rms): what the level match of the drive starts from
    double sourceRms (const Tick& tick, bool end) const noexcept;
    void setupDrive (const Voice& v, Tick& tick) const noexcept
    {
        drive::Setting& d = tick.drv; d.kind = vsKind; if (vsKind == vdOctave) d.oct = drive::octaveAt (tick.incB);
        auto unit = [] (float x) { return (double) std::min (1.0f, std::max (0.0f, x)); }; constexpr double k = 1.0 / (double) kControlPeriod;
        const double a0 = unit (hyPrev[hVsAmt] + v.modPrev.hy[hmVsAmt]), a1 = unit (hyCur[hVsAmt] + v.mod.hy[hmVsAmt]), b0 = unit (hyPrev[hVsBias]), b1 = unit (hyCur[hVsBias]), m0 = unit (hyPrev[hVsMix]), m1 = unit (hyCur[hVsMix]);
        const double g0 = drive::factorOf (a0), g1 = a1 == a0 ? g0 : drive::factorOf (a1), o0 = drive::matchOf (vsKind, a0, b0, sourceRms (tick, false)), o1 = drive::matchOf (vsKind, a1, b1, sourceRms (tick, true));
        d.g = g0; d.gS = (g1 - g0) * k; d.b = drive::biasOf (vsKind, b0); d.bS = (drive::biasOf (vsKind, b1) - d.b) * k; d.out = o0; d.outS = (o1 - o0) * k; d.mix = m0; d.mixS = (m1 - m0) * k;
    }
    // The drive at its place. The high-pass sits behind both filters wherever the drive is, so it can stay when the drive moves.
    void driveVoice (Voice& v, int from, int to, int tickPos, bool only2 = false) noexcept
    {
        const int at = indexOf (v), n = to - from, first = tickPos + from; const Tick& tick = ticks[at]; WayState& w = wayStates[(size_t) at]; const float g0 = vsGatePrev, gS = (vsGate - vsGatePrev) / (float) kControlPeriod;
        for (int ch = 0; ch < (tick.stereo ? 2 : 1); ++ch)
        {
            float* io = (only2 ? stretches[at].only2 : stretches[at].io)[ch] + from;
            float dry[kControlPeriod]; const bool fades = vsGatePrev < 1.0f || vsGate < 1.0f; if (fades) std::copy (io, io + n, dry);
            (only2 ? w.drv2 : w.drv)[ch].run (tick.drv, halfBand, dcCoef8, io, first, n);
            if (fades) for (int i = 0; i < n; ++i) { const float g = g0 + gS * (float) (first + i); io[i] = (1.0f - g) * dry[i] + g * io[i]; }
        }
    }
    void lateRun (const Voice& v, int line, float* io, int from, int to, int tickPos) noexcept
    {
        const float gS = (vsGate - vsGatePrev) / (float) kControlPeriod; wayStates[(size_t) indexOf (v)].late[line].run (io + from, tickPos + from, to - from, vsGatePrev, gS);
    }
    void lateSides (const Voice& v, int from, int to, int tickPos) noexcept
    {
        Stretch& s = stretches[indexOf (v)]; for (int ch = 0; ch < 2; ++ch) { lateRun (v, ch, s.noise[ch], from, to, tickPos); lateRun (v, 2 + ch, s.spec[ch], from, to, tickPos); }
        lateRun (v, 4, s.click, from, to, tickPos); lateRun (v, 5, s.sub, from, to, tickPos);
        if (sendOn) for (int k = 0; k < 4; ++k) lateRun (v, 6 + k, s.toWay[k >> 1][k & 1], from, to, tickPos);
    }
    void lateAll (const Voice& v, int from, int to, int tickPos) noexcept
    {
        if (waysOn && vsKind != 0) lateSides (v, from, to, tickPos);
        if (! fmOn) return;
        Stretch& s = stretches[indexOf (v)]; for (int ch = 0; ch < 2; ++ch) { lateFm (v, ch, s.noise[ch], from, to, tickPos); lateFm (v, 2 + ch, s.spec[ch], from, to, tickPos); }
        lateFm (v, 4, s.click, from, to, tickPos); lateFm (v, 5, s.sub, from, to, tickPos);
        if (sendOn) for (int k = 0; k < 4; ++k) lateFm (v, 8 + k, s.toWay[k >> 1][k & 1], from, to, tickPos);
    }

    // ---- an oscillator moves filter 1 (FilterFm.h). Voices with it leave the common path of the filters: at the doubled rate every half sample has a corner of its own.
    // The gate fades the moved filter in and out; its 15 samples of delay go with it. Another source fades over as well, so nothing jumps.
    std::vector<ffm::Voice> fmVoices = std::vector<ffm::Voice> ((size_t) kAllVoices); float fmIn[kAllVoices][kControlPeriod] {}, fmWet[kAllVoices][2][kControlPeriod] {};
    bool fmOn = false, fmRouted = false, waysHy = false; int fmFill = 0; float fmGate = 0.0f, fmGatePrev = 0.0f, fmCur = 0.0f, fmPrev = 0.0f, fmOctCur = 0.0f, fmOctPrev = 0.0f, fmShare[kNumFmSources] { 1.0f }, fmSharePrev[kNumFmSources] { 1.0f }, uniLowCur = 0.0f;
    bool fmHears (int source) const noexcept { return fmOn && (fmShare[source] > 0.0f || fmSharePrev[source] > 0.0f); }
    void stepFm (bool now) noexcept;
    // ---- oscillators 1 and 2 modulate each other (OscFm.h). The gate fades the depth in and out; the kind and the source change where it stands at zero.
    struct OfmState { int kind = 0, source = 0; bool on = false, routed = false; float gate = 0, gatePrev = 0, d = 0, dPrev = 0, oct = 0, octPrev = 0; } ofm_[2];
    std::vector<ofm::Voice> ofmVoices = std::vector<ofm::Voice> ((size_t) kAllVoices); bool ofmOn = false; double ofmPhase[2][ofm::kHalf] {};      // ofmPhase: where oscillators 2 and 3 are read in the stretch at hand
    static constexpr int kOfmParam[2][4] { { c5O1Kind, c5O1Fm, c5O1Src, c5O1Ratio }, { c5O2Kind, c5O2Fm, c5O2Src, c5O2Ratio } };
    bool ofmHears (int source) const noexcept { return ofmOn && ((ofm_[0].on && ofm_[0].source == source) || (ofm_[1].on && ofm_[1].source == source)); }
    template <typename Fn> void eachVoice (Fn fn) noexcept { for (auto& v : voices) fn (v); for (auto& v : echoVoices) fn (v); }
    void stepOscFm (bool now) noexcept;
    // ---- filter 1 acts back on oscillator 1 (ofm::Loop). Its kind changes where the gate stands at zero.
    int loopKind = 0, loopMode = 0; bool loopOn = false, loopRouted = false; float loopGate = 0, loopGatePrev = 0, loopCur = 0, loopPrev = 0; std::vector<float> loopMem; int loopMask = 0;
    float* loopComb (int voice) noexcept { return loopMem.data() + (size_t) voice * 2 * (size_t) (loopMask + 1); }
    void stepLoop (bool now) noexcept
    {
        const float depth = target.c5[c5O1Fb]; const bool want = depth != 0.0f || loopRouted; if (! now && ! want && ! loopOn) return;
        const int kind = target.hy.pick (hF1Ext, kNumFilterKinds), mode = target.filterMode; auto fresh = [this] { eachVoice ([this] (Voice& v) { ofmVoices[(size_t) indexOf (v)].loop.reset(); }); };
        if (now) { loopKind = kind; loopMode = mode; loopCur = loopPrev = depth; loopOn = want; loopGate = loopGatePrev = want ? 1.0f : 0.0f; return; }
        if (! loopOn) { loopOn = true; loopKind = kind; loopMode = mode; loopCur = loopPrev = depth; loopGate = loopGatePrev = 0.0f; fresh(); return; }      // this tick runs without and fills the filter
        const float step = (float) ((double) kControlPeriod / (0.012 * sr)); loopPrev = loopCur; loopCur += (depth - loopCur) * smoothCoef; if (std::abs (depth - loopCur) < 1.0e-5f) loopCur = depth;
        const bool same = kind == loopKind && (kind != 0 || mode == loopMode); loopGatePrev = loopGate; loopGate = want && same ? std::min (1.0f, loopGate + step) : std::max (0.0f, loopGate - step);
        if (loopGate > 0.0f || loopGatePrev > 0.0f || (want && same)) return;
        if (want) { loopKind = kind; loopMode = mode; fresh(); } else loopOn = false;
    }
    static constexpr double kLoopTop = 3.0, kLoopSpread = 0.9;      // the two low-passes of the loop against the note; behind the diffusor, which holds back every partial for another while, lower
    void loopCorner (const Voice& v, ofm::Loop::Corner& to) const noexcept
    {
        const Tick& t = ticks[(size_t) indexOf (v)]; to.less = std::exp2 (-3.6 * (double) v.resEff) / (t.fm[0].on ? t.fm[0].top : 1.0);      // modulated, the wave runs up to `top` times as steep
        const bool bright = loopKind == 0 ? loopMode != 0 : loopKind == fkHigh24 || loopKind == fkBand24 || loopKind == fkDiffusor; to.soft = bright ? 1.0 - std::exp (-6.283185307179586 * std::min (0.25, 0.5 * (loopKind == fkDiffusor ? kLoopSpread : kLoopTop) * t.incB)) : 1.0;
        if (loopKind != 0) { makeKind (v, 0, loopKind, 2.0 * sr, to.ext); return; }
        to.g = std::tan (3.14159265358979323846 * std::min (0.45 * sr, std::max (10.0, std::exp2 (v.svfFor))) / (2.0 * sr)); to.k = std::max (v.damp, 0.03);
    }
    void moveLoop (const Voice& v) noexcept { ofm::Loop& l = ofmVoices[(size_t) indexOf (v)].loop; if (l.fresh) return; l.was = l.now; loopCorner (v, l.now); }      // once per tick, behind setFilter
    // The mean over a cycle of a table or the sub, kept for the two ends of a tick: a pure function of what stands in the key
    struct OfmKept { std::array<float, 9> key[2] {}; ofm::Cycle got[2]; unsigned tables[2] {}; int next = 0; bool full[2] {}; };
    std::vector<std::array<OfmKept, 2>> ofmKept = std::vector<std::array<OfmKept, 2>> ((size_t) kAllVoices);
    template <typename Fn> ofm::Cycle ofmCycle (const Voice& v, int o, const std::array<float, 9>& key, Fn make) noexcept
    {
        OfmKept& k = ofmKept[(size_t) indexOf (v)][(size_t) o]; for (int i = 0; i < 2; ++i) if (k.full[i] && k.tables[i] == (unsigned) tableSerial && k.key[i] == key) return k.got[i];
        const int i = k.next; k.next = 1 - i; k.full[i] = true; k.tables[i] = (unsigned) tableSerial; k.key[i] = key; return k.got[i] = make();
    }
    static double ofmPulse (const WavetableSet& t, double q, double w, float pos, WavetableSet::Mip mip) noexcept { double z = q + w; if (z >= 1.0) z -= 1.0; return (double) kPulseGain * ((double) t.readMorphMip (q, pos, mip) - (double) t.readMorphMip (z, pos, mip)); }
    double subRatioNow() const noexcept { return target.subOctDown >= 2 ? 0.25 : (target.subOctDown == 1 ? 0.5 : 1.0); }
    void setupOscFm (Voice& v, Tick& tick, int o) noexcept;      // behind the sources, whose levels and places it needs
    // What oscillator o hears in the samples a..b-1, two values each
    void hearOscFm (Voice& v, const Tick& tick, int o, const double* inc, int a, int b, int tickPos, const float (*o3s)[2], ofm::Run& run) noexcept;
    double ofmSub = 0.0, ofmSquare[ofm::kHalf] {};      // phase of the sub at the start of the stretch, its square
    void lateFm (const Voice& v, int line, float* io, int from, int to, int tickPos) noexcept { fmVoices[(size_t) indexOf (v)].late[line].run (io + from, tickPos + from, to - from, fmGatePrev, (fmGate - fmGatePrev) / (float) kControlPeriod); }
    // What moves the filter: the source before its level, made as strong as the sine (a table has rms 0.5)
    template <typename Fn> void hearFm (const Voice& v, int source, int a, int b, int tickPos, Fn at) noexcept
    {
        float* to = fmIn[indexOf (v)]; const float g0 = fmSharePrev[source], gS = (fmShare[source] - g0) / (float) kControlPeriod; for (int i = a; i < b; ++i) to[i] += (g0 + gS * (float) (tickPos + i)) * at (i);
    }
    static constexpr float kFmPeak = 1.41421356f;
    void movedFilter (Voice* const* list, int n, int from, int to, int tickPos, Svf::Mode mode) noexcept;      // fmWet: what enters, then what comes out
    // "Unten schmaler": how much of its detune a unison keeps, below middle C only
    double narrowAt (const Voice& v) const noexcept { return uniLowCur > 0.0f && v.pitchGl < 60.0f ? std::exp2 ((double) (v.pitchGl - 60.0f) / 12.0 * (double) uniLowCur) : 1.0; }

    // One filter of all voices: the old one (`old` runs it), a further kind, or both while one fades into the other
    template <typename Fn> void throughSlot (int slot, Voice* const* list, int n, int from, int to, int tickPos, Fn old) noexcept
    {
        const ExtSlot& e = extSlots[slot]; if (! e.on()) { old(); return; }
        for (int k = 0; k < n; ++k) { const int at = indexOf (*list[k]); for (int ch = 0; ch < (ticks[at].stereo ? 2 : 1); ++ch) std::copy (stretches[at].io[ch] + from, stretches[at].io[ch] + to, extIn[at][ch]); }
        if (e.usesOld()) old();
        const int m = to - from; const float w0 = e.fadePrev, wS = (e.fade - e.fadePrev) / (float) kControlPeriod; const bool combIn = e.fading() && ext::isComb (e.kind[e.side]);      // a comb that comes in gets its input faded: a hard start would come back after every round
        float in[kControlPeriod]; if (e.fading()) for (int i = 0; i < m; ++i) { const float t = w0 + wS * (float) (tickPos + from + i); in[i] = t * t * (3.0f - 2.0f * t); }      // no corner at either end
        for (int k = 0; k < n; ++k)
        {
            Voice& v = *list[k]; const int at = indexOf (v), channels = ticks[at].stereo ? 2 : 1; WayState& w = wayStates[(size_t) at]; float out[2][2][kControlPeriod];
            for (int side = 0; side < 2; ++side)
            {
                if (! e.uses (side)) continue;
                const int kind = e.kind[side]; float (*o)[kControlPeriod] = out[side];
                for (int ch = 0; ch < channels; ++ch) { const float* x = kind == 0 ? stretches[at].io[ch] + from : extIn[at][ch]; std::copy (x, x + m, o[ch]); if (combIn && side == e.side) for (int i = 0; i < m; ++i) o[ch][i] *= in[i]; }
                if (kind == 0 || kind == kExtThru) continue;
                if (w.extFresh[slot][side]) { w.extFresh[slot][side] = false; w.ext[slot][side].reset (v.seed + 77u * (uint32_t) slot); makeExt (v, slot, side, w.extNow[slot][side]); w.extWas[slot][side] = w.extNow[slot][side]; }
                ext::Runner::run (kind, w.ext[slot][side], w.extWas[slot][side], w.extNow[slot][side], combOf (at, slot), combMask, sr, o[0], o[channels - 1], tickPos + from, m);
            }
            for (int ch = 0; ch < channels; ++ch)
            {
                float* io = stretches[at].io[ch] + from; const float *b = out[e.side][ch], *a = out[1 - e.side][ch];
                if (! e.fading()) std::copy (b, b + m, io); else for (int i = 0; i < m; ++i) io[i] = (1.0f - in[i]) * a[i] + (combIn ? 1.0f : in[i]) * b[i];
            }
        }
    }
    // runFilters with something before, between or behind the filters
    void runWays (Voice* const* list, int n, int from, int to, int tickPos) noexcept;

    void renderVoices (Voice* vs, int count, int m, int tickPos, bool hasRight) noexcept;

    // A stolen voice whose queued note starts at sample `at` of the stretch, where the old one has become silent. amp and wtM are filled up to there.
    void renderSplit (Voice& v, Stretch& s, float* amp, float* wtM, int at, int m, int tickPos, bool hasRight) noexcept
    {
        Tick& tick = ticks[indexOf (v)]; Voice* const one[1] { &v };
        sourceVoice (v, tick, s, amp, wtM, 0, at, tickPos); filterVoices (one, 1, 0, at, 0, tickPos); lateAll (v, 0, at, tickPos); gainVoice (tick, s, 0, at, tickPos, hasRight);
        clockAt = sampleClock + (uint64_t) at;
        beginPending (v);
        clockAt = sampleClock;
        setupTick (v, tick);                                          // `serial` stays 0: the routes are looked at again with the next stretch
        for (int i = at + 1; i < m; ++i) { amp[i] = v.ampEnv.next (tick.aCoef, fastCoef); wtM[i] = tick.wtMA + tick.wtMStep * (float) (tickPos + i); }
        sourceVoice (v, tick, s, amp, wtM, at, m, tickPos); filterVoices (one, 1, at, m, at + 1, tickPos); lateAll (v, at, m, tickPos); gainVoice (tick, s, at, m, tickPos, hasRight);      // the envelopes of the new note move from the next sample on
    }

    // Filters: envelope and coefficients (every fltEnvStep samples), then filter 1 and 2 of all voices in `list`. envFrom: first sample at which the envelopes move.
    void filterVoices (Voice* const* list, int n, int from, int to, int envFrom, int tickPos) noexcept;
    void runFilters (Voice* const* list, int n, int from, int to, int tickPos) noexcept;

    // Behind the filters: voice gain, what joins there, panorama
    void gainVoice (const Tick& tick, Stretch& s, int a, int b, int tickPos, bool hasRight) noexcept;

    // ---- sends to the ways A and B of the effects (docs/Hybrid-Plan.md 6.1): single sources behind the amp envelope and in front of the filters, "sum" is the finished voice
    // as it goes to the main way. Single sources need the voice split up by source, so they switch the buses on.
    enum { wsO1, wsO2, wsO3, wsSpc, wsKorn, wsNoise, wsSum };
    float sendCur[2][kNumWaySources] {}, sendPrev[2][kNumWaySources] {}; bool sendOn = false, sumOn = false, sendsRest = false; int wayHang[2] {}; wts::DcBlocker wayDc[2][2];
    float sent (int way, int source, int i) const noexcept { return sendPrev[way][source] + (sendCur[way][source] - sendPrev[way][source]) * ((float) i / (float) kControlPeriod); }
    void stepSends (bool now) noexcept;
    void sendVoices (WayOut& out, int m, int off, int tickPos, bool hasRight, bool subApart) noexcept;

    // The sums, in the order of the voices
    static void mixVoice (const Stretch& s, float* dst, float* dstR, float* sub, int m) noexcept;

    // half-band decimator of the 2x oversampled oscillators: two new samples in, one out
    float decimate (float* hb, unsigned w, float a, float b) const noexcept
    {
        hb[w & (kOsHist - 1)] = a; hb[(w + 1) & (kOsHist - 1)] = b;
        const unsigned c = w + 1u - (unsigned) kOsC;
        float y = osCentre * hb[c & (kOsHist - 1)];
        for (int k = 0; k < kOsK; ++k) { const unsigned j = (unsigned) (2 * k + 1); y += osK[k] * (hb[(c - j) & (kOsHist - 1)] + hb[(c + j) & (kOsHist - 1)]); }
        return y;
    }

    // The doubled rate starts under a sounding note (see setupTick): both histories get the last 15 samples as if it had been running, the phases end 7 samples ahead.
    void fillHistories (Voice& v, const Tick& now, float wtMod, unsigned osW0) noexcept;

    // Everything in front of the filters for the samples a..b-1, and what goes past them (noise, recording, click, sub). amp, wtM: amp envelope and matrix part of the
    // morph position per sample.
    void sourceVoice (Voice& v, const Tick& tick, Stretch& s, const float* amp, const float* wtM, int a, int b, int tickPos) noexcept;
    // The further sub shapes: as strong (rms) as the sine, their first partial in phase with it
    // Edges over four samples (the step of a cubic B-spline): the images fall twice as fast as with polyBlep. For a step from -1 to +1 at t = 0, steps below a quarter.
    static float smoothEdge (double t, double dt) noexcept
    {
        dt = std::min (dt, 0.24); auto before = [] (double x) { if (x <= -1.0) { const double y = x + 2.0, z = y * y; return z * z / 24.0; } return 0.5 + x * (2.0 / 3.0 - x * x * (1.0 / 3.0 + 0.125 * x)); };      // x from -2 to 0
        if (t < 2.0 * dt) return (float) (-2.0 * before (-t / dt));
        if (t > 1.0 - 2.0 * dt) return (float) (2.0 * before ((t - 1.0) / dt));
        return 0.0f;
    }
    static float subShape (int kind, double ph, double dt) noexcept;
    // Shaped: the sub has a shape of its own. Decided outside, so the old sub pays nothing for it.
    template <bool Shaped> WTS_INLINE void subVoice (Voice& v, const Tick& tick, Stretch& s, const float* amp, const float* velG, const double* inc, int a, int b, int tickPos) noexcept
    {
        constexpr double kTurn = 6.283185307179586;
        if (tick.subOn)                                               // sub: after the filter, own level, mono, shaped by the amp envelope only
        {
            const double subRatio = target.subOctDown >= 2 ? 0.25 : (target.subOctDown == 1 ? 0.5 : 1.0); const float subW = std::min (1.0f, std::max (0.0f, subWaveCur));
            if (! s.hasSub) { s.hasSub = true; for (auto& x : s.sub) x = 0.0f; }
            const float lvl = tick.subLvl; float wave[kControlPeriod];
            for (int i = a; i < b; ++i)
            {
                const double dt = std::min (0.45, inc[i] * subRatio);
                const double ph = v.subPhase;
                float sv = subW < 1.0f ? std::sin (kTurn * ph) : 0.0f;
                if (subW > 0.0f)
                {
                    float sq = ph < 0.5 ? 1.0f : -1.0f;
                    sq += polyBlep (ph, dt) - polyBlep (ph + 0.5 - std::floor (ph + 0.5), dt);
                    sv = sv * (1.0f - subW) + 0.7071f * sq * subW;
                }
                if constexpr (Shaped)      // a shape of its own instead of the old one, 5 ms from one to the other
                {
                    const float w = subSlot.fadePrev + (subSlot.fade - subSlot.fadePrev) * (float) (tickPos + i) / (float) kControlPeriod, g = w * w * (3.0f - 2.0f * w); auto one = [&] (int k) { return k == 0 ? sv : subShape (k, ph, dt); };
                    sv = subSlot.fading() ? (1.0f - g) * one (subSlot.kind[1 - subSlot.side]) + g * one (subSlot.kind[subSlot.side]) : one (subSlot.kind[subSlot.side]);
                }
                wave[i] = sv;
                v.subPhase += inc[i] * subRatio; v.subPhase -= std::floor (v.subPhase);
            }
            for (int i = a; i < b; ++i) s.sub[i] = wave[i] * (amp[i] * velG[i] * lvl);
        }
    }
    // Ways: every source into filter 1, into filter 2 only, and past both. io holds oscillator 1 alone when this begins. What passes takes the place of noise behind the filters.
    void sendSources (Voice& v, const Tick& tick, Stretch& s, const float* amp, const float* velS, const float* velG, const float* gain, const double* inc, const float (*own2)[kControlPeriod], const float (*own3)[kControlPeriod], int a, int b, int tickPos) noexcept;
    // The saturation of the oscillator sum (pre_sat), as in sourceVoice()
    void saturate (const Tick& tick, float amount, float* io, double& lastX, double& lastF, int a, int b) const noexcept
    {
        const double g = 1.0 + 3.0 * (double) amount, norm = 1.0 / std::sqrt (g), dc = tick.satBias != 0.0 ? Filter2::fastTanh (tick.satBias) : 0.0; const float mix = std::min (1.0f, amount * 10.0f);
        for (int i = a; i < b; ++i)
        {
            const float x = io[i]; const double u = g * (double) x + tick.satBias, F = Filter2::fastTanhInt (u), du = u - lastX, y = (target.preSatAdaa && std::abs (du) > 1.0e-5) ? (F - lastF) / du : Filter2::fastTanh (target.preSatAdaa ? 0.5 * (u + lastX) : u);
            lastX = u; lastF = F; io[i] = x + mix * ((float) ((y - dc) * norm) - x);
        }
    }
    static constexpr double kRingRatios[4] { 0.5, 1.5, 2.0, 3.0 };
    using Pairs = float[2];

    // Oscillator 3 as a table (level 0 = off does not get here): the value of every sample and, for the modulated ones, half a step later
    void runOscillator3 (Voice& v, const Tick& tick, const double* inc, int a, int b, int tickPos, Pairs* o3s, float* o3Lv) noexcept;

    // Oscillator 2 and its unison without sync, one oscillator after the other over the whole stretch. o3To2: depth of oscillator 3 on its phase, 0 = none.
    void runOscillator2 (Voice& v, const Tick& tick, const double* inc, int a, int b, int tickPos, double o3To2, const Pairs* o3s, const float* o3Lv, Pairs* o2s, float* o2Lv, float (*o2side)[kControlPeriod][2], ofm::Run* fm = nullptr) noexcept;

    // Decimator over a whole stretch: x holds 2n new samples (index w and up), the history before them comes from the ring, which takes the new ones. Same order of the sum as decimate().
    void decimateRun (float* hb, unsigned w, const float* x, int n, float* out) const noexcept;

    // Oscillator 1 and its unison with warp, PM, ring or a modulator, everything but sync: the phases of the stretch first, then all reads, then the decimator
    // Takes the fundamental out of a run (own: phases of the note, turn: their steps)
    void fundRun (const shaper::Set& set, shaper::Fund& f, const double* own, const double* turn, int m, int first, int steps, float* o) const noexcept
    {
        const double rate = sr * (double) steps; for (int j = 0; j < m; ++j) o[j] -= (float) ((set.fundG + set.fundGS * (double) (first + j / steps)) * f.step (own[j], turn[j], (double) o[j], rate));
    }
    void runExtras (Voice& v, const Tick& tick, const double* inc, const float* wtM, int a, int b, int tickPos, unsigned osW0, double o3To1, const Pairs* o2s, const float* o2Lv, const Pairs* o3s, const float* o3Lv,
                    float* oscL, float* oscR, float uniGain, ofm::Run* fm = nullptr) noexcept;

    // Between two tables: B is read at the same places and mixed in. m0: the share of B at step 0 of the control tick.
    float morphAt (const Tick& tick, int step) const noexcept { return tick.abA + tick.abS * (float) step; }
    void readB (const WavetableSet::Places& at, const WavetableSet::Frames& frames, int n, WavetableSet::Mip mip, float* o, const float* share) const noexcept
    {
        alignas (16) float y[WavetableSet::kRun]; pinnedPair->b.readRun (at, frames, n, mip, target.fundRemove, y); for (int i = 0; i < n; ++i) o[i] += share[i] * (y[i] - o[i]);
    }
    float readBoth (double phase, float pos, WavetableSet::Mip mip, float share) const noexcept
    {
        const float x = pinned1->readMorphMip (phase, pos, mip, target.fundRemove); return pinnedPair == nullptr ? x : x + share * (pinnedPair->b.readMorphMip (phase, pos, mip, target.fundRemove) - x);
    }

    // Oscillator 1 and its unison, nothing but tables: one oscillator after the other over the whole stretch, the sum grows in the order of the oscillators
    void runOscillators (Voice& v, const Tick& tick, const double* inc, const float* wtM, float* l, float* r, int n, int k0, float uniGain) noexcept;
    // The same for one or two samples, read one at a time
    template <bool Two> void stepOscillators (Voice& v, const Tick& tick, const double* inc, const float* wtM, float* l, float* r, int n, int k0, float uniGain) noexcept
    {
        const int U = unisonCur; const bool stereo = tick.stereo, nf = target.fundRemove; const WavetableSet& set = *pinned1;
        for (int i = 0; i < n; ++i)
        {
            const float k = (float) (k0 + i), wt = wtBase + wtStep * k; float sumL = 0.0f, sumR = 0.0f, rip = 0.0f, ripG = 1.0f; double back = 0.0;
            if (tick.ripOn) { rip = tick.rip1.a + tick.rip1.s * k; ripG = tick.rip1.g + tick.rip1.gs * k; back = tick.rip1.ph + tick.rip1.phS * (double) (k0 + i); }
            for (int u = 0; u < U; ++u)
            {
                double& ph = u == 0 ? v.phase : v.uphase[u - 1]; double q = ph;
                ph += inc[i] * tick.uRat[u] * tick.driftMul[u]; ph -= std::floor (ph);
                if (tick.o1Off || tick.mute[u]) continue;
                const float pos = wt + tick.wtOff[u] + wtM[i];
                if (tick.ripOn) { q -= back; q -= std::floor (q); }
                [[maybe_unused]] const float share = Two ? morphAt (tick, k0 + i) : 0.0f; auto read = [&] (double z) { if constexpr (Two) return readBoth (z, pos, tick.mip[u], share); else return set.readMorphMip (z, pos, tick.mip[u], nf); }; float x = read (q);
                if (tick.ripOn) { q += WavetableSet::kRippleShift; if (q >= 1.0) q -= 1.0; x = ripG * x + rip * read (q); }
                const float y = x * tick.w1.at (u, k0 + i);
                if (stereo) { sumL += y * leftOf (u, k0 + i); sumR += y * rightOf (u, k0 + i); } else sumL += y;
            }
            l[i] = U > 1 ? sumL * uniGain : sumL; r[i] = U > 1 ? sumR * uniGain : sumR;
        }
    }
    static void stepMaster (double& ph, double d, bool twoSteps) noexcept      // the phase of an oscillator 1 one sample on, exactly as in sourceVoice
    {
        const double h = twoSteps ? 0.5 * d : d; for (int k = 0; k < (twoSteps ? 2 : 1); ++k) { ph += h; ph -= std::floor (ph); }
    }

    // Two wavetable sets: the audio thread reads the active one; a table change is built into the spare one on the message thread
    // (never in the audio thread) and published by flipping the index. Index 0 starts as the classic set.
    WavetableSet wtSets[2] { WavetableSet (true), WavetableSet (false) };
    struct ActiveIdx   // copyable atomic (engines are copied by value in the tests)
    {
        std::atomic<int> v { 0 };
        ActiveIdx() = default;
        ActiveIdx (int k) : v (k) {}
        ActiveIdx (const ActiveIdx& o) : v (o.v.load()) {}
        ActiveIdx& operator= (const ActiveIdx& o) { v.store (o.v.load()); return *this; }
    };
    ActiveIdx wtActiveIdx;
public:
    const WavetableSet& activeWavetables() const noexcept { return wtSets[wtActiveIdx.v.load (std::memory_order_acquire)]; }
    WavetableSet& spareWavetables() noexcept { return wtSets[1 - wtActiveIdx.v.load (std::memory_order_acquire)]; }
    void publishSpareWavetables() noexcept { ++tableChanges.v; wtActiveIdx.v.store (1 - wtActiveIdx.v.load()); }
    // The audio thread announces the set it reads for one block (PinTables). A builder waits until the spare set is really out of use: after two quick table changes the set
    // from before is the spare again while the block may still be reading it. The audio thread itself never waits. Several builders exclude each other in the processor.
    void waitUntilUnread (int osc) const { const int k = osc == 0 ? 1 - wtActiveIdx.v.load() : (osc == 1 ? wt2Idx : wt3Idx).v.load() == 0 ? 1 : 0; while ((osc == 0 ? wtRead : osc == 1 ? wt2Read : wt3Read).v.load() == k) std::this_thread::sleep_for (std::chrono::microseconds (100)); }
    // Oscillator 2 has its own pair of sets, built only when it leaves the classic table (memory): index -1 = the shared classic set
    const WavetableSet& activeWavetables2() const noexcept { const int k = wt2Idx.v.load (std::memory_order_acquire); return k < 0 ? *classic2 : wt2Sets[k]; }
    WavetableSet& spareWavetables2() noexcept { return wt2Sets[wt2Idx.v.load (std::memory_order_acquire) == 0 ? 1 : 0]; }
    void publishSpareWavetables2() noexcept { ++tableChanges.v; wt2Idx.v.store (wt2Idx.v.load() == 0 ? 1 : 0); }
    void useClassicWavetables2() noexcept { ++tableChanges.v; wt2Idx.v.store (-1); }
    const WavetableSet& activeWavetables3() const noexcept { const int k = wt3Idx.v.load (std::memory_order_acquire); return k < 0 ? *classic2 : wt3Sets[k]; }      // the same for oscillator 3
    WavetableSet& spareWavetables3() noexcept { return wt3Sets[wt3Idx.v.load (std::memory_order_acquire) == 0 ? 1 : 0]; }
    void publishSpareWavetables3() noexcept { ++tableChanges.v; wt3Idx.v.store (wt3Idx.v.load() == 0 ? 1 : 0); }
    void useClassicWavetables3() noexcept { ++tableChanges.v; wt3Idx.v.store (-1); }
    // Oscillator 1 between two tables (o1_tbl_b): both rebuilt over the same phases, in place of its own set. Index -1 = off, nothing is kept in memory then.
    struct TablePair { WavetableSet a { false }, b { false }; float cross[WavetableSet::kMaxFrames] {}; };
    const TablePair* activePair() const noexcept { const int k = pairIdx.v.load (std::memory_order_acquire); return k < 0 ? nullptr : &pairs[k]; }
    void buildPair (const WavetableSet& a, const WavetableSet& b)      // message thread
    {
        const int k = pairIdx.v.load() == 0 ? 1 : 0; waitUntilPairUnread (k); TablePair& p = pairs[k]; p.a.buildAligned (a); p.b.buildAligned (b);
        for (int f = 0; f < WavetableSet::kMaxFrames; ++f) { const float *x = p.a.table (f, 0), *y = p.b.table (f, 0); double e = 0; for (int n = 0; n < WavetableSet::kFrameSize; ++n) e += (double) x[n] * y[n]; p.cross[f] = (float) (e / WavetableSet::kFrameSize); }
        ++tableChanges.v; pairIdx.v.store (k); waitUntilPairUnread (1 - k); pairs[1 - k].a.release(); pairs[1 - k].b.release();
    }
    void dropPair() { const int k = pairIdx.v.load(); if (k < 0) return; ++tableChanges.v; pairIdx.v.store (-1); waitUntilPairUnread (k); pairs[k].a.release(); pairs[k].b.release(); }
private:
    static constexpr int kNotReading = -2;
    void waitUntilPairUnread (int k) const { while (pairRead.v.load() == k) std::this_thread::sleep_for (std::chrono::microseconds (100)); }
    TablePair pairs[2]; ActiveIdx pairIdx { -1 }, pairRead { kNotReading }; const TablePair* pinnedPair = nullptr;
    ActiveIdx tableChanges { 0 }; int pinnedLast[7] { -9, -9, -9, -9, -9, -9, -9 };      // a set can be rebuilt and published twice between two blocks and then has its old index
    ActiveIdx wtRead { kNotReading }, wt2Read { kNotReading }, wt3Read { kNotReading }, spcRead[2] { { kNotReading }, { kNotReading } }, spcIdx[2] { { -1 }, { -1 } };
    spec::Sound spcSets[2][2]; const spec::Sound *pinnedA = nullptr, *pinnedB = nullptr;
    std::vector<korn::Voice> kornVoices { (size_t) kAllVoices }; korn::Shared kornNow; float kornCur = 0.0f, kornPrev = 0.0f, kornShift = 0.0f; bool kornAny = false, kornHeard = false, kornRouted = false;
    struct RawPlace                                          // like Idx: an engine can be moved while nobody plays it
    {
        std::atomic<const korn::RawSlot*> v { nullptr }; RawPlace() = default; RawPlace (const RawPlace& o) noexcept : v (o.v.load()) {} RawPlace& operator= (const RawPlace& o) noexcept { v.store (o.v.load()); return *this; }
        const korn::RawSlot* load() const noexcept { return v.load(); } void store (const korn::RawSlot* p) noexcept { v.store (p); }
    };
    RawPlace rawNext[2], rawNow[2], rawWait[2]; std::vector<std::shared_ptr<const korn::RawSlot>> rawKept[2];
    std::vector<spec::Voice> spcVoices { (size_t) kAllVoices }; spec::NoiseBank spcBank;      // on the heap: 13 KB per voice
    float spcCur[SpectralParams::kNumValues] {}, spcPrevLevel = 0.0f, o1Cur = 1.0f, o1Prev = 1.0f; bool spcWideRouted = false;
    const WavetableSet *pinned1 = nullptr, *pinned2 = nullptr, *pinned3 = nullptr;       // valid during render()
    struct PinTables
    {
        SynthEngine& e;
        explicit PinTables (SynthEngine& en) noexcept : e (en)
        {
            const int a = pin (e.wtActiveIdx, e.wtRead), b = pin (e.wt2Idx, e.wt2Read), c = pin (e.wt3Idx, e.wt3Read);
            const int sa = pin (e.spcIdx[0], e.spcRead[0]), sb = pin (e.spcIdx[1], e.spcRead[1]); e.pinnedA = sa < 0 ? nullptr : &e.spcSets[0][sa]; e.pinnedB = sb < 0 ? nullptr : &e.spcSets[1][sb];
            e.pinned1 = &e.wtSets[a]; e.pinned2 = b < 0 ? e.classic2 : &e.wt2Sets[b]; e.pinned3 = c < 0 ? e.classic2 : &e.wt3Sets[c];
            const int ab = pin (e.pairIdx, e.pairRead); e.pinnedPair = ab < 0 ? nullptr : &e.pairs[ab]; if (ab >= 0) e.pinned1 = &e.pairs[ab].a;
            const int now[7] { a, b, c, sa, sb, e.tableChanges.v.load(), ab }; if (! std::equal (now, now + 7, e.pinnedLast)) { std::copy (now, now + 7, e.pinnedLast); e.forgetTicks(); ++e.tableSerial; }
        }
        ~PinTables() { e.pairRead.v.store (kNotReading); for (auto& r : e.spcRead) r.v.store (kNotReading); e.wtRead.v.store (kNotReading); e.wt2Read.v.store (kNotReading); e.wt3Read.v.store (kNotReading); }
        static int pin (ActiveIdx& active, ActiveIdx& reading) noexcept { int k; do { k = active.v.load(); reading.v.store (k); } while (active.v.load() != k); return k; }   // sequentially consistent: either the builder sees the mark or we see the new index
    };
    static const WavetableSet& sharedClassic() { static const WavetableSet s; return s; }      // built by the first engine that is constructed (message thread), read-only afterwards
    const WavetableSet* classic2 = &sharedClassic();
    WavetableSet wt2Sets[2] { WavetableSet (false), WavetableSet (false) };
    WavetableSet wt3Sets[2] { WavetableSet (false), WavetableSet (false) };
    ActiveIdx wt2Idx { -1 }, wt3Idx { -1 };
    Params target;
    AdsrCoefs ampCoef, fltCoef;
    std::array<Voice, kNumVoices> voices;
    // Melody echo: answers of the played notes, sounded by voices of their own
    std::array<Voice, kEchoVoices> echoVoices;
    EchoSlot echoSlot[kEchoVoices];
    MelodyEcho echoes; MelodyEchoParams echoPar; unsigned echoAge = 0x40000000u; uint32_t echoRng = 0x51ED270Bu; AdsrCoefs ampCoefEcho; Lr4 echoHpL, echoHpR; int echoRest = 0;
    ChordEvent lastChord { 0, -1, {} };
    unsigned ageCounter = 0; uint64_t sampleClock = 0, clockAt = 0;      // samples since reset; clockAt: the sample a note starts at (free-running phases)
    bool sustainPedal = false;
    double sr = 44100.0;
    // Hybrid 1: the continuous parameters glide like all others; a shaper of another kind comes in through amount 0, where every kind is the original
    static constexpr HyP kWarpSlot[4] { hO1W1, hO1W2, hO2W1, hO2W2 };
    float hyCur[kNumHyParams] {}, hyPrev[kNumHyParams] {}, warpGate[4] {}, warpGatePrev[4] {}, fundGate[2] {}, fundGatePrev[2] {}; int warpKind[4] {}; bool fundOn[2] {};
    // Paket 3 state
    bool startWaits = false, offWaits = false;            // a note / "all notes off" came with a block of no samples
    float aftertouch = 0.0f, aftertouchSm = 0.0f, fxEchoTime = 0.0f, fxSpaceMix = 0.0f, modWheel = 0.0f, wheelSm = 0.0f, gritCur = 0.0f, motionCur = 0.0f, fixCur[4] {}, slotDepth[kNumModSlots] {};
    int slotEnd = kOldModSlots, wiredEnd = 0, liveCount = 0, fadeCount = 0, liveSlots[kNumModSlots] {}, fadeSlots[kNumModSlots] {}; bool wiringKnown = false; uint64_t sourcesUsed = 0;      // end of the connections in use; one bit per source
    // Hybrid 4: movements
    static inline const std::array<moves::Path, pfOwn> pathWorks = [] { std::array<moves::Path, pfOwn> a; for (int k = 0; k < pfOwn; ++k) a[(size_t) k] = moves::Path::of (k, {}); return a; }(); static inline const moves::OrbitStarts orbitStarts; static inline const moves::Set movesNone { moves::Path::of (pfOwn, {}), {} };
    struct MovesPlace      // like RawPlace
    {
        std::atomic<const moves::Set*> v { nullptr }; MovesPlace() = default; MovesPlace (const MovesPlace& o) noexcept : v (o.v.load()) {} MovesPlace& operator= (const MovesPlace& o) noexcept { v.store (o.v.load()); return *this; }
        const moves::Set* load() const noexcept { return v.load(); } void store (const moves::Set* p) noexcept { v.store (p); }
    };
    MovesPlace movesNext, movesNow; std::vector<std::shared_ptr<const moves::Set>> movesKept; const moves::Set* moveSetNow = &movesNone;
    moves::PointMods pointMods; unsigned curveBound = 0; float pointSharedPm[moves::kMaxPointMods] {};      // bindings of single curve points, their values for the whole instrument
    moves::Orbit orbit[kNumChaos]; int orbitKind[kNumChaos] { -1, -1 }; double newPos[kNumNewLfos + 1] {}; float moreOut[kNumMore] {}, macroCur[kNumNewMacros] {}, activeCur = 0.0f, kartenCur = 0.0f, pointShared[4] {}; bool pointsRouted = false, zonesOn = false; unsigned moreUsed = 0, playedNotes = 0, echoNotes = 0;
    float bendNow[kNewModSlots] {}, mapW[kNewModSlots] {}, mapShared[kNewModSlots] {}, fadeMapW[kNewModSlots] {}; int mapKind[kNewModSlots] {}, fadeMap[kNewModSlots] {}; bool mapFresh[kNewModSlots] {}; unsigned mapsOn = 0;
    int slotKey[kNumModSlots] {}, fadeKey[kNumModSlots] {}; float fadeDepth[kNumModSlots] {};
    double lfo2Phase = 0.0; float lfo2A = 0.0f, lfo2B = 0.0f, lfo2Out = 0.0f; uint32_t lfo2Rng = 0x2545F491u, noteRng = 0x9E3779B1u;
    float fxDrive = 0.0f, fxEchoMix = 0.0f, fxEchoFb = 0.0f, lfoRateMul = 1.0f, lfo1Inc = 0.0f, menvDecayCoef = 0.99f, pmDecayCoef = 0.99f;
    FxModOut* fxOut = nullptr; float fxMore[kNumFxMod] {};
    float accMemDecay = 0.99f, warpCur = 0.0f, pmCur = 0.0f, syncCur = 1.0f, ringCur = 0.0f, clickCur = 0.0f;
    float noiseCur = 0.0f, noiseColCur = 0.0f, noiseHpCur = 20.0f, noiseHpG = 0.0f, preSatCur = 0.0f, resCompCur = kResComp;
    double beatPos = 0.0, quietBeats = 1.0e9, samplesPerBeat = 24000.0, transportAt = 0.0, moverPos[kNumMovers] {}; uint64_t transportClock = 0; bool transportOn = false, envUsed = false, widthRouted = false; unsigned moverUsed = 0;
    float moverOut[kNumMovers] {}, moverHeld[kNumMovers] {}, fxReverbTime = 0.0f; AdsrCoefs env3Coef, env4Coef;
    float o3LvlCur = 0.0f, o3LvlPrev = 0.0f, o3PosCur = 0.0f, o3PosPrev = 0.0f, o3PitCur = 0.0f, o3PitPrev = 0.0f, pmAmtCur = 0.0f, pmAmtPrev = 0.0f;   // oscillator 3 and the PM envelope amount, ramped over the tick
    float o2LvlCur = 0.0f, o2LvlPrev = 0.0f, o2PosCur = 0.667f, o2PosPrev = 0.667f, o2PwCur = 0.5f, o2PwPrev = 0.5f, o2PitCur = 0.0f, o2PitPrev = 0.0f;   // oscillator 2, ramped over the tick
    float o2DetCur = 0.0f, o2SprCur = 0.0f, o2PanCur = 0.0f, g2L[kMaxUnison2] {}, g2R[kMaxUnison2] {}, side1 = 0.0f, side2 = 0.0f, widthCur = 0.0f, widthPrev = 0.0f, vSprCur = 0.0f, vSprPrev = 0.0f;   // stereo image; side1/2 = share of the side in the power of oscillator 1/2
    DrawnMove drawnCur[2];      // curve 1 and 2 as shapers of the oscillators
    float frameSoft = 0, blendWay[2] { 1, 1 }, blendCur[2] { 1, 1 }, blendPrev[2] { 1, 1 }, sideNow[2][kMaxUnison] {}; double sideTo[2][kMaxUnison] {}; Inputs<6> sidesIn[2]; float was1[kMaxUnison][2] {}, was2[kMaxUnison2][2] {}; bool slides[2] {}; bool sidesOn[2] {}, pairedNow[2] {}; int sidesFor[2] { -1, -1 }, placedFor[2] {}, curveNow[2] {}; double spot[2][kMaxUnison] {};      // places, sides and outer copies of both unisons (Source/UniShape.h)
    int unison2Cur = 1; double u2Ratio[kMaxUnison2] { 1, 1, 1, 1, 1 }; bool o2Wide = false;
    float tdX[kAllVoices][kNumTimbreWalks] {}, tdY[kAllVoices][kNumTimbreWalks] {}, tdW[kAllVoices][kNumTimbreWalks] {}, tdPrev[kAllVoices][kNumTimbreWalks] {}, tdA = 0.0f, tdB = 0.0f, tdNorm = 1.0f, tdCur = 0.0f, tdPrevAmt = 0.0f; uint32_t tdRng[kAllVoices][kNumTimbreWalks] {}; float tdRate = 0.5f;
    float driftX[kAllVoices][kMaxUnison] {}, driftY[kAllVoices][kMaxUnison] {}, driftW[kAllVoices][kMaxUnison] {}, driftA = 0.0f, driftB = 0.0f, driftNorm = 1.0f;
    uint32_t driftRng[kAllVoices][kMaxUnison] {};
    float wtBase = 0.667f, wtNext = 0.667f, wtCur = 0.667f, wtStep = 0.0f, pitchBend = 0.0f, bendSm = 0.0f, bendCur = 0.0f, bendPrev = 0.0f, wtEnd = 0.667f, lfoSm = 0.0f, lfoAmtCut = 0.0f, lfoAmtPit = 0.0f, lfoAmtWt = 0.0f, lfoCutOct = 0.0f, lfoPit = 0.0f, lfoWtNow = 0.0f, lfoWtPrev = 0.0f, subLevelCur = 0.0f, subWaveCur = 0.0f, envOctCur = 3.0f, driveCur = 0.0f,
          cutoffLog2Cur = 13.5f, resCur = 0.2f, smoothCoef = 0.07f, cutoffCoef = 0.05f, fastCoef = 0.95f, velCoef = 0.009f;
    struct Held { int note; float vel; };
    Held held[kMaxHeld] {}; int nHeld = 0, lastPolyNote = -1;
    float uW[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }, uPos[kMaxUnison] {};
    int unisonCur = 1, stackFor = -1; bool stackOn = false; double stackNow[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }, stackPrev[kMaxUnison] { 1, 1, 1, 1, 1, 1, 1 }; double uRatio[kMaxUnison] { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 }; float detuneCur = 0.0f;
    float spreadCur = 0.0f, penvDecay = 1.0f, gL[kMaxUnison] {}, gR[kMaxUnison] {}, xoverCur = 150.0f, sideAmt = 1.0f; Lr4 sideLr; DynSmooth cutDyn;
    wts::DcBlocker dcL, dcRr;
    double lfoPhase = 0.0;
    int countdown = 0;
};
}
