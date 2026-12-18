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
enum Lock { kLockSubMono = 1, kLockEnv = 2, kLockFx = 4, kLockSeq = 8 };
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
    { "wt_table", 0, kChoice, 0, 30, 0.10f, 0.25f },     { "wt_pos", 0, kFloat, 0, 1, 0.15f, 0.30f },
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
    { "f2_type", 0, kChoice, 0, 2, 0.15f, 0.30f },       { "f2_cutoff", 0, kLogFloat, 150, 4000, 0.12f, 0.22f },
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
};
inline constexpr int kNumSpecs = (int) (sizeof (kSpecs) / sizeof (kSpecs[0]));

inline int indexOf (const char* id) noexcept
{
    for (int i = 0; i < kNumSpecs; ++i) if (std::strcmp (kSpecs[i].id, id) == 0) return i;
    return -1;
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

// Mutate: floats move by uniform(-q, q) with q = weight * range (log parameters: range in octaves), discrete parameters change with probability = weight.
inline void mutate (Values& v, int lockMask, Rng& rng) noexcept
{
    for (int i = 0; i < kNumSpecs; ++i)
    {
        const Spec& s = kSpecs[i];
        if (locked (s, lockMask)) continue;
        if (s.kind == kFloat || s.kind == kLogFloat)
        {
            const float lo = toLin (s, s.lo), hi = toLin (s, s.hi), q = s.weight * (hi - lo);
            v[(size_t) i] = clampSafe (s, fromLin (s, std::min (hi, std::max (lo, toLin (s, v[(size_t) i]) + q * rng.bi()))));
        }
        else if (rng.uni() < s.weight)
        {
            if (s.kind == kBool) v[(size_t) i] = v[(size_t) i] > 0.5f ? 0.0f : 1.0f;
            else { const int n = (int) (s.hi - s.lo) + 1; v[(size_t) i] = s.lo + (float) rng.below (n); }
        }
    }
}

// Smart dice: every unlocked parameter is drawn around the archetype value (truncated normal, sigma = spread * range); discrete ones keep the
// archetype value with probability 0.75, otherwise take a random value. Locked parameters keep `cur`.
inline void smart (Values& out, const Values& cur, const Values& archetype, int lockMask, Rng& rng) noexcept
{
    for (int i = 0; i < kNumSpecs; ++i)
    {
        const Spec& s = kSpecs[i];
        if (locked (s, lockMask)) { out[(size_t) i] = cur[(size_t) i]; continue; }
        const float a = archetype[(size_t) i];
        if (s.kind == kFloat || s.kind == kLogFloat)
        {
            const float lo = toLin (s, s.lo), hi = toLin (s, s.hi), x = toLin (s, a) + s.spread * (hi - lo) * rng.gauss();
            out[(size_t) i] = clampSafe (s, fromLin (s, std::min (hi, std::max (lo, x))));
        }
        else if (rng.uni() < 0.25f)
        {
            if (s.kind == kBool) out[(size_t) i] = rng.uni() < 0.5f ? 0.0f : 1.0f;
            else out[(size_t) i] = s.lo + (float) rng.below ((int) (s.hi - s.lo) + 1);
        }
        else out[(size_t) i] = a;
    }
}

// Post-validation (docs/Sound-Plan.md, Paket 4). `category` = archetype of the sound (index into kPresetCategories, -1 = none); `lowpass` = filter mode is LP.
// A locked group is never touched, so a rule that needs a locked parameter is skipped (the lock wins).
inline void validate (Values& v, int lockMask, int category, bool lowpass) noexcept
{
    auto ref = [&] (const char* id) -> float& { return v[(size_t) indexOf (id)]; };
    auto isFree = [&] (const char* id) { return ! locked (kSpecs[indexOf (id)], lockMask); };
    // (a) no silent fundamental: the main oscillator is always at unity; with "remove fundamental" the sub has to carry it (>= 0.6)
    if (isFree ("sub_level") && ref ("fund_remove") > 0.5f) ref ("sub_level") = std::max (ref ("sub_level"), 0.6f);
    // (b) it must sound: amp decay >= 80 ms or sustain >= 25 %
    if (isFree ("amp_d") && ref ("amp_s") < 0.25f) ref ("amp_d") = std::max (ref ("amp_d"), 0.08f);
    // (c) lowpass: cutoff * 2^envelope amount (the peak the envelope reaches) must reach 250 Hz
    if (lowpass)
    {
        const float peak = ref ("cutoff") * std::exp2 (std::max (0.0f, ref ("flt_env_amt")));
        if (peak < 250.0f) ref ("cutoff") = 250.0f / std::exp2 (std::max (0.0f, ref ("flt_env_amt")));
    }
    // (d) octave detents / fine tune +-5 ct: the plugin has no coarse/fine tune parameter and the dice never touches pitch (sub octave is a choice parameter,
    //     detune is limited to 30 ct): satisfied by construction, nothing to do here.
    // (e) 808 / Reese / Acid are monophonic: Reese mono, 808 and Acid legato (only when the voice group is not locked)
    if (isFree ("voice_mode"))
    {
        if (category == 1 || category == 4) ref ("voice_mode") = 2.0f;
        else if (category == 3) ref ("voice_mode") = std::max (1.0f, ref ("voice_mode"));
    }
    // (f) output limiter on: not part of the dice values (the processor forces it on)
}
}
