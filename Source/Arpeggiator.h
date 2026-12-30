#pragma once
// Arpeggiator (roadmap step 3): own implementation, no JUCE types, no allocation. Held notes (insertion order) -> a step clock that keeps its
// place in quarter notes (StepClock.h: a tempo change is not a jump) and decides every step as an integer sample of the running block, so the
// result cannot depend on how the host splits the stream into blocks -> note-on / note-off events with block-relative positions.
// Modes: Up, Down, Up-Down, Random (deterministic xorshift), As Played. Octaves 1..4, gate 5..105 % (above 100 % the note overlaps the next step),
// swing 50..75 % (same formula as the melody sequencer: odd steps start at `swing` of the step pair), latch, original velocity of each key.
#include "ArpPattern.h"
#include "StepClock.h"
#include <algorithm>
#include <cmath>

namespace wts
{
inline constexpr float kArpBeats[] = { 0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 2.0f };   // 1/32, 1/16T, 1/16, 1/8T, 1/8, 3/16, 1/4, 1/2
inline constexpr int kNumArpRates = (int) (sizeof (kArpBeats) / sizeof (kArpBeats[0]));

struct ArpParams { bool on = false, latch = false; int mode = 0, rate = 2, octaves = 1; float gate = 0.6f; float swingPct = 50.0f; const ArpPattern* pattern = nullptr; int length = 0, shift = 12; float chance = 1.0f; bool waits = false; };      // pattern: nullptr = the five plain modes; length 0 = its own; shift: semitones between the passes of `octaves`; waits: a step left out by chance is played next time instead of being silent
struct ArpEvent { int sample; unsigned char d[3]; };

class Arpeggiator
{
public:
    static constexpr int kMax = 16, kMaxActive = 32, kMaxSteps = 256, kMaxDue = 128;

    void reset() noexcept { nHeld = nPhys = nActive = 0; latchArmed = false; idx = 0; clock.reset(); wasOn = false; wasLatch = false; rng = 0x9E3779B9u; forgetPattern(); shownStep = -1; }
    bool isOn() const noexcept { return wasOn; }
    int step() const noexcept { return shownStep; }      // of the pattern, for the display; -1 = none

