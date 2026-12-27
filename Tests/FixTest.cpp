// Tests of the order "Fehler und Bedienung", part A (docs/Arbeitsprotokoll.md): tempo automation, sample rates, ducking on the send way, the switch of the
// antialiasing and the reported tail. Linked into WTSynthHostTests: every part is one more block at the end ("WTSynthHostTests fix <n>" runs one of them).
#include "FxRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FxTemplates.h"
#include "PresetFinder.h"
#include "FactoryPresets.h"
#include "FixTest.h"
#include "Arpeggiator.h"
#include "Effects.h"
#include "Sequencer.h"

namespace fixtest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::Rig; using fxtest::db; using fxtest::kPi;

// ------------------------------------------------ a host: every block has its own tempo, the position goes on exactly by what that tempo says
struct Note { double on = 0, off = -1; int note = 0; };
struct Host
{
    double sr = 48000.0; int block = 512;
    std::function<double (double)> bpm = [] (double) { return 120.0; };          // tempo at a place (quarters)
    std::function<double (double, int)> jump;                                     // where the block with this number starts instead (loop, jump)
    std::function<double (int)> wobble;                                           // added to the reported place, in samples
    int empty = 0;                                                                // a block without samples in front of every block with a number that this divides
    bool inside = false;                                                          // the tempo goes on changing inside a block, the host reports the one at its beginning
};
struct Take
{
    std::vector<Note> notes; int hanging = 0, doubled = 0; std::vector<double> jumps; int openAfterJump = 0;
    void event (double q, int st, int note)
    {
        if ((st & 0xF0) == 0x90) { for (auto& n : notes) if (n.note == note && n.off < 0) ++doubled; notes.push_back ({ q, -1.0, note }); }
        else if ((st & 0xF0) == 0x80) for (auto& n : notes) if (n.note == note && n.off < 0) { n.off = q; break; }
    }
    void close() { for (auto& n : notes) if (n.off < 0) ++hanging; }
    double meanMs (double bpm) const { double s = 0; int c = 0; for (auto& n : notes) if (n.off >= 0) { s += (n.off - n.on) * 60000.0 / bpm; ++c; } return c > 0 ? s / c : 0.0; }
};
// drive (ppq, bpm, n, events) runs one block; it calls `emit (sample, status, note)`
template <typename F> Take play (const Host& h, double quarters, F&& drive)
{
    Take t; double q = 0.0; int block = 0;
    while (q < quarters)
    {
        const double b = h.bpm (q), from = h.jump ? h.jump (q, block) : q;
        const bool jumped = std::abs (from - q) > 1.0e-9; q = from;
        const double spq = h.sr * 60.0 / b;
        const double place = q + (h.wobble ? h.wobble (block) / spq : 0.0);
        if (h.empty > 0 && block % h.empty == 0) drive (place, b, 0, [&] (int, int st, int note) { t.event (q, st, note); });
        drive (place, b, h.block, [&] (int at, int st, int note) { t.event (q + at / spq, st, note); });
        if (jumped) { t.jumps.push_back (q); for (auto& n : t.notes) if (n.off < 0 && n.on < q - 1.0e-9) ++t.openAfterJump; }
        if (h.inside) for (int i = 0; i < 64; ++i) q += h.block / 64.0 / (h.sr * 60.0 / h.bpm (q)); else q += h.block / spq;
        ++block;
    }
    return t;
}
static Take arpTake (const Host& h, const ArpParams& ap, double quarters)
{
    Arpeggiator a; a.reset(); bool first = true;
    auto t = play (h, quarters, [&] (double ppq, double bpm, int n, auto&& emit)
    {
        ArpEvent in[3] = { { 1, { 0x90, 60, 100 } }, { 1, { 0x90, 64, 100 } }, { 1, { 0x90, 67, 100 } } }, out[256];
        const int no = a.process (ap, true, ppq, bpm, h.sr, n, in, first && n > 0 ? 3 : 0, out, 256); first = first && n == 0;      // the keys come behind the first step, never in an empty block
        for (int i = 0; i < no; ++i) emit (out[i].sample, out[i].d[0], out[i].d[1]);
    });
    // the end: release, so that what still sounds is closed
    ArpParams off = ap; off.on = false; ArpEvent out[256]; const int no = a.process (off, true, quarters, h.bpm (quarters), h.sr, h.block, nullptr, 0, out, 256);
    for (int i = 0; i < no; ++i) t.event (quarters, out[i].d[0], out[i].d[1]);
    t.close(); return t;
}
static Take seqTake (const Host& h, const GenPattern& pat, double quarters)
{
    PatternExchange ex; ex.writeSlot() = pat; ex.publish(); Sequencer s;
    auto t = play (h, quarters, [&] (double ppq, double bpm, int n, auto&& emit)
    {
        SeqEvent out[256]; const int no = s.process (ex, true, true, true, ppq, bpm, h.sr, n, 1.0f, out, 256);
        for (int i = 0; i < no; ++i) emit (out[i].sample, out[i].data[0], out[i].data[1]);
    });
    SeqEvent out[256]; const int no = s.process (ex, true, false, true, quarters, h.bpm (quarters), h.sr, h.block, 1.0f, out, 256);      // stop
    for (int i = 0; i < no; ++i) t.event (quarters, out[i].data[0], out[i].data[1]);
    t.close(); return t;
}
// the same notes at the same places (quarters) as at a fixed tempo; `end`: only what starts before it counts
static bool same (const Take& a, const Take& b, double end, double tol, std::string& why)
{
    auto cut = [&] (const Take& t) { std::vector<Note> v; for (auto& n : t.notes) if (n.on < end) v.push_back (n); std::sort (v.begin(), v.end(), [] (const Note& x, const Note& y) { return std::llround (x.on * 64) != std::llround (y.on * 64) ? x.on < y.on : x.note < y.note; }); return v; };
    const auto x = cut (a), y = cut (b); char m[200];
    if (x.size() != y.size()) { std::snprintf (m, sizeof m, "%zu notes against %zu", x.size(), y.size()); why = m; return false; }
    for (size_t i = 0; i < x.size(); ++i)
        if (x[i].note != y[i].note || std::abs (x[i].on - y[i].on) > tol || (y[i].off < end && std::abs (x[i].off - y[i].off) > tol))
        { std::snprintf (m, sizeof m, "note %zu: %d at %.4f..%.4f against %d at %.4f..%.4f", i, x[i].note, x[i].on, x[i].off, y[i].note, y[i].on, y[i].off); why = m; return false; }
    return true;
}
static std::vector<std::pair<const char*, std::function<double (double)>>> tempos()
{
    return { { "120 > 121 at quarter 16", [] (double q) { return q < 16 ? 120.0 : 121.0; } },
             { "ramp 120 > 130", [] (double q) { return 120.0 + std::min (10.0, std::max (0.0, (q - 4.0) * 0.5)); } },
             { "ramp 130 > 120", [] (double q) { return 130.0 - std::min (10.0, std::max (0.0, (q - 4.0) * 0.5)); } },
             { "step 120 > 174 > 90", [] (double q) { return q < 9.1 ? 120.0 : q < 21.3 ? 174.0 : 90.0; } } };
}
// a tempo change inside a block: the host's next place is off by what the old tempo would have said
constexpr double kTempoTol = 0.02;

