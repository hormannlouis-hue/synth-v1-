#pragma once
// "Eigener Raum": makes the impulse response out of a library sound or a recorded clap (docs/Effekte-2-Plan.md section 6, calculation after Tools/effekt_prototyp/raum_antwort.py). Own code, no JUCE.
// Everything in here allocates and takes its time: a worker or the message thread, never the audio thread. RoomReverb.h plays what comes out.
#include "SpectralVoice.h"
#include <memory>
#include <string>
#include <vector>

namespace wts
{
// What is kept of a recording: from the clap on, 48 kHz, 16 bit (so the project gives back exactly the same numbers). r is empty where the recording was mono.
struct RoomTake
{
    std::string name; std::vector<int16_t> l, r; double seconds = 0;      // seconds: the reverberation time that was found (middle of the range)
    static constexpr double kMostSeconds = 6.0;
    double length() const noexcept { return (double) l.size() / spec::kRate; }
};
using RoomTakePtr = std::shared_ptr<const RoomTake>;
// Finds the clap, cuts, checks. x: left and (may be empty) right, any rate. nullptr: `error` says why, German, for the user
RoomTakePtr makeRoomTake (const std::vector<float>& left, const std::vector<float>& right, double rate, std::string& error);

struct RoomRequest
{
    std::shared_ptr<const spec::Sound> sound; float hz = 261.63f;         // either a library sound, played at this pitch ...
    RoomTakePtr take[2];                                                   // ... or one or two recordings (left, right)
    double rate = 48000, seconds = 2.5; float tone = 0, tune = 0;          // seconds: a sound has died away after them; a recorded room is stretched to this reverberation time
    int samples = 0;                                                       // > 0: exact length in time with the beat
    bool reverse = false, front = false;                                   // front: everything begins at once (minimum phase), for loudspeakers and bodies
    bool any() const noexcept { return sound != nullptr || take[0] != nullptr || take[1] != nullptr; }
    bool operator== (const RoomRequest& o) const noexcept
    {
        return sound == o.sound && take[0] == o.take[0] && take[1] == o.take[1] && hz == o.hz && rate == o.rate && std::abs (seconds - o.seconds) < 1.0e-6 && tone == o.tone && tune == o.tune && samples == o.samples && reverse == o.reverse && front == o.front;
    }
};
struct RoomImpulse { std::vector<float> l, r; double seconds = 1; };       // seconds: the time in which it really dies away
RoomImpulse makeRoomImpulse (const RoomRequest&, const std::atomic<bool>* stop = nullptr);      // stop: whoever asked is about to leave; what comes back then is empty

// Pieces the tests look at
struct RoomDecay { double seconds = 0, power = 0, noise = 0; int usable = 0; };      // of one octave band: reverberation time, power at the beginning, power of the noise, samples until the noise takes over
inline constexpr int kRoomBands = 7;
void roomDecays (const std::vector<float>& x, double rate, RoomDecay (&out)[kRoomBands]);
// Both sides with the levels they have at every frequency and the least delay: as much of the energy at the beginning as there can be. At least eight times as long a transform as the response
void toFront (std::vector<double>& l, std::vector<double>& r, const std::atomic<bool>* stop = nullptr);
double roomSeconds (const RoomDecay (&d)[kRoomBands]);
}
