#pragma once
// Arpeggiator (roadmap step 3): own implementation, no JUCE types, no allocation. Held notes (insertion order) -> a step clock that keeps its
// place in quarter notes (StepClock.h: a tempo change is not a jump) and decides every step as an integer sample of the running block, so the
// result cannot depend on how the host splits the stream into blocks -> note-on / note-off events with block-relative positions.
// Modes: Up, Down, Up-Down, Random (deterministic xorshift), As Played. Octaves 1..4, gate 5..105 % (above 100 % the note overlaps the next step),
// swing 50..75 % (same formula as the melody sequencer: odd steps start at `swing` of the step pair), latch, original velocity of each key.
#include "StepClock.h"
#include <algorithm>
#include <cmath>

namespace wts
{
inline constexpr float kArpBeats[] = { 0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 2.0f };   // 1/32, 1/16T, 1/16, 1/8T, 1/8, 3/16, 1/4, 1/2
inline constexpr int kNumArpRates = (int) (sizeof (kArpBeats) / sizeof (kArpBeats[0]));

struct ArpParams { bool on = false, latch = false; int mode = 0, rate = 2, octaves = 1; float gate = 0.6f; float swingPct = 50.0f; };
struct ArpEvent { int sample; unsigned char d[3]; };

class Arpeggiator
{
public:
    static constexpr int kMax = 16, kMaxActive = 32, kMaxSteps = 256;

    void reset() noexcept { nHeld = nPhys = nActive = 0; latchArmed = false; idx = 0; clock.reset(); wasOn = false; wasLatch = false; rng = 0x9E3779B9u; }
    bool isOn() const noexcept { return wasOn; }

    // in: input note-on/off and CC120/123 events of this block (sorted by sample). Returns events written to out (block-relative samples).
    // Call it when `p.on` or after it was on (the call that sees `on == false` releases everything and returns).
    int process (const ArpParams& p, bool useHost, double ppq, double bpm, double sr, int n, const ArpEvent* in, int nIn, ArpEvent* out, int maxOut) noexcept
    {
        no = 0; outp = out; maxO = maxOut;
        const double spq = sr * 60.0 / std::max (1.0, bpm);
        const bool jumped = clock.begin (useHost, ppq, spq, n, ! wasOn);
        const long long s0 = clock.s0, s1 = clock.s1;
        base = s0; len = n;
        for (int i = 0; i < nActive; ++i) active[i].offS = toSample (active[i].offQ, spq);      // a note ends at its place in the song, at whatever tempo it gets there
        if (! p.on)
        {
            if (wasOn) { releaseAll (s0); nHeld = nPhys = 0; latchArmed = false; wasOn = false; }
            clock.end (spq); return no;
        }
        if (! wasOn) { put (s0, 0xB0, 123, 0); nHeld = nPhys = nActive = 0; latchArmed = false; idx = 0; wasOn = true; wasLatch = p.latch; }
        if (wasLatch && ! p.latch) { releaseAll (s0); nHeld = nPhys; for (int i = 0; i < nPhys; ++i) held[i] = phys[i]; latchArmed = false; }
        wasLatch = p.latch;
        if (jumped) { releaseAll (s0); idx = 0; }   // transport jumped
        // the steps behind what was covered so far and in front of the end of this block
        const float stepQ = kArpBeats[std::max (0, std::min (p.rate, kNumArpRates - 1))];
        const double sw = std::max (50.0f, std::min (p.swingPct, 75.0f)) / 100.0;
        long long stepS[kMaxSteps]; double stepOff[kMaxSteps]; int ns = 0;
        if (n > 0)
        {
            const long k0 = (long) std::floor (clock.covered / stepQ) - 1, k1 = (long) std::floor ((double) (s1 + 2) / spq / stepQ) + 1;
            for (long k = k0; k <= k1 && ns < kMaxSteps; ++k)
            {
                const double pos = (k & 1) ? (double) (k - 1) * stepQ + 2.0 * stepQ * sw : (double) k * stepQ;
                const long long S = toSample (pos, spq);
                if (pos <= clock.covered || S >= s1) continue;
                stepS[ns] = std::max (S, s0); stepOff[ns] = pos + (double) stepQ * std::max (0.05f, std::min (p.gate, 1.05f)); ++ns;      // S < s0: the tempo rose inside the last block, the step comes at once
            }
        }
        int ii = 0, jj = 0;
        while (ii < nIn || jj < ns)
        {
            const long long ti = ii < nIn ? s0 + in[ii].sample : (long long) 1 << 60, tj = jj < ns ? stepS[jj] : (long long) 1 << 60;
            if (ti <= tj)
            {
                flushOffs (ti, true); handleInput (p, in[ii], ti); ++ii;
            }
            else
            {
                flushOffs (tj, true); doStep (p, tj, stepOff[jj], std::max (tj + 1, toSample (stepOff[jj], spq))); ++jj;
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
    void releaseAll (long long t) noexcept { for (int i = 0; i < nActive; ++i) put (t, 0x80, active[i].note, 0); nActive = 0; }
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
            if (nHeld == 0) idx = 0;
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
        int note = list[j % N].note + 12 * (int) (j / N); while (note > 127) note -= 12;
        for (int i = 0; i < nActive; ++i) if (active[i].note == note) { put (S, 0x80, note, 0); active[i] = active[--nActive]; break; }   // same key again: release it first
        if (nActive >= kMaxActive) { put (S, 0x80, active[0].note, 0); active[0] = active[--nActive]; }
        put (S, 0x90, note, list[j % N].vel);
        active[nActive++] = { note, offS, offQ };
    }

    struct Act { int note; long long offS; double offQ; };   // offQ: the end in quarters, offS: the same as a sample of the running block
    Note phys[kMax] {}, held[kMax] {}; int nPhys = 0, nHeld = 0;
    Act active[kMaxActive] {}; int nActive = 0;
    bool latchArmed = false, wasOn = false, wasLatch = false;
    StepClock clock; long long base = 0; long idx = 0; int len = 0, no = 0, maxO = 0; ArpEvent* outp = nullptr; unsigned rng = 0x9E3779B9u;
};
}
