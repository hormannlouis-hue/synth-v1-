#pragma once
// Internal step sequencer for the melody generator: turns a GenPattern into MIDI-like events in host tempo.
// process() is real-time safe (fixed arrays, no allocation). Pattern generation (makePattern) allocates and
// runs on the message thread; the audio thread gets patterns through a lock-free triple buffer.
#include "StepClock.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace wts
{
struct GenPattern
{
    static constexpr int kMaxLen = 128, kMaxBars = 8;
    struct Step { bool on = false, acc = false, slide = false; int pitch = 0, gap = 1, stabN = 0; double lenSteps = 0.0; int stab[4] {}; };
    bool valid = false;
    int len = 0, bars = 0;
    double swingPct = 50.0, bpmHint = 120.0;
    int root = 0, scaleIdx = 0;   // what was actually used (index into mel::scales())
    int bass[kMaxBars] {};
    bool hasBass = true;
    int bassType = 0;          // 0 drone (1 note/bar), 1 long (2 notes/bar), 2 offbeat (4 eighth-note offbeats/bar); rhythms are my own reading of the profile names
    Step steps[kMaxLen];
};

// Everything that decides the notes. Auto values (root/scale -1, hold 0, source 0) follow the profile and the seeds like the browser tool.
struct GenSettings
{
    int profile = 0, rs = 1, ts = 1;
    int root = -1;            // -1 auto (from profile + seeds), 0..11 = C..B (German H)
    int scale = -1;           // -1 auto, else index into mel::scales()
    float hold = 0.0f;        // 0 = profile default note length, else the "Laenge" slider value 0..1
    int source = 0;           // 0 formula (profile + seeds), 1 pi, 2 e, 3 sqrt(2), 4 Fibonacci, 5 primes
    int reading = 0;          // number modes: 0 digit = tone (base 32), 1 digit = step on the scale (base 16)
    int offset = 0;           // number modes: start digit of the source
    bool operator== (const GenSettings&) const = default;
};
// Message thread (allocates): the pattern for these settings.
GenPattern makePattern (const GenSettings& gs);
GenPattern makePattern (int profileIndex, int rs, int ts);
std::string generatorNumber (const GenSettings& gs);     // the melody number (decimal) of a number source; empty for the formula mode
int numScales();
unsigned scaleMask (int index) noexcept;                   // bit n = semitone n over the root
const char* scaleName (int index);                        // UTF-8
int numProfiles();
const char* profileName (int index);                      // UTF-8

// Lock-free hand-over (one writer thread, one reader thread): the reader never sees a half-written pattern.
class PatternExchange
{
public:
    GenPattern& writeSlot() noexcept { return slots[writeIdx]; }
    void publish() noexcept { writeIdx = mid.exchange (writeIdx | 4) & 3; }
    bool hasNew() const noexcept { return (mid.load() & 4) != 0; }
    const GenPattern* acquire() noexcept { if (hasNew()) readIdx = mid.exchange (readIdx) & 3; return &slots[readIdx]; }
    const GenPattern* current() const noexcept { return &slots[readIdx]; }
private:
    GenPattern slots[3];
    std::atomic<int> mid { 1 };
    int writeIdx = 0, readIdx = 2;
};

// The eight places for melodies (order "Hybrid 4"): all of them are made beforehand, so that the audio thread can change between them at the start of a bar. A place without a melody is not valid.
struct MelodyPlaces { static constexpr int kPlaces = 8; GenPattern p[kPlaces]; };
class PlaceExchange      // the same hand-over as PatternExchange
{
public:
    MelodyPlaces& writeSlot() noexcept { return slots[writeIdx]; }
    void publish() noexcept { writeIdx = mid.exchange (writeIdx | 4) & 3; }
    bool hasNew() const noexcept { return (mid.load() & 4) != 0; }
    const MelodyPlaces* acquire() noexcept { if (hasNew()) readIdx = mid.exchange (readIdx) & 3; return &slots[readIdx]; }
private:
    MelodyPlaces slots[3]; std::atomic<int> mid { 1 }; int writeIdx = 0, readIdx = 2;
};
struct PlaceWish { PlaceExchange* places = nullptr; int want = 0; double barStart = 0.0, barLen = 4.0; };      // want: 0 = the melody of the knobs, 1 to 8 = a place

struct SeqEvent { int sample; unsigned char data[3]; };

class Sequencer
{
public:
    static constexpr int kMaxActive = 24, kMaxPending = 96;

    void reset() noexcept { nActive = 0; clock.reset(); cur = nullptr; fromPlace = nullptr; place = 0; }
    // Returns the number of events written to out (sorted by sample). `playing`/`bpm`/`ppq` come from the host.
    // autoBuild: the build-up value is not `buildup` but a ramp over the position (0 -> 1 over 4 loops, then 2 loops at 1), see autoBuildAt.
    int process (PatternExchange& ex, bool enabled, bool playing, bool havePpq, double ppqStart, double bpm, double sampleRate,
                 int numSamples, float buildup, SeqEvent* out, int maxOut, bool autoBuild = false, const PlaceWish& wish = {}) noexcept;
    static float autoBuildAt (double ppq, int len) noexcept;
    // the pattern that is played, or the newest one while the sequencer is off (audio thread). While it is off the chosen place counts at once, there is no bar to wait for
    const GenPattern* pattern (PatternExchange& ex, const PlaceWish& wish) noexcept { if (! clock.running() || cur == nullptr || ! cur->valid) cur = ex.acquire(); if (! clock.running() && other (wish)) choose (wish); return fromPlace != nullptr ? fromPlace : cur; }
    int playingPlace() const noexcept { return fromPlace != nullptr ? place : 0; }
    int currentLen() const noexcept { return fromPlace != nullptr ? fromPlace->len : cur != nullptr && cur->valid ? cur->len : 64; }

private:
    struct Active { int note; long long offS; double offQ; };   // offQ: the end in quarters, offS: the same as a sample of the running block
    struct Pending { long long smp; int order; unsigned char d[3]; };
    void scan (const GenPattern& pat, double fromQ, long long s0, long long s1, double spq, float buildup, bool autoBuild, Pending* pend, int& np) noexcept;
    void addPending (Pending* pend, int& np, long long smp, int order, int status, int d1, int d2) noexcept;
    void allOff (long long smp, Pending* pend, int& np) noexcept;

    bool other (const PlaceWish& w) const noexcept { return w.places != nullptr && (w.want != place || (w.want > 0 && w.places->hasNew())); }      // not what plays now
    void choose (const PlaceWish& w) noexcept { const auto* all = w.places != nullptr ? w.places->acquire() : nullptr; place = w.want; fromPlace = all != nullptr && w.want > 0 && w.want <= MelodyPlaces::kPlaces && all->p[w.want - 1].valid ? &all->p[w.want - 1] : nullptr; }
    const GenPattern *cur = nullptr, *fromPlace = nullptr; int place = 0;      // fromPlace: the melody of a place, nullptr = that of the knobs
    Active active[kMaxActive] {};
    int nActive = 0;
    StepClock clock;
};
}
