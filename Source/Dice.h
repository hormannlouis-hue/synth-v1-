#pragma once
// Sound dice (Paket 4): "Mutate" (small random steps, step size q = weight * range, weight 0.10..0.25) and "Smart Dice" (pick an archetype first,
// then sample every parameter from a weighted distribution around that archetype), locks, and the post-validation rules of docs/Sound-Plan.md.
// Pure logic on a plain value vector: no JUCE, no parameter access (the processor reads/writes the values); runs on the message thread only.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>

namespace wts::dice
{
enum Lock { kLockSubMono = 1, kLockEnv = 2, kLockFx = 4, kLockSeq = 8, kLockArp = 16 };   // kLockArp: arp_* parameters (the processor adds it by itself while arp_on is off)
enum Kind { kFloat, kLogFloat, kChoice, kBool };

struct Spec
{
    const char* id; int lockGroup;   // 0 = never locked, else one Lock bit
    Kind kind; float lo, hi;         // safe range (plain values; choices: index range)
    float weight;                    // mutate: step = weight * range (choices: probability of a change)
    float spread;                    // smart dice: sigma as a fraction of the range around the archetype value
};

// The tables of the bank Core in wt_table (one more in osc2_table, which starts with Pulse and Classic).
inline constexpr int kCoreFirst = 31, kCoreCount = 22;

// Safe ranges are deliberately narrower than the parameter ranges (no silent patch at resonance 1, no 20 s decay, no pitch drops of 36 semitones ...).
inline constexpr Spec kSpecs[] = {
    { "wt_table", 0, kChoice, kCoreFirst, kCoreFirst + kCoreCount - 1, 0.10f, 0.25f },     { "wt_pos", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "cutoff", 0, kLogFloat, 140, 14000, 0.10f, 0.14f }, { "resonance", 0, kFloat, 0, 0.85f, 0.12f, 0.22f },
    { "flt_env_amt", 0, kFloat, 0, 4.5f, 0.12f, 0.22f }, { "osc_warp", 0, kFloat, 0, 0.7f, 0.15f, 0.25f },
    { "pm_depth", 0, kFloat, 0, 0.6f, 0.15f, 0.25f },    { "pm_ratio", 0, kChoice, 0, 2, 0.15f, 0.30f },
    { "sync_ratio", 0, kFloat, 1, 2.5f, 0.15f, 0.25f },  { "ring_mix", 0, kFloat, 0, 0.4f, 0.15f, 0.25f },
    { "ring_ratio", 0, kChoice, 0, 3, 0.15f, 0.30f },    { "click_level", 0, kFloat, 0, 0.5f, 0.15f, 0.25f },
    { "click_ms", 0, kFloat, 5, 25, 0.15f, 0.25f },
    { "unison", 0, kChoice, 0, 5, 0.15f, 0.25f },        { "detune", 0, kFloat, 0, 30, 0.12f, 0.20f },
    { "spread", 0, kFloat, 0, 0.8f, 0.15f, 0.25f },      { "uni_shape", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "uni_wt_spread", 0, kFloat, 0, 1, 0.15f, 0.30f },  { "drift_cents", 0, kFloat, 0, 5, 0.15f, 0.30f },
    { "var_amt", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "f2_type", 0, kChoice, 3, 4, 0.15f, 0.30f },       { "f2_cutoff", 0, kLogFloat, 120, 12000, 0.10f, 0.14f },
    { "f2_res", 0, kFloat, 0, 0.8f, 0.12f, 0.22f },      { "f2_drive", 0, kFloat, 0, 0.6f, 0.15f, 0.25f },
    { "f2_env", 0, kFloat, -1, 3, 0.12f, 0.22f },        { "f2_key", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "f2_accmem", kLockSeq, kFloat, 0, 1, 0.15f, 0.30f },
    { "lfo_dest", 0, kChoice, 0, 3, 0.15f, 0.30f },      { "lfo_shape", 0, kChoice, 0, 3, 0.15f, 0.30f },
    { "lfo_rate", 0, kLogFloat, 0.1f, 12, 0.12f, 0.22f }, { "lfo_depth", 0, kFloat, 0, 0.7f, 0.15f, 0.25f },
    { "accent", kLockSeq, kFloat, 0, 0.9f, 0.15f, 0.25f },
    { "mod_vel_cut", 0, kFloat, 0, 2, 0.15f, 0.25f },    { "mod_key_cut", 0, kFloat, -1, 1, 0.15f, 0.25f },
    { "mod_env_pitch", 0, kFloat, -7, 12, 0.12f, 0.22f }, { "menv_d", 0, kLogFloat, 20, 800, 0.12f, 0.20f },
    // sub / mono group
    { "sub_level", kLockSubMono, kFloat, 0, 1, 0.12f, 0.22f }, { "sub_wave", kLockSubMono, kChoice, 0, 1, 0.12f, 0.25f },
    { "sub_oct", kLockSubMono, kChoice, 0, 2, 0.12f, 0.25f },  { "sub_bypass", kLockSubMono, kChoice, 0, 1, 0.12f, 0.25f },
    { "voice_mode", kLockSubMono, kChoice, 0, 2, 0.10f, 0.20f }, { "glide", kLockSubMono, kFloat, 0, 0.2f, 0.12f, 0.22f },
    { "fund_remove", kLockSubMono, kBool, 0, 1, 0.10f, 0.20f }, { "xover_hz", kLockSubMono, kFloat, 100, 200, 0.10f, 0.20f },
    { "xover_dry", kLockSubMono, kBool, 0, 1, 0.10f, 0.20f },
    // envelopes (amp, filter, pitch drop)
    { "amp_a", kLockEnv, kLogFloat, 0.001f, 0.08f, 0.12f, 0.20f }, { "amp_d", kLockEnv, kLogFloat, 0.06f, 3.5f, 0.12f, 0.22f },
    { "amp_s", kLockEnv, kFloat, 0, 1, 0.12f, 0.25f },             { "amp_r", kLockEnv, kLogFloat, 0.04f, 1.5f, 0.12f, 0.22f },
    { "flt_a", kLockEnv, kLogFloat, 0.001f, 0.15f, 0.12f, 0.20f }, { "flt_d", kLockEnv, kLogFloat, 0.05f, 2.0f, 0.12f, 0.22f },
    { "flt_s", kLockEnv, kFloat, 0, 0.8f, 0.12f, 0.25f },          { "flt_r", kLockEnv, kLogFloat, 0.04f, 1.5f, 0.12f, 0.22f },
    { "pitch_env_amt", kLockEnv, kFloat, 0, 18, 0.12f, 0.22f },    { "pitch_env_ms", kLockEnv, kLogFloat, 20, 120, 0.12f, 0.20f },
    // distortion, echo, space
    { "drive", kLockFx, kFloat, 0, 0.8f, 0.12f, 0.22f },       { "drive_mode", kLockFx, kChoice, 0, 2, 0.12f, 0.25f },
    { "dist_bias", kLockFx, kFloat, 0, 0.7f, 0.12f, 0.22f },   { "dist_fb", kLockFx, kFloat, 0, 0.3f, 0.12f, 0.22f },
    { "tone", kLockFx, kLogFloat, 2500, 20000, 0.12f, 0.20f },
    { "echo_mix", kLockFx, kFloat, 0, 0.3f, 0.12f, 0.22f },    { "echo_sync", kLockFx, kChoice, 1, 7, 0.12f, 0.25f },
    { "echo_fb", kLockFx, kFloat, 0, 0.6f, 0.12f, 0.22f },     { "echo_lp", kLockFx, kLogFloat, 1200, 6000, 0.12f, 0.20f },
    { "echo_hp", kLockFx, kLogFloat, 200, 600, 0.12f, 0.20f }, { "echo_duck", kLockFx, kFloat, 0, 12, 0.12f, 0.22f },
    { "chorus_mode", kLockFx, kChoice, 0, 3, 0.12f, 0.25f },   { "chorus_mix", kLockFx, kFloat, 0, 0.7f, 0.12f, 0.22f },
    { "disp_amt", kLockFx, kFloat, 0, 0.6f, 0.12f, 0.22f },
    // wave 2 (roadmap step 5): parameters that were missing in the random vector. The base ranges are conservative; the class profiles below widen them.
    { "filter_mode", 0, kChoice, 0, 0, 0.10f, 0.25f },         { "uni_rand_phase", 0, kBool, 0, 1, 0.10f, 0.25f },
    { "lfo_sync", 0, kChoice, 0, 7, 0.10f, 0.25f },            { "lfo2_rate", 0, kLogFloat, 0.05f, 8, 0.12f, 0.20f },
    // the new core (docs/Messung-Kern-2.md, section 3): oscillator 2 (0 pulse, 32.. Core) and the living note; the route is known here so that the rules can tell a mix from a modulator
    { "osc2_level", 0, kFloat, 0.2f, 0.7f, 0.15f, 0.20f },     { "osc2_table", 0, kChoice, 0, kCoreFirst + kCoreCount, 0.10f, 0.25f },
    { "osc2_pos", 0, kFloat, 0, 1, 0.15f, 0.25f },             { "osc2_pw", 0, kFloat, 0.12f, 0.5f, 0.15f, 0.25f },
    { "osc2_semi", 0, kChoice, -12, 19, 0.10f, 0.25f },        { "osc2_fine", 0, kFloat, -7, 7, 0.15f, 0.25f },
    { "osc2_route", 0, kChoice, 0, 3, 0.10f, 0.25f },
    { "timbre_drift", 0, kFloat, 0, 0.6f, 0.15f, 0.20f },      { "timbre_rate", 0, kFloat, 0.25f, 0.75f, 0.15f, 0.20f },
    // arpeggiator (lock group kLockArp): the mode and rate change only rarely (weight 0.05), the rest like any other parameter
    { "arp_mode", kLockArp, kChoice, 0, 4, 0.05f, 0.25f },     { "arp_rate", kLockArp, kChoice, 1, 6, 0.05f, 0.25f },
    { "arp_gate", kLockArp, kFloat, 0.2f, 1.0f, 0.12f, 0.22f }, { "arp_swing", kLockArp, kFloat, 50, 62, 0.12f, 0.25f },
    { "arp_oct", kLockArp, kChoice, 0, 2, 0.12f, 0.25f },
};
inline constexpr int kNumSpecs = (int) (sizeof (kSpecs) / sizeof (kSpecs[0]));

inline int indexOf (const char* id) noexcept
{
    for (int i = 0; i < kNumSpecs; ++i) if (std::strcmp (kSpecs[i].id, id) == 0) return i;
    return -1;
}

// ---- sound classes (roadmap step 5, wave 2): a profile overlays the safe ranges of kSpecs for one class of sounds and adds class invariants to validate().
enum Cls { kClsNone = -1, kClsBass = 0, kClsLead, kClsPad, kClsSpacey, kClsArp, kClsKeys, kClsFx, kNumCls };
inline constexpr const char* kClsNames[kNumCls] = { "Bass", "Lead", "Pad", "Spacey", "Arp", "Keys", "FX" };

// "X alt" / "X neu" / "X neu hell": the versions of a listening comparison (Showcase). Smart Dice does not take them as an archetype.
inline bool isListeningCopy (const char* name) noexcept
{
    const size_t n = std::strlen (name);
    return (n > 4 && (std::strcmp (name + n - 4, " alt") == 0 || std::strcmp (name + n - 4, " neu") == 0)) || (n > 9 && std::strcmp (name + n - 9, " neu hell") == 0);
}

// Class of a factory preset, from the name prefix (names are "<PREFIX> <words>"); INIT presets and unknown names get no class (plain kSpecs ranges).
inline int classOfName (const char* name) noexcept
{
    auto is = [&] (const char* p) { return std::strncmp (name, p, std::strlen (p)) == 0; };
    if (is ("LED ")) return kClsLead;
    if (is ("PAD ")) return kClsPad;
    if (is ("SPC ")) return kClsSpacey;
    if (is ("ARP ") || is ("SEQ ")) return kClsArp;
    if (is ("KEY ") || is ("BEL ") || is ("PLK ")) return kClsKeys;
    if (is ("FX ")) return kClsFx;
    if (is ("808 ") || is ("BAS ") || is ("SUB ") || is ("SAW ") || is ("RES ") || is ("ACD ") || is ("ECH ")) return kClsBass;
    return kClsNone;
}

struct Ov { int cls; const char* id; float lo, hi; };
inline constexpr Ov kOv[] = {
    // Bass: the base ranges are the bass ranges (nothing to overlay)
    // Lead
    { kClsLead, "cutoff", 500, 14000 }, { kClsLead, "f2_cutoff", 400, 12000 }, { kClsLead, "amp_r", 0.05f, 1.2f }, { kClsLead, "unison", 0, 6 }, { kClsLead, "detune", 0, 22 }, { kClsLead, "echo_mix", 0, 0.35f },
    { kClsLead, "pitch_env_amt", 0, 2 }, { kClsLead, "sync_ratio", 1, 3 }, { kClsLead, "filter_mode", 0, 1 }, { kClsLead, "amp_s", 0.2f, 1 },
    // Pad
    { kClsPad, "cutoff", 300, 14000 }, { kClsPad, "f2_cutoff", 300, 9000 }, { kClsPad, "amp_a", 0.08f, 3.5f }, { kClsPad, "amp_r", 0.6f, 6 }, { kClsPad, "flt_a", 0.1f, 3 }, { kClsPad, "unison", 2, 6 },
    { kClsPad, "detune", 8, 24 }, { kClsPad, "spread", 0.6f, 1 }, { kClsPad, "drift_cents", 1, 5 }, { kClsPad, "chorus_mix", 0.3f, 0.9f }, { kClsPad, "disp_amt", 0, 0.8f },
    { kClsPad, "xover_hz", 60, 100 }, { kClsPad, "amp_d", 0.5f, 3.5f }, { kClsPad, "amp_s", 0.4f, 1 }, { kClsPad, "filter_mode", 0, 1 }, { kClsPad, "echo_mix", 0, 0.45f },
    // Spacey / ambient
    { kClsSpacey, "cutoff", 250, 14000 }, { kClsSpacey, "f2_cutoff", 300, 9000 }, { kClsSpacey, "filter_mode", 0, 2 }, { kClsSpacey, "amp_a", 0.6f, 5 }, { kClsSpacey, "amp_r", 2, 9 }, { kClsSpacey, "amp_d", 1, 3.5f },
    { kClsSpacey, "amp_s", 0.5f, 1 }, { kClsSpacey, "drift_cents", 2, 6 }, { kClsSpacey, "uni_wt_spread", 0.3f, 1 }, { kClsSpacey, "echo_mix", 0.25f, 0.65f },
    { kClsSpacey, "echo_fb", 0.45f, 0.82f }, { kClsSpacey, "echo_hp", 300, 700 }, { kClsSpacey, "chorus_mix", 0.5f, 1 }, { kClsSpacey, "disp_amt", 0.4f, 0.9f },
    { kClsSpacey, "unison", 2, 6 }, { kClsSpacey, "detune", 8, 30 }, { kClsSpacey, "flt_a", 0.1f, 3 }, { kClsSpacey, "lfo_rate", 0.1f, 0.4f }, { kClsSpacey, "lfo2_rate", 0.05f, 0.3f },
    { kClsSpacey, "xover_hz", 60, 100 },
    // Arp / sequence
    { kClsArp, "cutoff", 300, 14000 }, { kClsArp, "amp_a", 0.001f, 0.015f }, { kClsArp, "amp_d", 0.06f, 0.45f }, { kClsArp, "amp_s", 0, 0.35f }, { kClsArp, "amp_r", 0.05f, 0.45f },
    { kClsArp, "flt_d", 0.05f, 0.35f }, { kClsArp, "echo_mix", 0.1f, 0.45f }, { kClsArp, "click_level", 0, 0.35f }, { kClsArp, "echo_hp", 250, 600 }, { kClsArp, "filter_mode", 0, 1 },
    // Keys / bells
    { kClsKeys, "cutoff", 800, 16000 }, { kClsKeys, "f2_cutoff", 400, 12000 }, { kClsKeys, "amp_a", 0.001f, 0.02f }, { kClsKeys, "amp_d", 0.25f, 3.8f }, { kClsKeys, "amp_s", 0, 0.35f }, { kClsKeys, "amp_r", 0.15f, 2 },
    { kClsKeys, "pm_depth", 0, 0.55f }, { kClsKeys, "drive", 0, 0.35f }, { kClsKeys, "click_level", 0, 0.30f }, { kClsKeys, "pm_ratio", 0, 2 }, { kClsKeys, "detune", 0, 12 },
    { kClsKeys, "unison", 0, 2 }, { kClsKeys, "sub_level", 0, 0.2f },
    // FX: wide ranges
    { kClsFx, "pitch_env_amt", 0, 36 }, { kClsFx, "detune", 0, 80 }, { kClsFx, "resonance", 0, 0.88f }, { kClsFx, "chorus_mode", 0, 4 }, { kClsFx, "cutoff", 100, 14000 },
    { kClsFx, "filter_mode", 0, 2 }, { kClsFx, "amp_a", 0.001f, 4 }, { kClsFx, "amp_d", 0.2f, 4 }, { kClsFx, "amp_r", 0.1f, 4 }, { kClsFx, "unison", 0, 6 }, { kClsFx, "echo_mix", 0, 0.5f },
};

// The ranges that apply for a class (cls < 0: the plain kSpecs ranges).
struct Limits { std::array<float, kNumSpecs> lo, hi; };
inline Limits limitsFor (int cls) noexcept
{
    Limits l;
    for (int i = 0; i < kNumSpecs; ++i) { l.lo[(size_t) i] = kSpecs[i].lo; l.hi[(size_t) i] = kSpecs[i].hi; }
    if (cls >= 0)
        for (const auto& o : kOv)
            if (o.cls == cls) { const int i = indexOf (o.id); if (i >= 0) { l.lo[(size_t) i] = o.lo; l.hi[(size_t) i] = o.hi; } }
    return l;
}

struct Rng
{
    uint32_t s = 1u;
    explicit Rng (uint32_t seed = 1u) : s (seed * 2654435761u + 0x9E3779B9u) { next(); next(); }
    uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() noexcept { return (float) (next() >> 8) * (1.0f / 16777216.0f); }                 // [0,1)
    float bi() noexcept { return 2.0f * uni() - 1.0f; }                                           // [-1,1)
    float gauss() noexcept { float a = 0; for (int i = 0; i < 4; ++i) a += uni(); return (a - 2.0f) * 1.7320508f; }   // sum of 4 uniforms, unit variance
    int below (int n) noexcept { return (int) (next() % (uint32_t) std::max (1, n)); }
};

using Values = std::array<float, kNumSpecs>;      // plain parameter values, same order as kSpecs

inline bool locked (const Spec& s, int lockMask) noexcept { return s.lockGroup != 0 && (lockMask & s.lockGroup) != 0; }

inline float toLin (const Spec& s, float v) noexcept { return s.kind == kLogFloat ? std::log2 (std::max (v, 1.0e-6f)) : v; }
inline float fromLin (const Spec& s, float x) noexcept { return s.kind == kLogFloat ? std::exp2 (x) : x; }
inline float clampSafe (const Spec& s, float v) noexcept { return std::min (s.hi, std::max (s.lo, v)); }
inline float clampTo (float lo, float hi, float v) noexcept { return std::min (hi, std::max (lo, v)); }

// Mutate: floats move by uniform(-q, q) with q = weight * range (log parameters: range in octaves), discrete parameters change with probability = weight.
inline void mutate (Values& v, int lockMask, Rng& rng, int cls = kClsNone) noexcept
{
    const Limits L = limitsFor (cls);
    // a small step does not switch oscillator 2 on every time: off stays off three times out of four, otherwise it comes in as the standard second voice (pulse, 6 ct)
    const bool o2Off = v[(size_t) indexOf ("osc2_level")] <= 0.0f, o2Stays = o2Off && rng.uni() >= 0.25f;
    if (o2Off && ! o2Stays) { v[(size_t) indexOf ("osc2_level")] = 0.5f; v[(size_t) indexOf ("osc2_table")] = 0.0f; v[(size_t) indexOf ("osc2_semi")] = 0.0f; v[(size_t) indexOf ("osc2_fine")] = 6.0f; v[(size_t) indexOf ("osc2_route")] = 0.0f; v[(size_t) indexOf ("osc2_pw")] = 0.35f; }
    for (int i = 0; i < kNumSpecs; ++i)
    {
        const Spec& s = kSpecs[i];
        if (locked (s, lockMask) || (o2Stays && std::strncmp (s.id, "osc2_", 5) == 0)) continue;
        if (s.kind == kFloat || s.kind == kLogFloat)
        {
            const float lo = toLin (s, L.lo[(size_t) i]), hi = toLin (s, L.hi[(size_t) i]), q = s.weight * (hi - lo);
            v[(size_t) i] = clampTo (L.lo[(size_t) i], L.hi[(size_t) i], fromLin (s, std::min (hi, std::max (lo, toLin (s, v[(size_t) i]) + q * rng.bi()))));
        }
        else if (rng.uni() < s.weight)
        {
            if (s.kind == kBool) v[(size_t) i] = v[(size_t) i] > 0.5f ? 0.0f : 1.0f;
            else { const int n = (int) (L.hi[(size_t) i] - L.lo[(size_t) i]) + 1; v[(size_t) i] = L.lo[(size_t) i] + (float) rng.below (n); }
        }
    }
}

// The new standard sound (docs/Messung-Kern-2.md, section 3): an archetype from the time of one oscillator on the Classic table is moved to the new core before the dice samples around it:
// a Core table that suits the class, oscillator 2 (level 0.45..0.7, 5..7 ct apart or an octave down), filter 1 opened and its job given to the new filter types, a note that lives.
inline void towardsCore (Values& a, Rng& rng, int cls) noexcept
{
    auto at = [&] (const char* id) -> float& { return a[(size_t) indexOf (id)]; };
    auto between = [&] (float lo, float hi) { return lo + (hi - lo) * rng.uni(); };
    // indices into the bank Core: 0 Basic Shapes, 1 Tilt Open, 2 Formant A-O, 3 Formant E-I, 4 Saw to Square, 5 Square to Hollow, 6 Pulse Narrowing, 7 PM 1-2, 8 PM 2-3, 9 Comb 2, 10 Comb 4, 11 Morph B,
    // 12 Phase Dispersed Saw, 13 Analog Warmth, 14 Vocal, 15 Wavefold, 16 Comb Glide, 17 Harmonic Stack, 18 Metallic Bell, 19 Reed Nasal, 20 Bowed String, 21 Spectral Glass
    static constexpr int kBass[] = { 1, 2, 4, 5, 6, 7, 11, 12, 13, 15, 19 }, kLead[] = { 1, 2, 3, 4, 6, 7, 8, 12, 13, 14, 15, 19, 20, 21 }, kSoft[] = { 1, 2, 5, 9, 12, 13, 14, 16, 17, 20, 21 }, kPluck[] = { 4, 6, 7, 8, 10, 15, 16, 17, 18, 19, 21 };
    auto pick = [&]
    {
        if (cls == kClsLead) return kLead[rng.below ((int) std::size (kLead))];
        if (cls == kClsPad || cls == kClsSpacey) return kSoft[rng.below ((int) std::size (kSoft))];
        if (cls == kClsArp || cls == kClsKeys) return kPluck[rng.below ((int) std::size (kPluck))];
        if (cls == kClsBass) return kBass[rng.below ((int) std::size (kBass))];
        return rng.below (kCoreCount);
    };
    if (at ("wt_table") < (float) kCoreFirst - 0.5f) { at ("wt_table") = (float) (kCoreFirst + pick()); at ("wt_pos") = between (0.15f, 0.85f); }
    if (at ("osc2_level") <= 0.0f)
    {
        at ("osc2_level") = between (0.45f, 0.7f); at ("osc2_route") = 0.0f; at ("osc2_table") = rng.uni() < 0.35f ? 0.0f : (float) (kCoreFirst + 1 + pick());
        at ("osc2_pos") = between (0.1f, 0.9f); at ("osc2_pw") = between (0.2f, 0.5f);
        const bool octave = rng.uni() < 0.35f && at ("fund_remove") < 0.5f; at ("osc2_semi") = octave ? -12.0f : 0.0f; at ("osc2_fine") = (rng.uni() < 0.5f ? -1.0f : 1.0f) * between (5.0f, 7.0f);
    }
    at ("timbre_drift") = std::max (at ("timbre_drift"), between (0.12f, 0.45f)); at ("timbre_rate") = between (0.35f, 0.65f);
    const float was = at ("f2_type");
    if (was < 2.5f) at ("f2_type") = was > 0.5f ? was + 2.0f : (rng.uni() < 0.6f ? 3.0f : 4.0f);
    if (was < 0.5f)
    {
        at ("f2_drive") = between (0.1f, 0.45f);
        if (at ("filter_mode") < 0.5f)                               // filter 2 takes over the low-pass
        {
            at ("f2_cutoff") = at ("cutoff"); at ("f2_res") = 0.85f * at ("resonance"); at ("f2_env") = at ("flt_env_amt"); at ("f2_accmem") = std::max (at ("f2_accmem"), 0.6f * at ("accent"));
            at ("cutoff") = 14000.0f; at ("resonance") = 0.0f; at ("flt_env_amt") = 0.0f;
            if (at ("lfo_dest") > 0.5f && at ("lfo_dest") < 1.5f) { at ("lfo_dest") = 3.0f; at ("lfo_depth") *= 0.7f; }      // LFO 1 has no fixed way to filter 2: it moves the position instead
        }
        else { at ("f2_cutoff") = std::min (9000.0f, std::max (2500.0f, 4.0f * at ("cutoff"))); at ("f2_res") = 0.1f; at ("f2_env") = 0.0f; }
    }
}

// Smart dice: every unlocked parameter is drawn around the archetype value (truncated normal, sigma = spread * range); discrete ones keep the
// archetype value with probability 0.75, otherwise take a random value. Locked parameters keep `cur`.
inline void smart (Values& out, const Values& cur, const Values& preset, int lockMask, Rng& rng, int cls = kClsNone) noexcept
{
    Values archetype = preset; towardsCore (archetype, rng, cls);
    const Limits L = limitsFor (cls);
    for (int i = 0; i < kNumSpecs; ++i)
    {
        const Spec& s = kSpecs[i];
        if (locked (s, lockMask)) { out[(size_t) i] = cur[(size_t) i]; continue; }
        const float a = archetype[(size_t) i];
        if (s.kind == kFloat || s.kind == kLogFloat)
        {
            const float lo = toLin (s, L.lo[(size_t) i]), hi = toLin (s, L.hi[(size_t) i]), x = toLin (s, a) + s.spread * (hi - lo) * rng.gauss();
            out[(size_t) i] = clampTo (L.lo[(size_t) i], L.hi[(size_t) i], fromLin (s, std::min (hi, std::max (lo, x))));
        }
        else if (rng.uni() < 0.25f)
        {
            if (s.kind == kBool) out[(size_t) i] = rng.uni() < 0.5f ? 0.0f : 1.0f;
            else out[(size_t) i] = L.lo[(size_t) i] + (float) rng.below ((int) (L.hi[(size_t) i] - L.lo[(size_t) i]) + 1);
        }
        else out[(size_t) i] = clampTo (L.lo[(size_t) i], L.hi[(size_t) i], a);
    }
    // the way oscillator 2 goes belongs to its table and interval: nine times out of ten all three stay together as in the archetype
    if (rng.uni() < 0.9f) for (const char* id : { "osc2_route", "osc2_table", "osc2_semi" }) { const size_t k = (size_t) indexOf (id); out[k] = clampTo (L.lo[k], L.hi[k], archetype[k]); }
}

// Post-validation (docs/Sound-Plan.md, Paket 4, and the class invariants of roadmap step 5). `category` = archetype of the sound (index into kPresetCategories,
// -1 = none), `cls` = sound class (kClsNone = only the general rules). Whether the filter is a lowpass is read from the values themselves (filter_mode),
// not passed in. A locked group is never touched, so a rule that needs a locked parameter is skipped (the lock wins).
inline void validate (Values& v, int lockMask, int category, int cls = kClsNone) noexcept
{
    auto ref = [&] (const char* id) -> float& { return v[(size_t) indexOf (id)]; };
    auto isFree = [&] (const char* id) { return ! locked (kSpecs[indexOf (id)], lockMask); };
    const bool lowpass = ref ("filter_mode") < 0.5f, highpass = ref ("filter_mode") > 0.5f && ref ("filter_mode") < 1.5f;
    auto capAbove = [&] (const char* id, float mx) { if (isFree (id)) ref (id) = std::min (ref (id), mx); };
    auto force    = [&] (const char* id, float x)  { if (isFree (id)) ref (id) = x; };
    // (a) no silent fundamental: the main oscillator is always at unity; with "remove fundamental" the sub has to carry it (>= 0.6)
    if (isFree ("sub_level") && ref ("fund_remove") > 0.5f) ref ("sub_level") = std::max (ref ("sub_level"), 0.6f);
    // (b) it must sound: amp decay >= 80 ms or sustain >= 25 %
    if (isFree ("amp_d") && ref ("amp_s") < 0.25f) ref ("amp_d") = std::max (ref ("amp_d"), 0.08f);
    // (c) lowpass: cutoff * 2^envelope amount (the peak the envelope reaches) must reach 250 Hz (leads 800 Hz)
    if (lowpass && isFree ("cutoff"))
    {
        const float need = cls == kClsLead ? 800.0f : 250.0f, e = std::exp2 (std::max (0.0f, ref ("flt_env_amt")));
        if (ref ("cutoff") * e < need) ref ("cutoff") = need / e;
    }
    // (c3) a highpass or bandpass must leave the tone: the ranges of `cutoff` reach 14 kHz because filter 1 stands open on the new core, as a lowpass
    if (! lowpass && isFree ("cutoff"))
    {
        ref ("cutoff") = std::min (ref ("cutoff"), highpass ? (cls == kClsFx ? 4000.0f : 900.0f) : 3000.0f);
        const float top = highpass ? (cls == kClsFx ? 4000.0f : 1800.0f) : 6000.0f;
        ref ("flt_env_amt") = std::min (ref ("flt_env_amt"), std::log2 (top / ref ("cutoff")));
        if (highpass && ref ("f2_type") > 0.5f) ref ("f2_cutoff") = std::max (ref ("f2_cutoff"), 2.0f * ref ("cutoff"));      // and filter 2 does not close below it
    }
    // (c2) the same for filter 2, which is the main filter of the new core
    if (ref ("f2_type") > 0.5f)
    {
        const float need = cls == kClsLead ? 800.0f : 250.0f, e = std::exp2 (std::max (0.0f, ref ("f2_env")));
        if (ref ("f2_cutoff") * e < need) ref ("f2_cutoff") = need / e;
        if (cls == kClsPad) capAbove ("f2_res", 0.65f);
    }
    // (h) oscillator 2 in the mix: 0.45..0.7, a unison 5..7 ct apart or an octave down (at most 7 ct off); as a modulator a musical interval
    if (ref ("osc2_level") > 0.0f)
    {
        float &semi = ref ("osc2_semi"), &fine = ref ("osc2_fine"), &table = ref ("osc2_table");
        if (ref ("osc2_route") < 0.5f)
        {
            ref ("osc2_level") = clampTo (0.45f, 0.7f, ref ("osc2_level"));
            semi = semi < -6.0f && ref ("fund_remove") < 0.5f ? -12.0f : 0.0f;
            if (semi == 0.0f) fine = (fine < 0.0f ? -1.0f : 1.0f) * clampTo (5.0f, 7.0f, std::abs (fine));
            if (table > 0.5f && table < (float) kCoreFirst + 0.5f) table = (float) (kCoreFirst + 1 + (int) table % kCoreCount);
        }
        else
        {
            ref ("osc2_level") = std::min (0.6f, ref ("osc2_level"));
            float best = 0.0f; for (float x : { -12.0f, 0.0f, 7.0f, 12.0f, 19.0f }) if (std::abs (semi - x) < std::abs (semi - best)) best = x;
            semi = best;
        }
        fine = clampTo (-7.0f, 7.0f, fine);
    }
    // (d) octave detents / fine tune +-5 ct: the plugin has no coarse/fine tune parameter and the dice never touches pitch: satisfied by construction.
    // (e) 808 / Reese / Acid are monophonic: Reese mono, 808 and Acid legato (only when the voice group is not locked)
    if (isFree ("voice_mode"))
    {
        if (category == 1 || category == 4) ref ("voice_mode") = 2.0f;
        else if (category == 3) ref ("voice_mode") = std::max (1.0f, ref ("voice_mode"));
    }
    // (f) output limiter on: not part of the dice values (the processor forces it on)
    // (g) class invariants
    switch (cls)
    {
        case kClsLead:
            if (isFree ("amp_d") && ref ("amp_s") < 0.35f) ref ("amp_d") = std::max (ref ("amp_d"), 0.25f);
            if (ref ("unison") > 0.5f && ref ("unison") < 1.5f) capAbove ("spread", 0.6f);                 // two voices: mono protection
            if (isFree ("sync_ratio") && ref ("sync_ratio") > 1.0001f) ref ("sync_ratio") = clampTo (1.0f, 3.0f, std::round (ref ("sync_ratio")));   // integer ratios are alias-free
            break;
        case kClsPad:
            force ("voice_mode", 0); force ("pitch_env_amt", 0); capAbove ("sub_level", 0.25f); capAbove ("xover_hz", 100); capAbove ("resonance", 0.65f); force ("uni_rand_phase", 1);
            break;
        case kClsSpacey:
            force ("voice_mode", 0); force ("pitch_env_amt", 0); force ("echo_duck", 0); capAbove ("echo_fb", 0.85f); capAbove ("lfo_rate", 0.4f); capAbove ("lfo2_rate", 0.3f);
            break;
        case kClsArp:
            capAbove ("amp_d", 0.85f);                                                                   // decay + release <= 0.9 s (no mush at sixteenth notes)
            if (isFree ("amp_r") && ref ("amp_d") + ref ("amp_r") > 0.9f) ref ("amp_r") = std::max (0.04f, 0.9f - ref ("amp_d"));
            if (isFree ("echo_sync")) ref ("echo_sync") = std::max (ref ("echo_sync"), 1.0f);           // tempo-bound (never free time)
            if (isFree ("echo_hp")) ref ("echo_hp") = std::max (ref ("echo_hp"), 250.0f);
            break;
        case kClsKeys:
            force ("voice_mode", 0); force ("pitch_env_amt", 0); capAbove ("sub_level", 0.2f); capAbove ("detune", 12);
            break;
        case kClsFx:
            capAbove ("echo_fb", 0.85f);
            if (highpass) capAbove ("cutoff", 4000.0f);                                                   // a highpass above that is silent
            break;
        default: break;
    }
}
}