static void arpTempo()
{
    for (float swing : { 50.0f, 66.0f }) for (float gate : { 0.5f, 1.05f })
    {
        ArpParams ap; ap.on = true; ap.rate = 2; ap.mode = 0; ap.gate = gate; ap.swingPct = swing;
        const Take ref = arpTake (Host {}, ap, 32.0);
        for (auto& [name, f] : tempos()) for (int block : { 64, 512, 4096 })
        {
            Host h; h.bpm = f; h.block = block; const Take t = arpTake (h, ap, 32.0); std::string why;
            const bool ok = same (t, ref, 31.4, block > 512 ? 0.2 : kTempoTol, why) && t.hanging == 0 && t.doubled == 0;
            if (! ok || (block == 512 && swing == 50.0f && gate == 0.5f)) report (ok, "arp, %s, blocks of %d, swing %.0f, gate %.0f %%: %zu notes (fixed tempo %zu), %d hanging, %d doubled %s", name, block, swing, 100 * gate, t.notes.size(), ref.notes.size(), t.hanging, t.doubled, why.c_str());
            else report (true, "arp, %s, blocks of %d, swing %.0f, gate %.0f %%: as at a fixed tempo", name, block, swing, 100 * gate);
        }
    }
}
static void melodyTempo()
{
    for (int prof = 0; prof < numProfiles(); ++prof)
    {
        GenPattern pat = makePattern (prof, 7 + prof, 1234); if (prof % 2 == 0) pat.swingPct = 66.0;
        const Take ref = seqTake (Host {}, pat, 48.0);
        for (auto& [name, f] : tempos()) for (int block : { 64, 512 })
        {
            Host h; h.bpm = f; h.block = block; const Take t = seqTake (h, pat, 48.0); std::string why;
            const bool ok = same (t, ref, 46.9, kTempoTol, why) && t.hanging == 0;
            report (ok, "melody %d, %s, blocks of %d: %zu notes (fixed tempo %zu), mean %.0f ms (%.0f), %d hanging %s", prof, name, block, t.notes.size(), ref.notes.size(), t.meanMs (120), ref.meanMs (120), t.hanging, why.c_str());
        }
    }
}
static void wobble()
{
    ArpParams ap; ap.on = true; ap.gate = 0.6f; const GenPattern pat = makePattern (0, 7, 1234);
    for (int block : { 64, 512 })
    {
        Host h; h.block = block; h.wobble = [] (int k) { return 0.7 * std::sin (1.7 * k); };
        Host still; still.block = block; std::string why;
        const Take a = arpTake (h, ap, 32.0), a0 = arpTake (still, ap, 32.0); const bool okA = same (a, a0, 31.4, 4.0 / 24000.0, why) && a.hanging == 0;
        report (okA, "arp, place wobbles by 0.7 samples, blocks of %d: mean %.0f ms (%.0f), %zu notes (%zu) %s", block, a.meanMs (120), a0.meanMs (120), a.notes.size(), a0.notes.size(), why.c_str());
        const Take s = seqTake (h, pat, 32.0), s0 = seqTake (still, pat, 32.0); const bool okS = same (s, s0, 31.4, 4.0 / 24000.0, why) && s.hanging == 0;
        report (okS, "melody, place wobbles by 0.7 samples, blocks of %d: mean %.0f ms (%.0f), %zu notes (%zu) %s", block, s.meanMs (120), s0.meanMs (120), s.notes.size(), s0.notes.size(), why.c_str());
    }
}
static void jumpsAndLoops()
{
    ArpParams ap; ap.on = true; ap.gate = 1.05f; const GenPattern pat = makePattern (0, 7, 1234);
    struct Case { const char* name; std::function<double (double, int)> jump; };
    const Case cases[] = { { "loop of 4 quarters", [] (double q, int) { return q >= 8.0 && q < 8.02 ? 4.0 : q; } },      // goes round once per passage: play() ends at 24
                           { "jump forward", [] (double q, int k) { return k == 300 ? q + 7.3 : q; } },
                           { "jump back by a 32nd", [] (double q, int k) { return k == 300 ? q - 0.125 : q; } },
                           { "jump forward by a quarter", [] (double q, int k) { return k == 300 ? q + 1.0 : q; } } };
    for (auto& c : cases) for (int block : { 64, 512 })
    {
        Host h; h.block = block; int rounds = 0; auto j = c.jump;
        h.jump = [j, &rounds] (double q, int k) { const double to = j (q, k); if (to < q - 2.0 && ++rounds > 2) return q; return to; };
        const Take a = arpTake (h, ap, 24.0); rounds = 0; const Take s = seqTake (h, pat, 24.0);
        report (! a.jumps.empty() && a.openAfterJump == 0 && a.hanging == 0, "arp, %s, blocks of %d: %zu jumps, %d notes still open after one, %d hanging", c.name, block, a.jumps.size(), a.openAfterJump, a.hanging);
        report (! s.jumps.empty() && s.openAfterJump == 0 && s.hanging == 0, "melody, %s, blocks of %d: %zu jumps, %d notes still open after one, %d hanging", c.name, block, s.jumps.size(), s.openAfterJump, s.hanging);
    }
}
// a block without samples (some hosts send one for events alone) changes nothing: not the notes, not the steps, not what counts as a jump
static void emptyBlocks()
{
    std::string why; ArpParams ap; ap.on = true; ap.gate = 1.05f;
    auto ramp = [] (double q) { return 90.0 + 90.0 * (0.5 - 0.5 * std::cos (q)); };        // 90 to 180 BPM and back, all the time
    for (int every : { 1, 20, 100 }) for (int block : { 64, 512, 4096 }) for (bool moving : { false, true })
    {
        Host plain; plain.block = block; if (moving) { plain.bpm = ramp; plain.inside = true; }
        Host h = plain; h.empty = every;
        int bad = 0, notes = 0, hanging = 0;
        for (int prof = 0; prof < numProfiles(); ++prof)
        {
            const GenPattern pat = makePattern (prof, 7 + prof, 1234); const Take a = seqTake (plain, pat, 48.0), b = seqTake (h, pat, 48.0);
            bad += same (b, a, 47.0, 1.0e-9, why) ? 0 : 1; notes += (int) b.notes.size(); hanging += b.hanging;
        }
        report (bad == 0 && hanging == 0 && notes > 0, "melody, empty block in front of every %d. of %d samples, tempo %s: %d of %d profiles differ, %d notes, %d hanging %s", every, block, moving ? "moving" : "fixed", bad, numProfiles(), notes, hanging, bad ? why.c_str() : "");
        const Take a = arpTake (plain, ap, 48.0), b = arpTake (h, ap, 48.0); const bool ok = same (b, a, 47.0, 1.0e-9, why);
        report (ok && b.hanging == 0 && b.doubled == a.doubled, "arp, the same: %zu notes (%zu without), %d hanging %s", b.notes.size(), a.notes.size(), b.hanging, ok ? "" : why.c_str());
    }
    // a loop or a jump right behind an empty block, or in it, still ends everything
    struct Case { const char* name; double by; }; const GenPattern pat = makePattern (0, 7, 1234);
    for (const Case& c : { Case { "back by 4 quarters", -4.0 }, Case { "on by 7.3 quarters", 7.3 }, Case { "back by a 32nd", -0.125 } }) for (int block : { 64, 512 }) for (bool emptyMoved : { false, true })
        for (int who = 0; who < 2; ++who)
        {
            PatternExchange ex; ex.writeSlot() = pat; ex.publish(); Sequencer s; Arpeggiator a; a.reset(); int open = 0, atJump = 0; double q = 0.0; const double spq = 24000.0;
            auto step = [&] (double ppq, int n, bool first) { int ons = 0;      // the notes still open that began before this block
                if (who == 0) { SeqEvent out[256]; const int no = s.process (ex, true, true, true, ppq, 120.0, 48000.0, n, 1.0f, out, 256); for (int i = 0; i < no; ++i) { const int st = out[i].data[0] & 0xF0; if (st == 0x90) ++ons; else if (st == 0x80 && open > 0) --open; else if (st == 0x80) --ons; } }
                else { ArpEvent in[1] = { { 0, { 0x90, 60, 100 } } }, out[256]; const int no = a.process (ap, true, ppq, 120.0, 48000.0, n, in, first ? 1 : 0, out, 256); for (int i = 0; i < no; ++i) { const int st = out[i].d[0] & 0xF0; if (st == 0x90) ++ons; else if (st == 0x80 && open > 0) --open; else if (st == 0x80) --ons; } }
                const int before = open; open += ons; return before; };
            bool first = true; while (q < 9.0 || open == 0) { step (q, block, first); first = false; q += block / spq; }
            atJump = open; if (! emptyMoved) step (q, 0, false);
            const bool kept = open == atJump; q += c.by; if (emptyMoved) step (q, 0, false);
            const int left = step (q, block, false);
            report (atJump > 0 && kept && left == 0, "%s, %s %s an empty block, blocks of %d: %d notes sounding, %d left of them", who == 0 ? "melody" : "arp", c.name, emptyMoved ? "in" : "right behind", block, atJump, left);
        }
    for (int why2 = 0; why2 < 3; ++why2)      // the sequencer alone: off, stop or no place any more, said by an empty block
    {
        PatternExchange ex; ex.writeSlot() = pat; ex.publish(); Sequencer s; int open = 0; double q = 0.0; SeqEvent out[256];
        auto step = [&] (bool on, bool rolling, bool place, int n) { const int no = s.process (ex, on, rolling, place, q, 120.0, 48000.0, n, 1.0f, out, 256); for (int i = 0; i < no; ++i) { const int st = out[i].data[0] & 0xF0; open += st == 0x90 ? 1 : st == 0x80 ? -1 : 0; } q += n / 24000.0; };
        while (q < 9.0 || open == 0) step (true, true, true, 512);
        const int before = open; step (why2 != 0, why2 != 1, why2 != 2, 0);
        report (before > 0 && open == 0, "melody, %s in an empty block: %d notes sounding, %d after it", why2 == 0 ? "off" : why2 == 1 ? "stop" : "no place", before, open);
    }
    // through the plugin: the generator (arpeggiator) goes off, or the host stops, in the empty block itself
    struct Head : juce::AudioPlayHead { double ppq = 0; bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (120.0); i.setPpqPosition (ppq); i.setIsPlaying (on); return i; } };
    for (int who = 0; who < 2; ++who) for (int how = 0; how < 3; ++how)
    {
        if (who == 1 && how == 1) continue;        // the arpeggiator goes on with its own clock when the host stops: held keys play on
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); Head head; p->setPlayHead (&head);
        auto set = [&] (const char* id, float v) { auto* q = p->apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        auto run = [&] (int n, bool key) { juce::AudioBuffer<float> b (2, n); juce::MidiBuffer m; if (key) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); p->processBlock (b, m); if (head.on) head.ppq += n / 24000.0; return n > 0 ? b.getMagnitude (0, n) : 0.0f; };
        set (who == 0 ? "gen_on" : "arp_on", 1.0f); if (who == 1) { set ("arp_gate", 1.0f); set ("arp_rate", 0.0f); }
        float loud = 0.0f; for (int k = 0; k < 40 || loud < 0.01f; ++k) { loud = run (512, k == 0 && who == 1); if (k > 2000) break; }
        if (how == 0) set (who == 0 ? "gen_on" : "arp_on", 0.0f); else if (how == 1) { set ("gen_on", 0.0f); head.on = false; } else { run (0, false); set (who == 0 ? "gen_on" : "arp_on", 0.0f); }
        run (0, false); float last = 0.0f; for (int k = 0; k < 600; ++k) last = run (512, false);
        report (loud >= 0.01f && last < 1.0e-4f, "%s, %s in an empty block: level %.3f, %.6f after 6 s", who == 0 ? "melody" : "arp", how == 0 ? "off" : how == 1 ? "off and stop" : "off in the second of two", loud, last); p->setPlayHead (nullptr);
    }
}

