#pragma once
// Melody echo: which notes answer a played note, when and how. No sound in here: the engine plays the answers with extra voices of the same sound (SynthEngine.h).
// Own code. Heard values: Tools/effekt_prototyp/melodie_echo.py, docs/Effekte-Plan.md section 5. Fixed size, no allocation; everything counts in samples since the engine's reset.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wts
{
// The keys that are down, written by the engine: one entry per change inside the block (the six played last)
inline constexpr int kChordNotes = 6;
struct ChordEvent { int at = 0, n = 0; int8_t note[kChordNotes] {}; };

struct MelodyEchoParams
{
    bool on = false;
    int mode = 0, oct = 0;                   // 0 scale, 1 chord, 2 pattern; octaves: 0 as they are, 1 echoes 2 and 4 one up, 2 echo 2 one up and echo 4 one down
    int voices = 8, root = 0;
    double step = 12000.0;                   // samples from echo to echo
    float fb = 0.45f, spread = 0.65f, bassHz = 150.0f;
    unsigned scale = 0x5ADu;                 // bit n = semitone n over the root (natural minor)
    int seqLen = 0; int8_t seq[128] {};      // pattern of the melody page: the note of every sixteenth, -1 = none
};

struct EchoNote { int note = 60; float vel = 0.5f, level = 0.5f, pan = 0.0f, lpHz = 5000.0f; int source = 0, number = 0; unsigned id = 0; };

class MelodyEcho
{
public:
    static constexpr int kEchoes = 4, kPasses = 4, kSources = 64;
    static constexpr int kSteps[kEchoes] { 2, 4, 7, -3 }, kVel[kEchoes] { 80, 66, 54, 44 };
    static constexpr float kPan[kEchoes] { -0.55f, 0.55f, -0.3f, 0.3f }, kLp[kEchoes] { 7000, 5000, 3600, 2600 }, kLevel[kEchoes] { 0.8f, 0.64f, 0.5f, 0.38f };

    void clear() noexcept { for (auto& s : src) s = {}; nRecent = 0; }
    // `steps`: position in the pattern in sixteenths
    void noteOn (int note, float vel, int64_t now, double steps) noexcept
    {
        close (note, now);                                                    // the same key again without a note-off in between
        Source* s = nullptr; for (auto& x : src) if (! x.used) { s = &x; break; }
        if (s == nullptr) for (auto& x : src) if (s == nullptr || (int) (x.id - s->id) < 0) s = &x;      // full: the oldest one makes room
        *s = {}; s->used = s->open = true; s->note = note; s->vel = vel; s->on = now; s->id = ++ids; s->place = (int64_t) std::floor (steps + 0.05);
        for (int k = std::min (nRecent, kRecent - 1); k > 0; --k) recent[k] = recent[k - 1];
        recent[0] = note; nRecent = std::min (kRecent, nRecent + 1);
    }
    void noteOff (int note, int64_t now, bool pedal) noexcept
    {
        if (! pedal) { close (note, now); return; }
        for (auto& s : src) if (s.used && s.open && s.note == note) s.pedal = true;
    }
    void pedalUp (int64_t now) noexcept { for (auto& s : src) if (s.used && s.open && s.pedal) { s.open = false; s.off = now; } }

    // On every tick: calls start (EchoNote) for every echo that is due
    template <typename Start> void tick (int64_t now, double sr, const MelodyEchoParams& p, Start&& start) noexcept
    {
        const int64_t T = stepOf (p); int passes = 1; { float g = p.fb; while (passes < kPasses && g >= 0.03f) { ++passes; g *= p.fb; } }
        const int total = kEchoes * passes;
        for (int k = 0; k < kSources; ++k)
        {
            Source& s = src[k]; if (! s.used) continue;
            while (s.next < total && now >= s.on + (s.next + 1) * T)
            {
                const int e = s.next++; if ((double) (now - (s.on + (e + 1) * T)) > 0.03 * sr) continue;      // the time was turned shorter: what lies in the past stays silent
                const int i = e % kEchoes, w = e / kEchoes; EchoNote n; n.source = k; n.number = e; n.id = s.id; n.note = noteFor (s, i, p);
                n.vel = std::max (0.08f, s.vel * (float) (kVel[i] - 10 * w) / 100.0f); n.level = kLevel[i] * std::pow (p.fb, (float) w);
                n.pan = std::min (1.0f, std::max (-1.0f, kPan[i] * p.spread / 0.65f)); n.lpHz = kLp[i]; start (n);
            }
            if (s.next >= total && ! s.open && now >= s.off + total * T) s.used = false;
        }
    }
    // has the key been let go that long ago that this echo ends too?
    bool ended (const EchoNote& n, int64_t now, const MelodyEchoParams& p) const noexcept
    {
        const Source& s = src[n.source]; if (! s.used || s.id != n.id) return true;
        return ! s.open && now >= s.off + (n.number + 1) * stepOf (p);
    }

    // k steps up or down the scale. A note outside the scale counts from the scale note below it and keeps its distance.
    static int walk (int note, int k, int root, unsigned scale) noexcept
    {
        int iv[12], n = 0; for (int i = 0; i < 12; ++i) if ((scale >> i & 1u) != 0) iv[n++] = i;
        if (n == 0) return note;
        int oct = floorDiv (note - root, 12); const int rest = note - root - 12 * oct; int i = -1; for (int j = 0; j < n; ++j) if (iv[j] <= rest) i = j;
        int from = rest; if (i < 0) { i = n - 1; --oct; from += 12; }          // a scale without its own root
        const int off = from - iv[i], to = i + k, o = floorDiv (to, n); return root + 12 * (oct + o) + iv[to - n * o] + off;
    }

private:
    static constexpr int kRecent = 4;
    struct Source { bool used = false, open = false, pedal = false; int note = 0, next = 0; float vel = 0; int64_t on = 0, off = 0, place = 0; unsigned id = 0; };
    static int floorDiv (int a, int b) noexcept { return a >= 0 ? a / b : -((b - 1 - a) / b); }
    static int64_t stepOf (const MelodyEchoParams& p) noexcept { return (int64_t) std::llround (std::max (64.0, p.step)); }
    void close (int note, int64_t now) noexcept { for (auto& s : src) if (s.used && s.open && s.note == note) { s.open = false; s.off = now; } }

    int noteFor (const Source& s, int i, const MelodyEchoParams& p) const noexcept
    {
        int t = s.note;
        if (p.mode == 1)
        {
            unsigned chord = 1u << (s.note % 12); int n = 1;
            for (auto& x : src) if (x.used && x.id != s.id && (x.open || x.off > s.on) && (s.open || x.on < s.off)) chord |= 1u << (x.note % 12);
            auto count = [] (unsigned m) { int c = 0; for (; m != 0; m &= m - 1) ++c; return c; };
            if (count (chord) < 2) for (int k = 0; k < nRecent; ++k) chord |= 1u << (recent[k] % 12);       // a line: the notes played last make the chord
            n = count (chord); static constexpr int step[kEchoes] { 1, 2, 3, -1 }, alone[kEchoes] { 0, 12, 0, -12 };
            t = n < 2 ? s.note + alone[i] : walk (s.note, step[i], 0, chord);
        }
        else if (p.mode == 2 && p.seqLen > 0)
        {
            const int len = std::min (128, p.seqLen); int at = (int) (((s.place % len) + len) % len), found = -1;
            for (int k = 0; k <= i; ++k) { int g = 0; do { at = (at + 1) % len; ++g; } while (p.seq[at] < 0 && g < len); if (p.seq[at] >= 0) found = p.seq[at]; }
            if (found >= 0) { t = found; while (t > s.note + 12) t -= 12; while (t < s.note - 12) t += 12; }      // near the played note, wherever the pattern lies
        }
        else t = walk (s.note, kSteps[i], p.root, p.scale);
        if (p.oct == 1 && (i & 1) != 0) t += 12; if (p.oct == 2 && i == 1) t += 12; if (p.oct == 2 && i == 3) t -= 12;
        while (t > 120) t -= 12; while (t < 12) t += 12; return t;
    }
    Source src[kSources]; int recent[kRecent] {}, nRecent = 0; unsigned ids = 0;
};
}