    // in: input note-on/off and CC120/123 events of this block (sorted by sample). Returns events written to out (block-relative samples).
    // Call it when `p.on` or after it was on (the call that sees `on == false` releases everything and returns).
    int process (const ArpParams& p, bool useHost, double ppq, double bpm, double sr, int n, const ArpEvent* in, int nIn, ArpEvent* out, int maxOut) noexcept
    {
        no = 0; outp = out; maxO = maxOut;
        const double spq = sr * 60.0 / std::max (1.0, bpm);
        const bool jumped = clock.begin (useHost, ppq, spq, n, ! wasOn);
        const long long s0 = clock.s0, s1 = clock.s1;
        base = s0; len = n;
        quartersPerSecond = bpm / 60.0; for (int i = 0; i < nActive; ++i) if (active[i].offS < kTied) active[i].offS = toSample (active[i].offQ, spq);      // a note ends at its place in the song, at whatever tempo it gets there
        if (! p.on)
        {
            if (wasOn) { releaseAll (s0); nHeld = nPhys = 0; latchArmed = false; wasOn = false; }
            clock.end (spq); return no;
        }
        if (! wasOn) { put (s0, 0xB0, 123, 0); nHeld = nPhys = nActive = 0; latchArmed = false; idx = 0; forgetPattern(); wasOn = true; wasLatch = p.latch; }
        if (wasLatch && ! p.latch) { releaseAll (s0); nHeld = nPhys; for (int i = 0; i < nPhys; ++i) held[i] = phys[i]; latchArmed = false; }
        wasLatch = p.latch;
        if (jumped) { releaseAll (s0); idx = 0; walked = -1; }   // transport jumped
        // the steps behind what was covered so far and in front of the end of this block
        const float stepQ = kArpBeats[std::max (0, std::min (p.rate, kNumArpRates - 1))];
        const double sw = std::max (50.0f, std::min (p.swingPct, 75.0f)) / 100.0;
        long long stepS[kMaxSteps], stepK[kMaxSteps]; double stepOff[kMaxSteps], stepQ0[kMaxSteps], stepLen[kMaxSteps]; int ns = 0;
        if (n > 0)
        {
            const long k0 = (long) std::floor (clock.covered / stepQ) - 1, k1 = (long) std::floor ((double) (s1 + 2) / spq / stepQ) + 1;
            for (long k = k0; k <= k1 && ns < kMaxSteps; ++k)
            {
                const double pos = (k & 1) ? (double) (k - 1) * stepQ + 2.0 * stepQ * sw : (double) k * stepQ;
                const long long S = toSample (pos, spq);
                if (pos <= clock.covered || S >= s1) continue;
                stepK[ns] = k; stepQ0[ns] = pos; stepLen[ns] = (k & 1) ? 2.0 * stepQ * (1.0 - sw) : 2.0 * stepQ * sw;
                stepS[ns] = std::max (S, s0); stepOff[ns] = pos + (double) stepQ * std::max (0.05f, std::min (p.gate, 1.05f)); ++ns;      // S < s0: the tempo rose inside the last block, the step comes at once
            }
        }
        int ii = 0, jj = 0;
        for (;;)
        {
            const int d = nextDue(); const long long td = d >= 0 ? std::max (s0, toSample (due[d].q, spq)) : (long long) 1 << 60; if (ii >= nIn && jj >= ns && td >= s1) break;
            const long long ti = ii < nIn ? s0 + in[ii].sample : (long long) 1 << 60, tj = jj < ns ? stepS[jj] : (long long) 1 << 60;
            if (td < s1 && td < ti && td <= tj) { flushOffs (td, true); const Due x = due[d]; due[d] = due[--nDue]; if (holds (x.key)) strike (td, x.note, x.vel, x.q + x.len, x.tie, spq); continue; }
            if (ti <= tj)
            {
                flushOffs (ti, true); handleInput (p, in[ii], ti); ++ii;
            }
            else
            {
                flushOffs (tj, true); if (p.pattern != nullptr) patternStep (p, useHost, tj, stepK[jj], stepQ0[jj], stepLen[jj], spq); else { endTies (tj); shownStep = -1; doStep (p, tj, stepOff[jj], std::max (tj + 1, toSample (stepOff[jj], spq))); } ++jj;
            }
        }
        flushOffs (s1, false);
        clock.end (spq);
        return no;
    }

private:
    struct Note { int note, vel; };
    static long long toSample (double q, double spq) noexcept { return (long long) std::ceil (q * spq - 1.0e-6); }
    void put (long long smp, int st, int d1, int d2) noexcept
    {
        if (no >= maxO) return;
        const long long r = std::max<long long> (0, std::min<long long> (smp - base, std::max (0, len - 1)));
        outp[no++] = { (int) r, { (unsigned char) st, (unsigned char) d1, (unsigned char) d2 } };
    }
    void flushOffs (long long t, bool inclusive) noexcept
    {
        for (;;)
        {
            int best = -1;
            for (int i = 0; i < nActive; ++i) if ((inclusive ? active[i].offS <= t : active[i].offS < t) && (best < 0 || active[i].offS < active[best].offS)) best = i;
            if (best < 0) return;
            put (active[best].offS, 0x80, active[best].note, 0); active[best] = active[--nActive];
        }
    }
    void releaseAll (long long t) noexcept { for (int i = 0; i < nActive; ++i) put (t, 0x80, active[i].note, 0); nActive = 0; nDue = 0; }
    static void removeNote (Note* a, int& n, int note) noexcept { for (int i = 0; i < n; ++i) if (a[i].note == note) { for (int j = i; j + 1 < n; ++j) a[j] = a[j + 1]; --n; return; } }
    static void addNote (Note* a, int& n, int note, int vel) noexcept
    {
        for (int i = 0; i < n; ++i) if (a[i].note == note) { a[i].vel = vel; return; }
        if (n < kMax) a[n++] = { note, vel };
    }
    void handleInput (const ArpParams& p, const ArpEvent& e, long long t) noexcept
    {
        const int st = e.d[0] & 0xF0;
        if (st == 0xB0) { releaseAll (t); nHeld = nPhys = 0; latchArmed = false; return; }       // CC120 / CC123
        if (st == 0x90 && e.d[2] > 0)
        {
            if (p.latch && nPhys == 0 && latchArmed) { nHeld = 0; latchArmed = false; }
            if (nHeld == 0) { idx = 0; begins = true; }
            addNote (phys, nPhys, e.d[1], e.d[2]); addNote (held, nHeld, e.d[1], e.d[2]);
        }
        else
        {
            removeNote (phys, nPhys, e.d[1]);
            if (! p.latch) removeNote (held, nHeld, e.d[1]);
            else if (nPhys == 0) latchArmed = true;
        }
    }
    void doStep (const ArpParams& p, long long S, double offQ, long long offS) noexcept
    {
        const int N = nHeld; if (N <= 0) return;
        const int O = std::max (1, std::min (p.octaves, 4)), M = N * O;
        Note list[kMax]; for (int i = 0; i < N; ++i) list[i] = held[i];
        if (p.mode != 4 && p.mode != 3) for (int i = 1; i < N; ++i) { const Note x = list[i]; int j = i - 1; while (j >= 0 && list[j].note > x.note) { list[j + 1] = list[j]; --j; } list[j + 1] = x; }
        long j = 0;
        switch (p.mode)
        {
            case 1:  j = M - 1 - (int) (idx % M); break;
            case 2:  if (M > 1) { const int per = 2 * M - 2; const int q = (int) (idx % per); j = q < M ? q : per - q; } break;
            case 3:  rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; j = (long) (rng % (unsigned) M); break;
            default: j = (int) (idx % M); break;
        }
        ++idx;
        int note = list[j % N].note + p.shift * (int) (j / N); while (note > 127) note -= 12;
        for (int i = 0; i < nActive; ++i) if (active[i].note == note) { put (S, 0x80, note, 0); active[i] = active[--nActive]; break; }   // same key again: release it first
        if (nActive >= kMaxActive) { put (S, 0x80, active[0].note, 0); active[0] = active[--nActive]; }
        put (S, 0x90, note, list[j % N].vel);
        active[nActive++] = { note, offS, offQ };
    }

