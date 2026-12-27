// Tests of the order "Hybrid 1: Klangkern" (docs/Hybrid-Plan.md, sections 4 and 11): the appended parameters and targets, shapers, drive per note, filter kinds, ways,
// small additions. Linked into WTSynthHostTests: every part is one more block at the end ("WTSynthHostTests hybrid <n>" runs one of them).
#include "FxRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HybridTest.h"

namespace hybridtest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using fxtest::kPi;
using Settings = std::vector<std::pair<const char*, float>>;

static void set (WTSynthProcessor& p, const char* id, float plain)
{
    auto* q = p.apvts.getParameter (id); if (q == nullptr) { report (false, "no parameter %s", id); return; }
    q->setValueNotifyingHost (q->convertTo0to1 (plain));
}
static void putAll (WTSynthProcessor& p, const Settings& s) { for (auto& [id, v] : s) set (p, id, v); }

// A plain sound to test on: one sharp saw, no effects, full sustain, all of it through the open filter
static const Settings kPlain { { "wt_table", 0 }, { "wt_pos", 1 }, { "cutoff", 20000 }, { "resonance", 0 }, { "flt_env", 0 }, { "amp_a", 0.002f }, { "amp_d", 0.3f }, { "amp_s", 1 }, { "amp_r", 0.05f }, { "unison", 1 }, { "detune", 0 }, { "sub_level", 0 },
                               { "drive", 0 }, { "chorus_mix", 0 }, { "echo_mix", 0 }, { "reverb_mix", 0 }, { "click_level", 0 }, { "noise_level", 0 }, { "voice_mode", 0 } };
struct Ev { double at; int note; int vel; };      // vel 0 = off
struct Stereo { Vec l, r; bool operator== (const Stereo& o) const { return l == o.l && r == o.r; } };

static std::unique_ptr<WTSynthProcessor> make (const Settings& s, double sr = 48000.0, int block = 512, const Settings& base = kPlain)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr, block); p->prepareToPlay (sr, block); p->setCurrentProgram (0);
    putAll (*p, base); putAll (*p, s); p->syncWavetable(); p->prepareToPlay (sr, block); return p;
}
// Notes and changes of parameters at exact samples: a change cuts the block, as a host with sample-exact automation does
static Stereo render (WTSynthProcessor& p, const std::vector<Ev>& ev, double seconds, int block, const std::vector<std::pair<double, Settings>>& turns = {})
{
    const double sr = p.getSampleRate(); const int n = (int) (seconds * sr); Stereo o; o.l.reserve ((size_t) n); o.r.reserve ((size_t) n);
    std::set<int> cuts; for (auto& t : turns) cuts.insert ((int) (t.first * sr));
    juce::AudioBuffer<float> b (2, block); int at = 0;
    while (at < n)
    {
        for (auto& t : turns) if ((int) (t.first * sr) == at) putAll (p, t.second);
        int m = std::min (block, n - at); if (auto c = cuts.upper_bound (at); c != cuts.end()) m = std::min (m, *c - at);
        juce::MidiBuffer mb; for (auto& e : ev) { const int k = (int) (e.at * sr); if (k >= at && k < at + m) mb.addEvent (e.vel > 0 ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), k - at); }
        b.setSize (2, m, false, false, true); p.processBlock (b, mb);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + m); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + m); at += m;
    }
    return o;
}
static bool sound (const Stereo& o, float& peak) { peak = 0; for (auto* v : { &o.l, &o.r }) for (float x : *v) { if (! std::isfinite (x)) return false; peak = std::max (peak, std::abs (x)); } return peak > 1.0e-3f && peak <= 1.0f; }
static float bend (const Vec& x, size_t a, size_t b) { float m = 0; for (size_t i = std::max<size_t> (a, 2); i < std::min (b, x.size()); ++i) m = std::max (m, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2])); return m; }      // largest second difference: a click stands out

static const std::vector<Ev> kSong { { 0.0, 48, 100 }, { 0.02, 55, 90 }, { 0.05, 63, 110 }, { 0.18, 48, 0 }, { 0.2, 36, 120 }, { 0.27, 55, 0 }, { 0.3, 48, 80 }, { 0.36, 36, 0 } };

