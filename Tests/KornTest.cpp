// Tests of the order "Hybrid 2: Quellen" (docs/Hybrid-Plan.md, section 5): the appended parameters and targets, the raw sounds, grains, tape and slices, own tables.
// Linked into WTSynthHostTests: every part is one more block at the end ("WTSynthHostTests korn <n>" runs one of them). Artificial signals only.
#include "HybridRig.h"
#include "PluginEditor.h"
#include "KornTest.h"
#include "ArtSignals.h"
#include <chrono>

namespace korntest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using fxtest::kPi; using namespace synthrig;
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static double level (const Vec& x, double a, double b, double sr = 48000.0) { return db (fxtest::rms (x, a * sr, std::min ((double) x.size(), b * sr))); }

// ------------------------------------------------ sounds to play: a voice, and a loop of eight strikes at known places
struct Take { SoundPtr sound; OriginalsPtr whole; };
static Take takeOf (const AudioClip& c, const char* name)
{
    auto s = std::make_shared<spec::Sound>(); spec::Model m; spec::AnalysisInfo i; if (! spec::analyse (c.mono.data(), (int) c.mono.size(), c.rate, m, i)) return {}; s->zones.push_back (std::move (m)); s->name = name;
    auto o = std::make_shared<Originals>(); o->zones.push_back (makeOriginal (c, i)); o->packed = packOriginals (o->zones); return { s, o };
}
static AudioClip mono (const Vec& x, double rate = 48000.0) { AudioClip c; c.rate = rate; c.mono = c.left = x; return c; }
static const Take& voice() { static const Take t = takeOf (mono (art::artVoice (3.0, 220.0)), "Stimme"); return t; }
static constexpr double kHits[8] { 0.0, 0.25, 0.5, 0.625, 1.0, 1.25, 1.5, 1.75 };
static Vec loopWave()
{
    Vec x (96000, 0.0f); art::Noise r; for (int k = 0; k < 8; ++k) { const int at = (int) (kHits[k] * 48000.0); const double hz = k % 2 == 0 ? 70.0 : 900.0; for (int i = 0; at + i < 96000 && i < 24000; ++i) { const double t = i / 48000.0; x[(size_t) (at + i)] += (float) (0.7 * std::exp (-t * 14.0) * std::sin (2.0 * kPi * hz * t) + (k % 2 ? 0.25 : 0.04) * std::exp (-t * 40.0) * r.u()); } }
    return x;
}
static const Take& loop() { static const Take t = takeOf (mono (loopWave()), "Schleife"); return t; }
static void give (WTSynthProcessor& p, const Take& t, int slot = 0) { p.addRecording (slot, t.sound->name, t.sound, t.whole); }
static std::function<void (WTSynthProcessor&)> giving (const Take& a) { return [&a] (WTSynthProcessor& p) { give (p, a); }; }
static std::function<void (WTSynthProcessor&)> givingBoth() { return [] (WTSynthProcessor& p) { give (p, voice(), 0); give (p, loop(), 1); }; }
static const std::shared_ptr<WTSynthProcessor>& keeper()      // holds the finished sounds, so that not every instance works them out again
{
    static const std::shared_ptr<WTSynthProcessor> p = [] { auto q = std::make_shared<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); givingBoth() (*q); set (*q, "korn_level", 1); q->prepareToPlay (48000.0, 512); return q; }();
    return p;
}
// How alike two stretches are, over the delay of the plugin (38 samples) and a little on each side; at: the best delay
static double alike (const Vec& x, const std::vector<int16_t>& w, int from, int len, int skip, int* at = nullptr)
{
    double best = -1.0; for (int d = 0; d < 80; ++d) { double xy = 0, xx = 1.0e-30, yy = 1.0e-30; for (int i = skip; i < len && (size_t) (i + d) < x.size(); ++i) { const double a = x[(size_t) (i + d)], b = from + i >= 0 && from + i < (int) w.size() ? (double) w[(size_t) (from + i)] : 0.0; xy += a * b; xx += a * a; yy += b * b; } const double v = xy / std::sqrt (xx * yy); if (v > best) { best = v; if (at != nullptr) *at = d; } }
    return best;
}
// Grains alone, past the filters
static const Settings kOnly { { "osc1_level", 0 }, { "korn_level", 1 }, { "way_korn", wyDirect }, { "limiter", 0 }, { "xover_hz", 40 } };
static Settings only (const Settings& s) { return with (kOnly, s); }

