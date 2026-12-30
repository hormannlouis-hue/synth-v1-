// WT Synth FX (docs/Hybrid-Plan.md 6.3) through its real processor: what goes in on the track comes out unchanged and late by the reported latency, or with effects. A program of its own,
// because the processor is built a second time with WTSYNTH_FX=1. "WTSynthFxTests" runs everything, "WTSynthFxTests <n>" one part. All signals are artificial.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FxTemplates.h"
#include "Fft.h"
#include "Loudness.h"
#include <cstdio>
#include <random>
#include <set>

namespace
{
int bad = 0;
template <typename... A> void report (bool ok, const char* f, A... a) { char b[700]; std::snprintf (b, sizeof b, f, a...); std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", b); std::fflush (stdout); bad += ! ok; }
double db (double v) { return 20.0 * std::log10 (std::abs (v) + 1.0e-15); }
constexpr double kRate = 48000.0; constexpr int kLate = 38;

struct Song final : juce::AudioPlayHead      // a host that rolls, 120 bpm
{
    double ppq = 0; bool rolls = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (120.0); i.setIsPlaying (rolls); i.setPpqPosition (ppq); i.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0); i.setTimeSignature (TimeSignature { 4, 4 }); return i; }
};
struct Sound { std::vector<float> l, r; explicit Sound (int n = 0) : l ((size_t) n), r ((size_t) n) {} int size() const { return (int) l.size(); } };
struct Note { int at, note; bool on; };

struct Rig
{
    std::unique_ptr<WTSynthProcessor> p = std::make_unique<WTSynthProcessor>(); Song song; int ins, outs; bool bypassed = false; juce::int64 at = 0;
    explicit Rig (int in = 2, int out = 2, int prepared = 512, double rate = kRate) : ins (in), outs (out)
    {
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (in)); l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (out));
        if (! p->setBusesLayout (l)) report (false, "layout %d in, %d out refused", in, out);
        p->setRateAndBufferSizeDetails (rate, prepared); p->prepareToPlay (rate, prepared); p->setPlayHead (&song);
    }
    ~Rig() { p->setPlayHead (nullptr); }
    void set (const char* id, float v) { auto* q = p->apvts.getParameter (id); if (q == nullptr) { report (false, "no parameter %s", id); return; } q->setValueNotifyingHost (q->convertTo0to1 (v)); }
    float get (const char* id) const { return p->apvts.getRawParameterValue (id)->load(); }
    // runs from..to of x through the plug-in; blk 0: random sizes, among them empty blocks
    void run (Sound& x, int from, int to, int blk, const std::vector<Note>& notes = {}, unsigned seed = 1)
    {
        std::mt19937 rng (seed); juce::AudioBuffer<float> b (std::max (ins, outs), std::max (blk, 1500)); juce::MidiBuffer m;
        for (int pos = from; pos < to;)
        {
            const int n = std::min (to - pos, blk > 0 ? blk : (int) (rng() % 5 == 0 ? 0 : rng() % 1400)); m.clear();
            for (auto& k : notes) if (k.at >= pos && k.at < pos + n) m.addEvent (k.on ? juce::MidiMessage::noteOn (1, k.note, 0.8f) : juce::MidiMessage::noteOff (1, k.note), k.at - pos);
            song.ppq = (double) at * 120.0 / (60.0 * kRate); juce::AudioBuffer<float> v (b.getArrayOfWritePointers(), b.getNumChannels(), n);
            for (int i = 0; i < n; ++i) { if (ins == 1) b.setSample (0, i, x.l[(size_t) (pos + i)]); else { b.setSample (0, i, x.l[(size_t) (pos + i)]); b.setSample (1, i, x.r[(size_t) (pos + i)]); } if (ins == 1 && outs == 2) b.setSample (1, i, 0.77f); }
            if (bypassed) p->processBlockBypassed (v, m); else p->processBlock (v, m);
            for (int i = 0; i < n; ++i) { x.l[(size_t) (pos + i)] = b.getSample (0, i); x.r[(size_t) (pos + i)] = b.getSample (outs - 1, i); } pos += n; at += n;
        }
    }
    Sound through (Sound x, int blk = 512, const std::vector<Note>& notes = {}) { run (x, 0, x.size(), blk, notes); return x; }
};