// ------------------------------------------------ the bass split of Echo 2 and Hall 2 at other sample rates
static double wetAt (int module, double sr, double hz)
{
    Rig g (sr, module); if (module == fxEcho) { g.set ("echo_engine", 1.0f); g.c.echo.mix = 1.0f; g.c.echo.feedback = 0.0f; g.c.echo.timeSec = 0.1f; g.c.echo.hpHz = 20.0f; } else { g.set ("rev_engine", 1.0f); g.c.revMix = 1.0f; g.c.revTime = 1.0f; }
    const int n = (int) (3.0 * sr); Vec l ((size_t) n), r ((size_t) n); for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.2 * std::sin (2 * kPi * hz * i / sr));
    const Vec dry = l; g.run (l, r); const int lat = g.chain.latencySamples(); double e = 0; for (int i = n / 2; i < n; ++i) { const double w = l[(size_t) i] - dry[(size_t) (i - lat)]; e += w * w; }
    return db (std::sqrt (e / (n / 2)));
}
static void bassRates()
{
    for (int module : { (int) fxEcho, (int) fxHall }) for (double hz : { 120.0, 200.0, 1000.0 })
    {
        const double ref = wetAt (module, 48000.0, hz);
        for (double sr : { 44100.0, 88200.0, 96000.0 })
        {
            const double d = wetAt (module, sr, hz) - ref;
            // a reverb has its own colour at every rate (modes, delay lengths): 3 dB there, 1.5 dB for the echo
            report (std::abs (d) < (module == fxHall ? 3.0 : 1.5), "%s, %.0f Hz at %.0f: wet %+.1f dB against 48 kHz", module == fxEcho ? "Echo 2" : "Hall 2", hz, sr, d);
        }
    }
}

// ------------------------------------------------ ducking on the send way with echo_mix 0
static double sendWet (int engine, float duckDb)
{
    Rig g (48000.0, fxOff); g.set ("echo_engine", (float) engine); g.set ("fx_send_src", 1.0f); g.set ("fx_send_lvl", 1.0f); g.set ("fx_send_hp", 20.0f);
    int entry = 0; for (int e = 1; e < 12; ++e) if (fxSendModule (e) == fxEcho) { entry = e; break; }
    g.set ("fx_send_slot", (float) entry); g.c.echo.mix = 0.0f; g.c.echo.feedback = 0.4f; g.c.echo.timeSec = 0.1f; g.c.duckDb = duckDb;
    const int n = 144000; Vec l ((size_t) n), r ((size_t) n); for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.2 * std::sin (2 * kPi * 1000 * i / 48000.0));
    const Vec dry = l; g.run (l, r); const int lat = g.chain.latencySamples(); double e = 0; for (int i = n / 2; i < n; ++i) { const double w = l[(size_t) i] - dry[(size_t) (i - lat)]; e += w * w; }
    return db (std::sqrt (e / (n / 2)));
}
static void sendDucking()
{
    const std::pair<const char*, int> kinds[] = { { "Classic", 0 }, { "Echo 2 (tape)", 1 }, { "pitch echo", 7 } };
    for (auto& [name, engine] : kinds)
    {
        const double open = sendWet (engine, 0.0f), held = sendWet (engine, 12.0f);
        report (open > -60.0 && std::abs ((held - open) + 12.0) < 0.5, "%s on the send way, echo_mix 0, key held: ducking 12 dB takes %.1f dB (wet %.1f dB)", name, held - open, open);
    }
}