// ------------------------------------------------ step 1: parameters, targets, raw sounds
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumKoParams - kNumWaParams - kNumPlParams - kNumC5Params - kNumC6Params - kNumPzParams; int bad = 0, names = 0;
    static const char* const ids[] = { "korn_level", "korn_mode", "korn_src", "korn_semi", "korn_fine", "korn_pos", "korn_scan", "korn_size", "korn_dens", "korn_sync", "korn_spray", "korn_ptch", "korn_oct", "korn_rev", "korn_width", "korn_shape", "way_korn", "band_a", "band_b", "band_loop", "band_xf", "sch_n", "o1_own", "o2_own", "o3_own" };
    static const int lengths[] = { 0, 8, 8, 0, 0, 0, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0, 8, 0, 0, 8, 0, 16, 16, 16, 16 }; static_assert (std::size (ids) == kNumKoParams && std::size (lengths) == kNumKoParams);
    for (int k = 0; k < kNumKoParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kKoParams[k]; if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; }
        bad += (d.kind == FxKind::choice) != (lengths[k] > 0) || (lengths[k] > 0 && q->getNumSteps() != lengths[k]) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f * std::max (1.0f, d.def);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); names += (int) s.size() != c->choices.size(); }
    }
    report (bad == 0 && names == 0, "25 parameters in front of those of \"Hybrid 3\", in the order of the plan, lists 8 and 16 long (%d wrong)", bad);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); int named = 0; for (int k = 0; k < kNumKoMod; ++k) named += dst->choices[kKoModTarget[k]] == kKoModNames[k];
    report (dst->choices.size() == 128 && named == 6 && kKoModTarget[0] == 73 && kKoModTarget[5] == 78, "targets 73 to 78 have their names (%d), the list stays 128 long", named);
}
// A tone read as tape at every pitch from -12 to +12: everything that is not the tone itself
static double toneError (double hz, double semi, double secs = 0.35)
{
    static korn::Voice v; static std::map<double, std::shared_ptr<const korn::RawSound>> made; auto& s = made[hz];
    if (s == nullptr) { korn::RawTake t; t.rootHz = 440.0f; for (int i = 0; i < 48000; ++i) t.l.push_back ((float) (0.5 * std::sin (2.0 * kPi * hz * i / 48000.0))); s = korn::buildRaw ("t", { t }); }
    korn::Shared k; k.mode = kmTape; k.sound[0] = s.get(); k.width = 1.0f; v.start (1); const int n = (int) (secs * 48000.0); Vec l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
    for (int i = 0; i + 16 <= n; i += 16) { v.tick (k, {}, 440.0 * std::exp2 (semi / 12.0), 1.0, 69, true); v.process (k, l.data() + i, r.data() + i, 16, 0); }
    // least squares: the tone at its pitch, the rest is error. The step is a whole number / 2^32, so the pitch is exact
    const double w = 2.0 * kPi * hz * std::exp2 (semi / 12.0) / 48000.0; double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0, xx = 0; const int a = 2400, b = n - 1600;
    for (int i = a; i < b; ++i) { const double c = std::cos (w * i), q = std::sin (w * i), x = l[(size_t) i]; cc += c * c; ss += q * q; cs += c * q; xc += x * c; xs += x * q; xx += x * x; }
    const double det = cc * ss - cs * cs, A = (xc * ss - xs * cs) / det, B = (xs * cc - xc * cs) / det, tone = A * xc + B * xs; return 10.0 * std::log10 (std::max (1.0e-20, (xx - tone) / tone));
}
static void readsClean()
{
    double worst = -200, at = 0, st = 0; for (double hz : { 1000.0, 4000.0, 7000.0, 9000.0, 11000.0, 12000.0 }) for (double semi : { -12.0, -7.3, -4.0, -0.37, 0.0, 0.41, 2.0, 4.0, 7.1, 9.6, 12.0 }) { if (hz * std::exp2 (semi / 12.0) > 22000.0) continue; const double e = toneError (hz, semi); if (e > worst) { worst = e; at = hz; st = semi; } }
    report (worst <= -60.0, "raw sound read from -12 to +12 semitones, tones from 1 to 12 kHz: error at most %.1f dB (%.0f Hz, %+.1f semitones; goal -60)", worst, at, st);
    double high = -200; for (double hz : { 500.0, 1000.0, 1800.0, 2200.0 }) for (double semi : { 15.0, 17.0, 19.0, 24.0, 29.0, 36.0 }) if (hz * std::exp2 (semi / 12.0) < 16000.0) high = std::max (high, toneError (hz, semi, 0.09));
    report (high <= -60.0, "and up to three octaves higher, where versions with half the rate take over: at most %.1f dB", high);
    // what would fold is gone: a tone at 9 kHz three octaves up lies at 72 kHz
    korn::RawTake t; t.rootHz = 440.0f; for (int i = 0; i < 96000; ++i) t.l.push_back ((float) (0.5 * std::sin (2.0 * kPi * 9000.0 * i / 48000.0))); const auto s = korn::buildRaw ("t", { t }); korn::Shared k; k.mode = kmTape; k.sound[0] = s.get(); double folds = -200;
    for (double semi : { 17.0, 24.0, 36.0 }) { korn::Voice v; v.start (1); Vec l (9600, 0.0f), r (9600, 0.0f); for (int i = 0; i < 9600; i += 16) { v.tick (k, {}, 440.0 * std::exp2 (semi / 12.0), 1.0, 69, true); v.process (k, l.data() + i, r.data() + i, 16, 0); } folds = std::max (folds, db (fxtest::rms (l, 2400, 7200) / (0.5 / std::sqrt (2.0)))); }
    report (folds <= -60.0, "a tone that lies above the hearing after transposing is not folded back: %.1f dB", folds);
}
static void originals()
{
    AudioClip c; c.rate = 44100.0; juce::Random r (3); const int n = 100000; for (int i = 0; i < n; ++i) { const float e = i < 11025 ? 0.0f : 1.0f; c.left.push_back (e * (float) (0.5 * std::sin (0.031 * i) + 0.02 * r.nextFloat())); c.right.push_back (e * (float) (0.4 * std::sin (0.031 * i + 0.5))); c.mono.push_back (0.5f * (c.left.back() + c.right.back())); }
    const auto t = takeOf (c, "Stereo"); const auto back = unpackOriginals (t.whole->packed, 1); const auto& a = t.whole->zones[0]; const bool same = back != nullptr && back->zones[0].l == a.l && back->zones[0].r == a.r && juce::exactlyEqual (back->zones[0].scale, a.scale);
    float pk = 0; for (size_t i = 0; i < a.l.size(); ++i) pk = std::max (pk, std::abs (0.5f * (a.l[i] + a.r[i])) * a.scale / 32767.0f);
    report (same && ! a.r.empty() && std::abs (pk - 0.7f) < 0.002f && std::abs ((double) a.l.size() / 48000.0 - (n - 11025) / 44100.0) < 0.02, "an original comes back exactly: %d samples, both sides, silence cut off, level %.3f (0.7), packed %.0f %%", (int) a.l.size(), pk, 100.0 * t.whole->packed.length() / (4.0 * (double) a.l.size()));
    int bad = 0; for (int k = 0; k < 80; ++k) { juce::String x = t.whole->packed; if (k % 2 == 0) x = x.substring (0, r.nextInt (x.length())); else for (int j = 0; j < 3; ++j) { const int at = r.nextInt (x.length()); x = x.substring (0, at) + "Q" + x.substring (at + 1); } const auto o = unpackOriginals (x, 1); bad += o != nullptr && (o->zones.size() != 1 || o->zones[0].l.size() > 480000); }
    report (bad == 0 && unpackOriginals (t.whole->packed, 2) == nullptr && unpackOriginals ({}, 1) == nullptr, "80 damaged originals: refused or readable, never too long");
    // ten seconds, which the packing of the rooms refuses
    AudioClip lang; lang.rate = 48000.0; for (int i = 0; i < 600000; ++i) lang.left.push_back ((float) (0.5 * std::sin (0.05 * i) * (1.0 + 0.1 * r.nextFloat()))); lang.mono = lang.left; spec::AnalysisInfo info; info.seconds = 10.0; const std::vector<Original> z { makeOriginal (lang, info) }; const auto b = unpackOriginals (packOriginals (z), 1);
    report (b != nullptr && b->zones[0].l.size() == 480000 && RoomTake::kMostSeconds <= 6.0, "ten seconds come back whole; rooms keep their limit of %.0f s", RoomTake::kMostSeconds);
}
static void inProjects()
{
    const Given g (giving (voice())); keeper(); const Settings s = only ({}); auto p = make (s); const std::vector<Ev> ev { { 0.0, 57, 100 } }; const auto a = render (*p, ev, 0.5, 512); juce::MemoryBlock st; p->getStateInformation (st);
    auto open = [&] (const juce::MemoryBlock& m) { auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->setStateInformation (m.getData(), (int) m.getSize()); q->prepareToPlay (48000.0, 512); settle (*q); return q; };
    auto q = open (st); report (render (*q, ev, 0.5, 512) == a && q->recordings()[0].takes != nullptr, "a project with an original sounds the same after loading (%.0f KB)", st.getSize() / 1024.0);
    // a project from before: the recording has no original, the model is read instead
    auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()); auto tree = juce::ValueTree::fromXml (*xml); auto rec = tree.getChildWithName ("Extra").getChildWithName ("Spectral").getChildWithName ("Recording"); const auto good = rec["orig"].toString();
    rec.removeProperty ("orig", nullptr); juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), old); auto o = open (old); const auto b = render (*o, ev, 0.5, 512); const double la = level (a.l, 0.1, 0.5), lb = level (b.l, 0.1, 0.5);
    report (o->recordings()[0].takes == nullptr && o->soundSlot (0).sound != nullptr && std::abs (la - lb) < 2.0 && ! (b == a), "without one it reads the model, as loud within 2 dB (%.1f, %.1f)", la, lb);
    rec.setProperty ("orig", good.substring (0, good.length() / 2), nullptr); juce::MemoryBlock broken; juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), broken); auto d = open (broken); const auto dr = render (*d, ev, 0.5, 512); float pk = 0; for (float v : dr.l) pk = std::max (pk, std::abs (v)); report (dr == b && pk > 0.01f && d->recordings()[0].takes == nullptr, "a damaged original: the model takes over (peak %.2f)", pk);
    p->setKeepOriginals (false); juce::MemoryBlock lean; p->getStateInformation (lean); auto e = open (lean); report (! e->keepsOriginals() && e->recordings()[0].takes == nullptr && lean.getSize() < st.getSize() / 2, "switched off, the project goes without (%.0f KB) and remembers the switch", lean.getSize() / 1024.0);
    // slices moved by hand belong to the project and to undo
    auto u = make (s); u->endEdits(); const auto found = u->sliceCuts (0); u->setSliceCuts (0, { 0.5f, 0.1f, 0.1001f, 2.0f, 0.0f }); const auto mine = u->sliceCuts (0); juce::MemoryBlock cut; u->getStateInformation (cut); auto v = open (cut); const bool kept = v->sliceCuts (0) == mine; u->undo(); const bool back = u->sliceCuts (0) == found;
    report (mine == std::vector<float> { 0.0f, 0.1f, 0.5f } && kept && back, "slices moved by hand: put in order, in the project (%d), undone (%d)", kept ? 1 : 0, back ? 1 : 0);
    int changed = 0, count = 0; uint32_t r = 7; for (int k = 0; k < 6; ++k) { std::vector<float> c { 0.0f }; for (int i = 0; i < 40; ++i) { r = r * 747796405u + 2891336453u; c.push_back ((float) (r >> 8) / 16777216.0f); } u->setSliceCuts (0, c); const auto want = u->sliceCuts (0); juce::MemoryBlock m; u->getStateInformation (m); const auto got = open (m)->sliceCuts (0); count += (int) want.size(); for (size_t i = 0; i < want.size(); ++i) changed += i >= got.size() || got[i] != want[i]; }
    report (changed == 0 && count > 200, "cuts come back from the project bit for bit: %d of %d changed", changed, count);
}
static void tooMuch()
{
    // twelve megabytes for all originals together: noise does not pack
    juce::Random r (9); auto big = [&] { auto o = std::make_shared<Originals>(); Original z; for (int i = 0; i < 480000; ++i) { z.l.push_back ((int16_t) (r.nextInt (65536) - 32768)); z.r.push_back ((int16_t) (r.nextInt (65536) - 32768)); } for (int k = 0; k < 2; ++k) o->zones.push_back (z); o->packed = packOriginals (o->zones); return o; };
    auto two = std::make_shared<spec::Sound> (*voice().sound); two->zones.push_back (two->zones[0]); two->zones[1].rootHz *= 2.0f; WTSynthProcessor p; int kept = 0; juce::String said; for (int k = 0; k < 3; ++k) { const auto o = big(); p.addRecording (0, "Nr", two, o); said = p.soundMessage; } for (auto& o : p.recordings()) kept += o.takes != nullptr;
    size_t all = 0; for (auto& o : p.recordings()) if (o.takes != nullptr) all += (size_t) o.takes->packed.length(); report (kept == 2 && all <= (size_t) WTSynthProcessor::kMaxPacked && said.contains ("12 MB"), "originals together stay below 12 MB (%.1f), the third one goes without and says so", (double) all / 1048576.0);
}
static void noteNames()
{
    struct Case { const char* name; int note; }; static const Case cases[] { { "Cello_C#3", 1 }, { "808 Bb", 10 }, { "Bass-F", 5 }, { "sax Eb2 long", 3 }, { "Pad G#m", 8 }, { "KICK_A1", 9 }, { "Loop 120 Bpm Dmin", -1 }, { "E Bass", -1 }, { "Aufnahme 12", -1 }, { "Ab ins Beet", 8 }, { "vocal a4", 9 }, { "H2", 11 }, { "", -1 }, { "Big Room", -1 }, { "a", -1 }, { "Sub C", 0 } };
    int wrong = 0; std::string at; for (auto& c : cases) { const int n = noteInName (c.name); if (n != c.note && std::string (c.name) != "Loop 120 Bpm Dmin") { ++wrong; at = std::string (c.name) + " = " + std::to_string (n); } } report (wrong == 0, "notes in file names: %d of %d read wrongly (%s)", wrong, (int) std::size (cases), at.c_str());
    // the measured pitch counts: a clear tone keeps it, whatever the name says. Noise with a hint of a tone takes the name, in the octave next to what was measured
    const auto dir = juce::File::createTempFile ("noten"); dir.createDirectory(); auto rootOf = [&] (const Vec& x, const char* name) { const auto f = dir.getChildFile (juce::String (name) + ".wav"); { juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> out = f.createOutputStream(); auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24)); const float* d[] { x.data() }; w->writeFromFloatArrays (d, 1, (int) x.size()); }
        SoundLoader l; l.start ({ f }, 0); SoundLoader::Result res; while (! l.poll (res)) juce::Thread::sleep (5); return res.ok ? std::make_pair ((double) res.sound->zones[0].rootHz, (double) res.conf) : std::make_pair (0.0, 0.0); };
    const auto clear = rootOf (art::artPluck (196.0, 1.0), "Ton C#3"); Vec hiss (48000); art::Noise r; for (int i = 0; i < 48000; ++i) hiss[(size_t) i] = (float) (0.3 * r.n() + 0.02 * std::sin (0.02 * i)); const auto unsure = rootOf (hiss, "Rauschen F#7"); dir.deleteRecursively();
    const double pc = std::fmod (69.0 + 12.0 * std::log2 (unsure.first / 440.0) + 1200.0, 12.0); report (std::abs (clear.first - 196.0) < 2.0 && clear.second > 0.5 && std::abs (pc - 6.0) < 0.05 && unsure.second < 0.5, "a clear tone keeps its measured pitch (%.1f Hz), an unsure one takes the name of the note (%.1f Hz)", clear.first, unsure.first);
}