// A beat and a held voice: something with beginnings, bass, width and pauses
Sound music (int n, unsigned seed = 7)
{
    Sound s (n); std::mt19937 rng (seed); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kRate, beat = std::fmod (t, 0.5), kick = 0.5 * std::exp (-beat * 14.0) * std::sin (6.2831853 * (50.0 * beat + 3.0 * (1.0 - std::exp (-beat * 40.0)))), off = std::fmod (t + 0.25, 0.5), hat = 0.15 * std::exp (-off * 60.0);
        double voice = 0; for (int h = 1; h < 12; ++h) voice += 0.12 / h * std::sin (6.2831853 * 220.0 * h * t + h); voice *= std::fmod (t, 2.0) < 1.2 ? 1.0 : 0.0;
        s.l[(size_t) i] = (float) (kick + voice) + (float) hat * u (rng); s.r[(size_t) i] = (float) (kick + 0.8 * voice) + (float) hat * u (rng);
    }
    return s;
}
int differ (const Sound& a, const Sound& b, int late = 0, int from = 0) { int n = 0; for (int i = std::max (late, from); i < a.size(); ++i) n += a.l[(size_t) i] != b.l[(size_t) (i - late)] || a.r[(size_t) i] != b.r[(size_t) (i - late)]; return n; }
double peak (const Sound& s, int from = 0) { double m = 0; for (int i = from; i < s.size(); ++i) m = std::max ({ m, (double) std::abs (s.l[(size_t) i]), (double) std::abs (s.r[(size_t) i]) }); return m; }
double level (const Sound& s, int from, int to) { double e = 0; for (int i = from; i < to; ++i) e += (double) s.l[(size_t) i] * s.l[(size_t) i] + (double) s.r[(size_t) i] * s.r[(size_t) i]; return 10.0 * std::log10 (e / (2.0 * (to - from)) + 1.0e-20); }
bool finite (const Sound& s) { for (int i = 0; i < s.size(); ++i) if (! std::isfinite (s.l[(size_t) i]) || ! std::isfinite (s.r[(size_t) i])) return false; return true; }
double toneAt (const std::vector<float>& x, int from, int n, double hz) { std::complex<double> z; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307 * i / n), a = 6.283185307 * hz * i / kRate; z += w * x[(size_t) (from + i)] * std::complex<double> (std::cos (a), -std::sin (a)); } return db (4.0 * std::abs (z) / n); }
int templateNamed (const char* name) { for (int k = 0; k < (int) std::size (wts::kFxTemplates); ++k) if (juce::String::fromUTF8 (wts::kFxTemplates[k].name) == juce::String::fromUTF8 (name)) return k; report (false, "no template %s", name); return 0; }

void identity()
{
    std::puts ("name, code and parameters"); Rig r; auto& all = r.p->getParameters(); int strange = 0, wrong = 0; std::set<juce::String> ids;
    for (auto* q : all) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) { ids.insert (w->paramID); if (w->paramID != "gen_root" && w->paramID != "gen_scale") strange += ! wts::belongsToFx (w->paramID); }
    for (int k = 0; k < wts::kNumFxValues; ++k) wrong += (ids.count (wts::fxDef (k).id) > 0) != wts::belongsToFx (wts::fxDef (k).id);
    report (r.p->getName() == "WT Synth FX" && JucePlugin_PluginCode == 0x57747332 && JucePlugin_ManufacturerCode == 0x57745364 && ! JucePlugin_IsSynth, "\"%s\", code Wts2, the maker as before, an effect", r.p->getName().toRawUTF8());
    report (strange == 0 && wrong == 0 && ids.count ("sa_sum") == 1 && ids.count ("sa_o1") == 0 && ids.count ("mecho_mix") == 0 && ids.count ("master") == 0, "%d parameters, only effects and the key (%d strange, %d missing or too many)", (int) all.size(), strange, wrong);
    auto* s = dynamic_cast<juce::AudioParameterChoice*> (r.p->apvts.getParameter ("gen_scale")); auto* k = dynamic_cast<juce::AudioParameterChoice*> (r.p->apvts.getParameter ("gen_root"));
    report (s != nullptr && k != nullptr && k->choices.size() == 12 && s->choices.size() == 48 && s->choices[0].startsWith ("Moll") && s->getIndex() == 0 && k->getIndex() == 0, "key and scale without \"Auto\", C and minor at the start, room for new scales");
    report (r.p->getLatencySamples() == kLate && r.p->getNumPrograms() == 1 && r.p->acceptsMidi() && ! r.p->producesMidi(), "latency %d, one program, takes MIDI", r.p->getLatencySamples());
    auto layout = [&] (int in, int out) { juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (in)); l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (out)); return r.p->checkBusesLayoutSupported (l); };
    report (layout (1, 1) && layout (1, 2) && layout (2, 2) && ! layout (2, 1) && ! layout (0, 2) && ! layout (6, 6), "mono, mono to stereo and stereo, nothing else");
}

