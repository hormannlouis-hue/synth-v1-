#pragma once
// The sound itself (not its model) for the source "Körner": grains, tape and slices read it directly. Order "Hybrid 2", docs/Hybrid-Plan.md, section 5.1. Pure C++ without JUCE.
// Reading with four points out of 48 kHz leaves 23 dB between a 12 kHz tone and its images (measured, docs/Messung-Hybrid-2.md). So the sound is kept at twice the rate and read with eight points of a
// windowed sinc: 61 dB up to 12 kHz between -12 and +12 semitones. Played higher, it would fold; for that there is one version per octave without the part above.
// Everything that allocates belongs to a worker or the message thread; the audio thread only reads finished sounds.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wts::korn
{
inline constexpr double kRawRate = 96000.0;          // level 0; level k has half the rate of level k - 1 and holds everything up to an eighth of the rate of the level above it
inline constexpr int kRawLevels = 7, kRawPad = 8, kMaxStrikes = 64;
inline constexpr double kLevelUp = 8.0 / 3.0;        // from this step on the next level: what folds stays above 16 kHz, what is missing lay above 16 kHz (48 kHz host)

struct RawZone
{
    struct Level { std::vector<float> d[2]; int last = 0; const float* at (int ch) const noexcept { return d[ch].data() + kRawPad; } };      // d[1] empty: mono; last = index of the last sample
    Level level[kRawLevels]; int levels = 0; float rootHz = 220.0f; double seconds = 0.0; bool stereo = false;
    std::vector<float> strikes;                      // beginnings of the strikes as parts of the length, the first one is 0
    const float* data (int lev, int ch) const noexcept { return level[lev].at (stereo ? ch : 0); }
};
struct RawSound { std::string name; std::vector<RawZone> zones; size_t bytes() const noexcept; };

struct RawTake { float rootHz = 220.0f; std::vector<float> l, r; };      // one recording at 48 kHz, already at the common playing level; r empty = mono
std::shared_ptr<const RawSound> buildRaw (const std::string& name, const std::vector<RawTake>&);

std::vector<float> twiceTheRate (const std::vector<float>&);             // parts the tests measure on their own
std::vector<float> halfTheRate (const std::vector<float>&);
std::vector<float> findStrikes (const std::vector<float>& mono48k);

// What the engine gets for one of its two places: the sound and the cuts the user moved by hand (empty: the strikes that were found)
struct RawSlot { std::shared_ptr<const RawSound> sound; std::vector<float> cuts; };
}
