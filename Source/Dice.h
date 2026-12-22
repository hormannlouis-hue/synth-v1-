#pragma once
// Sound dice (Paket 4): "Mutate" (small random steps, step size q = weight * range, weight 0.10..0.25) and "Smart Dice" (pick an archetype first,
// then sample every parameter from a weighted distribution around that archetype), locks, and the post-validation rules of docs/Sound-Plan.md.
// Pure logic on a plain value vector: no JUCE, no parameter access (the processor reads/writes the values); runs on the message thread only.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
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

// Safe ranges are deliberately narrower than the parameter ranges (no silent patch at resonance 1, no 20 s decay, no pitch drops of 36 semitones ...).
inline constexpr Spec kSpecs[] = {
    { "wt_table", 0, kChoice, 0, 52, 0.10f, 0.25f },     { "wt_pos", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "cutoff", 0, kLogFloat, 140, 3500, 0.12f, 0.20f }, { "resonance", 0, kFloat, 0, 0.85f, 0.12f, 0.22f },
    { "flt_env_amt", 0, kFloat, 0, 4.5f, 0.12f, 0.22f }, { "osc_warp", 0, kFloat, 0, 0.7f, 0.15f, 0.25f },
    { "pm_depth", 0, kFloat, 0, 0.6f, 0.15f, 0.25f },    { "pm_ratio", 0, kChoice, 0, 2, 0.15f, 0.30f },
    { "sync_ratio", 0, kFloat, 1, 2.5f, 0.15f, 0.25f },  { "ring_mix", 0, kFloat, 0, 0.4f, 0.15f, 0.25f },
    { "ring_ratio", 0, kChoice, 0, 3, 0.15f, 0.30f },    { "click_level", 0, kFloat, 0, 0.5f, 0.15f, 0.25f },
    { "click_ms", 0, kFloat, 5, 25, 0.15f, 0.25f },
    { "unison", 0, kChoice, 0, 5, 0.15f, 0.25f },        { "detune", 0, kFloat, 0, 30, 0.12f, 0.20f },
    { "spread", 0, kFloat, 0, 0.8f, 0.15f, 0.25f },      { "uni_shape", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "uni_wt_spread", 0, kFloat, 0, 1, 0.15f, 0.30f },  { "drift_cents", 0, kFloat, 0, 5, 0.15f, 0.30f },
    { "var_amt", 0, kFloat, 0, 1, 0.15f, 0.30f },
    { "f2_type", 0, kChoice, 0, 4, 0.15f, 0.30f },       { "f2_cutoff", 0, kLogFloat, 150, 4000, 0.12f, 0.22f },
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
    { kClsLead, "cutoff", 500, 12000 }, { kClsLead, "amp_r", 0.05f, 1.2f }, { kClsLead, "unison", 0, 6 }, { kClsLead, "detune", 0, 22 }, { kClsLead, "echo_mix", 0, 0.35f },
    { kClsLead, "pitch_env_amt", 0, 2 }, { kClsLead, "sync_ratio", 1, 3 }, { kClsLead, "filter_mode", 0, 1 }, { kClsLead, "amp_s", 0.2f, 1 },
    // Pad
    { kClsPad, "cutoff", 300, 10000 }, { kClsPad, "amp_a", 0.08f, 3.5f }, { kClsPad, "amp_r", 0.6f, 6 }, { kClsPad, "flt_a", 0.1f, 3 }, { kClsPad, "unison", 2, 6 },
    { kClsPad, "detune", 8, 24 }, { kClsPad, "spread", 0.6f, 1 }, { kClsPad, "drift_cents", 1, 5 }, { kClsPad, "chorus_mix", 0.3f, 0.9f }, { kClsPad, "disp_amt", 0, 0.8f },
    { kClsPad, "xover_hz", 60, 100 }, { kClsPad, "amp_d", 0.5f, 3.5f }, { kClsPad, "amp_s", 0.4f, 1 }, { kClsPad, "filter_mode", 0, 1 }, { kClsPad, "echo_mix", 0, 0.45f },
    // Spacey / ambient
    { kClsSpacey, "cutoff", 250, 12000 }, { kClsSpacey, "filter_mode", 0, 2 }, { kClsSpacey, "amp_a", 0.6f, 5 }, { kClsSpacey, "amp_r", 2, 9 }, { kClsSpacey, "amp_d", 1, 3.5f },
    { kClsSpacey, "amp_s", 0.5f, 1 }, { kClsSpacey, "drift_cents", 2, 6 }, { kClsSpacey, "uni_wt_spread", 0.3f, 1 }, { kClsSpacey, "echo_mix", 0.25f, 0.65f },
    { kClsSpacey, "echo_fb", 0.45f, 0.82f }, { kClsSpacey, "echo_hp", 300, 700 }, { kClsSpacey, "chorus_mix", 0.5f, 1 }, { kClsSpacey, "disp_amt", 0.4f, 0.9f },
    { kClsSpacey, "unison", 2, 6 }, { kClsSpacey, "detune", 8, 30 }, { kClsSpacey, "flt_a", 0.1f, 3 }, { kClsSpacey, "lfo_rate", 0.1f, 0.4f }, { kClsSpacey, "lfo2_rate", 0.05f, 0.3f },
    { kClsSpacey, "xover_hz", 60, 100 },
    // Arp / sequence
    { kClsArp, "cutoff", 300, 8000 }, { kClsArp, "amp_a", 0.001f, 0.015f }, { kClsArp, "amp_d", 0.06f, 0.45f }, { kClsArp, "amp_s", 0, 0.35f }, { kClsArp, "amp_r", 0.05f, 0.45f },
    { kClsArp, "flt_d", 0.05f, 0.35f }, { kClsArp, "echo_mix", 0.1f, 0.45f }, { kClsArp, "click_level", 0, 0.35f }, { kClsArp, "echo_hp", 250, 600 }, { kClsArp, "filter_mode", 0, 1 },
    // Keys / bells
    { kClsKeys, "cutoff", 800, 16000 }, { kClsKeys, "amp_a", 0.001f, 0.02f }, { kClsKeys, "amp_d", 0.25f, 3.8f }, { kClsKeys, "amp_s", 0, 0.35f }, { kClsKeys, "amp_r", 0.15f, 2 },
    { kClsKeys, "pm_depth", 0, 0.55f }, { kClsKeys, "drive", 0, 0.35f }, { kClsKeys, "click_level", 0, 0.30f }, { kClsKeys, "pm_ratio", 0, 2 }, { kClsKeys, "detune", 0, 12 },
    { kClsKeys, "unison", 0, 2 }, { kClsKeys, "sub_level", 0, 0.2f },
    // FX: wide ranges
    { kClsFx, "pitch_env_amt", 0, 36 }, { kClsFx, "detune", 0, 80 }, { kClsFx, "resonance", 0, 0.88f }, { kClsFx, "chorus_mode", 0, 4 }, { kClsFx, "cutoff", 100, 12000 },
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
    for (int i = 0; i < kNumSpecs; ++i)
    {
        const Spec& s = kSpecs[i];
        if (locked (s, lockMask)) continue;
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

// Smart dice: every unlocked parameter is drawn around the archetype value (truncated normal, sigma = spread * range); discrete ones keep the
// archetype value with probability 0.75, otherwise take a random value. Locked parameters keep `cur`.
inline void smart (Values& out, const Values& cur, const Values& archetype, int lockMask, Rng& rng, int cls = kClsNone) noexcept
{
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
