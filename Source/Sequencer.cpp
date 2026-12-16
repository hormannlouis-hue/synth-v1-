#include "Sequencer.h"
#include "MelodyCore.h"
#include <algorithm>
#include <cmath>

namespace wts
{
int numProfiles() { return (int) mel::profiles().size(); }
const char* profileName (int i) { return mel::profiles()[(size_t) std::clamp (i, 0, numProfiles() - 1)].name.c_str(); }

GenPattern makePattern (int profileIndex, int rs, int ts)
{
    const auto& P = mel::profiles()[(size_t) std::clamp (profileIndex, 0, numProfiles() - 1)];
    const auto setup = mel::pickSetup (P.id, (int64_t) rs);
    const auto p = mel::derive (P.id, (int64_t) rs, (int64_t) ts, setup.scale);
    const int base = mel::baseOf (setup.root);
    const auto pat = mel::build (p, base);

    GenPattern g;
    g.len = std::min ((int) pat.size(), GenPattern::kMaxLen);
    g.bars = std::min (p.bars, GenPattern::kMaxBars);
    g.swingPct = mel::effSwing ((double) setup.swing, (double) setup.bpm); g.bpmHint = (double) setup.bpm;
    g.bassType = p.bass == "offbeat" ? 2 : (p.bass == "long" ? 1 : 0);
    for (int b = 0; b < g.bars; ++b) g.bass[b] = mel::bassPitch (p, base, b);
    std::vector<int> st;
    for (int s = 0; s < g.len; ++s)
    {
        auto& d = g.steps[s]; const auto& e = pat[(size_t) s];
        d.on = e.on; d.acc = e.acc; d.slide = e.slide; d.pitch = e.pitch; d.gap = e.gap; d.on = e.on;
        d.lenSteps = mel::noteSteps (e, p.gate, P.hold);
        if (mel::stabPitches (p, base, s, st)) { d.stabN = (int) std::min<size_t> (4, st.size()); for (int i = 0; i < d.stabN; ++i) d.stab[i] = st[(size_t) i]; }
    }
    g.valid = true;
    return g;
}

void Sequencer::addPending (Pending* pend, int& np, long long smp, int order, int status, int d1, int d2) noexcept
{
    if (np >= kMaxPending) return;
    pend[np++] = { smp, order, { (unsigned char) status, (unsigned char) d1, (unsigned char) d2 } };
}

void Sequencer::allOff (long long smp, Pending* pend, int& np) noexcept
{
    for (int i = 0; i < nActive; ++i) addPending (pend, np, smp, 0, 0x80, active[i].note, 0);
    nActive = 0;
}

static long long toSample (double q, double spq) noexcept { return (long long) std::ceil (q * spq - 1.0e-6); }

// Collect events of `pat` whose absolute sample lies in [s0, s1). Everything is decided in the integer sample domain, so
// the result cannot depend on how the host splits the stream into blocks.
void Sequencer::scan (const GenPattern& pat, long long s0, long long s1, double spq, float buildup, Pending* pend, int& np) noexcept
{
    const double loopQ = pat.len * 0.25, sw = std::max (50.0, std::min (pat.swingPct, 75.0)) / 100.0;
    const bool bassOn = buildup >= 0.38f, melOn = buildup >= 0.55f, stabOn = buildup >= 0.75f;
    const double qa = (double) (s0 - 2) / spq, qb = (double) (s1 + 2) / spq;
    const long k0 = (long) std::floor (qa / loopQ), k1 = (long) std::floor (qb / loopQ);
    auto addNote = [&] (long long S, double lenQ, int note, int vel)
    {
        addPending (pend, np, S, 2, 0x90, note, vel);
        if (nActive < kMaxActive) active[nActive++] = { note, toSample ((double) S / spq + lenQ, spq) };
    };
    for (long k = k0; k <= k1; ++k)
    {
        const double lq = (double) k * loopQ;
        for (int s = 0; s < pat.len; ++s)
        {
            const auto& e = pat.steps[s];
            const double pos = (s & 1) ? ((double) (s - 1) * 0.25 + 0.5 * sw) : (double) s * 0.25;
            const long long S = toSample (lq + pos, spq);
            if (S < s0 || S >= s1) continue;
            if (melOn && e.on)
            {
                addPending (pend, np, S, 1, 0xB0, 74, e.acc ? 127 : 0);                         // accent (brightness) before the note
                // slide: hold until just after the next step starts, so the next note-on overlaps this one
                addNote (S, e.slide ? ((double) e.gap * 0.25 + 0.03) : e.lenSteps * 0.25, e.pitch, e.acc ? 120 : 88);
            }
            if (bassOn && pat.hasBass)
            {
                const int sb = s % 16; double lenSteps = 0.0;
                if (pat.bassType == 2)      { if (sb == 2 || sb == 6 || sb == 10 || sb == 14) lenSteps = 1.5; }   // offbeat eighths
                else if (pat.bassType == 1) { if (sb == 0 || sb == 8) lenSteps = 7.5; }                           // two long notes per bar
                else if (sb == 0)           lenSteps = 15.5;                                                       // drone: one note per bar
                if (lenSteps > 0.0) addNote (S, lenSteps * 0.25, pat.bass[(s / 16) % std::max (1, pat.bars)], 100);
            }
            if (stabOn && e.stabN > 0)
                for (int i = 0; i < e.stabN; ++i) addNote (S, 0.9 * 0.25, e.stab[i], 80);
        }
    }
}

int Sequencer::process (PatternExchange& ex, bool enabled, bool playing, bool havePpq, double ppqStart, double bpm, double sr,
                        int n, float buildup, SeqEvent* out, int maxOut) noexcept
{
    Pending pend[kMaxPending]; int np = 0;
    const double spq = sr * 60.0 / std::max (1.0, bpm);
    const bool run = enabled && playing && havePpq && bpm > 1.0 && n > 0;
    const long long s0 = (long long) std::llround (ppqStart * spq), s1 = s0 + n;

    if (! run)
    {
        if (nActive > 0) allOff (s0, pend, np);
        haveEnd = false;
    }
    else
    {
        if (cur == nullptr || ! cur->valid) cur = ex.acquire();
        if (haveEnd && s0 != lastEnd) allOff (s0, pend, np);          // transport jumped: release what is sounding
        long long a = s0;
        if (cur != nullptr && cur->valid)
        {
            // a freshly published pattern starts at the next loop boundary, never in the middle of a loop
            if (ex.hasNew())
            {
                const double loopQ = cur->len * 0.25;
                const long long b = toSample ((std::floor ((double) s0 / spq / loopQ - 1.0e-9) + 1.0) * loopQ, spq);
                if (b < s1) { if (b > a) { scan (*cur, a, b, spq, buildup, pend, np); a = b; } cur = ex.acquire(); }
            }
            scan (*cur, a, s1, spq, buildup, pend, np);
        }
        for (int i = 0; i < nActive;)
        {
            if (active[i].offS < s1) { addPending (pend, np, std::max (active[i].offS, s0), 0, 0x80, active[i].note, 0); active[i] = active[--nActive]; }
            else ++i;
        }
        lastEnd = s1; haveEnd = true;
    }

    // order: time, then off < cc < on (stable insertion sort; arrays are tiny)
    for (int i = 1; i < np; ++i)
    {
        const Pending x = pend[i]; int j = i - 1;
        while (j >= 0 && (pend[j].smp > x.smp || (pend[j].smp == x.smp && (pend[j].order > x.order || (pend[j].order == x.order && pend[j].d[1] > x.d[1]))))) { pend[j + 1] = pend[j]; --j; }
        pend[j + 1] = x;
    }
    int no = 0;
    for (int i = 0; i < np && no < maxOut; ++i)
        out[no++] = { (int) std::max<long long> (0, std::min<long long> (pend[i].smp - s0, std::max (0, n - 1))), { pend[i].d[0], pend[i].d[1], pend[i].d[2] } };
    return no;
}
}
