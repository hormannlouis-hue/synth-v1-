#pragma once
// The place of a step generator (arpeggiator, melody sequencer) in the song. The host names a position in quarters and a tempo per block; the
// generator works with integer samples of the running block, but remembers where it is in QUARTERS. A tempo change therefore moves neither the
// place nor the end of a note, and it is not mistaken for a jump. No JUCE types, no allocation.
//  - jump: the block does not begin where the last one ended, by more than 0.02 quarters or one and a half of the last block (a tempo change
//    inside a block, a wobble of the host's numbers). Loops count as jumps.
//  - covered: up to where steps have been decided. A step fires once, when its place lies behind `covered` and its sample in front of the end of
//    the block. At a fixed tempo this is the same as "the sample lies in [s0, s1)".
#include <algorithm>
#include <cmath>

namespace wts
{
struct StepClock
{
    long long s0 = 0, s1 = 0;      // the running block, as samples from the start of the song at the current tempo
    double covered = 0.0;

    void reset() noexcept { have = false; }
    bool running() const noexcept { return have; }
    static double before (long long s, double spq) noexcept { return ((double) (s - 1) + 1.0e-6) / spq; }      // every place behind this falls on sample s or later
    // host: the position comes from the host, else the own clock goes on. fresh: start over, forget what was covered. Returns true after a jump of the host.
    bool begin (bool host, double ppq, double spq, int n, bool fresh) noexcept
    {
        s0 = (long long) std::llround ((host ? ppq : have ? next : 0.0) * spq); s1 = s0 + std::max (0, n);
        const double tol = wasHost ? std::max (0.02, 1.5 * span) : 2.0 / spq;
        const bool jumped = host && have && std::abs (ppq - next) > tol;
        if (fresh || jumped || ! have) covered = before (s0, spq);
        else covered = std::max (covered, (double) s0 / spq - std::max (0.02, 1.5 * span));      // never a heap of old steps
        wasHost = host;
        return jumped;
    }
    void end (double spq) noexcept
    {
        if (s1 <= s0) return;      // a block without samples: the next one is still compared with the last real one, and what that one left behind (tempo rising inside it) is still made up for
        covered = std::max (covered, before (s1, spq));
        next = (double) s1 / spq; span = (double) (s1 - s0) / spq; have = true;
    }
private:
    double next = 0.0, span = 0.0; bool have = false, wasHost = false;
};
}
