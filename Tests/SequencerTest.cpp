#include "Sequencer.h"
#include "MidiExport.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>
#include <vector>
using namespace wts;
static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { ++fails; std::printf ("FAIL %s:%d ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

using Ev = std::tuple<long, int, int, int>;   // absolute sample, status, d1, d2

static std::vector<Ev> run (PatternExchange& ex, int block, long total, double bpm, float build, bool randomBlocks, long swapAt = -1, const GenPattern* swapTo = nullptr)
{
    Sequencer seq; std::vector<Ev> evs; SeqEvent out[256];
    const double sr = 48000.0, spq = sr * 60.0 / bpm; long pos = 0; unsigned r = 12345;
    while (pos < total)
    {
        int n = block;
        if (randomBlocks) { r = r * 1664525u + 1013904223u; n = 1 + (int) ((r >> 8) % 1500u); }
        if (swapTo && pos >= swapAt) { ex.writeSlot() = *swapTo; ex.publish(); swapTo = nullptr; }
        const int c = seq.process (ex, true, true, true, (double) pos / spq, bpm, sr, n, build, out, 256);
        for (int i = 0; i < c; ++i) if (pos + out[i].sample < total) evs.emplace_back (pos + out[i].sample, out[i].data[0], out[i].data[1], out[i].data[2]);
        pos += n;
    }
    return evs;
}

int main()
{
    std::printf ("profiles: %d\n", numProfiles());
    for (int prof = 0; prof < numProfiles(); ++prof)
    {
        PatternExchange ex; ex.writeSlot() = makePattern (prof, 7 + prof, 1234); ex.publish();
        const long total = 48000 * 20;
        const auto ref = run (ex, 512, total, 133.0, 1.0f, false);
        CHECK (! ref.empty(), "profile %d: no events", prof);
        for (int b : { 1, 17, 64, 480, 1000, 4096 })
        {
            PatternExchange e2; e2.writeSlot() = makePattern (prof, 7 + prof, 1234); e2.publish();
            CHECK (run (e2, b, total, 133.0, 1.0f, false) == ref, "profile %d block %d differs", prof, b);
        }
        PatternExchange e3; e3.writeSlot() = makePattern (prof, 7 + prof, 1234); e3.publish();
        CHECK (run (e3, 1, total, 133.0, 1.0f, true) == ref, "profile %d random blocks differ", prof);

        // every note-on is followed by a note-off for the same note (count balance at end, allowing the last loop's tail)
        std::map<int, int> open; int maxOpen = 0;
        for (auto& [t, st, d1, d2] : ref) { (void) t; (void) d2; if (st == 0x90) ++open[d1]; else if (st == 0x80) --open[d1]; int o = 0; for (auto& kv : open) o += kv.second; if (o > maxOpen) maxOpen = o; }
        for (auto& kv : open) CHECK (kv.second >= 0 && kv.second <= 1, "profile %d note %d open=%d", prof, kv.first, kv.second);
        CHECK (maxOpen <= 12, "profile %d too many open notes %d", prof, maxOpen);
        // events in time order
        for (size_t i = 1; i < ref.size(); ++i) CHECK (std::get<0> (ref[i]) >= std::get<0> (ref[i - 1]), "unsorted");
    }
    // automatic build-up: ramp over the position, identical for every block size; first loop (0..0.38) has no bass/melody, later loops do
    {
        GenSettings gs; gs.profile = 0; gs.rs = 5; gs.ts = 9;
        auto runAuto = [&] (int block, bool rnd)
        {
            PatternExchange ex; ex.writeSlot() = makePattern (gs); ex.publish();
            Sequencer seq; std::vector<Ev> evs; SeqEvent out[256];
            const double sr = 48000.0, bpm = 120.0, spq = sr * 60.0 / bpm; long pos = 0, total = 48000 * 40; unsigned r = 99;
            while (pos < total)
            {
                int n = block; if (rnd) { r = r * 1664525u + 1013904223u; n = 1 + (int) ((r >> 8) % 1500u); }
                const int c = seq.process (ex, true, true, true, (double) pos / spq, bpm, sr, n, 0.0f, out, 256, true);
                for (int i = 0; i < c; ++i) if (pos + out[i].sample < total) evs.emplace_back (pos + out[i].sample, out[i].data[0], out[i].data[1], out[i].data[2]);
                pos += n;
            }
            return evs;
        };
        const auto ref = runAuto (512, false);
        CHECK (runAuto (17, false) == ref && runAuto (1000, false) == ref && runAuto (1, true) == ref, "auto build-up: events identical for block sizes 17/1000 and random blocks");
        const long loopSamples = 48000L * 60 / 120 * (long) (makePattern (gs).len / 4);     // one loop at 120 BPM
        long firstNote = -1; for (auto& [t, st, d1, d2] : ref) { (void) d1; (void) d2; if (st == 0x90) { firstNote = t; break; } }
        CHECK (firstNote >= 0 && firstNote > loopSamples, "auto build-up starts silent (first note at sample %ld, loop %ld samples; bass enters at 0.38 of the 4-loop ramp)", firstNote, loopSamples);
        std::printf ("auto build-up: first note at %.2f s, ramp ends after 4 loops\n", (double) firstNote / 48000.0);
        CHECK (std::abs (Sequencer::autoBuildAt (0.0, 64)) < 1e-6 && std::abs (Sequencer::autoBuildAt (16.0 * 4.0, 64) - 1.0f) < 1e-6 && Sequencer::autoBuildAt (16.0 * 5.0, 64) == 1.0f && Sequencer::autoBuildAt (16.0 * 6.0, 64) == 0.0f, "autoBuildAt: 0 at start, 1 after 4 loops, holds, wraps after 6 loops");
    }
    // key / scale / source change the notes, hold overrides the note length
    {
        GenSettings a; a.profile = 1; a.rs = 3; a.ts = 4; GenSettings b = a; b.root = (makePattern (a).root + 5) % 12;
        const auto pa = makePattern (a), pb = makePattern (b);
        bool diff = false; for (int i = 0; i < pa.len; ++i) diff |= pa.steps[i].pitch != pb.steps[i].pitch;
        CHECK (diff && pb.root == b.root, "other key gives other pitches");
        GenSettings c = a; c.source = 1; GenSettings d = a; d.source = 4;
        CHECK (! generatorNumber (c).empty() && generatorNumber (c) != generatorNumber (d) && generatorNumber (a).empty(), "number sources differ; formula mode has no number");
        GenSettings e = a; e.hold = 0.9f; double l0 = 0, l1 = 0; const auto pe = makePattern (e);
        for (int i = 0; i < pa.len; ++i) { l0 += pa.steps[i].lenSteps; l1 += pe.steps[i].lenSteps; }
        CHECK (l1 >= l0, "hold slider lengthens notes (sum %.1f -> %.1f steps)", l0, l1);
        CHECK (makePattern (a).steps[0].pitch == makePattern (a).steps[0].pitch, "deterministic");
    }
    // build-up gating: melody only at >= 0.55
    { PatternExchange ex; ex.writeSlot() = makePattern (0, 3, 99); ex.publish();
      CHECK (run (ex, 256, 48000 * 8, 120.0, 0.3f, false).empty(), "buildup 0.3 should be silent"); }
    // stop: transport stops -> all notes released
    { PatternExchange ex; ex.writeSlot() = makePattern (0, 3, 99); ex.publish(); Sequencer s; SeqEvent o[256]; int on = 0, off = 0;
      for (int i = 0; i < 400; ++i) { int c = s.process (ex, true, true, true, i * 0.1, 120.0, 48000.0, 3000, 1.0f, o, 256); for (int k = 0; k < c; ++k) { on += o[k].data[0] == 0x90; off += o[k].data[0] == 0x80; } }
      int c = s.process (ex, true, false, true, 40.0, 120.0, 48000.0, 512, 1.0f, o, 256); for (int k = 0; k < c; ++k) { on += o[k].data[0] == 0x90; off += o[k].data[0] == 0x80; }
      CHECK (on == off, "after stop on=%d off=%d", on, off); }
    // pattern swap mid-run: the same result for every block size
    { GenPattern a = makePattern (1, 5, 5), b = makePattern (2, 6, 6);
      auto go = [&] (int blk) { PatternExchange ex; ex.writeSlot() = a; ex.publish(); return run (ex, blk, 48000 * 12, 128.0, 1.0f, false, 48000 * 5, &b); };
      const auto r1 = go (512);
      CHECK (! r1.empty(), "swap empty");
      // The swap time is quantised to block starts in this harness, so only check that every block size is self-consistent and balanced.
      for (int blk : { 64, 480 }) { auto r2 = go (blk); int on = 0, off = 0; for (auto& e : r2) { on += std::get<1> (e) == 0x90; off += std::get<1> (e) == 0x80; } CHECK (off <= on && on - off <= 12, "swap balance %d", blk); } }
    // bass rhythm per profile type: drone 1 / long 2 / offbeat 4 notes per bar (bass = velocity 100), accent notes = velocity 120
    for (int prof = 0; prof < numProfiles(); ++prof)
    {
        GenPattern g = makePattern (prof, 3 + prof, 99);
        const double bpm = 120.0, spq = 48000.0 * 60.0 / bpm; const long total = (long) (g.len * 0.25 * spq);   // exactly one loop
        PatternExchange ex; ex.writeSlot() = g; ex.publish();
        const auto evs = run (ex, 512, total, bpm, 1.0f, false);
        int bassOn = 0, accOn = 0; for (auto& [t, st, d1, d2] : evs) { (void) t; (void) d1; if (st == 0x90 && d2 == 100) ++bassOn; if (st == 0x90 && d2 == 120) ++accOn; }
        const int per = g.bassType == 2 ? 4 : (g.bassType == 1 ? 2 : 1);
        CHECK (bassOn == per * g.bars, "profile %d bass type %d: %d bass notes in %d bars (expected %d)", prof, g.bassType, bassOn, g.bars, per * g.bars);
        int accSteps = 0; for (int s = 0; s < g.len; ++s) accSteps += g.steps[s].on && g.steps[s].acc;
        CHECK (accOn == accSteps, "profile %d accent notes %d vs accented steps %d", prof, accOn, accSteps);
        std::printf ("  profile %d bass type %d: %d bass notes / %d bars, %d accents\n", prof, g.bassType, bassOn, g.bars, accOn);
    }
    // MIDI export: the file holds exactly the notes the sequencer plays, parsed back from the bytes
    for (int prof = 0; prof < numProfiles(); ++prof)
    {
        const GenPattern g = makePattern (prof, 4 + prof, 77);
        std::vector<MidiNote> notes;
        const auto f = exportMidiFile (g, 1.0f, false, 2, g.bpmHint, "test", &notes);
        CHECK (f.size() > 40 && f[0] == 'M' && f[1] == 'T' && f[2] == 'h' && f[3] == 'd' && f[9] == 0 && f[11] == 1 && f[12] == 0x03 && f[13] == 0xC0, "profile %d: bad header", prof);
        CHECK (f[14] == 'M' && f[15] == 'T' && f[16] == 'r' && f[17] == 'k', "profile %d: no track chunk", prof);
        const size_t len = ((size_t) f[18] << 24) | ((size_t) f[19] << 16) | ((size_t) f[20] << 8) | f[21];
        CHECK (22 + len == f.size(), "profile %d: track length %zu vs file %zu", prof, len, f.size());
        CHECK (f[f.size() - 3] == 0xFF && f[f.size() - 2] == 0x2F && f[f.size() - 1] == 0x00, "profile %d: no end-of-track", prof);
        // parse the track
        size_t i = 22; long long t = 0; int on = 0, off = 0, depth[128] {}; bool bal = true; long long lastNoteOff = 0; std::vector<std::pair<long long, int>> parsedOn;
        while (i < f.size())
        {
            long long dv = 0; while (f[i] & 0x80) dv = (dv << 7) | (f[i++] & 0x7F); dv = (dv << 7) | f[i++]; t += dv;
            const int st = f[i++];
            if (st == 0xFF) { const int ty = f[i++]; const int l = f[i++]; i += (size_t) l; (void) ty; }
            else if ((st & 0xF0) == 0x90) { ++on; ++depth[f[i] & 0x7F]; parsedOn.push_back ({ t, f[i] }); i += 2; }
            else if ((st & 0xF0) == 0x80) { ++off; if (--depth[f[i] & 0x7F] < 0) bal = false; lastNoteOff = t; i += 2; }
            else { CHECK (false, "profile %d: unexpected status %02x", prof, st); break; }
        }
        CHECK (on == off && on == (int) notes.size() && bal, "profile %d: %d note-ons, %d note-offs, %zu notes", prof, on, off, notes.size());
        CHECK (on > 8, "profile %d: only %d notes exported", prof, on);
        const long long endTick = (long long) std::llround (2.0 * g.len * 0.25 * 960.0);
        CHECK (lastNoteOff <= endTick && t == endTick, "profile %d: ends at %lld (expected %lld), last off %lld", prof, t, endTick, lastNoteOff);
        for (auto& n : notes) CHECK (n.offTick > n.onTick && n.note >= 0 && n.note < 128 && n.velocity > 0, "profile %d: bad note", prof);
        // the same notes as the live sequencer produces over the same 2 loops
        PatternExchange ex; ex.writeSlot() = g; ex.publish();
        const long long totalS = (long long) std::llround (2.0 * g.len * 0.25 * 24000.0);
        const auto live = run (ex, 512, (long) totalS, 120.0, 1.0f, false);
        int liveOn = 0; for (auto& e : live) liveOn += std::get<1> (e) == 0x90;
        CHECK (liveOn == on, "profile %d: live sequencer %d notes vs file %d", prof, liveOn, on);
        std::printf ("  profile %d: midi export %d notes, %zu bytes\n", prof, on, f.size());
    }
    // a lower build-up exports fewer notes than a full one
    { const GenPattern g = makePattern (0, 9, 9); std::vector<MidiNote> lo, hi; exportMidiFile (g, 0.5f, false, 1, 120, "a", &lo); exportMidiFile (g, 1.0f, false, 1, 120, "a", &hi);
      CHECK (lo.size() < hi.size(), "build-up 0.5 exports %zu notes, 1.0 exports %zu", lo.size(), hi.size()); }
    std::printf ("%s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}
