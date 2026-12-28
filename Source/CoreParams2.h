#pragma once
// The parameters of the order "Hybrid 5a" (docs/Hybrid-Plan.md, section 13), appended in one go behind those of "Hybrid 4" (behind the loop over kPlParams). One table for layout, cached pointers,
// reset by the programs 0-2 and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction of the range. Lists carry spare
// entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Later orders need a table of their own behind this one.
#include "PlayParams.h"

namespace wts
{
enum C5P { c5O1Kind, c5O1Fm, c5O1Src, c5O1Ratio, c5O2Kind, c5O2Fm, c5O2Src, c5O2Ratio, c5O1Fb, c5F1Y, c5F2Y, c5F1Set, c5F2Set, kNumC5Params };

enum OscFmKind { okOff, okThrough, okExp, okClamped, okAmp, kNumOscFmKinds };
enum OscFmSource { osSine, osOsc2, osOsc3, osSub, osNoise, kNumOscFmSources };      // of oscillator 1. The list of oscillator 2 leaves out oscillator 2 itself (oscFmSource)
inline constexpr int kNumOsc2FmSources = kNumOscFmSources - 1, kNumFormSets = 8;
constexpr int oscFmSource (int osc, int entry) noexcept { return osc == 1 && entry > 0 ? entry + 1 : entry; }

namespace c5n     // texts of the choices
{
inline constexpr const char* kind[] { "Aus", "Durch null", "Exponentiell", "Geklemmt", "Amplitude" };
inline constexpr const char* src1[] { "Eigener Sinus", "Oszillator 2", "Oszillator 3", "Sub", "Rauschen" };
inline constexpr const char* src2[] { "Eigener Sinus", "Oszillator 3", "Sub", "Rauschen" };
inline constexpr const char* set[] { "Vokale", "Tiefe Vokale", "Kerben", "Kerben eng", "K\xc3\xa4sten", "Glocken", "N\xc3\xa4seln", "Schlucht" };
}
#define WTS_L(n) c5n::n, (int) std::size (c5n::n)
inline constexpr FxParamDef kC5Params[] = {
    { "o1_fm_kind", "Osc 1 FM Kind", FxKind::choice, 0, 0, 0, WTS_L (kind), 16 }, { "o1_fm", "Osc 1 FM", FxKind::linear, 0, 1, 0 }, { "o1_fm_src", "Osc 1 FM Source", FxKind::choice, 0, 0, 0, WTS_L (src1), 8 }, { "o1_fm_ratio", "Osc 1 FM Ratio", FxKind::ratio, 0.25f, 8, 1 },
    { "o2_fm_kind", "Osc 2 FM Kind", FxKind::choice, 0, 0, 0, WTS_L (kind), 16 }, { "o2_fm", "Osc 2 FM", FxKind::linear, 0, 1, 0 }, { "o2_fm_src", "Osc 2 FM Source", FxKind::choice, 0, 0, 0, WTS_L (src2), 8 }, { "o2_fm_ratio", "Osc 2 FM Ratio", FxKind::ratio, 0.25f, 8, 1 },
    { "o1_fb", "Osc 1 Filter Feedback", FxKind::linear, -1, 1, 0 },
    { "f1_y", "Filter 1 Y", FxKind::linear, 0, 1, 0.5f }, { "f2_y", "Filter 2 Y", FxKind::linear, 0, 1, 0.5f },
    { "f1_set", "Filter 1 Set", FxKind::choice, 0, 0, 0, WTS_L (set), 32 }, { "f2_set", "Filter 2 Set", FxKind::choice, 0, 0, 0, WTS_L (set), 32 } };
#undef WTS_L
static_assert ((int) std::size (kC5Params) == kNumC5Params, "enum C5P and kC5Params must have the same order and length");
static_assert (std::size (c5n::kind) == kNumOscFmKinds && std::size (c5n::src1) == kNumOscFmSources && std::size (c5n::src2) == kNumOsc2FmSources && std::size (c5n::set) == kNumFormSets);

// Their targets in the matrix, all of them belong to a voice
enum C5Target { ctO1Fm = 92, ctO2Fm, ctO1Fb, ctF1Y, ctF2Y, kEndC5Targets };
enum C5Mod { cmO1Fm, cmO2Fm, cmO1Fb, cmF1Y, cmF2Y, kNumC5Mod };
inline constexpr int kC5ModTarget[] = { ctO1Fm, ctO2Fm, ctO1Fb, ctF1Y, ctF2Y };
inline constexpr const char* kC5ModNames[] = { "Osc 1 FM", "Osc 2 FM", "Osc 1 Feedback", "Filter 1 Y", "Filter 2 Y" };
static_assert (std::size (kC5ModTarget) == kNumC5Mod && std::size (kC5ModNames) == kNumC5Mod);

struct C5Values : std::array<float, kNumC5Params>
{
    constexpr C5Values() : std::array<float, kNumC5Params> {} { for (int k = 0; k < kNumC5Params; ++k) (*this)[(size_t) k] = kC5Params[k].def; }
    int pick (int p, int count) const noexcept { const int k = (int) (*this)[(size_t) p]; return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};
}