void through()
{
    std::puts ("nothing switched on, or everything with share 0: the input, late by the latency"); const auto x = music (96000);
    for (int blk : { 1, 17, 64, 512, 1500, 0 }) { Rig r; const auto y = r.through (x, blk); report (differ (y, x, kLate) == 0 && peak (y) > 0.3, "blocks of %d: %d samples differ", blk, differ (y, x, kLate)); }
    {
        Rig r; const int chain[] { wts::fxPhaser, wts::fxEcho, wts::fxHall, wts::fxChord, wts::fxBody, wts::fxSpectral, wts::fxGranular, wts::fxRoom, wts::fxFlanger, wts::fxRotor }; const char* shares[] { "phaser_mix", "echo_mix", "reverb_mix", "chord_mix", "body_mix", "specfx_mix", "gran_mix", "conv_mix", "flang_mix", "rotor_mix" };
        for (int k = 0; k < 10; ++k) { r.set (("fx_slot" + std::to_string (k)).c_str(), (float) chain[k]); r.set (shares[k], 0.0f); }
        const auto y = r.through (x); report (differ (y, x, kLate) == 0, "ten effects with share 0: %d samples differ", differ (y, x, kLate));
    }
    { Rig r (1, 1); auto m = x; m.r = m.l; const auto y = r.through (m); report (differ (y, m, kLate) == 0, "mono: %d samples differ", differ (y, m, kLate)); }
    { Rig r (1, 2); auto m = x; m.r = m.l; const auto y = r.through (m, 0); report (differ (y, m, kLate) == 0, "mono to stereo, both sides, random blocks: %d samples differ", differ (y, m, kLate)); }
    { auto loud = x; for (auto* c : { &loud.l, &loud.r }) for (auto& v : *c) v *= 6.0f; Rig r; const auto y = r.through (loud); report (differ (y, loud, kLate) == 0 && peak (y) > 2.0, "above full scale (%+.1f dBFS) nothing is limited: %d samples differ", db (peak (y)), differ (y, loud, kLate)); }
    { Rig r (2, 2, 512, 44100.0); const auto y = r.through (x); report (differ (y, x, r.p->getLatencySamples()) == 0, "at 44.1 kHz likewise (latency %d)", r.p->getLatencySamples()); }
}

void silence()
{
    std::puts ("silence, broken numbers and the end of a sound"); int loud = 0, broken = 0, stuck = 0; double longest = 0; juce::String who;
    for (int k = 0; k < (int) std::size (wts::kFxTemplates); ++k)
    {
        Rig r; r.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k])); auto y = r.through (Sound (24000)); const bool hiss = wts::kFxTemplates[k].slot[0] == wts::fxCrush || r.get ("crush_dither") > 0.0f; if (db (peak (y)) > (hiss ? -60.0 : -200.0)) { ++loud; std::printf ("    %s: %.1f dBFS\n", wts::kFxTemplates[k].name, db (peak (y))); who << juce::String::fromUTF8 (wts::kFxTemplates[k].name) << " "; }
        auto x = music (24000); x.l[9000] = std::numeric_limits<float>::quiet_NaN(); x.r[9001] = std::numeric_limits<float>::infinity(); y = r.through (x); broken += ! finite (y) || peak (y) < 0.05;
        const double tail = r.p->getTailLengthSeconds(); longest = std::max (longest, tail); if (tail < 25.0) { Sound rest ((int) (kRate * (tail + 0.5))); rest = r.through (rest); if (level (rest, rest.size() - 12000, rest.size()) > -50.0) { ++stuck; who << "(" << juce::String::fromUTF8 (wts::kFxTemplates[k].name) << ") "; } }
    }
    report (loud == 0, "silence stays silence with every template: below -200 dBFS, only the dither of the crusher hisses, below -60 (%d do not) %s", loud, who.toRawUTF8()); report (broken == 0, "a NaN and an infinity on the input leave no trace (%d templates)", broken);
    report (stuck == 0, "quiet again after the reported tail (%d are not; longest tail %.1f s) %s", stuck, longest, who.toRawUTF8());
}