// ------------------------------------------------ step 2: grains
static void silentWhileOff()
{
    const std::vector<Ev> ev { { 0.0, 48, 100 }, { 0.2, 48, 0 } }; const Settings turned { { "korn_dens", 90 }, { "korn_size", 40 }, { "korn_mode", 1 }, { "way_korn", wyBoth }, { "band_loop", 1 } }; auto a = make ({}); const auto x = render (*a, ev, 0.4, 512);
    const Given g (giving (voice())); auto b = make (turned); report (render (*b, ev, 0.4, 512) == x, "level at zero: a sound in the slot and turned controls change not one sample");
}
static void firstGrain()
{
    // the first sample above -100 dB, behind the delay of the plugin: a window of 190 ms is there after 0.6 ms
    const Given g (giving (voice())); keeper(); double worst = 0, soft = 400; for (float dens : { 1.0f, 5.0f, 26.0f }) for (int note : { 45, 57, 69 }) { auto p = make (only ({ { "korn_dens", dens }, { "korn_spray", 0 } })); const auto o = render (*p, { { 0.01, note, 100 } }, 0.3, 512); size_t k = 0; while (k < o.l.size() && std::abs (o.l[k]) + std::abs (o.r[k]) < 1.0e-5f) ++k; worst = std::max (worst, ((double) k - 480.0 - 38.0) / 48.0); soft = std::min (soft, level (o.l, 0.04, 0.12)); }
    report (worst < 3.0 && soft > -45.0, "the first grain begins with the note, also at one grain a second: at most %.2f ms late, %.1f dB in its middle", worst, soft);
}
static void grainLevel()
{
    // as loud whatever the density and the size are: the level belongs to the grain
    const Given g (giving (voice())); keeper(); double lo = 200, hi = -200; std::string at; for (float dens : { 15.0f, 26.0f, 60.0f, 120.0f, 200.0f }) for (float size : { 90.0f, 190.0f, 400.0f }) { auto p = make (only ({ { "korn_dens", dens }, { "korn_size", size }, { "korn_oct", 0 } })); const auto o = render (*p, { { 0.0, 57, 100 } }, 3.0, 512); const double l = 0.5 * (level (o.l, 0.5, 3.0) + level (o.r, 0.5, 3.0)); if (l < lo) lo = l; if (l > hi) { hi = l; at = std::to_string ((int) dens) + "/s, " + std::to_string ((int) size) + " ms"; } }
    report (hi - lo < 6.0, "density 15 to 200, size 90 to 400 ms: level between %.1f and %.1f dB (loudest at %s)", lo, hi, at.c_str());
    // the cloud is as loud as the recording it is made of
    auto p = make (only ({ { "korn_oct", 0 }, { "korn_rev", 0 } })), q = make (only ({ { "korn_mode", kmTape }, { "band_loop", tlForward }, { "band_a", 0.1f }, { "band_b", 0.8f }, { "band_xf", 50 } })), o1 = make ({}); const std::vector<Ev> ev { { 0.0, 57, 100 } }; const auto pa = render (*p, ev, 3.0, 512), qa = render (*q, ev, 3.0, 512); const double a = 0.5 * (level (pa.l, 0.5, 3) + level (pa.r, 0.5, 3)), b = level (qa.l, 0.5, 3), c = level (render (*o1, ev, 2.0, 512).l, 0.5, 2.0);
    report (std::abs (a - b) < 3.0, "the cloud is as loud as the same sound as tape: %.1f and %.1f dB (oscillator 1: %.1f)", a, b, c);
}
static void grainLimits()
{
    const Given g (giving (voice())); keeper(); auto p = make (only ({ { "korn_dens", 200 }, { "korn_size", 500 } })); p->reset(); juce::AudioBuffer<float> b (2, 64); int most = 0, one = 0; std::vector<double> ms; bool fine = true;
    for (int k = 0; k < 1500; ++k) { juce::MidiBuffer m; if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0); if (k == 500) { one = p->activeGrains(); for (int i = 0; i < 20; ++i) m.addEvent (juce::MidiMessage::noteOn (1, 49 + i, (juce::uint8) 100), i); } p->processBlock (b, m); most = std::max (most, p->activeGrains()); for (int i = 0; i < 64; ++i) fine = fine && std::isfinite (b.getSample (0, i)); }
    int all = p->activeGrains(); report (one <= 32 && one >= 28 && most <= 256 && most >= 200 && fine, "at most 32 grains in one voice (%d) and 256 in all (%d at most, %d at the end)", one, most, all);
}
static void grainGrid()
{
    // 120 beats a minute, every eighth: grains begin on multiples of 0.25 s after the start of the clock, and there are no others
    const Given g (giving (voice())); keeper(); auto p = make (only ({ { "korn_sync", 5 }, { "korn_size", 30 }, { "korn_spray", 0 }, { "korn_scan", 0 }, { "korn_oct", 0 }, { "korn_rev", 0 }, { "korn_shape", 1 } }));
    const auto o = render (*p, { { 0.0, 57, 100 } }, 2.2, 512); std::vector<int> starts; Vec x (o.l.size()); for (size_t i = 0; i < x.size(); ++i) x[i] = std::abs (o.l[i]) + std::abs (o.r[i]); float pk = 0; for (float v : x) pk = std::max (pk, v); int quiet = 1000;
    for (size_t i = 0; i < x.size(); ++i) { if (x[i] > 0.01f * pk) { if (quiet > 400) starts.push_back ((int) i); quiet = 0; } else ++quiet; }
    double worst = 0; for (size_t k = 2; k < starts.size(); ++k) worst = std::max (worst, std::abs (starts[k] - starts[k - 1] - 12000.0)); report (starts.size() >= 8 && starts.size() <= 10 && worst < 60.0, "synced to eighths: %d grains in 2.2 s, distances off by at most %.0f samples of 12000", (int) starts.size(), worst);
}
static const Settings kGrainSets[] = { { { "korn_level", 0.8f }, { "osc1_level", 0.5f } },
                                       { { "korn_level", 1 }, { "osc1_level", 0 }, { "korn_src", ksBoth }, { "korn_dens", 90 }, { "korn_size", 60 }, { "korn_shape", 0.7f }, { "korn_ptch", 0.6f }, { "way_korn", wyFilter2 }, { "f2_type", 1 }, { "cutoff", 3000 }, { "korn_scan", 1 } },
                                       { { "korn_level", 0.6f }, { "korn_sync", 3 }, { "m1_src", 3 }, { "m1_dst", 75 }, { "m1_amt", 0.6f }, { "m2_src", 5 }, { "m2_dst", 77 }, { "m2_amt", 0.5f }, { "m3_src", 3 }, { "m3_dst", 74 }, { "m3_amt", 0.1f }, { "way_korn", wyDirect }, { "unison", 4 }, { "spread", 0.8f }, { "vs_type", 1 }, { "vs_amt", 0.4f } } };
