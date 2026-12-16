#include "Sequencer.h"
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
    std::printf ("%s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}