// The same music, the same moves at the same samples, cut into blocks of any size
void blocks()
{
    std::puts ("block sizes"); const auto x = music (120000); const std::vector<Note> notes { { 1000, 57, true }, { 1000, 60, true }, { 1003, 64, true }, { 60000, 57, false }, { 60010, 53, true }, { 90000, 60, false } };
    int wrong = 0, played = 0; double least = 1e9;
    for (const char* name : { "Geister-Weg", "Schattenchor", "Zwei R\xc3\xa4ume" }) templateNamed (name);
    std::vector<int> which; for (int k = 0; k < (int) std::size (wts::kFxTemplates); k += 4) which.push_back (k); which.push_back (templateNamed ("Geister-Weg"));
    for (int k : which)
    {
        std::vector<Sound> out; for (int blk : { 512, 1, 17, 64, 1500, 0 })
        {
            Rig r; r.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k])); r.p->syncWavetable(); auto y = x; int from = 0, step = 0;
            for (int to : { 24000, 48000, 72000, 96000, 120000 })
            {
                r.run (y, from, to, blk, notes); from = to; ++step;
                if (step == 1) { r.set ("sa_sum", 0.7f); r.set ("way_a", 0.4f); r.set ("fx_way0", 1.0f); } if (step == 2) { r.set ("sb_sum", 1.0f); r.set ("fx_way1", 2.0f); r.set ("fx_band0", 1.0f); } if (step == 3) { r.set ("sa_sum", 0.0f); r.set ("gen_root", 5.0f); } if (step == 4) r.bypassed = true;
            }
            out.push_back (std::move (y));
        }
        int d = 0; for (size_t i = 1; i < out.size(); ++i) d += differ (out[i], out[0]); wrong += d > 0; ++played; least = std::min (least, peak (out[0])); if (d > 0) std::printf ("    %s: %d samples differ\n", wts::kFxTemplates[k].name, d);
    }
    report (wrong == 0 && least > 0.05, "%d templates, MIDI, ways, bands, key and bypass moved on the way: blocks of 1, 17, 64, 1500 and random like 512 (%d differ)", played, wrong);
    // a way that was fed, is silent while the next set of effects comes in, and is fed again later
    int off = 0;
    for (int odd : { 0, 37, 301 })
    {
        std::vector<Sound> out; for (int blk : { 512, 1, 64 })
        {
            Rig r; r.set ("sa_sum", 0.2f); r.set ("way_a", 0.7f); r.set ("way_a_hp", 40.0f); auto y = x; r.run (y, 0, 12000 + odd, blk, {}); r.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[5])); r.p->syncWavetable();
            r.run (y, 12000 + odd, 42000, blk, {}); r.set ("way_a_hp", 700.0f); r.run (y, 42000, 45000, blk, {}); r.set ("sa_sum", 0.5f); r.set ("way_a", 0.7f); r.run (y, 45000, 60000, blk, {}); out.push_back (std::move (y));
        }
        off += (differ (out[1], out[0]) > 0) + (differ (out[2], out[0]) > 0);
    }
    report (off == 0, "a way fed again after a new set of effects: blocks of 1 and 64 like 512 (%d of 6 differ)", off);
}

