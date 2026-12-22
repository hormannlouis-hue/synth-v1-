#pragma once
#include <cstdint>
#include <vector>

namespace wts::wtgen
{
// Own wavetable generator (no third-party tables or code): additive spectra, formula sweeps (fold, phase modulation, pulse width),
// and seeded keyframe morphs with phase alignment. Deterministic: the same (index, seed) always gives the same frames.
constexpr int kNumTables = 30;     // generated tables; the plugin lists "Classic" first (index 0), these as 1..30
constexpr int kFrames    = 32;
constexpr int kFrameLen  = 2048;
constexpr uint32_t kDefaultSeed = 20261218u;

const char* tableName (int index);                                         // 0..kNumTables-1
// frames: kFrames * kFrameLen floats, every frame DC-free, band-limited (harmonics 1..1023, raw: the sigma window is applied once in WavetableSet::buildFromFrames),
// RMS-normalised to a common level (peak-guarded), so frames of one table have about the same loudness.
void generate (int index, uint32_t seed, std::vector<float>& frames);

// Bank "Core" (core rebuild step 3). Every table is a set of partial LEVELS over one phase vector that is the same in all of its frames, so the
// linear crossfade between two frames can never cancel a partial (the one exception moves its phases on purpose, in small steps).
// Every frame has RMS 0.50 with a peak of at most 1.0 as the oscillator reads it (level 0 after the sigma): build with buildFromFrames (.., true).
constexpr int kNumCore = 22;
constexpr int kCoreMaxFrames = 64;
const char* coreName (int index);                                          // 0..kNumCore-1
int generateCore (int index, std::vector<float>& frames);                 // returns the number of frames
}
