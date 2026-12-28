#include "Sequencer.h"
#include "MelodyCore.h"
#include <algorithm>
#include <cmath>

namespace wts
{
int numProfiles() { return (int) mel::profiles().size(); }
const char* profileName (int i) { return mel::profiles()[(size_t) std::clamp (i, 0, numProfiles() - 1)].name.c_str(); }

int numScales() { return (int) mel::scales().size(); }
const char* scaleName (int i) { return mel::scales()[(size_t) std::clamp (i, 0, numScales() - 1)].name.c_str(); }
unsigned scaleMask (int i) noexcept { unsigned m = 0; for (int s : mel::scales()[(size_t) std::clamp (i, 0, numScales() - 1)].iv) m |= 1u << (((s % 12) + 12) % 12); return m; }

static const char* const kSourceIds[] = { "", "pi", "e", "w2", "fib", "prim" };

GenPattern makePattern (const GenSettings& gs)
{
    const int pi = std::clamp (gs.profile, 0, numProfiles() - 1);
    const auto& P = mel::profiles()[(size_t) pi];
    const auto setup = mel::pickSetup (P.id, (int64_t) gs.rs * 7 + (int64_t) gs.ts);     // as the browser tool: seed = rs*7 + ts
    const int root = gs.root >= 0 ? gs.root % 12 : setup.root;
    int scaleIdx = -1;
    if (gs.scale >= 0 && gs.scale < numScales()) scaleIdx = gs.scale;
    else for (int i = 0; i < numScales(); ++i) if (mel::scales()[(size_t) i].name == setup.scale) { scaleIdx = i; break; }
    if (scaleIdx < 0) scaleIdx = 0;
    const auto p = mel::derive (P.id, (int64_t) gs.rs, (int64_t) gs.ts, mel::scales()[(size_t) scaleIdx].name);
    const int base = mel::baseOf (root);
    auto pat = mel::build (p, base);
    const int src = std::clamp (gs.source, 0, 5);
    if (src > 0)
    {
        const std::string id = kSourceIds[src];
        if (gs.reading == 1) pat = mel::fromSteps (p, pat, mel::stepsFromSource (p, pat, id, gs.offset), base);
        else                 pat = mel::fromNumber (p, pat, mel::numberFromSource (p, pat, id, gs.offset), base);
    }
    const double hold = gs.hold > 0.0f ? (double) gs.hold : P.hold;

    GenPattern g;
    g.root = root; g.scaleIdx = scaleIdx;
    g.len = std::min ((int) pat.size(), GenPattern::kMaxLen);
    g.bars = std::min (p.bars, GenPattern::kMaxBars);
    g.swingPct = mel::effSwing ((double) setup.swing, (double) setup.bpm); g.bpmHint = (double) setup.bpm;
    g.bassType = p.bass == "offbeat" ? 2 : (p.bass == "long" ? 1 : 0);
    for (int b = 0; b < g.bars; ++b) g.bass[b] = mel::bassPitch (p, base, b);
    std::vector<int> st;
    for (int s = 0; s < g.len; ++s)
    {
        auto& d = g.steps[s]; const auto& e = pat[(size_t) s];
        d.on = e.on; d.acc = e.acc; d.slide = e.slide; d.pitch = e.pitch; d.gap = e.gap;
        d.lenSteps = mel::noteSteps (e, p.gate, hold);
        if (mel::stabPitches (p, base, s, st)) { d.stabN = (int) std::min<size_t> (4, st.size()); for (int i = 0; i < d.stabN; ++i) d.stab[i] = st[(size_t) i]; }
    }
    g.valid = true;
    return g;
}

GenPattern makePattern (int profileIndex, int rs, int ts) { GenSettings gs; gs.profile = profileIndex; gs.rs = rs; gs.ts = ts; return makePattern (gs); }

std::string generatorNumber (const GenSettings& gs)
{
    const int src = std::clamp (gs.source, 0, 5);
    if (src == 0) return {};
    const auto& P = mel::profiles()[(size_t) std::clamp (gs.profile, 0, numProfiles() - 1)];
    const auto setup = mel::pickSetup (P.id, (int64_t) gs.rs * 7 + (int64_t) gs.ts);
    const int root = gs.root >= 0 ? gs.root % 12 : setup.root;
    std::string scl = setup.scale;
    if (gs.scale >= 0 && gs.scale < numScales()) scl = mel::scales()[(size_t) gs.scale].name;
    const auto p = mel::derive (P.id, (int64_t) gs.rs, (int64_t) gs.ts, scl);
    const auto pat = mel::build (p, mel::baseOf (root));
    return (gs.reading == 1 ? mel::stepsFromSource (p, pat, kSourceIds[src], gs.offset) : mel::numberFromSource (p, pat, kSourceIds[src], gs.offset)).toString();
}

float Sequencer::autoBuildAt (double ppq, int len) noexcept
{
    const double cyc = (double) std::max (1, len) * 6.0, pos = std::fmod (std::max (0.0, ppq) * 4.0, cyc);
    return (float) std::min (1.0, pos / ((double) std::max (1, len) * 4.0));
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

// Collect events of `pat` behind the place `fromQ` (quarters) whose sample lies in front of s1; s0 = first sample of the block.
// Everything is decided in the integer sample domain, so the result cannot depend on how the host splits the stream into blocks.
void Sequencer::scan (const GenPattern& pat, double fromQ, long long s0, long long s1, double spq, float buildup, bool autoBuild, Pending* pend, int& np) noexcept
{
    const double loopQ = pat.len * 0.25, sw = std::max (50.0, std::min (pat.swingPct, 75.0)) / 100.0;
    const double qb = (double) (s1 + 2) / spq;
    const long k0 = (long) std::floor (fromQ / loopQ), k1 = (long) std::floor (qb / loopQ);
    auto addNote = [&] (long long S, double lenQ, int note, int vel)
    {
        const long long on = std::max (S, s0);        // S < s0: the tempo rose inside the last block, the step comes at once
        addPending (pend, np, on, 2, 0x90, note, vel);
        const double offQ = std::max ((double) S / spq + lenQ, (double) (on + 1) / spq);
        if (nActive < kMaxActive) active[nActive++] = { note, std::max (on + 1, toSample (offQ, spq)), offQ };
    };
    for (long k = k0; k <= k1; ++k)
    {
        const double lq = (double) k * loopQ;
        for (int s = 0; s < pat.len; ++s)
        {
            const auto& e = pat.steps[s];
            const double pos = (s & 1) ? ((double) (s - 1) * 0.25 + 0.5 * sw) : (double) s * 0.25;
            const long long S = toSample (lq + pos, spq);
            if (lq + pos <= fromQ || S >= s1) continue;
            const float bu = autoBuild ? autoBuildAt (lq + pos, pat.len) : buildup;           // decided per step from its absolute position
            const bool bassOn = bu >= 0.38f, melOn = bu >= 0.55f, stabOn = bu >= 0.75f;
            if (melOn && e.on)
            {
                addPending (pend, np, std::max (S, s0), 1, 0xB0, 74, e.acc ? 127 : 0);                         // accent (brightness) before the note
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
                        int n, float buildup, SeqEvent* out, int maxOut, bool autoBuild, const PlaceWish& wish) noexcept
{
    if (n <= 0 && enabled && playing && havePpq) return 0;      // a block without samples in the running song: no time passes, so neither notes nor clock are touched. Off, stopped or without a place it still ends everything (below), because the next block may not come here
    Pending pend[kMaxPending]; int np = 0;
    const double spq = sr * 60.0 / std::max (1.0, bpm);
    const bool run = enabled && playing && havePpq && bpm > 1.0 && n > 0;
    long long s0 = (long long) std::llround (ppqStart * spq), s1 = s0 + n;

    if (! run)
    {
        if (nActive > 0) allOff (s0, pend, np);
        clock.reset();
    }
    else
    {
        if (cur == nullptr || ! cur->valid) cur = ex.acquire();
        const bool starts = ! clock.running(), jumps = clock.begin (true, ppqStart, spq, n, false);
        if (jumps) allOff (s0, pend, np);          // transport jumped: release what is sounding
        auto other = [&] { return wish.places != nullptr && (wish.want != place || (wish.want > 0 && wish.places->hasNew())); }; if ((starts || jumps) && other()) choose (wish);
        for (int i = 0; i < nActive; ++i) active[i].offS = toSample (active[i].offQ, spq);      // a note ends at its place in the song, at whatever tempo it gets there
        double from = clock.covered;
        if (other())      // another place: from the start of the next bar on
        {
            const double bar = wish.barLen > 0.01 ? wish.barLen : 4.0; const long long b = toSample (wish.barStart + (std::floor ((from - wish.barStart) / bar) + 1.0) * bar, spq);
            if (b < s1) { if (const auto* now = fromPlace != nullptr ? fromPlace : cur; now != nullptr && now->valid) scan (*now, from, s0, b, spq, buildup, autoBuild, pend, np); from = std::max (from, StepClock::before (b, spq)); choose (wish); }
        }
        if (fromPlace != nullptr) scan (*fromPlace, from, s0, s1, spq, buildup, autoBuild, pend, np);
        else if (cur != nullptr && cur->valid)
        {
            // a freshly published pattern starts at the next loop boundary, never in the middle of a loop
            if (ex.hasNew())
            {
                const double loopQ = cur->len * 0.25;
                const long long b = toSample ((std::floor (from / loopQ) + 1.0) * loopQ, spq);
                if (b < s1) { scan (*cur, from, s0, b, spq, buildup, autoBuild, pend, np); from = std::max (from, StepClock::before (b, spq)); cur = ex.acquire(); }
            }
            scan (*cur, from, s0, s1, spq, buildup, autoBuild, pend, np);
        }
        for (int i = 0; i < nActive;)
        {
            if (active[i].offS < s1) { addPending (pend, np, std::max (active[i].offS, s0), 0, 0x80, active[i].note, 0); active[i] = active[--nActive]; }
            else ++i;
        }
        clock.end (spq);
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