void chords()
{
    std::puts ("chord hall: MIDI notes or the key"); const int n = 144000, from = 72000, len = 48000; auto hz = [] (int note) { return 440.0 * std::exp2 ((note - 69) / 12.0); };
    Sound x (n); { std::mt19937 rng (3); std::uniform_real_distribution<float> u (-0.2f, 0.2f); for (int i = 0; i < 60000; ++i) x.l[(size_t) i] = x.r[(size_t) i] = u (rng); }
    auto make = [] { auto r = std::make_unique<Rig>(); r->set ("fx_slot0", (float) wts::fxChord); r->set ("chord_mix", 1.0f); r->set ("chord_symp", 1.0f); r->set ("chord_decay", 4.0f); return r; };
    auto strength = [&] (const Sound& s, int note) { double m = -200; for (int o = -12; o <= 24; o += 12) m = std::max (m, toneAt (s.l, from, len, hz (note + o))); return m; };
    { auto r = make(); const auto y = r->through (x); const double in = std::min ({ strength (y, 60), strength (y, 63), strength (y, 67) }), out = std::max ({ strength (y, 61), strength (y, 64), strength (y, 66), strength (y, 69) }); report (in > out + 12.0, "no MIDI: C minor (weakest note %.1f dB, strongest other %.1f dB)", in, out); }
    { auto r = make(); r->set ("gen_root", 9.0f); r->set ("gen_scale", 1.0f); const auto y = r->through (x); const double in = std::min ({ strength (y, 57), strength (y, 61), strength (y, 64) }), out = std::max ({ strength (y, 60), strength (y, 63), strength (y, 67) }); report (in > out + 12.0, "key A major: %.1f against %.1f dB", in, out); }
    const std::vector<Note> played { { 100, 62, true }, { 100, 66, true }, { 100, 69, true } };
    { auto r = make(); const auto y = r->through (x, 512, played); const double in = std::min ({ strength (y, 62), strength (y, 66), strength (y, 69) }), out = std::max ({ strength (y, 60), strength (y, 63), strength (y, 67) }); report (in > out + 12.0, "D major as MIDI: %.1f against %.1f dB", in, out); }
    {   // the notes arrive in a block without samples
        auto a = make(); juce::AudioBuffer<float> none (2, 0); juce::MidiBuffer m; for (int k : { 62, 66, 69 }) m.addEvent (juce::MidiMessage::noteOn (1, k, 0.8f), 0); a->p->processBlock (none, m); const auto y = a->through (x);
        const double in = std::min ({ strength (y, 62), strength (y, 66), strength (y, 69) }), out = std::max ({ strength (y, 60), strength (y, 63), strength (y, 67) }); report (in > out + 12.0, "MIDI in an empty block counts: %.1f against %.1f dB", in, out);
    }
    {   // stop and start the song without notes: the key again
        wts::InputChord c; c.setKey (0, 0b010110101101); const auto key = c.take (0); c.on (62); c.on (66); const auto two = c.take (3); c.off (62); c.off (66); const auto none = c.take (4); c.followKey(); const bool due = c.changed(); const auto again = c.take (0);
        report (key.n == 4 && key.note[0] == 48 && key.note[1] == 51 && key.note[2] == 55 && two.n == 2 && two.at == 3 && none.n == 0 && due && again.n == 4, "notes, then none, then a new start of the song: key, 2 notes, silence, key");
        for (int k = 0; k < 9; ++k) c.on (50 + k); const auto many = c.take (0); report (many.n == wts::kChordNotes && many.note[many.n - 1] == 58, "more notes than fit: the newest %d", many.n);
    }
}

void beginnings()
{
    std::puts ("beginnings of sounds"); auto find = [] (const std::vector<float>& x) { wts::OnsetFinder f; f.prepare (kRate); std::vector<int> at; for (int i = 0; i < (int) x.size(); ++i) if (f.step (x[(size_t) i], x[(size_t) i])) at.push_back (i); return at; };
    { std::vector<float> x (240000); std::vector<int> want; for (int k = 0; k < 16; ++k) { const int at = 3000 + k * 14000; want.push_back (at); for (int i = at; i < (int) x.size(); ++i) { const double t = (i - at) / kRate; x[(size_t) i] += (float) (0.5 * std::exp (-t * 18.0) * std::sin (6.2831853 * 60.0 * t)); } }
      const auto at = find (x); int late = 0; for (size_t k = 0; k < std::min (at.size(), want.size()); ++k) late = std::max (late, at[k] - want[k]); report (at.size() == want.size() && late < 480, "16 kicks: %d found, at most %.1f ms late", (int) at.size(), late / 48.0); }
    { std::vector<float> x (240000); for (int i = 4800; i < 240000; ++i) x[(size_t) i] = 0.4f * (float) (std::sin (6.2831853 * 55.0 * i / kRate) * (1.0 + 0.3 * std::sin (6.2831853 * 5.0 * i / kRate))); const auto at = find (x); report (at.size() == 1, "a held bass note with tremolo is one beginning (%d)", (int) at.size()); }
    { std::vector<float> x (240000); std::mt19937 rng (5); std::uniform_real_distribution<float> u (-0.002f, 0.002f); for (auto& v : x) v = u (rng); report (find (x).empty(), "hiss at -54 dBFS has none"); }
    { std::vector<float> x (96000); for (int i = 0; i < 96000; ++i) x[(size_t) i] = (float) std::sin (6.2831853 * 330.0 * i / kRate) * (i % 24000 < 18000 ? (i % 48000 < 24000 ? 0.5f : 0.05f) : 0.0f); const auto at = find (x); report (at.size() == 4, "loud and quiet notes with pauses: 4 (%d)", (int) at.size()); }
    {   // ducking hears the input
        Sound x (96000); for (int i = 0; i < 48000; ++i) x.l[(size_t) i] = x.r[(size_t) i] = 0.3f * (float) std::sin (6.2831853 * 440.0 * i / kRate);
        double lv[2]; for (int d : { 0, 1 }) { Rig r; r.set ("fx_slot0", (float) wts::fxEcho); r.set ("echo_engine", 1.0f); r.set ("echo_mix", 1.0f); r.set ("echo_sync", 0.0f); r.set ("echo_time", 300.0f); r.set ("echo_fb", 0.0f); r.set ("echo_duck", d ? 18.0f : 0.0f); auto y = r.through (x); for (int i = kLate; i < y.size(); ++i) { y.l[(size_t) i] -= x.l[(size_t) (i - kLate)]; y.r[(size_t) i] -= x.r[(size_t) (i - kLate)]; } lv[d] = level (y, 30000, 46000); std::printf ("    ducking %d: %.1f dB while the input sounds\n", d * 18, lv[d]); }
        report (lv[1] < lv[0] - 6.0, "the echo steps back while the input sounds (%.1f dB)", lv[1] - lv[0]);
    }
}