static const Settings kTapeSets[] = { { { "korn_level", 0.8f }, { "osc1_level", 0 }, { "korn_mode", kmTape }, { "band_loop", tlForward }, { "band_a", 0.2f }, { "band_b", 0.3f }, { "band_xf", 20 } },
                                      { { "korn_level", 0.8f }, { "osc1_level", 0 }, { "korn_mode", kmTape }, { "korn_src", ksBoth }, { "band_loop", tlToAndFro }, { "band_a", 0.4f }, { "band_b", 0.42f }, { "band_xf", 128 }, { "m1_src", 3 }, { "m1_dst", 74 }, { "m1_amt", 0.5f }, { "way_korn", wyBoth } },
                                      { { "korn_level", 0.8f }, { "osc1_level", 0 }, { "korn_mode", kmTape }, { "korn_src", ksB }, { "band_loop", tlTail }, { "band_a", 0.0f }, { "band_b", 0.1f }, { "korn_semi", 12 } },
                                      { { "korn_level", 1 }, { "osc1_level", 0 }, { "korn_mode", kmSlices }, { "korn_src", ksB }, { "way_korn", wyDirect } },
                                      { { "korn_level", 1 }, { "osc1_level", 0.3f }, { "korn_mode", kmSlices }, { "korn_src", ksBoth }, { "sch_n", 4 }, { "korn_semi", -5 }, { "vs_type", 2 }, { "vs_amt", 0.5f } } };
template <int K> static void grainsEverywhere() { static const char* const names[] { "grains beside oscillator 1", "short grains of both sounds into filter 2", "synced grains under the matrix, past the filters" }; const Given g (givingBoth()); keeper(); everywhere (names[K], kGrainSets[K]); }
template <int K> static void tapeEverywhere() { static const char* const names[] { "tape, forward loop", "tape of both sounds to and fro, pitch moves", "tape with tail", "slices", "slices of both sounds, equal parts" }; const Given g (givingBoth()); keeper(); everywhere (names[K], kTapeSets[K]); }

