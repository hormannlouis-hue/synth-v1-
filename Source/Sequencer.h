#pragma once
// Internal step sequencer for the melody generator: turns a GenPattern into MIDI-like events in host tempo.
// process() is real-time safe (fixed arrays, no allocation). Pattern generation (makePattern) allocates and
// runs on the message thread; the audio thread gets patterns through a lock-free triple buffer.
#include <atomic>
#include <cstdint>

namespace wts
{
struct GenPattern
{
    static constexpr int kMaxLen = 128, kMaxBars = 8;
    struct Step { bool on = false, acc = false, slide = false; int pitch = 0, gap = 1, stabN = 0; double lenSteps = 0.0; int stab[4] {}; };
    bool valid = false;
    int len = 0, bars = 0;
    double swingPct = 50.0, bpmHint = 120.0;
    int bass[kMaxBars] {};
    bool hasBass = true;
    int bassType = 0;          // 0 drone (1 note/bar), 1 long (2 notes/bar), 2 offbeat (4 eighth-note offbeats/bar); rhythms are my own reading of the profile names
    Step steps[kMaxLen];
};

// Message thread: profile index into mel::profiles() (0..6), seeds as in the browser tool.
GenPattern makePattern (int profileIndex, int rs, int ts);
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

struct SeqEvent { int sample; unsigned char data[3]; };

class Sequencer
{
public:
    static constexpr int kMaxActive = 24, kMaxPending = 96;

    void reset() noexcept { nActive = 0; haveEnd = false; cur = nullptr; }
    // Returns the number of events written to out (sorted by sample). `playing`/`bpm`/`ppq` come from the host.
    int process (PatternExchange& ex, bool enabled, bool playing, bool havePpq, double ppqStart, double bpm, double sampleRate,
                 int numSamples, float buildup, SeqEvent* out, int maxOut) noexcept;

private:
    struct Active { int note; long long offS; };
    struct Pending { long long smp; int order; unsigned char d[3]; };
    void scan (const GenPattern& pat, long long s0, long long s1, double spq, float buildup, Pending* pend, int& np) noexcept;
    void addPending (Pending* pend, int& np, long long smp, int order, int status, int d1, int d2) noexcept;
    void allOff (long long smp, Pending* pend, int& np) noexcept;

    const GenPattern* cur = nullptr;
    Active active[kMaxActive] {};
    int nActive = 0;
    long long lastEnd = 0;
    bool haveEnd = false;
};
}