// What section 11 of the plan asks of every new function
static void everywhere (const char* what, const Settings& s)
{
    float peak = 0; char rates[120] = {}; bool ok = true;
    auto first = make (s); const auto a = render (*first, kSong, 0.45, 512); ok = sound (a, peak);
    bool same = true; for (int blk : { 1, 17, 64 }) { auto p = make (s, 48000.0, blk); same = same && render (*p, kSong, 0.45, blk) == a; }
    report (ok && same, "%s: finite, peak %.2f, bit-identical in blocks of 1, 17, 64 and 512", what, peak);
    first->reset(); const bool again = render (*first, kSong, 0.45, 512) == a;
    juce::MemoryBlock state; first->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->prepareToPlay (48000.0, 512); q->setStateInformation (state.getData(), (int) state.getSize()); q->syncWavetable(); q->prepareToPlay (48000.0, 512);
    report (again && render (*q, kSong, 0.45, 512) == a, "%s: after reset like a fresh instance (%d), saved and loaded the same sound", what, again ? 1 : 0);
    float pk[2] {}; bool fine = true; int k = 0; for (double sr : { 44100.0, 96000.0 }) { auto p = make (s, sr); fine = sound (render (*p, kSong, 0.45, 512), pk[k++]) && fine; }
    std::snprintf (rates, sizeof rates, "%.2f and %.2f", pk[0], pk[1]); report (fine, "%s: 44.1 and 96 kHz sound too (peaks %s, 48 kHz %.2f)", what, rates, peak);
    // many notes at once: every voice is stolen, then legato
    std::vector<Ev> salvo; for (int i = 0; i < 40; ++i) salvo.push_back ({ 0.01 * i, 36 + (i * 7) % 48, 100 }); auto p = make (s); float hard = 0; fine = sound (render (*p, salvo, 0.6, 512), hard);
    Settings mono = s; mono.push_back ({ "voice_mode", 2 }); mono.push_back ({ "glide", 0.05f }); auto m = make (mono); float leg = 0; fine = sound (render (*m, { { 0, 48, 100 }, { 0.1, 60, 100 }, { 0.2, 43, 100 }, { 0.3, 43, 0 }, { 0.35, 60, 0 } }, 0.5, 512), leg) && fine;
    report (fine, "%s: 40 notes on %d voices and legato with glide stay finite (peaks %.2f, %.2f)", what, SynthEngine::kNumVoices, hard, leg);
}
// One control torn between two settings while a note is held: no step that neither of the steady sounds has
static void torn (const char* what, const Settings& base, const Settings& a, const Settings& b, double limitDb = 3.0, int note = 45)
{
    const std::vector<Ev> ev { { 0.0, note, 100 } }; Settings sa = base, sb = base; sa.insert (sa.end(), a.begin(), a.end()); sb.insert (sb.end(), b.begin(), b.end());
    auto pa = make (sa), pb = make (sb); const auto x = render (*pa, ev, 0.8, 512), y = render (*pb, ev, 0.8, 512); const float calm = std::max ({ bend (x.l, 4800, 38400), bend (y.l, 4800, 38400), 1.0e-4f });
    std::vector<std::pair<double, Settings>> turns; for (int k = 0; k < 12; ++k) turns.push_back ({ 0.12 + 0.0517 * k, k % 2 == 0 ? b : a }); auto p = make (sa); const auto z = render (*p, ev, 0.8, 512, turns); const float most = bend (z.l, 4800, 38400);
    report (db (most / calm) <= limitDb, "%s: largest bend of the wave %.4f, in the steady sounds %.4f (%+.1f dB, limit %+.1f)", what, most, calm, db (most / calm), limitDb);
}