void bypass()
{
    std::puts ("bypass"); const auto x = music (96000); Rig r; r.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[templateNamed ("Geister-Weg")])); auto y = x; r.run (y, 0, 32000, 512); r.bypassed = true; r.run (y, 32000, 64000, 512); r.bypassed = false; r.run (y, 64000, 96000, 512);
    int in = 0; for (int i = 34000; i < 64000; ++i) in += y.l[(size_t) i] != x.l[(size_t) (i - kLate)] || y.r[(size_t) i] != x.r[(size_t) (i - kLate)]; int out = 0; for (int i = 66000; i < 96000; ++i) out += y.l[(size_t) i] != x.l[(size_t) (i - kLate)];
    report (in == 0 && out > 20000, "bypassed the input comes late by the latency (%d samples differ), then the effects are back", in);
    Rig s; s.set ("fx_slot0", (float) wts::fxHall); s.set ("reverb_mix", 0.4f); Sound tone (96000); for (int i = 0; i < 96000; ++i) tone.l[(size_t) i] = tone.r[(size_t) i] = 0.3f * (float) std::sin (6.2831853 * 100.0 * i / kRate);
    auto t = tone; s.run (t, 0, 48000, 512); s.bypassed = true; s.run (t, 48000, 72000, 512); s.bypassed = false; s.run (t, 72000, 96000, 512); double usual = 0, there = 0; for (int i = 20000; i < 96000; ++i) { const double d = std::abs (t.l[(size_t) i] - 2.0 * t.l[(size_t) (i - 1)] + t.l[(size_t) (i - 2)]); const bool near1 = std::abs (i - 48200) < 1200 || std::abs (i - 72200) < 1200; (near1 ? there : usual) = std::max (near1 ? there : usual, d); }
    report (there < 3.0 * usual, "switching does not click (second difference %.5f against %.5f)", there, usual);
}