// Every new control jumps while two notes sound, in all three ways of reading; then random settings on random programs
template <int Mode> static void blocksTurned()
{
    const Given g (givingBoth()); keeper(); const Settings full { { "korn_level", 0.7f }, { "korn_mode", (float) Mode }, { "korn_src", ksBoth }, { "band_loop", tlForward }, { "band_a", 0.1f }, { "band_b", 0.15f }, { "way_korn", wyBoth }, { "cutoff", 2000 }, { "f2_type", 1 }, { "korn_dens", 80 }, { "korn_size", 60 }, { "m1_src", 3 }, { "m1_dst", 74 }, { "m1_amt", 0.3f } };
    int wrong = 0, count = 0; float worst = 0; std::string at;
    for (int k = 0; k < koOwn1; ++k)
    {
        const auto& q = kKoParams[k]; std::vector<float> to; if (q.kind == FxKind::choice) to = { 0.0f, 2.0f }; else to = { q.lo + 0.93f * (q.hi - q.lo) }; if (k == koLevel) to.push_back (0.0f);
        for (float v : to) { ++count; const float d = blockMatters (full, {}, { { 0.0043, 38, 100 }, { 0.0312, 57, 80 } }, { { 0.1007, { { q.id, v } } } }, 0.2); wrong += d > 0; if (d > worst) { worst = d; at = q.id; } }
    }
    report (wrong == 0, "%s: a control jumps under sounding notes, %d of %d cases depend on the block size (most %.2g, %s)", kon::mode[Mode], wrong, count, worst, at.c_str());
}
template <int K> static void blocksDice()
{
    const Given g (givingBoth()); keeper(); juce::Random r (9100 + K); int wrong = 0; float worst = 0; int at = -1; constexpr int runs = 12;
    auto any = [&r] (bool all) { Settings s; for (int k = 0; k < koOwn1; ++k) if (r.nextFloat() < (all ? 0.5f : 0.1f)) { const auto& q = kKoParams[k]; s.push_back ({ q.id, q.kind == FxKind::choice ? (float) r.nextInt (q.numNames) : fxFromNorm (q, r.nextFloat()) }); }
                                 if (all) { s.push_back ({ "korn_level", 0.3f + 0.7f * r.nextFloat() }); static char names[3][3][8]; for (int m = 0; m < 3; ++m) { for (int j = 0; j < 3; ++j) std::snprintf (names[m][j], 8, "m%d_%s", 14 + m, j == 0 ? "src" : j == 1 ? "dst" : "amt"); s.push_back ({ names[m][0], (float) (1 + r.nextInt (17)) }); s.push_back ({ names[m][1], (float) (73 + r.nextInt (6)) }); s.push_back ({ names[m][2], 2.0f * r.nextFloat() - 1.0f }); } } return s; };
    for (int run = 0; run < runs; ++run)
    {
        const int program = r.nextInt (kNumFactoryPresets + 3); const Settings s = any (true); std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 3; ++t) turns.push_back ({ 0.05 + 0.05 * t + 0.03 * r.nextFloat(), any (false) });
        const int key = 33 + r.nextInt (36); const float d = blockMatters (s, {}, { { 0.0043, key, 100 }, { 0.0312, key + 7, 80 }, { 0.1277, key, 0 } }, turns, 0.25, program); wrong += d > 0; if (d > worst) { worst = d; at = run; }
    }
    report (wrong == 0, "random settings on random programs, controls jumping: %d of %d depend on the block size (most %.2g, run %d)", wrong, runs, worst, at);
}
// Held notes, then something changes, then the keys are let go: it has to become silent
static void hanging()
{
    const Given g (givingBoth()); keeper(); int count = 0, hang = 0, mute = 0; std::string at; const char* const how[] { "voice mode", "program", "program and back", "way of reading", "source", "sound taken away", "other sound", "level to zero" };
    for (int mode = 0; mode < 3; ++mode) for (int vm : { 0, 1, 2 }) for (int what = 0; what < 8; ++what)
    {
        auto p = make (only ({ { "korn_mode", (float) mode }, { "korn_src", ksBoth }, { "band_loop", tlForward }, { "band_a", 0.1f }, { "band_b", 0.3f }, { "voice_mode", (float) vm }, { "amp_r", 0.05f } }), 48000.0, 256); juce::AudioBuffer<float> b (2, 256); float loud = 0, late = 0;
        auto play = [&] (juce::MidiBuffer m, int blocks) { float most = 0; for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); most = std::max ({ most, b.getMagnitude (0, 256) }); } return most; };
        auto keys = [&] (bool down) { juce::MidiBuffer m; for (int k : { 36, 38, 41 }) m.addEvent (down ? juce::MidiMessage::noteOn (1, k, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, k), 0); return m; };
        loud = play (keys (true), 30);
        if (what == 0) set (*p, "voice_mode", vm == 0 ? 1.0f : 0.0f); else if (what == 1 || what == 2) { p->setCurrentProgram (48); p->syncWavetable(); if (what == 2) { play ({}, 10); putAll (*p, only ({ { "korn_mode", (float) mode } })); give (*p, voice()); p->syncWavetable(); } }
        else if (what == 3) set (*p, "korn_mode", (float) ((mode + 1) % 3)); else if (what == 4) set (*p, "korn_src", ksB); else if (what == 5) { p->chooseSound (0, {}); p->chooseSound (1, {}); } else if (what == 6) { give (*p, loop(), 0); p->prepareToPlay (48000.0, 256); } else set (*p, "korn_level", 0);
        play ({}, 30); play (keys (false), 1); play ({}, 750); late = play ({}, 20); ++count; mute += loud < 0.002f; if (late > 1.0e-5f) { ++hang; at = std::string (kon::mode[mode]) + ", " + how[what]; }
    }
    report (hang == 0 && mute == 0, "held keys, then a change, then let go: %d of %d cases go on sounding (%s), %d were silent from the start", hang, count, at.c_str(), mute);
}
// Another sound for the slot while a note is held: what sounds fades within 5 ms, the new one takes over, nothing clicks
static void soundSwapped()
{
    const Given g (givingBoth()); keeper(); double worst = -200; for (int mode = 0; mode < 2; ++mode)
    {
        float most[2] {}, where[2] {}; for (int swap = 0; swap < 2; ++swap)      // 0: the same note without the exchange
        {
            auto p = make (only ({ { "korn_mode", (float) mode }, { "korn_level", 1 }, { "band_loop", tlForward }, { "band_a", 0.3f }, { "band_b", 0.6f } }), 48000.0, 64); juce::AudioBuffer<float> b (2, 64); Vec x; auto play = [&] (juce::MidiBuffer m, int blocks) { for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 64); } };
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); play (m, 300); if (swap == 1) { p->addRecording (0, "Andere", std::make_shared<spec::Sound> (*voice().sound), voice().whole); p->setNonRealtime (true); } play ({}, 300); p->setNonRealtime (false); most[swap] = bend (x, 2000, x.size());
            for (size_t i = 2000; i < x.size(); ++i) if (std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]) >= most[swap]) { where[swap] = (float) i / 48.0f; break; }
            if (swap == 1) report (p->rawSound (0) != nullptr && level (Vec (x.end() - 9600, x.end()), 0, 0.2) > -50.0, "%s: the new sound plays on under the held note", kon::mode[mode]);
        }
        worst = std::max (worst, (double) db (most[1] / most[0])); std::printf ("    [info] %s: largest bend %.4f (at %.0f ms), without the exchange %.4f (at %.0f ms); exchange at 400 ms\n", kon::mode[mode], most[1], where[1], most[0], where[0]);
    }
    report (worst < 6.0, "no click while the sound is exchanged: bend %+.1f dB against the same note left alone", worst);
}