// ------------------------------------------------ step 1: parameters and targets
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumHyParams; int bad = 0, names = 0;
    static const int lengths[] = { 32, 0, 32, 0, 32, 0, 32, 0, 16, 0, 0, 4, 0, 0, 32, 0, 32, 0, 8, 0, 8, 8, 8, 8, 8, 8, 8, -1, 0 }; static_assert (std::size (lengths) == kNumHyParams);
    static const char* const ids[] = { "o1_w1", "o1_w1a", "o1_w2", "o1_w2a", "o2_w1", "o2_w1a", "o2_w2", "o2_w2a", "vs_type", "vs_amt", "vs_bias", "vs_pos", "vs_mix", "vs_hp", "f1_ext", "f1_var", "f2_ext", "f2_var", "flt_route", "flt_bal", "way_o1", "way_o2", "way_o3", "way_spc", "way_noise", "sub_ext", "uni_stack", "o1_tbl_b", "o1_morph" };
    auto* wt = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("wt_table"));
    for (int k = 0; k < kNumHyParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kHyParams[k]; if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; }
        const int want = lengths[k] >= 0 ? lengths[k] : 1 + wt->choices.size() + kTableSpare; bad += (d.kind == FxKind::choice) != (want > 0) || (want > 0 && q->getNumSteps() != want) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); names += (int) s.size() != c->choices.size(); }
    }
    auto* b = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("o1_tbl_b")); bool list = b != nullptr && b->choices[0] == "Aus"; for (int i = 0; list && i < wt->choices.size(); ++i) list = b->choices[i + 1] == wt->choices[i];
    report (bad == 0 && names == 0 && list, "29 parameters at the very end, in the order of the plan, lists 32/32/16/4/8 long, table B names the list of wt_table behind \"Aus\" (%d wrong)", bad);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); int spare = 0, named = 0; std::set<juce::String> unique (dst->choices.begin(), dst->choices.end());
    for (int t = 73; t <= 85; ++t) spare += dst->choices[t].startsWith ("(frei"); for (int k = 0; k < kNumHyMod; ++k) named += dst->choices[kHyModTarget[k]] == kHyModNames[k];
    report (dst->choices.size() == 128 && (int) unique.size() == 128 && spare == 13 && named == kNumHyMod && kHyModTarget[0] == 64 && kHyModTarget[8] == 72 && kHyModTarget[9] == 86, "targets: 64 to 72 and 86 have their names (%d), 73 to 85 stay free (%d)", named, spare);
}
static void silentWhileOff()
{
    // everything that belongs to a function that is off may stand anywhere; connections to the new targets change nothing then
    Settings wild, routed; for (const char* id : { "o1_w1a", "o1_w2a", "o2_w1a", "o2_w2a", "vs_amt", "vs_bias", "o1_morph", "f1_var", "f2_var", "flt_bal" }) wild.push_back ({ id, 0.83f });
    wild.push_back ({ "vs_mix", 0.3f }); wild.push_back ({ "vs_hp", 200.0f }); wild.push_back ({ "vs_pos", 2.0f });
    static const char* const slots[][3] = { { "m8_src", "m8_dst", "m8_amt" }, { "m9_src", "m9_dst", "m9_amt" }, { "m10_src", "m10_dst", "m10_amt" }, { "m11_src", "m11_dst", "m11_amt" }, { "m12_src", "m12_dst", "m12_amt" }, { "m13_src", "m13_dst", "m13_amt" }, { "m14_src", "m14_dst", "m14_amt" }, { "m15_src", "m15_dst", "m15_amt" }, { "m16_src", "m16_dst", "m16_amt" } };
    for (int k = 0; k < 9; ++k) { routed.push_back ({ slots[k][0], 3.0f }); routed.push_back ({ slots[k][1], (float) (64 + k) }); routed.push_back ({ slots[k][2], 0.9f }); }
    int differs[2] {}; for (int prog : { 0, 40, 135, 219, 262 })
        for (int way : { 0, 1 })
        {
            Stereo o[2]; for (int k : { 0, 1 }) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (prog); for (int m = 8; way == 1 && m <= 16; ++m) set (*p, ("m" + std::to_string (m) + "_src").c_str(), 0.0f); if (k == 1) putAll (*p, way == 0 ? wild : routed); p->syncWavetable(); p->prepareToPlay (48000.0, 512); o[k] = render (*p, kSong, 0.45, 512); }
            differs[way] += ! (o[0] == o[1]);
        }
    report (differs[0] == 0 && differs[1] == 0, "off is off: values of the new functions (%d differ) and nine connections to their targets (%d differ) leave five programs bit-identical", differs[0], differs[1]);
}

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { silentWhileOff } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