    // ---- patterns. A step puts everything it plays into `due`, places in the song, and what is due sounds at its sample: rolls and struck chords cross the ends of blocks and tempo changes like everything else.
    struct Due { double q, len; int note, vel, key; bool tie; };
    void forgetPattern() noexcept { nDue = 0; walked = -1; begins = true; }
    int nextDue() const noexcept { int best = -1; for (int i = 0; i < nDue; ++i) if (best < 0 || due[i].q < due[best].q) best = i; return best; }
    bool holds (int key) const noexcept { for (int i = 0; i < nHeld; ++i) if (held[i].note == key) return true; return false; }
    void endTies (long long S) noexcept { for (int i = nActive; i-- > 0;) if (active[i].offS >= kTied) { put (S, 0x80, active[i].note, 0); active[i] = active[--nActive]; } }
    void strike (long long S, int note, int vel, double offQ, bool tie, double spq) noexcept
    {
        if (no + 2 * nActive + 8 >= maxO) return;      // there is always room left for the ends of all notes
        for (int i = 0; i < nActive; ++i) if (active[i].note == note) { put (S, 0x80, note, 0); active[i] = active[--nActive]; break; }
        if (nActive >= kMaxActive) { put (S, 0x80, active[0].note, 0); active[0] = active[--nActive]; }
        put (S, 0x90, note, vel); active[nActive++] = { note, tie ? kTied : std::max (S + 1, toSample (offQ, spq)), tie ? kNever : offQ };
    }
    // Which step of the pattern the step k of the song plays, -1 = none. "Waits": the steps that chance has left out so far are counted from the beginning of the song, so every place in it has its own answer
    int stepAt (const ArpParams& p, long long k, int n) noexcept
    {
        auto chance = [&] (int i) { return p.chance * (float) ArpStep::from (p.pattern->s[(size_t) i]).prob * 0.01f; }; const auto wrapped = [n] (long long x) { return (int) (((x % n) + n) % n); };
        if (! p.waits || k < 0) { const int i = wrapped (k); pass = k >= 0 ? k / n : 0; return arpPlays (k, chance (i)) ? i : -1; }
        if (walked < 0 || walked > k || k - walked > 16384) { walked = std::max (0LL, k - 16384); counted = walked; }
        for (;; ++walked) { const int i = wrapped (counted); const bool plays = (p.pattern->s[(size_t) i] & 1u) == 0 || arpPlays (walked, chance (i)); if (walked == k) { pass = counted / n; if (plays) ++counted; ++walked; return plays ? i : -1; } if (plays) ++counted; }
    }
    void patternStep (const ArpParams& p, bool host, long long S, long long k, double pos, double len, double spq) noexcept
    {
        const int n = std::max (1, std::min (ArpPattern::kMost, p.length > 0 ? p.length : p.pattern->n)); if (host) { origin = 0; begins = nHeld == 0; } else if (nHeld > 0 && begins) { origin = k; begins = false; walked = -1; }      // without a playing host the pattern starts with the first key
        const int at = nHeld > 0 || host ? stepAt (p, k - origin, n) : -1; shownStep = at; if (nHeld == 0 || ! p.pattern->sounds (n)) { endTies (S); return; } if (at < 0) return;
        const ArpStep s = ArpStep::from (p.pattern->s[(size_t) at]); if (! s.on) return;
        const int N = nHeld; Note list[kMax]; for (int i = 0; i < N; ++i) { const Note x = held[i]; int j = i - 1; while (j >= 0 && list[j].note > x.note) { list[j + 1] = list[j]; --j; } list[j + 1] = x; }
        const int up = 12 * s.oct + p.shift * (int) (pass % std::max (1, std::min (p.octaves, 4))), count = s.chord != 0 ? N : 1; int notes[kMax];
        for (int c = 0; c < count; ++c) { const int j = s.chord == 0 ? s.tone : c; int note = list[j % N].note + 12 * (j / N) + up; while (note > 127) note -= 12; while (note < 0) note += 12; notes[c] = note; }
        const bool tie = s.len == ArpStep::kTie; const double part = len / s.roll, sounds = part * (tie ? 1.0 : 0.05 * s.len);
        const double strum = count > 1 ? 0.001 * s.strum * quartersPerSecond / (double) (count - 1) : 0.0; bool kept[kMax] {}; int late[kMaxActive], numLate = 0;
        for (int i = 0; i < nActive; ++i) if (active[i].offS >= kTied)      // tied into this step: the same tone goes on, another one ends once the new one has begun
        {
            int c = 0; while (c < count && (kept[c] || notes[c] != active[i].note)) ++c;
            if (c < count && s.roll == 1) { kept[c] = true; if (! tie) { active[i].offQ = pos + sounds; active[i].offS = std::max (S + 1, toSample (active[i].offQ, spq)); } } else late[numLate++] = active[i].note;
        }
        for (int c = 0; c < count; ++c)
        {
            if (kept[c]) continue; const int j = s.chord == 0 ? s.tone % N : c; const double from = pos + strum * (s.chord == 2 ? count - 1 - c : c);
            for (int q = 0; q < s.roll; ++q)
            {
                const int vel = std::max (1, std::min (127, (int) std::lround (0.01 * (double) list[j].vel * (double) (q == 0 ? s.vel : std::max (30, s.vel - 14 * q))))); const bool last = q == s.roll - 1; const double begin = from + part * q, lasts = tie && ! last ? 0.9 * part : sounds;
                if (begin <= pos) strike (S, notes[c], vel, begin + lasts, tie && last, spq); else if (nDue < kMaxDue) due[nDue++] = { begin, lasts, notes[c], vel, list[j].note, tie && last };
            }
        }
        for (int l = 0; l < numLate; ++l) for (int i = 0; i < nActive; ++i) if (active[i].note == late[l] && active[i].offS >= kTied && ! mine (notes, count, late[l])) { put (S, 0x80, late[l], 0); active[i] = active[--nActive]; break; }
    }
    static bool mine (const int* notes, int count, int note) noexcept { for (int c = 0; c < count; ++c) if (notes[c] == note) return true; return false; }
    static constexpr long long kTied = (long long) 1 << 61; static constexpr double kNever = 1.0e15;
    Due due[kMaxDue] {}; int nDue = 0, shownStep = -1; long long walked = -1, counted = 0, origin = 0, pass = 0; bool begins = true; double quartersPerSecond = 2.0;

    struct Act { int note; long long offS; double offQ; };   // offQ: the end in quarters, offS: the same as a sample of the running block
    Note phys[kMax] {}, held[kMax] {}; int nPhys = 0, nHeld = 0;
    Act active[kMaxActive] {}; int nActive = 0;
    bool latchArmed = false, wasOn = false, wasLatch = false;
    StepClock clock; long long base = 0; long idx = 0; int len = 0, no = 0, maxO = 0; ArpEvent* outp = nullptr; unsigned rng = 0x9E3779B9u;
};
}