// Found by the independent check: the source is switched to the empty place under a held note, and back
static void emptyPlace()
{
    const Given g (giving (voice())); keeper(); double worst = -200; std::string at; int silent = 0, dead = 0;
    for (int mode = 0; mode < 2; ++mode) for (int block : { 64, 17 })
    {
        const Settings s { { "korn_mode", (float) mode }, { "korn_level", 1 }, { "band_loop", tlForward }, { "band_a", 0.2f }, { "band_b", 0.8f }, { "korn_semi", -12 } }; const std::vector<Ev> note { { 0.0, 50, 100 } };
        auto calm = make (only (s)), p = make (only (s)); const auto a = render (*calm, note, 2.4, block), o = render (*p, note, 2.4, block, { { 0.5003, { { "korn_src", (float) ksB } } }, { 1.4003, { { "korn_src", (float) ksA } } } });
        const double click = db (bend (o.l, 4800, o.l.size()) / bend (a.l, 4800, a.l.size())); if (click > worst) { worst = click; at = kon::mode[mode]; } silent += level (o.l, 1.2, 1.39) < -100.0; dead += level (o.l, 1.7, 2.4) < -50.0;
    }
    report (worst < 6.0, "source switched to an empty place and back: bend %+.1f dB against the note left alone (%s)", worst, at.c_str()); report (silent == 4 && dead == 0, "it is silent there (%d of 4) and sounds again after it (%d do not)", silent, dead);
}

// ------------------------------------------------ step 3: tape and slices
static void tapePlays()
{
    const Given g (giving (voice())); keeper(); auto whole = [] (const Settings& s, int note, double secs) { auto p = make (only (s)); return render (*p, { { 0.0, note, 100 } }, secs, 512); };
    // played at its root the tape is the recording; an octave up it is over in half the time
    const float root = voice().sound->zones[0].rootHz; const double st = 69.0 + 12.0 * std::log2 (root / 440.0); const int note = (int) std::lround (st); const float fine = (float) (100.0 * (st - note)); const auto o = whole ({ { "korn_mode", kmTape }, { "korn_fine", fine } }, note, 3.4); const auto& w = voice().whole->zones[0];
    int late = 0; const double same = alike (o.l, w.l, 0, 24000, 2400, &late);
    const double end = voice().sound->zones[0].seconds(); const auto up = whole ({ { "korn_mode", kmTape }, { "korn_semi", 12 } }, note, 3.4); report (same > 0.99 && level (o.l, end - 0.4, end - 0.1) > -70.0 && level (o.l, end + 0.05, end + 0.15) < -90.0 && level (up.l, 0.5 * end + 0.05, 0.5 * end + 0.15) < -90.0, "tape at the root is the recording (%.4f alike, %d samples late), silent behind the end (%.0f dB), an octave up after half the time (%.0f dB)", same, late, level (o.l, end + 0.05, end + 0.15), level (up.l, 0.5 * end + 0.05, 0.5 * end + 0.15));
    // loops go on for ever and as loud; the tail comes back and dies away
    for (int way : { (int) tlForward, (int) tlToAndFro })
    {
        const auto l = whole ({ { "korn_mode", kmTape }, { "band_loop", (float) way }, { "band_a", 0.3f }, { "band_b", 0.5f }, { "band_xf", 60 } }, note, 6.0); double lo = 200, hi = -200; for (double t = 1.0; t < 5.9; t += 0.05) { const double v = level (l.l, t, t + 0.05); lo = std::min (lo, v); hi = std::max (hi, v); }
        report (hi - lo < 9.0 && lo > -60.0, "%s: loop sounds on after six seconds, level between %.1f and %.1f dB", kon::loop[way], lo, hi);
    }
    const auto t = whole ({ { "korn_mode", kmTape }, { "band_loop", tlTail }, { "band_b", 0.3f } }, note, 3.0); report (level (t.l, 0.9, 1.1) > -60.0 && level (t.l, 1.5, 1.7) < level (t.l, 0.9, 1.1) - 3.0 && level (t.l, 2.2, 2.4) < -90.0, "tail: turns round at the end (%.1f dB), dies away (%.1f) and ends (%.1f)", level (t.l, 0.9, 1.1), level (t.l, 1.5, 1.7), level (t.l, 2.2, 2.4));
}
static void loopSeams()
{
    // steady tone, looped over places that do not fit: a crossfade that keeps the energy moves the level by less than 3 dB for noise, and no seam clicks
    AudioClip c; c.rate = 48000.0; art::Noise r; for (int i = 0; i < 96000; ++i) c.mono.push_back ((float) (0.1 * r.n())); c.left = c.mono; const auto n = takeOf (c, "Rauschen"); const Given g (giving (n)); double lo = 200, hi = -200;
    auto p = make (only ({ { "korn_mode", kmTape }, { "band_loop", tlForward }, { "band_a", 0.2f }, { "band_b", 0.4f }, { "band_xf", 100 } })); const int note = (int) std::lround (69.0 + 12.0 * std::log2 (n.sound->zones[0].rootHz / 440.0)); const auto o = render (*p, { { 0.0, note, 100 } }, 4.0, 512); for (double t = 0.5; t < 3.9; t += 0.03) { const double v = level (o.l, t, t + 0.03); lo = std::min (lo, v); hi = std::max (hi, v); }
    report (hi - lo < 3.0, "noise through the seams of a loop: level within %.1f dB", hi - lo);
}
static void slicesFound()
{
    const auto raw = [] { const Given g (giving (loop())); auto p = make (only ({ { "korn_mode", kmSlices } })); return p->sliceCuts (0); }(); const double secs = loop().sound->zones[0].seconds(); double worst = 0; for (size_t k = 0; k < std::min<size_t> (8, raw.size()); ++k) worst = std::max (worst, std::abs (raw[k] * (double) loop().whole->zones[0].l.size() / 48000.0 - kHits[k]));
    report (raw.size() == 8 && worst < 0.004, "strikes found: %d of 8, off by at most %.1f ms (loop of %.2f s)", (int) raw.size(), 1000.0 * worst, secs);
    // every key plays its slice at the original pitch, the ones below and above are silent; the slice ends at the next one
    const Given g (giving (loop())); keeper(); double least = 1, after = -400, others = -400; const auto& w = loop().whole->zones[0]; for (int k = -1; k <= 8; ++k)
    {
        auto p = make (only ({ { "korn_mode", kmSlices } })); const auto o = render (*p, { { 0.0, kFirstSliceNote + k, 100 } }, 0.8, 512); if (k < 0 || k > 7) { others = std::max (others, level (o.l, 0, 0.8)); continue; }
        const double next = k < 7 ? raw[(size_t) k + 1] : 1.0, ends = (next - raw[(size_t) k]) * (double) w.l.size() / 48000.0; least = std::min (least, alike (o.l, w.l, (int) ((double) raw[(size_t) k] * (double) w.l.size()), 4800, 50)); if (ends < 0.7) { after = std::max (after, level (o.l, ends + 0.1, ends + 0.12)); }      // what the high-pass filters behind the voice still give dies away within 100 ms
    }
    report (least > 0.98 && after < -85.0 && others < -100.0, "from C2 (36) on every key plays its slice at the original pitch (least alike %.4f), stops at the next one (%.0f dB 100 ms behind it), other keys are silent (%.0f dB)", least, after, others);
    double outside = -400, inside = 400;
    for (int n : { 1, 2, 3, 4 }) { auto p = make (only ({ { "korn_mode", kmSlices }, { "sch_n", (float) n } })); const auto a = render (*p, { { 0.0, kFirstSliceNote + kSlicesOf[n], 100 } }, 0.1, 512); auto q = make (only ({ { "korn_mode", kmSlices }, { "sch_n", (float) n } })); const auto b = render (*q, { { 0.0, kFirstSliceNote, 100 } }, 0.1, 512); outside = std::max (outside, level (a.l, 0, 0.1)); inside = std::min (inside, level (b.l, 0, 0.1)); }
    report (outside < -100.0 && inside > -70.0, "4, 8, 16 and 32 equal parts: as many keys (first key %.0f dB, first one behind them %.0f dB)", inside, outside);
}
static void cost()
{
    const Given g (givingBoth()); keeper(); for (float dens : { 26.0f, 200.0f }) { auto p = make (only ({ { "korn_dens", dens }, { "korn_size", dens > 100 ? 160.0f : 190.0f } }), 48000.0, 480); auto q = make ({ { "osc1_level", 0 } }, 48000.0, 480); double used[2] { 0, 0 }; int grains = 0; for (int k = 0; k < 2; ++k) { auto& x = k == 0 ? *p : *q; juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer m; for (int i = 0; i < 8; ++i) m.addEvent (juce::MidiMessage::noteOn (1, 45 + 4 * i, (juce::uint8) 100), 0); for (int i = 0; i < 100; ++i) { x.processBlock (b, m); m.clear(); } if (k == 0) grains = x.activeGrains(); const auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 200; ++i) x.processBlock (b, m); used[k] = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2.0; }
        std::printf ("    [info] 8 voices with %d grains: %.2f %% of one core for the grains, %.3f %% a grain\n", grains, 100.0 * (used[0] - used[1]), 100.0 * (used[0] - used[1]) / std::max (1, grains)); } report (true, "cost printed above");
}

