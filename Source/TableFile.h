#pragma once
// Wavetables as WAV files (order Hybrid 5b): 2048 values per frame, a "clm " chunk names the length of a frame. Own reader, because every length in a foreign file has to be checked, and because a
// damaged file should still give what it holds. Pure C++; allocates: never the audio thread.
#include "OwnTable.h"

namespace wts::own
{
inline constexpr size_t kMostFileBytes = 64u * 1024u * 1024u;
struct WaveFile { std::vector<float> x; int size = 0, count = 0; bool named = false; };      // named: a "clm " chunk says that this is a wavetable              // the first channel: count frames of size values (a power of two, 64 .. 8192)
bool readWaveFile (const uint8_t* data, size_t bytes, WaveFile&, std::string& error);
OwnTablePtr fromFile (const uint8_t* data, size_t bytes, std::string& error);    // more than 64 frames: evenly chosen, fewer: mixed in between. The levels of the frames against each other stay. text: how many the file has
std::vector<uint8_t> toFile (const OwnTable&);                                   // 32 bit float, one channel, 64 frames, highest peak 1
}