// ------------------------------------------------ dist_aa is switched while a note sounds through the fold
static double biggestStep (const Vec& x, int a, int b) { double m = 0; for (int i = std::max (1, a); i < b; ++i) m = std::max (m, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1])); return m; }
static void aaSwitch()
{
    for (int mode : { 0, 2 }) for (float drive : { 0.3f, 0.7f, 1.0f }) for (int blk : { 64, 441 })
    {
        const int sw = 24000, n = 36000; Vec x ((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (0.4 * std::sin (2 * kPi * 220 * i / 48000.0));
        for (int from : { 0, 1 })
        {
            Distortion d; d.prepare (48000.0); Vec y = x; int done = 0;
            while (done < n) { const int m = std::min ({ blk, n - done, done < sw ? sw - done : n }); d.setCharacter (done < sw ? from : 1 - from, 0, 0, 0); d.process (y.data() + done, m, drive, mode); done += m; }
            const double calm = std::max (biggestStep (y, sw - 4800, sw), biggestStep (y, sw + 2400, n)), all = biggestStep (y, sw - 10, sw + 1200);
            // Soft switches between two curves that differ by half a sample: measured +0.2 to +1.6 dB, left as it is
            report (db (all / calm) < 2.0, "%s, drive %.1f, dist_aa %d > %d, blocks of %d: largest step %.3f against %.3f in the steady sound (%+.1f dB)", mode == 2 ? "Fold" : "Soft", drive, from, 1 - from, blk, all, calm, db (all / calm));
        }
    }
    // there and back again while the crossfade still runs (automation, two clicks)
    for (int gap : { 64, 240, 400 }) for (int from : { 0, 1 })
    {
        const int sw = 24000, n = 36000; Vec x ((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (0.4 * std::sin (2 * kPi * 220 * i / 48000.0));
        Distortion d; d.prepare (48000.0); Vec y = x; int done = 0;
        while (done < n) { const int m = std::min ({ 64, n - done, done < sw ? sw - done : done < sw + gap ? sw + gap - done : n }); d.setCharacter (done >= sw && done < sw + gap ? 1 - from : from, 0, 0, 0); d.process (y.data() + done, m, 0.7f, 2); done += m; }
        const double calm = std::max (biggestStep (y, sw - 4800, sw), biggestStep (y, sw + 2400, n)), all = biggestStep (y, sw - 10, sw + gap + 1200);
        report (db (all / calm) < 3.0, "Fold, dist_aa %d > %d and back after %d samples: largest step %.3f against %.3f (%+.1f dB)", from, 1 - from, gap, all, calm, db (all / calm));
    }
}

// ------------------------------------------------ the tail that is reported
static void frozenHall()
{
    float v[kNumFxParams]; for (int k = 0; k < kNumFxParams; ++k) v[k] = kFxParams[k].def;
    v[pRevEngine] = 1.0f; v[pRev2Freeze] = 1.0f; const float alone = FxChain::tailSeconds (v, 0.3f, 2.0f, 0.3, 0.3f);
    v[pSlot0] = (float) fxSpectral; v[pOn0] = 1.0f; v[pSpMix] = 0.5f; v[pSpMode] = (float) SpectralFx::echo; v[pSpFb] = 0.3f; const float both = FxChain::tailSeconds (v, 0.3f, 2.0f, 0.3, 0.3f);
    report (alone >= 60.0f && both >= alone, "frozen Hall 2 reports %.1f s; with the spectral echo beside it %.1f s (never less)", alone, both);
}

// The whole plugin: a chord is held for 2 s and let go. How long does anything above -80 dBFS still sound, and what was reported?
static void reportedTail()
{
    struct Case { const char* name; std::vector<std::pair<const char*, float>> set; };
    const std::vector<Case> cases {
        { "echo 0.8 at 600 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.8f }, { "echo_sync", 0 }, { "echo_time", 600 } } },
        { "echo 0.95 at 600 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.95f }, { "echo_sync", 0 }, { "echo_time", 600 } } },
        { "send echo 0.9 at 500 ms", { { "fx_send_src", 1 }, { "fx_send_slot", 2 }, { "fx_send_lvl", 1 }, { "echo_mix", 0 }, { "echo_fb", 0.9f }, { "echo_sync", 0 }, { "echo_time", 500 } } },
        { "echo 0.7 at 1500 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.7f }, { "echo_sync", 0 }, { "echo_time", 1500 } } },
        { "echo 0.5 at 1500 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.5f }, { "echo_sync", 0 }, { "echo_time", 1500 } } },
        { "filtered echo 0.76 at 1500 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.55f }, { "echo_fb", 0.76f }, { "echo_sync", 0 }, { "echo_time", 1500 }, { "echo_hp", 480 }, { "echo_lp", 7800 } } },
        { "filtered echo 0.7 at 1500 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.4f }, { "echo_fb", 0.7f }, { "echo_sync", 0 }, { "echo_time", 1500 }, { "echo_hp", 400 }, { "echo_lp", 6500 } } },
        { "filtered echo 0.8 at 1500 ms", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.8f }, { "echo_sync", 0 }, { "echo_time", 1500 }, { "echo_hp", 300 }, { "echo_lp", 8000 } } },
        { "echo 0.7 at 1500 ms after a release of 8 s", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.7f }, { "echo_sync", 0 }, { "echo_time", 1500 }, { "amp_r", 8 } } },
        { "filtered echo 0.76 at 1500 ms after a release of 6 s", { { "fx_slot0", (float) fxEcho }, { "echo_mix", 0.55f }, { "echo_fb", 0.76f }, { "echo_sync", 0 }, { "echo_time", 1500 }, { "echo_hp", 480 }, { "echo_lp", 7800 }, { "amp_r", 6 } } },
        { "Hall 2, 7.5 s, shimmer 0.42", { { "fx_slot0", (float) fxHall }, { "rev_engine", 1 }, { "reverb_mix", 0.4f }, { "reverb_time", 7.5f }, { "rev2_char", 5 }, { "rev2_shim", 0.42f } } },
        { "Hall 2, 12 s, shimmer 1", { { "fx_slot0", (float) fxHall }, { "rev_engine", 1 }, { "reverb_mix", 0.5f }, { "reverb_time", 12 }, { "rev2_shim", 1 } } },
        { "Hall 10 s", { { "fx_slot0", (float) fxHall }, { "reverb_mix", 1 }, { "reverb_time", 10 } } },
        { "Hall 12 s", { { "fx_slot0", (float) fxHall }, { "reverb_mix", 1 }, { "reverb_time", 12 } } },
        { "Press behind a 12 s hall", { { "fx_slot0", (float) fxHall }, { "reverb_mix", 1 }, { "reverb_time", 12 }, { "fx_slot1", (float) fxPress }, { "mbc_depth", 1 }, { "mbc_lo_gain", 12 }, { "mbc_mid_gain", 12 }, { "mbc_hi_gain", 12 } } },
        { "Press behind Hall 2, 12 s", { { "fx_slot0", (float) fxHall }, { "rev_engine", 1 }, { "reverb_mix", 0.6f }, { "reverb_time", 12 }, { "fx_slot1", (float) fxPress }, { "mbc_depth", 1 }, { "mbc_lo_gain", 12 }, { "mbc_mid_gain", 12 }, { "mbc_hi_gain", 12 } } },
        { "echo 0.8 at 1000 ms into Hall 2", { { "fx_slot0", (float) fxEcho }, { "fx_slot2", (float) fxHall }, { "echo_mix", 0.6f }, { "echo_fb", 0.8f }, { "echo_sync", 0 }, { "echo_time", 1000 }, { "rev_engine", 1 }, { "reverb_mix", 0.6f }, { "reverb_time", 12 } } },
        { "echo 0.8 at 1000 ms into the hall", { { "fx_slot0", (float) fxEcho }, { "fx_slot2", (float) fxHall }, { "echo_mix", 0.6f }, { "echo_fb", 0.8f }, { "echo_sync", 0 }, { "echo_time", 1000 }, { "reverb_mix", 0.6f }, { "reverb_time", 12 } } },
        { "echo into Hall 2 with Press behind", { { "fx_slot0", (float) fxEcho }, { "fx_slot2", (float) fxHall }, { "echo_mix", 0.6f }, { "echo_fb", 0.8f }, { "echo_sync", 0 }, { "echo_time", 1000 }, { "rev_engine", 1 }, { "reverb_mix", 0.6f }, { "reverb_time", 12 }, { "fx_slot3", (float) fxPress }, { "mbc_depth", 1 }, { "mbc_lo_gain", 12 }, { "mbc_mid_gain", 12 }, { "mbc_hi_gain", 12 } } } };
    for (const auto& c : cases)
    {
        auto p = std::make_unique<WTSynthProcessor>(); constexpr int blk = 480; p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setNonRealtime (true);
        for (int i = 0; i < p->getNumPrograms(); ++i) if (p->getProgramName (i) == "INIT Saw") p->setCurrentProgram (i);
        auto set = [&] (const char* id, float plain) { auto* q = p->apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
        for (const char* id : { "fx_slot0", "fx_slot1", "fx_slot2", "fx_slot3" }) set (id, 0);
        for (const auto& [id, v] : c.set) set (id, v);
        p->syncWavetable();
        juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m; for (int w = 0; w < 100; ++w) { b.clear(); p->processBlock (b, m); }
        constexpr int hold = 200, most = hold + 13000; int last = hold, quiet = 0; double reported = 0.0;
        for (int w = 0; w < most && quiet < 1200; ++w)
        {
            m.clear(); for (int n : { 48, 55, 64 }) { if (w == 0) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0); if (w == hold) m.addEvent (juce::MidiMessage::noteOff (1, n), 0); }
            b.clear(); p->processBlock (b, m); if (w == hold) reported = p->getTailLengthSeconds(); if (w < hold) continue;
            if (b.getMagnitude (0, blk) > 1.0e-4f) { last = w + 1; quiet = 0; } else ++quiet;
        }
        const double sounds = 0.01 * (last - hold);
        report (reported >= sounds, "%s: sounds for %.2f s after the key, reported %.2f s", c.name, sounds, reported);
    }
}

// ------------------------------------------------ B1: the two pictures at the top of the main page show what sounds
static bool differ (const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return true;
    return false;
}
struct Window
{
    std::unique_ptr<WTSynthProcessor> p = std::make_unique<WTSynthProcessor>(); std::unique_ptr<juce::AudioProcessorEditor> ed;
    static constexpr int blk = 480; juce::AudioBuffer<float> b { 2, blk };
    Window()
    {
        p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk);
        for (int i = 0; i < p->getNumPrograms(); ++i) if (p->getProgramName (i) == "INIT Saw") p->setCurrentProgram (i);
        p->uiPage.store (0); ed.reset (p->createEditor()); ed->setSize (960, 600);
    }
    void set (const char* id, float plain) { auto* q = p->apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); }
    void run (int blocks, int note = 0) { juce::MidiBuffer m; if (note > 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 127), 0); for (int i = 0; i < blocks; ++i) { b.clear(); p->processBlock (b, m); m.clear(); } }
    juce::Image picture (juce::Rectangle<int> r)
    {
        ((juce::Timer&) *p).timerCallback(); static_cast<WTSynthEditor&> (*ed).updateNow();       // the processor builds the table, the window looks
        return ed->createComponentSnapshot (r, true, 1.0f, juce::SoftwareImageType());
    }
};
static const juce::Rectangle<int> kWave { 40, 62, 280, 84 }, kFilter { 340, 62, 280, 84 };
static void topPictures()
{
    {
        Window w; const auto classic = w.picture (kWave);
        w.set ("wt_table", 7); report (differ (classic, w.picture (kWave)), "wave picture: another wavetable of oscillator 1 looks different");
        w.set ("wt_table", 0); report (! differ (classic, w.picture (kWave)), "wave picture: back to the classic table, the first picture again");
    }
    {
        Window w; w.set ("m1_src", 1); w.set ("m1_dst", 2); w.set ("m1_amt", -1.0f); const auto rest = w.picture (kWave);      // velocity moves the position
        w.run (8, 48); const auto held = w.picture (kWave); report (differ (rest, held), "wave picture: a held note moves the position, the picture follows");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::allSoundOff (1), 0); w.b.clear(); w.p->processBlock (w.b, off); w.run (4);
        report (! differ (rest, w.picture (kWave)), "wave picture: without a note the knob position is shown");
    }
    {
        Window w; w.set ("m1_src", 3); w.set ("m1_dst", 2); w.set ("m1_amt", 1.0f); const auto rest = w.picture (kWave);      // an LFO runs without a note too
        w.run (30); report (! differ (rest, w.picture (kWave)), "wave picture: without a note a running LFO does not move it");
    }
    {
        Window w; w.set ("resonance", 0.8f); w.set ("svf_res_comp", 0); const auto full = w.picture (kFilter);
        w.set ("svf_res_comp", 1); report (differ (full, w.picture (kFilter)), "filter picture: the resonance compensation lowers the drawn curve as it lowers the sound");
        w.set ("m1_src", 1); w.set ("m1_dst", 7); w.set ("m1_amt", 0.6f); const auto rest = w.picture (kFilter); w.run (8, 48);
        report (differ (rest, w.picture (kFilter)), "filter picture: a moved cutoff moves the curve");
    }
}

// ------------------------------------------------ B2: every value can be hit exactly
static juce::Component* showing (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id && c.isVisible()) return &c;
    for (auto* k : c.getChildren()) if (k->isVisible()) if (auto* found = showing (*k, id)) return found;
    return nullptr;
}
template <typename T> static T* firstShowing (juce::Component& c)
{
    if (auto* t = dynamic_cast<T*> (&c)) if (c.isVisible()) return t;
    for (auto* k : c.getChildren()) if (k->isVisible()) if (auto* found = firstShowing<T> (*k)) return found;
    return nullptr;
}
static juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> at, juce::Point<float> down, int mods)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, down, t, 1, at != down };
}
struct Gestures final : juce::AudioProcessorParameter::Listener
{
    int begun = 0, ended = 0;
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { (starting ? begun : ended) += 1; }
};
static void fineAndTyped()
{
    constexpr int left = juce::ModifierKeys::leftButtonModifier, shift = juce::ModifierKeys::shiftModifier, ctrl = juce::ModifierKeys::commandModifier;
    Window w; w.picture (kWave);
    auto value = [&] (const char* id) { auto* q = w.p->apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
    auto wheel = [] (juce::Component& c, float dy, int mods) { c.mouseWheelMove (mouseAt (c, { 10, 10 }, { 10, 10 }, mods), { 0.0f, dy, false, false, false }); };
    if (auto* slider = showing (*w.ed, "wt_pos"))
    {
        w.set ("wt_pos", 0.5f); const float at = (float) slider->getWidth() * 0.8f; const juce::Point<float> down { at, 12 };
        slider->mouseDown (mouseAt (*slider, down, down, left | shift));
        report (std::abs (value ("wt_pos") - 0.5f) < 0.001f, "slider grabbed with shift: no jump (%.3f)", value ("wt_pos"));
        slider->mouseDrag (mouseAt (*slider, down.translated (33, 0), down, left | shift)); slider->mouseUp (mouseAt (*slider, down.translated (33, 0), down, left | shift));
        report (value ("wt_pos") > 0.5f && value ("wt_pos") < 0.53f, "slider dragged a tenth of its way with shift: a fine step (%.4f)", value ("wt_pos") - 0.5f);
        slider->mouseDown (mouseAt (*slider, down, down, left)); slider->mouseUp (mouseAt (*slider, down, down, left));
        report (value ("wt_pos") > 0.75f, "slider clicked without shift: jumps to the place as before (%.3f)", value ("wt_pos"));
        w.set ("wt_pos", 0.5f); wheel (*slider, 0.2f, 0); const float coarse = value ("wt_pos") - 0.5f;
        w.set ("wt_pos", 0.5f); wheel (*slider, 0.2f, shift); const float fine = value ("wt_pos") - 0.5f;
        report (coarse > 0.015f && fine > 0.0f && fine < 0.2f * coarse, "slider wheel: %.4f, with shift %.4f", coarse, fine);
    }
    else report (false, "no slider for wt_pos");
    if (auto* knob = showing (*w.ed, "cutoff"))
    {
        w.set ("cutoff", 1000.0f); wheel (*knob, 0.2f, 0); const float coarse = value ("cutoff") - 1000.0f;
        w.set ("cutoff", 1000.0f); wheel (*knob, 0.2f, shift); const float fine = value ("cutoff") - 1000.0f;
        report (coarse > 0.0f && fine > 0.0f && fine < 0.2f * coarse, "knob wheel: %.1f Hz, with shift %.1f Hz", coarse, fine);
        // typing a value
        auto type = [&] (juce::Component& c, const juce::String& text, const juce::KeyPress& key)
        {
            c.mouseDown (mouseAt (c, { 20, 20 }, { 20, 20 }, left | ctrl)); c.mouseUp (mouseAt (c, { 20, 20 }, { 20, 20 }, left | ctrl));
            auto* box = firstShowing<juce::TextEditor> (*w.ed); if (box == nullptr) return false;
            box->setText (text, false); box->keyPressed (key); return true;
        };
        const juce::KeyPress enter (juce::KeyPress::returnKey), escape (juce::KeyPress::escapeKey);
        w.set ("cutoff", 1000.0f); Gestures g; w.p->apvts.getParameter ("cutoff")->addListener (&g);
        const bool opened = type (*knob, "2,5 kHz", enter);
        report (opened && std::abs (value ("cutoff") - 2500.0f) < 1.0f && g.begun == 1 && g.ended == 1, "knob: Ctrl+click, \"2,5 kHz\", Enter gives %.1f Hz in %d host gesture(s)", value ("cutoff"), g.begun);
        report (opened && firstShowing<juce::TextEditor> (*w.ed) == nullptr, "the entry is gone after Enter");
        type (*knob, "800", escape); report (std::abs (value ("cutoff") - 2500.0f) < 1.0f && g.begun == 1, "Escape leaves the value alone (%.1f Hz)", value ("cutoff"));
        const bool wrong = type (*knob, "99999", enter); report (wrong && std::abs (value ("cutoff") - 2500.0f) < 1.0f && firstShowing<juce::TextEditor> (*w.ed) != nullptr, "out of range: nothing changes and the entry stays open");
        if (const auto dir = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_SCREENSHOT_DIR", {}); dir.isNotEmpty())       // a look at the entry with its range line
        {
            static_cast<WTSynthEditor&> (*w.ed).updateNow(); const auto shot = w.ed->createComponentSnapshot (w.ed->getLocalBounds(), true, 2.0f);
            juce::File out (juce::File (dir).getChildFile ("eingabe.png")); out.deleteFile(); juce::FileOutputStream stream (out); juce::PNGImageFormat().writeImageToStream (shot, stream);
        }
        if (auto* box = firstShowing<juce::TextEditor> (*w.ed)) box->keyPressed (escape);
        w.p->apvts.getParameter ("cutoff")->removeListener (&g);
        if (auto* res = showing (*w.ed, "resonance")) { type (*res, "35", enter); report (std::abs (value ("resonance") - 0.35f) < 0.002f, "a control shown in percent: \"35\" means 35 %% (%.3f)", value ("resonance")); }
        if (auto* a = showing (*w.ed, "amp_a")) { w.set ("amp_a", 0.01f); type (*a, "250", enter); report (std::abs (value ("amp_a") - 0.25f) < 0.002f, "a time shown in ms: \"250\" means 250 ms (%.3f s)", value ("amp_a")); type (*a, "1.2 s", enter); report (std::abs (value ("amp_a") - 1.2f) < 0.002f, "\"1.2 s\" (%.3f s)", value ("amp_a")); }
        type (*knob, "700", enter); w.ed.reset(); report (std::abs (value ("cutoff") - 700.0f) < 1.0f, "window closed after an entry");
        w.ed.reset (w.p->createEditor()); w.ed->setSize (960, 600); w.picture (kWave);
        if (auto* again = showing (*w.ed, "cutoff")) { again->mouseDown (mouseAt (*again, { 20, 20 }, { 20, 20 }, left | ctrl)); w.ed.reset(); report (std::abs (value ("cutoff") - 700.0f) < 1.0f, "window closed in the middle of an entry: no crash, value unchanged"); w.ed.reset (w.p->createEditor()); w.ed->setSize (960, 600); }
    }
    else report (false, "no knob for cutoff");
    // the same parameter as a plain number on the effect page: there "0,5" means 0.5, not half a percent
    w.ed.reset(); w.p->uiPage.store (3 + 9); w.ed.reset (w.p->createEditor()); w.ed->setSize (960, 600); w.picture (kWave);
    w.set ("fx_slot0", (float) wts::fxDrive); w.picture (kWave);
    if (auto* dist = showing (*w.ed, "drive"))
    {
        dist->mouseDown (mouseAt (*dist, { 20, 20 }, { 20, 20 }, left | ctrl));
        if (auto* box = firstShowing<juce::TextEditor> (*w.ed)) { box->setText ("0,5", false); box->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); }
        report (std::abs (value ("drive") - 0.5f) < 0.002f, "drive on the effect page, \"0,5\": %.3f", value ("drive"));
    }
    else report (false, "no drive knob on the effect page");
    // whole numbers: many fine notches must add up
    w.ed.reset(); w.p->uiPage.store (9); w.ed.reset (w.p->createEditor()); w.ed->setSize (960, 600); w.picture (kWave);
    if (auto* semi = showing (*w.ed, "osc2_semi"))
    {
        w.set ("osc2_semi", 0); for (int i = 0; i < 20; ++i) wheel (*semi, 0.1f, shift);
        report (value ("osc2_semi") >= 1.0f && value ("osc2_semi") <= 2.0f, "whole numbers, 20 fine notches add up to %.0f semitone(s)", value ("osc2_semi"));
    }
    else report (false, "no control for osc2_semi on page 9");
}

// ------------------------------------------------ B3: everything changed by hand can be taken back and brought again
static std::vector<float> everything (WTSynthProcessor& p) { std::vector<float> v; for (auto* q : p.getParameters()) v.push_back (q->getValue()); return v; }
static int differing (const std::vector<float>& a, const std::vector<float>& b) { int n = 0; for (size_t i = 0; i < a.size(); ++i) n += std::abs (a[i] - b[i]) > 1.0e-6f; return n; }
static void history()
{
    constexpr int left = juce::ModifierKeys::leftButtonModifier;
    Window w; auto& p = *w.p; w.picture (kWave); p.undoMergeMs = 0.0;
    auto value = [&] (const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
    auto commit = [&] { ((juce::Timer&) p).timerCallback(); };
    auto drag = [&] (const char* id, float dy)
    {
        auto* c = showing (*w.ed, id); if (c == nullptr) return false; const juce::Point<float> at { 20, 20 };
        c->mouseDown (mouseAt (*c, at, at, left)); c->mouseDrag (mouseAt (*c, at.translated (0, dy), at, left)); c->mouseUp (mouseAt (*c, at.translated (0, dy), at, left)); commit(); return true;
    };
    report (p.undoDepth() == 0 && p.redoDepth() == 0, "a fresh window has nothing to take back (%d / %d)", p.undoDepth(), p.redoDepth());
    w.set ("cutoff", 900.0f); w.set ("resonance", 0.2f); commit();
    report (p.undoDepth() == 0, "values that move without a gesture (host automation) are no steps (%d)", p.undoDepth());
    drag ("cutoff", -40.0f); const float turned = value ("cutoff");
    report (turned > 901.0f && p.undoDepth() == 1, "one drag on a knob is one step (%.0f Hz, %d step(s))", turned, p.undoDepth());
    w.set ("resonance", 0.6f); commit();                                        // automation meanwhile
    p.undo();
    report (std::abs (value ("cutoff") - 900.0f) < 0.5f && std::abs (value ("resonance") - 0.6f) < 0.001f, "undo takes back the knob (%.0f Hz) and leaves the automation alone (%.2f)", value ("cutoff"), value ("resonance"));
    w.set ("resonance", 0.4f); commit();
    report (p.redoDepth() == 1 && p.redo() && std::abs (value ("cutoff") - turned) < 0.5f && std::abs (value ("resonance") - 0.4f) < 0.001f, "automation does not clear redo, redo brings the knob again (%.0f Hz)", value ("cutoff"));
    // a click that changes nothing
    p.undo(); if (auto* c = showing (*w.ed, "cutoff")) { c->mouseDown (mouseAt (*c, { 20, 20 }, { 20, 20 }, left)); c->mouseUp (mouseAt (*c, { 20, 20 }, { 20, 20 }, left)); commit(); }
    report (p.redoDepth() == 1, "a click that changes nothing leaves redo alone (%d)", p.redoDepth());
    drag ("resonance", -20.0f); report (p.redoDepth() == 0, "a new step clears redo (%d)", p.redoDepth());
    // a preset chosen in the window: parameters and name in one step
    const auto before = everything (p); const int program = p.getCurrentProgram();
    p.chooseProgram (3 + 136); const auto chosen = everything (p);
    report (p.getCurrentProgram() == 3 + 136 && differing (before, chosen) > 5, "a preset chosen (%d values)", differing (before, chosen));
    p.undo(); report (p.getCurrentProgram() == program && differing (before, everything (p)) == 0, "undo: program %d again, %d value(s) differ", p.getCurrentProgram(), differing (before, everything (p)));
    p.redo(); report (p.getCurrentProgram() == 3 + 136 && differing (chosen, everything (p)) == 0, "redo: exactly the preset again (%d differ)", differing (chosen, everything (p)));
    const int depth = p.undoDepth(); p.setCurrentProgram (3 + 20); commit();
    report (p.undoDepth() == depth, "a program change by the host is no step (%d -> %d)", depth, p.undoDepth());
    // effects: several values, one step
    const auto dry = everything (p); p.pickEffect (2, wts::fxCrush); const auto crushed = everything (p);
    report (differing (dry, crushed) >= 2, "an effect picked (%d values)", differing (dry, crushed));
    const int steps = p.undoDepth(); p.undo(); report (differing (dry, everything (p)) == 0 && p.undoDepth() == steps - 1, "one undo takes all of it back (%d differ)", differing (dry, everything (p)));
    p.redo(); report (differing (crushed, everything (p)) == 0, "redo sets the effect again (%d differ)", differing (crushed, everything (p)));
    // dice, a knob, effects: one order in time, there and back
    std::vector<std::vector<float>> states { everything (p) };
    p.diceLevel = false; p.diceSeed (7); p.diceSmart(); states.push_back (everything (p)); w.picture (kWave);
    drag ("cutoff", -30.0f); states.push_back (everything (p));
    p.loadEffects (wts::fxSetOf (wts::kFxTemplates[3])); states.push_back (everything (p));
    p.diceMutate(); states.push_back (everything (p));
    bool back = true; for (int k = 3; k >= 0; --k) { back = p.undo() && back; back = differing (states[(size_t) k], everything (p)) == 0 && back; }
    report (back, "dice, knob, effect template, dice: four times undo, each state exactly");
    bool fwd = true; for (int k = 1; k <= 4; ++k) { fwd = p.redo() && fwd; fwd = differing (states[(size_t) k], everything (p)) == 0 && fwd; }
    report (fwd, "and four times redo");
    // the level that the dice sets later is no step of its own and stays with its roll
    p.diceLevel = true; p.diceLevelInBackground = true; drag ("resonance", -15.0f);
    const float trim0 = value ("out_trim"); p.diceMutate(); const int rolled = p.undoDepth();
    for (int i = 0; i < 2000 && p.diceLevelPending(); ++i) { juce::Thread::sleep (10); p.diceLevelPoll(); }
    commit(); const float trim1 = value ("out_trim");
    report (! p.diceLevelPending() && p.undoDepth() == rolled, "the level arrives later (%.2f -> %.2f dB) and makes no step (%d -> %d)", trim0, trim1, rolled, p.undoDepth());
    p.undo(); report (std::abs (value ("out_trim") - trim0) < 0.01f, "undo of the roll takes its level back as well (%.2f dB)", value ("out_trim"));
    p.redo(); report (std::abs (value ("out_trim") - trim1) < 0.01f && ! p.diceLevelPending(), "redo brings it without measuring again (%.2f dB)", value ("out_trim"));
    p.diceLevelInBackground = false; p.diceLevel = false;
    // sounds and room are no parameters
    if (p.library().entries().size() >= 2)
    {
        const auto& all = p.library().entries(); const auto s0 = p.soundSlot (0).key; p.pickSound (0, all[0].id); p.pickSound (0, all[1].id);
        p.undo(); report (p.soundSlot (0).key == juce::String (all[0].id), "undo: the sound before"); p.undo(); report (p.soundSlot (0).key == s0, "undo again: no sound, as at the start");
        p.redo(); p.redo(); report (p.soundSlot (0).key == juce::String (all[1].id), "two times redo: the second sound");
        const auto r0 = p.room().key; p.chooseRoomSound (all[0].id); p.undo(); report (p.room().key == r0, "a room chosen and taken back"); p.redo(); report (p.room().key == juce::String (all[0].id), "and brought again");
    }
    else std::printf ("  [info] no sound library here: sounds and room are not checked\n");
    // at least 50 steps
    for (int i = 0; i < 60; ++i) drag (i % 2 ? "cutoff" : "resonance", i % 4 < 2 ? -6.0f : 6.0f);
    report (p.undoDepth() >= 60, "60 drags: %d steps", p.undoDepth());
    // a loaded project empties it
    juce::MemoryBlock state; p.getStateInformation (state); p.setStateInformation (state.getData(), (int) state.getSize()); commit();
    report (p.undoDepth() == 0 && p.redoDepth() == 0 && ! p.undo(), "after loading a project there is nothing to take back (%d / %d)", p.undoDepth(), p.redoDepth());
    // the window closes in the middle of a drag
    if (auto* c = showing (*w.ed, "cutoff")) { c->mouseDown (mouseAt (*c, { 20, 20 }, { 20, 20 }, left)); c->mouseDrag (mouseAt (*c, { 20, -10 }, { 20, 20 }, left)); }
    w.ed.reset(); report (p.undoDepth() == 1, "window closed in the middle of a drag: the step is there (%d)", p.undoDepth());
}

// ------------------------------------------------ B4: finding presets
static void findPresets()
{
    Window w; auto& p = *w.p; const auto before = wts::finder::Favourites::file();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts_fix_fav", ""); wts::finder::Favourites::file() = dir.getChildFile ("presets.txt");
    auto find = [&] (const juce::String& word, bool favOnly)
    {
        return wts::finder::search (p.getNumPrograms(), [&] (int i) { return p.getProgramName (i); }, [&] (int i) { return p.programCategory (i); }, [] (int c) { return juce::String (juce::CharPointer_UTF8 (wts::kPresetCategories[c])); }, word, favOnly, wts::finder::Favourites::read(), wts::kArchiveCategory);
    };
    const auto a = find (juce::String (juce::CharPointer_UTF8 ("K\xc3\xb6rn")), false), b = find ("Koern", false), c = find ("korn", false);
    report (! a.empty() && a == b && b == c, "three ways to write it find the same (%d, %d, %d)", (int) a.size(), (int) b.size(), (int) c.size());
    const auto all = find ("a", false); bool sorted = true, seenOld = false; int old = 0;
    for (int i : all) { const bool o = p.programCategory (i) == wts::kArchiveCategory; old += o; sorted = sorted && ! (seenOld && ! o); seenOld = seenOld || o; }
    report (old > 0 && sorted, "%d hits, the %d from the archive stand at the end", (int) all.size(), old);
    // favourites: by program number, two instances do not overwrite each other
    wts::finder::Favourites::set (7, p.getProgramName (7), true); const auto mine = wts::finder::Favourites::read();
    { juce::StringArray l; l.add ("9\tvon der anderen Instanz"); l.add ("7\tx"); wts::finder::Favourites::file().replaceWithText (l.joinIntoString ("\n")); }
    wts::finder::Favourites::set (11, p.getProgramName (11), true);
    report (wts::finder::Favourites::read() == std::set<int> { 7, 9, 11 }, "a favourite written by another instance stays");
    report (find ({}, true) == std::vector<int> { 7, 9, 11 }, "the list of favourites");
    wts::finder::Favourites::set (9, {}, false); report (wts::finder::Favourites::read() == std::set<int> { 7, 11 }, "taken out again");
    // the page: a search word, a tile, the star
    w.ed.reset(); p.uiPage.store (2); w.ed.reset (p.createEditor()); w.ed->setSize (960, 600); w.picture (kWave);
    auto* box = dynamic_cast<juce::TextEditor*> (showing (*w.ed, "presetSearch"));
    if (box != nullptr)
    {
        box->setText ("Korntakt", true); auto* page = box->getParentComponent();
        auto click = [&] (juce::Point<float> at) { page->mouseDown (mouseAt (*page, at, at, juce::ModifierKeys::leftButtonModifier)); };
        click ({ 150, 120 }); report (p.getProgramName (p.getCurrentProgram()) == "ARP Korntakt", "search, then the first tile: %s", p.getProgramName (p.getCurrentProgram()).toRawUTF8());
        click ({ 52, 120 }); report (wts::finder::Favourites::read().count (p.getCurrentProgram()) == 1, "its star makes it a favourite");
        click ({ 52, 120 }); report (wts::finder::Favourites::read().count (p.getCurrentProgram()) == 0, "and takes it out again");
        if (const auto shot = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_SCREENSHOT_DIR", {}); shot.isNotEmpty())
        {
            box->setText ("pad", true); click ({ 52, 120 }); click ({ 52, 196 }); w.picture (kWave);
            const auto image = w.ed->createComponentSnapshot (w.ed->getLocalBounds(), true, 2.0f); juce::File out (juce::File (shot).getChildFile ("suche.png")); out.deleteFile(); juce::FileOutputStream stream (out); juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
    else report (false, "no search field on the preset page");
    w.ed.reset(); wts::finder::Favourites::file() = before; dir.deleteRecursively();
}

// Findings of the independent check of this order
static void reviewed()
{
    constexpr int left = juce::ModifierKeys::leftButtonModifier;
    {   // a displaced recording brought back by undo has to survive saving and loading
        Window w; auto& p = *w.p; const auto& all = p.library().entries();
        if (all.empty()) std::printf ("  [info] no sound library here: recordings are not checked\n");
        else
        {
            auto sound = p.library().load (all[0].id);
            for (int i = 0; i < 4; ++i) p.addRecording (0, "Take " + juce::String (i), sound);
            p.addRecording (1, "Other", sound); p.addRecording (0, "Take 4", sound);
            for (int i = 0; i < 4; ++i) p.undo();
            const auto name = p.soundSlot (0).name; juce::MemoryBlock state; p.getStateInformation (state); p.setStateInformation (state.getData(), (int) state.getSize());
            report ((int) p.recordings().size() <= WTSynthProcessor::kMaxRecordings && p.soundSlot (0).name == name && ! p.soundSlot (0).missing() && ! p.soundSlot (1).missing(), "undo brings back a displaced recording: it is still there after saving and loading (%s, missing %d)", name.toRawUTF8(), (int) p.soundSlot (0).missing());
        }
    }
    {
        Window w; auto& p = *w.p; w.picture (kWave);
        auto commit = [&] { ((juce::Timer&) p).timerCallback(); };
        auto* c = showing (*w.ed, "cutoff"); auto value = [&] { auto* q = p.apvts.getParameter ("cutoff"); return q->convertFrom0to1 (q->getValue()); };
        auto gesture = [&] (float dy, bool automation)
        {
            const juce::Point<float> at { 20, 20 }, to = at.translated (0, dy);
            c->mouseDown (mouseAt (*c, at, at, left)); if (dy != 0.0f) c->mouseDrag (mouseAt (*c, to, at, left)); if (automation) w.set ("cutoff", 3000.0f);
            c->mouseUp (mouseAt (*c, to, at, left)); static_cast<WTSynthEditor&> (*w.ed).mouseUp (mouseAt (*c, to, at, left)); commit();
        };
        w.set ("cutoff", 500.0f); w.set ("resonance", 0.2f); commit(); w.set ("resonance", 0.5f);
        gesture (-30.0f, false); p.undo(); const int redo = p.redoDepth();
        gesture (0.0f, true);                                                     // held still while the host moves the value
        report (p.undoDepth() == 0 && p.redoDepth() == redo && std::abs (value() - 3000.0f) < 1.0f, "a click without a movement on an automated knob is no step (%d / %d, %.0f Hz)", p.undoDepth(), p.redoDepth(), value());
        p.undoMergeMs = 450.0; gesture (-10.0f, false); gesture (-10.0f, false);
        report (p.undoDepth() == 2, "two drags on the same knob right after each other are two steps (%d)", p.undoDepth());
    }
    {   // the window closes in the middle of a drag: the host gets the end of the gesture
        struct Count final : juce::AudioProcessorParameter::Listener { int open = 0; void parameterValueChanged (int, float) override {} void parameterGestureChanged (int, bool b) override { open += b ? 1 : -1; } } count;
        Window w; auto* q = w.p->apvts.getParameter ("cutoff"); q->addListener (&count); w.picture (kWave);
        auto* c = showing (*w.ed, "cutoff"); c->mouseDown (mouseAt (*c, { 20, 20 }, { 20, 20 }, left)); c->mouseDrag (mouseAt (*c, { 20, -10 }, { 20, 20 }, left)); w.ed.reset();
        report (count.open == 0, "window closed in the middle of a drag: the host gesture is ended (%d open)", count.open); q->removeListener (&count);
    }
}
struct Part { void (*run)(); };
static const Part parts[] = { { arpTempo }, { melodyTempo }, { wobble }, { jumpsAndLoops }, { bassRates }, { sendDucking }, { aaSwitch }, { frozenHall }, { reportedTail }, { topPictures }, { fineAndTyped }, { history }, { findPresets }, { reviewed }, { emptyBlocks } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