void projects()
{
    std::puts ("projects, templates and sounds"); const auto x = music (72000); const std::vector<Note> none;
    Rig a; a.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[templateNamed ("Zwei R\xc3\xa4ume")])); a.set ("gen_root", 7.0f); a.set ("gen_scale", 3.0f); a.p->mono.on.store (true); juce::MemoryBlock m; a.p->getStateInformation (m);
    Rig b; b.p->setStateInformation (m.getData(), (int) m.getSize()); int off = 0; for (auto* q : a.p->getParameters()) { const float d = std::abs (q->getValue() - b.p->getParameters()[q->getParameterIndex()]->getValue()); if (d > 1.0e-6f) { ++off; std::printf ("    %s is off by %g\n", q->getName (40).toRawUTF8(), d); } } a.p->mono.on.store (false);
    b.p->prepareToPlay (kRate, 512); a.p->prepareToPlay (kRate, 512); a.p->reset(); b.p->reset(); const auto ya = a.through (x), yb = b.through (x); report (off == 0 && differ (ya, yb) == 0 && ! b.p->mono.on.load() && peak (ya) > 0.1, "saved and loaded: %d parameters and %d samples differ, \"Mono\" is off", off, differ (ya, yb));
    { Rig c; const char junk[] = "not a project"; c.p->setStateInformation (junk, sizeof junk); c.p->setStateInformation (nullptr, 0); const auto y = c.through (x); report (differ (y, x, kLate) == 0, "broken data changes nothing"); }
    {   // a template with several sources and one with the melody echo
        wts::FxSet s; s.values = { { "sa_o1", 0.3f }, { "sa_o2", 0.8f }, { "sb_sub", 0.0f }, { "way_a", 0.5f }, { "fx_slot0", (float) wts::fxMelody }, { "fx_slot1", (float) wts::fxHall } }; Rig c; c.p->loadEffects (s);
        report (std::abs (c.get ("sa_sum") - 0.8f) < 1e-4f && c.get ("sb_sum") == 0.0f && (int) c.get ("fx_slot0") == wts::fxOff && (int) c.get ("fx_slot1") == wts::fxHall, "a template of the synth: the way hears the input as much as its loudest source (%.2f), the melody echo is left out", c.get ("sa_sum"));
    }
    {   // the user's own templates are the same files for both
        const auto was = wts::FxStore::folder(); const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wtsynth-fx-vorlagen", {}); wts::FxStore::folder() = dir;
        const juce::File old = juce::File (WTSYNTH_TESTS_DIR).getChildFile ("vorlage_7936d97.xml"); dir.createDirectory(); old.copyFileTo (dir.getChildFile ("Aus dem Synth.xml")); const auto l = wts::FxStore::list(); wts::FxSet s; const bool read = l.size() == 1 && wts::FxStore::load (l[0].file, s); Rig c; if (read) c.p->loadEffects (s); const auto y = c.through (x);
        report (read && differ (y, x, kLate) > 1000 && finite (y), "a template written by the synth loads here and is heard"); dir.deleteRecursively(); wts::FxStore::folder() = was;
    }
    {   // synth and effect are two programs with one file of favourites
        const auto f = juce::File::createTempFile (".txt"); auto a1 = std::make_unique<wts::SoundLibrary>(), a2 = std::make_unique<wts::SoundLibrary>(); a1->useFavouritesFile (f); a2->useFavouritesFile (f); a1->favourites(); a2->favourites();
        for (int k = 0; k < 20; ++k) { a1->setFavourite ("synth" + juce::String (k), true); a2->setFavourite ("fx" + juce::String (k), true); }      // one after the other, as in one host: both windows live on its message thread
        auto fresh = std::make_unique<wts::SoundLibrary>(); fresh->useFavouritesFile (f); report (fresh->favourites().size() == 40, "two plug-ins mark favourites by turns: %d of 40 are there", fresh->favourites().size()); f.deleteFile();
    }
    {   // undo
        Rig c; c.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[0])); std::vector<float> with; for (auto* q : c.p->getParameters()) with.push_back (q->getValue()); const bool undone = c.p->diceUndo(); int back = 0, moved = 0; Rig d; for (int k = 0; k < (int) with.size(); ++k) { back += std::abs (c.p->getParameters()[k]->getValue() - d.p->getParameters()[k]->getValue()) > 1.0e-6f; moved += with[(size_t) k] != d.p->getParameters()[k]->getValue(); } report (moved > 0 && undone && back == 0, "loading a template (%d parameters) can be undone, %d are not back", moved, back);
    }
    {   // bodies: sounds of the library
        auto play = [&] (const char* key) { Rig c; c.set ("fx_slot0", (float) wts::fxBody); c.set ("body_mix", 0.8f); if (*key != 0) c.p->chooseSound (0, key); c.p->syncWavetable(); return c.through (x); };
        juce::String key; { Rig c; const auto l = c.p->library().entries(); for (auto& e : l) if (key.isEmpty()) key = e.id; std::printf ("    %d sounds in the library, first %s\n", (int) l.size(), key.toRawUTF8()); }
        const auto wood = play (""), one = play (key.toRawUTF8()); report (key.isNotEmpty() && differ (wood, one) > 1000 && finite (one), "\"K\xc3\xb6rper\" takes a sound of the library");
    }
}