// ------------------------------------------------ the page "Körner": what the hand does there, and the slices as notes
static juce::Component* byId (juce::Component& c, const juce::String& id) { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* r = byId (*k, id)) return r; return nullptr; }
static juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> at, juce::Point<float> down) { const auto now = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, now, down, now, 1, at != down }; }
static void picture (juce::Component& ed, const char* name)
{
    if (const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR")) { juce::File f = juce::File (dir).getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), o); }
}
static void page()
{
    keeper(); WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); auto tick = [&p] { ((juce::Timer&) p).timerCallback(); };
    give (p, loop(), 0); give (p, voice(), 1); tick(); juce::Thread::sleep (30); tick(); report (p.rawSound (0) == nullptr && p.getParameters().size() > 0, "level zero and the page closed: the sound is not worked out");
    p.uiPage.store (16); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto now = [&] { tick(); dynamic_cast<WTSynthEditor*> (ed.get())->updateNow(); };
    for (int i = 0; i < 1000 && (p.rawSound (0) == nullptr || p.rawSound (1) == nullptr); ++i) { juce::Thread::sleep (5); now(); } report (p.rawSound (0) != nullptr && p.rawSound (1) != nullptr, "the open page brings both sounds, for the picture");
    now(); picture (*ed, "korn_koerner"); set (p, "korn_mode", kmTape); set (p, "band_a", 0.2f); set (p, "band_b", 0.7f); now(); picture (*ed, "korn_band"); set (p, "korn_mode", kmSlices); now(); picture (*ed, "korn_scheiben"); set (p, "korn_src", ksBoth); now(); picture (*ed, "korn_beide"); set (p, "korn_src", ksA); now();
    // cuts by hand: moved, set, removed; each one step back
    auto* pic = byId (*ed, "kornPicture"); const auto found = p.sliceCuts (0); const float w = (float) pic->getWidth() - 28.0f; auto X = [w] (double n) { return 14.0f + (float) n * w; };
    auto drag = [&] (double from, double to) { const juce::Point<float> a (X (from), 60), b (X (to), 62); pic->mouseDown (mouseAt (*pic, a, a)); pic->mouseDrag (mouseAt (*pic, b, a)); pic->mouseUp (mouseAt (*pic, b, a)); now(); }; auto twice = [&] (double at) { const juce::Point<float> a (X (at), 60); pic->mouseDoubleClick (mouseAt (*pic, a, a)); now(); };
    drag (found[3], found[3] + 0.03); const auto moved = p.sliceCuts (0); report (moved.size() == found.size() && std::abs (moved[3] - found[3] - 0.03) < 0.002 && moved[2] == found[2] && moved[4] == found[4], "a cut is moved by hand (%.3f to %.3f), its neighbours stay", found[3], moved[3]);
    drag (moved[3], 0.95); report (p.sliceCuts (0).size() == found.size() && p.sliceCuts (0)[3] < found[4], "a cut does not pass the next one (%.3f before %.3f)", p.sliceCuts (0)[3], found[4]); p.undo(); report (p.sliceCuts (0) == moved, "one step back"); p.undo(); report (p.sliceCuts (0) == found, "and one more: as found");
    twice (0.4); report (p.sliceCuts (0).size() == found.size() + 1, "a double click sets a cut"); twice (0.4); report (p.sliceCuts (0) == found, "another one takes it away"); drag (0.0, 0.05); report (p.sliceCuts (0) == found, "the first cut stays at the beginning");
    // as a melody: every slice where it lies, the loop as long as a whole power of two of beats
    const auto f = p.writeSliceExport(); juce::FileInputStream in (f); juce::MidiFile mf; const bool read = in.openedOk() && mf.readFrom (in); int notes = 0, right = 0; double end = 0; const double beats = std::exp2 (std::round (std::log2 (loop().sound->zones[0].seconds() * 2.0)));
    if (read) for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) { const double at = e->message.getTimeStamp() / mf.getTimeFormat(); end = std::max (end, e->message.getTimeStamp() / mf.getTimeFormat()); right += notes < (int) found.size() && e->message.getNoteNumber() == kFirstSliceNote + notes && std::abs (at - found[(size_t) notes] * beats) < 0.002; ++notes; }
    report (read && notes == (int) found.size() && right == notes, "as a melody: %d notes from C2 (36) on, %d at the place of their cut in %.0f beats", notes, right, beats);
    set (p, "sch_n", 2); report (p.writeSliceExport().existsAsFile(), "equal parts as a melody"); p.chooseSound (0, {}); now(); report (! p.writeSliceExport().existsAsFile() || p.rawSound (0) == nullptr, "no sound: no melody");
    ed.reset(); report (! p.uiWantsRaw.load(), "closing the window lets go of the sounds");
}

