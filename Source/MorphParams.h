#pragma once
// The parameters of the order "UI/UX Stufe 4C": the four corners of the filter kind "Pol/Nullstelle" (one pole pair and one zero pair), appended in one go behind everything else.
// One set of corners for both filters of a voice; where a filter stands between them are its Var (x) and Y. NEVER reorder, rename, or change a range or a default: hosts store
// automation as a fraction of the range. Later orders need a table of their own behind this one.
#include <cmath>
#include "CoreParams3.h"

namespace wts
{
enum PzValue { pzPoleHz, pzPoleQ, pzZeroHz, pzZeroQ, pzGain, kNumPzValues };
inline constexpr int kNumPzCorners = 4, kNumPzParams = kNumPzCorners * kNumPzValues;      // corners: A (x 0, y 0), B (x 1, y 0), C (x 0, y 1), D (x 1, y 1)

#define WTS_CORNER(c, C, fp, qp, fz, qz, g) \
    { "pz_" c "_fp", "Morph Filter " C " Pole (Hz)", FxKind::logarithmic, 20, 20000, fp }, { "pz_" c "_qp", "Morph Filter " C " Pole Q", FxKind::logarithmic, 0.3f, 30, qp }, \
    { "pz_" c "_fz", "Morph Filter " C " Zero (Hz)", FxKind::logarithmic, 20, 20000, fz }, { "pz_" c "_qz", "Morph Filter " C " Zero Q", FxKind::logarithmic, 0.3f, 30, qz }, \
    { "pz_" c "_g", "Morph Filter " C " Level (dB)", FxKind::linear, -24, 24, g }
inline constexpr FxParamDef kPzParams[] = {
    WTS_CORNER ("a", "A", 500.0f, 2.0f, 8000.0f, 0.7f, 0.0f), WTS_CORNER ("b", "B", 3000.0f, 2.0f, 150.0f, 0.7f, 0.0f),
    WTS_CORNER ("c", "C", 800.0f, 6.0f, 1600.0f, 6.0f, 0.0f), WTS_CORNER ("d", "D", 2400.0f, 4.0f, 600.0f, 4.0f, 0.0f) };
#undef WTS_CORNER
static_assert ((int) std::size (kPzParams) == kNumPzParams);

// Where cutoff and resonance of a filter stand when the corners sound as they are drawn: the start values of those two knobs
inline constexpr float kPzHomeHz[2] { 12000.0f, 1200.0f }, kPzHomeRes[2] { 0.2f, 0.3f };

// What reaches the engine, to five digits. A log value comes back from saving and loading off by a few millionths (and JUCE leaves
// the start value of a parameter unsnapped), and the filter has to sound to the bit the same
inline float pzQuantised (float v) noexcept
{
    const float a = std::abs (v);
    const double step = a >= 10000.0f ? 1.0 : a >= 1000.0f ? 0.1 : a >= 100.0f ? 0.01 : a >= 10.0f ? 0.001 : a >= 1.0f ? 0.0001 : 0.00001;
    return (float) (std::round ((double) v / step) * step);
}

struct PzValues : std::array<float, kNumPzParams>
{
    constexpr PzValues() : std::array<float, kNumPzParams> {} { for (int k = 0; k < kNumPzParams; ++k) (*this)[(size_t) k] = kPzParams[k].def; }
};
}