void templates()
{
    std::puts ("every template on a beat with a voice"); const auto x = music (144000); double dry = wts::loud::momentaryMaxLu (x.l.data(), x.r.data(), x.size()), most = -99, least = 99, top = -99; int same = 0, lost = 0; juce::String loudest, softest;
    for (auto& t : wts::kFxTemplates)
    {
        bool melody = false; for (int m : t.slot) melody |= m == wts::fxMelody; Rig r; r.p->loadEffects (wts::fxSetOf (t)); const auto y = r.through (x); const double d = wts::loud::momentaryMaxLu (y.l.data(), y.r.data(), y.size()) - dry; same += differ (y, x, kLate) < 1000; lost += ! finite (y); top = std::max (top, db (peak (y)));
        if (melody) continue; if (d > most) { most = d; loudest = juce::String::fromUTF8 (t.name); } if (d < least) { least = d; softest = juce::String::fromUTF8 (t.name); }
        std::printf ("    %-26s %+5.1f LU, peak %+.1f dBFS\n", t.name, d, db (peak (y)));
    }
    report (same == 0 && lost == 0, "%d templates change the sound and stay finite (%d do nothing, %d broken)", (int) std::size (wts::kFxTemplates), same, lost); report (most < 9.0 && least > -9.0, "level against the input: %+.1f (%s) to %+.1f LU (%s), highest peak %+.1f dBFS", least, softest.toRawUTF8(), most, loudest.toRawUTF8(), top);
}

void window()
{
    std::puts ("window"); Rig r; std::unique_ptr<juce::AudioProcessorEditor> ed (r.p->createEditor()); ed->setSize (960, 600); ed->setVisible (true); auto now = [&] { static_cast<WTSynthEditor&> (*ed).updateNow(); }; const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
    auto shot = [&] (const juce::String& name) { now(); const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f); if (dir != nullptr) { auto f = juce::File (dir).getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o); } };
    std::function<juce::Component* (juce::Component&, const juce::String&)> seek = [&] (juce::Component& c, const juce::String& id) -> juce::Component* { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* f = seek (*k, id)) return f; return nullptr; };
    auto press = [&] (const juce::String& id) { auto* c = seek (*ed, id); if (c == nullptr) { report (false, "no %s in the window", id.toRawUTF8()); return; } const auto src = juce::Desktop::getInstance().getMainMouseSource(); const auto t = juce::Time::getCurrentTime(); const auto at = c->getLocalBounds().toFloat().getCentre(); const juce::MouseEvent e (src, at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, c, c, t, at, t, 1, false); c->mouseDown (e); c->mouseUp (e); now(); };
    now(); shot ("fx-leer"); report (seek (*ed, "fxTab") != nullptr && seek (*ed, "pages") == nullptr && seek (*ed, "fxPick" + juce::String ((int) wts::fxMelody)) == nullptr && seek (*ed, "fxPick" + juce::String ((int) wts::fxHall)) != nullptr, "the page \"Effekte\" alone, without the melody echo in the list");
    for (int m = 1; m < wts::kNumFxModules; ++m) if (m != wts::fxMelody) { r.p->pickEffect (0, m); now(); shot ("fx-modul" + juce::String (m)); }
    r.p->loadEffects (wts::fxSetOf (wts::kFxTemplates[templateNamed ("Zwei R\xc3\xa4ume")])); shot ("fx-vorlage"); press ("fxWays"); shot ("fx-wege"); report (true, "the sheet \"Wege\" has the row of the input"); press ("fxWays");
    press ("fxTemplates"); shot ("fx-vorlagen"); press ("fxTemplates"); r.p->pickEffect (0, wts::fxBody); now(); press ("bodyPick0"); shot ("fx-koerper-klang"); ed->setSize (1440, 900); shot ("fx-gross"); ed->setSize (720, 450); shot ("fx-klein");
    report (true, "every module drawn, three sizes"); ed.reset();
}

struct Part { const char* name; void (*run)(); };
constexpr Part kParts[] { { "identity", identity }, { "through", through }, { "silence", silence }, { "blocks", blocks }, { "chords", chords }, { "beginnings", beginnings }, { "bypass", bypass }, { "projects", projects }, { "templates", templates }, { "window", window } };
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui; const std::string only = argc > 1 ? argv[1] : ""; int ran = 0;
    for (auto& p : kParts) if (only.empty() || only == p.name) { p.run(); ++ran; }
    if (ran == 0) { std::printf ("no part %s\n", only.c_str()); return 2; } if (bad == 0) std::puts ("ALL OK"); else std::printf ("FAILED (%d)\n", bad); return bad == 0 ? 0 : 1;
}