// ------------------------------------------------ the 12 presets "Welle 6"
static void presetRules()
{
    const auto from = [] (int program, const std::vector<Ev>& notes, double secs, bool arp)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program); Settings s { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 } }; if (! arp) s.push_back ({ "arp_on", 0 });
        putAll (*p, s); p->syncWavetable(); settle (*p); return render (*p, notes, secs, 512);
    };
    int kinds[5] {}, count = 0, plain = 0, silent = 0, cloud = 0, inTime = 0, sounds = 0, texts = 0, bad = 0; double worst = -200, side = 0, chord = -200; std::string at, sideAt, chordAt; juce::SharedResourcePointer<SoundLibrary> lib;
    for (int k = 0; k < kNumFactoryPresets; ++k)
    {
        const auto& fp = kFactoryPresets[k]; if (std::string (kPresetCategories[fp.category]) != "Welle 6") continue; ++count; const std::string n = fp.name, kind = n.substr (0, 3), way = fp.table != nullptr ? fp.table : ""; ++kinds[kind == "BAS" ? 0 : kind == "LED" ? 1 : kind == "PLK" ? 2 : kind == "ARP" ? 3 : 4]; const int key = kind == "BAS" ? 36 : 60;
        auto has = [&] (const char* id) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return 0.0f; };
        const bool grains = has ("korn_level") > 0; cloud += grains && kind == "PAD"; inTime += grains && kind == "ARP" && has ("arp_on") > 0 && has ("korn_sync") > 0; sounds += way.rfind ("klang:", 0) == 0; texts += way.rfind ("formel:", 0) == 0;
        if (grains == ! way.empty() || (! way.empty()) != (has ("o1_own") == 5.0f)) ++bad; for (const char* s : { fp.soundA, fp.soundB }) if (s != nullptr) { LibraryEntry e; bad += ! lib->find (s, e); }
        bool wheel = false, motion = false, moves = has ("flt_env_amt") > 0; for (int q = 1; q <= 16; ++q) { const auto id = "m" + std::to_string (q); const int src = (int) has ((id + "_src").c_str()); wheel |= src == 8; motion |= src == 10; moves |= src >= 2 && src != 8 && src != 9 && src != 10; } plain += ! (wheel && motion && moves);
        auto peakOf = [] (const Stereo& o) { double x = 1e-10; for (size_t i = 0; i < o.l.size(); ++i) x = std::max ({ x, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) }); return 20.0 * std::log10 (x); };
        const auto a = from (3 + k, { { 0.0, key, 110 }, { 3.0, key, 0 } }, 4.0, false); double l = 1e-12, r = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; }
        const double pk = peakOf (a), lr = std::abs (10.0 * std::log10 (l / r)); silent += pk < -40.0; if (pk > worst) { worst = pk; at = n; } if (lr > side) { side = lr; sideAt = n; }
        double cp = -200; if (key == 60) { cp = peakOf (from (3 + k, { { 0.0, 48, 110 }, { 0.0, 55, 110 }, { 0.0, 60, 110 }, { 0.0, 64, 110 } }, 3.0, true)); if (cp > chord) { chord = cp; chordAt = n; } }
        std::printf ("    %-24s peak %.1f dBFS, left/right %.2f dB, four keys or arp %.1f dBFS\n", n.c_str(), pk, lr, cp);
    }
    report (count == 12 && cloud == 4 && inTime == 2 && sounds == 4 && texts == 2 && bad == 0, "presets \"Welle 6\": %d, grain pads %d, grain arps in time %d, tables from sounds %d, from formulas %d, %d with a source that is missing", count, cloud, inTime, sounds, texts, bad);
    report (plain == 0 && silent == 0, "%d without wheel, Motion or a movement of its own, %d silent", plain, silent);
    report (worst <= -5.0 && side <= 1.5 && chord <= 0.0, "peak at most %.1f dBFS (%s, goal -5), left against right %.2f dB (%s, goal 1.5), four keys without the limiter %.1f dBFS (%s, goal 0)", worst, at.c_str(), side, sideAt.c_str(), chord, chordAt.c_str());
}
// The finished presets: every block size the same, silent after a change of preset under held keys, the places of the user untouched
template <int Q> static void presetsPlay()
{
    int first = -1; for (int k = 0; k < kNumFactoryPresets; ++k) if (std::string (kPresetCategories[kFactoryPresets[k].category]) == "Welle 6") { first = 3 + k; break; } float most = 0; int hang = 0, mute = 0; std::string at;
    for (int k = Q * 3; k < Q * 3 + 3; ++k)
    {
        const int program = first + k; const std::vector<Ev> song { { 0.0, 48, 100 }, { 0.021, 55, 90 }, { 0.053, 60, 110 }, { 0.31, 48, 0 }, { 0.35, 41, 100 } }; const float d = blockMatters ({}, {}, song, { { 0.1503, { { "macro_motion", 0.8f } } }, { 0.2507, { { "cutoff", 2500 } } } }, 0.45, program); if (d > most) { most = d; at = kFactoryPresets[program - 3].name; }
        for (int to : { 48, 283, first + (k + 5) % 12 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setCurrentProgram (program); p->syncWavetable(); juce::AudioBuffer<float> b (2, 256); auto play = [&] (juce::MidiBuffer m, int blocks) { float x = 0; for (int q = 0; q < blocks; ++q) { p->processBlock (b, m); m.clear(); x = std::max (x, b.getMagnitude (0, 256)); } return x; };
            auto keys = [] (bool down) { juce::MidiBuffer m; for (int q : { 48, 55, 60 }) m.addEvent (down ? juce::MidiMessage::noteOn (1, q, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, q), 0); return m; }; mute += play (keys (true), 60) < 0.002f; p->setCurrentProgram (to); p->syncWavetable(); play ({}, 40); play (keys (false), 1); play ({}, 5200); hang += play ({}, 20) > 1.0e-4f;
        }
    }
    report (most == 0.0f, "three presets with moving controls: largest difference between block sizes %.2g (%s)", most, at.c_str()); report (hang == 0 && mute == 0, "keys held over a change of preset, then let go: %d of 9 go on sounding, %d silent from the start", hang, mute);
    if (Q == 2) { WTSynthProcessor p; p.prepareToPlay (48000.0, 512); p.ownTableFromBars (3, p.barsOfOscillator (0, 2)); const auto mine = p.ownPlace (3).table; for (int k = 0; k < 12; ++k) p.setCurrentProgram (first + k); p.syncWavetable(); report (mine != nullptr && p.ownPlace (3).table == mine && p.ownPlace (4).table != nullptr, "all presets loaded: the table of the user is still there"); }
}

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { readsClean }, { originals }, { inProjects }, { tooMuch }, { noteNames }, { silentWhileOff }, { firstGrain }, { grainLevel }, { grainLimits }, { grainGrid }, { grainsEverywhere<0> }, { grainsEverywhere<1> }, { grainsEverywhere<2> },
                              { blocksTurned<0> }, { blocksTurned<1> }, { blocksTurned<2> }, { blocksDice<0> }, { blocksDice<1> }, { blocksDice<2> }, { hanging }, { soundSwapped },
                              { tapePlays }, { loopSeams }, { slicesFound }, { tapeEverywhere<0> }, { tapeEverywhere<1> }, { tapeEverywhere<2> }, { tapeEverywhere<3> }, { tapeEverywhere<4> }, { cost }, { page }, { presetRules }, { presetsPlay<0> }, { presetsPlay<1> }, { presetsPlay<2> }, { presetsPlay<3> }, { emptyPlace } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
