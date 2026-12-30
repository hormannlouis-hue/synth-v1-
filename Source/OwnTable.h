#pragma once
// Own wavetables (docs/Hybrid-Plan.md, section 5.3): 64 frames as levels of up to 512 partials over ONE set of phases, so that blending between frames never cancels a partial.
// Ways in: a sound (or the sound of the synth itself, frozen), a formula, bars drawn by hand. "Original" and WAV files keep the phases of every frame instead (order Hybrid 5b). Pure C++; everything here allocates: never the audio thread.
#include "Wavetable.h"
#include <array>
#include <complex>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wts::own
{
inline constexpr int kFrames = 64, kPartials = 512, kBars = 64, kMaxKeys = 8;
enum Kind { kEmpty, kSound, kFrozen, kFormula, kDrawn, kOriginal, kFile, kNumKinds };
using Bars = std::array<uint8_t, kBars>;                                       // a level as below, partials 1..64
struct OwnTable
{
    int kind = kEmpty; std::string name, text;                                 // text: the formula as typed; of a WAV file how many frames it has
    std::vector<uint8_t> level = std::vector<uint8_t> ((size_t) (kFrames * kPartials), 0);      // 0 = silent, else 0.4 dB per step, 255 = 1
    std::array<uint8_t, kPartials> phase {};                                   // 256 steps per turn, 0 = sine
    std::vector<Bars> keys;                                                    // drawn by hand: 1..8 pictures, evenly spread over the frames
    std::vector<int16_t> wave;                                                 // kOriginal, kFile: kFrames x kPartials x (re, im), 32767 = 1; `level` then only shows it, `phase` is unused
    float sure = 1.0f;                                                         // from a sound: how certain its pitch was, 0..1
    bool operator== (const OwnTable&) const = default;
};
using OwnTablePtr = std::shared_ptr<const OwnTable>;

double levelOf (uint8_t) noexcept; uint8_t byteOf (double) noexcept;
// mag, phase: kFrames x kPartials. Every frame gets the same loudness; a partial takes its phase from the frame in which it is strongest (own phases), or from `fixed`
OwnTablePtr fromPartials (std::vector<double> mag, const std::vector<double>& phase, const std::vector<double>* fixed, int kind);
OwnTablePtr fromSound (const std::vector<float>& mono48k, double rootHint, std::string& error);      // rootHint: used when the measured pitch is not certain; 0 = none
// 64 stretches of a steady tone, each starting at the same phase: `cycle` samples per period, x[k] at least 6 periods long
OwnTablePtr fromSteady (const std::vector<std::vector<float>>& x, double cycle);
// Real cycles of the recording with their phases, every frame turned so that it fits the one before best: in the middle between two frames nothing goes missing
OwnTablePtr fromSoundOriginal (const std::vector<float>& mono48k, double rootHint, std::string& error);
OwnTablePtr fromWaves (std::vector<std::complex<double>> x, bool even, int kind);      // kFrames x kPartials, wave = sum of Re (x e^(i h w)). even: every frame equally loud, else as they are; nullptr when silent
// now: what `in` and `sel` stand for, kFrames x WavetableSet::kFrameSize (nullptr: silence); chosen: the frame of `sel`
OwnTablePtr fromFormula (const std::string& text, std::string& error, int& at, const std::vector<float>* now = nullptr, int chosen = 0);
OwnTablePtr fromBars (std::vector<Bars> keys);
std::vector<Bars> barsFrom (const OwnTable&, int keys); std::vector<Bars> barsFrom (const WavetableSet&, int keys);
void toFrames (const OwnTable&, std::vector<float>& frames);                   // kFrames x WavetableSet::kFrameSize
void build (const OwnTable&, WavetableSet&);
std::vector<uint8_t> toBytes (const OwnTable&);                                // levels, phases, bars: what a project keeps besides name, text and kind
bool fromBytes (const std::vector<uint8_t>&, OwnTable&);
}
