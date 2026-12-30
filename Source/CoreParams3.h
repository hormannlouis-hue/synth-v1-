#pragma once
// The parameters of the order "Hybrid 5b" (docs/Hybrid-Plan.md, section 14), appended in one go behind those of "Hybrid 5a" (behind the loop over kC5Params). One table for layout, cached pointers,
// reset by the programs 0-2, effect templates and editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store automation as a fraction of the range. Lists
// carry spare entries for that reason; a spare entry sounds like entry 0 and the editor does not offer it. Later orders need a table of their own behind this one.
// The last three belong to the effect section: the effect chain reads them behind "Original mitgeben" (fxDef in WayParams.h).
#include "CoreParams2.h"

namespace wts
{
enum C6P { c6O1Crv, c6O1Blend, c6O2Crv, c6O2Blend, c6Sym, c6Smooth, c6ShTime, c6ShBlur, c6Front, kNumC6Params };
inline constexpr int kFirstFxC6 = c6ShTime, kNumFxC6 = kNumC6Params - kFirstFxC6;

enum UniCurve { ucAsBefore, ucEven, ucSuper, ucInner, ucOuter, ucRandom, kNumUniCurves };
namespace c6n { inline constexpr const char* curve[] { "Wie bisher", "Gleichm\xc3\xa4\xc3\x9fig", "Super", "Innen dicht", "Au\xc3\x9f" "en dicht", "Zufall" }; }
#define WTS_CURVE(id, name) { id, name, FxKind::choice, 0, 0, 0, c6n::curve, (int) std::size (c6n::curve), 16 }
inline constexpr FxParamDef kC6Params[] = {
    WTS_CURVE ("o1_uni_crv", "Osc 1 Unison Curve"), { "o1_uni_blend", "Osc 1 Unison Blend", FxKind::linear, 0, 1, 1 }, WTS_CURVE ("o2_uni_crv", "Osc 2 Unison Curve"), { "o2_uni_blend", "Osc 2 Unison Blend", FxKind::linear, 0, 1, 1 },
    { "uni_sym", "Unison Balanced Sides", FxKind::toggle, 0, 1, 0 }, { "wt_smooth", "Wavetable Smooth Frames", FxKind::toggle, 0, 1, 0 },
    { "fshift_time", "Freq Shift Time (ms)", FxKind::quadratic, 0, 500, 0 }, { "fshift_blur", "Freq Shift Blur", FxKind::linear, 0, 1, 0 }, { "conv_front", "Room Up Front", FxKind::toggle, 0, 1, 0 } };
#undef WTS_CURVE
static_assert ((int) std::size (kC6Params) == kNumC6Params, "enum C6P and kC6Params must have the same order and length");
static_assert (std::size (c6n::curve) == kNumUniCurves);

// Their targets in the matrix: the first two belong to a voice, the other two to the effect section (kFxModTarget)
enum C6Target { ctO1Blend = kEndC5Targets, ctO2Blend, ctShTime, ctShBlur, kEndC6Targets };
static_assert (ctO1Blend == 97 && kFxModTarget[fmShTime] == ctShTime && kFxModTarget[fmShBlur] == ctShBlur);
enum C6Mod { cmO1Blend, cmO2Blend, kNumC6Mod };
inline constexpr int kC6ModTarget[] = { ctO1Blend, ctO2Blend };
inline constexpr const char* kC6ModNames[] = { "Osc 1 Unison Blend", "Osc 2 Unison Blend" };
static_assert (std::size (kC6ModTarget) == kNumC6Mod && std::size (kC6ModNames) == kNumC6Mod);

struct C6Values : std::array<float, kNumC6Params>
{
    constexpr C6Values() : std::array<float, kNumC6Params> {} { for (int k = 0; k < kNumC6Params; ++k) (*this)[(size_t) k] = kC6Params[k].def; }
    int pick (int p, int count) const noexcept { const int k = (int) (*this)[(size_t) p]; return k > 0 && k < count ? k : 0; }      // a spare entry is entry 0
};
}
