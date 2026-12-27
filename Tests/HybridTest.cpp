// Tests of the order "Hybrid 1: Klangkern" (docs/Hybrid-Plan.md, sections 4 and 11): the appended parameters and targets, shapers, drive per note, filter kinds, ways,
// small additions. Linked into WTSynthHostTests: every part is one more block at the end ("WTSynthHostTests hybrid <n>" runs one of them).
#include "FxRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HybridTest.h"
#include "Loudness.h"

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
// "unison" is a list: 0 = one voice
static const Settings kPlain { { "wt_table", 0 }, { "wt_pos", 1 }, { "cutoff", 20000 }, { "resonance", 0 }, { "flt_env_amt", 0 }, { "osc2_level", 0 }, { "f2_type", 0 }, { "amp_a", 0.002f }, { "amp_d", 0.3f }, { "amp_s", 1 }, { "amp_r", 0.05f }, { "tone", 20000 }, { "spread", 0 }, { "unison", 0 }, { "detune", 0 }, { "sub_level", 0 },
                               { "drive", 0 }, { "chorus_mix", 0 }, { "echo_mix", 0 }, { "reverb_mix", 0 }, { "click_level", 0 }, { "noise_level", 0 }, { "voice_mode", 0 }, { "fund_remove", 0 }, { "xover_dry", 0 }, { "dist_comp", 0 } };
struct Ev { double at; int note; int vel; };      // vel 0 = off
struct Stereo { Vec l, r; bool operator== (const Stereo& o) const { return l == o.l && r == o.r; } };

// The engine takes the settings over with the first block and glides there: ten milliseconds of silence, then a reset, as the other tests do it
static void settle (WTSynthProcessor& p) { juce::AudioBuffer<float> b (2, p.getBlockSize()); for (int n = 0; n < 480; n += b.getNumSamples()) { juce::MidiBuffer m; p.processBlock (b, m); } p.reset(); }
static std::unique_ptr<WTSynthProcessor> make (const Settings& s, double sr = 48000.0, int block = 512, const Settings& base = kPlain)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr, block); p->prepareToPlay (sr, block); p->setCurrentProgram (0);
    putAll (*p, base); putAll (*p, s); p->syncWavetable(); p->prepareToPlay (sr, block); settle (*p); return p;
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
    first->reset(); const auto z = render (*first, kSong, 0.45, 512); const bool again = z == a; if (! again) { int at = 0; float m = 0; for (int i = 0; i < (int) a.l.size(); ++i) { const float d = std::abs (a.l[(size_t) i] - z.l[(size_t) i]); if (d > 0 && at == 0) at = i; m = std::max (m, d); } std::printf ("    first difference at sample %d, at most %.6f\n", at, m); }
    juce::MemoryBlock state; first->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->prepareToPlay (48000.0, 512); q->setStateInformation (state.getData(), (int) state.getSize()); q->syncWavetable(); q->prepareToPlay (48000.0, 512); settle (*q);
    report (again && render (*q, kSong, 0.45, 512) == a, "%s: after reset like a fresh instance (%d), saved and loaded the same sound", what, again ? 1 : 0);
    float pk[2] {}; bool fine = true; int k = 0; for (double sr : { 44100.0, 96000.0 }) { auto p = make (s, sr); fine = sound (render (*p, kSong, 0.45, 512), pk[k++]) && fine; }
    std::snprintf (rates, sizeof rates, "%.2f and %.2f", pk[0], pk[1]); report (fine, "%s: 44.1 and 96 kHz sound too (peaks %s, 48 kHz %.2f)", what, rates, peak);
    // many notes at once: every voice is stolen, then legato
    std::vector<Ev> salvo; for (int i = 0; i < 40; ++i) salvo.push_back ({ 0.01 * i, 36 + (i * 7) % 48, 100 }); auto p = make (s); float hard = 0; fine = sound (render (*p, salvo, 0.6, 512), hard);
    Settings mono = s; mono.push_back ({ "voice_mode", 2 }); mono.push_back ({ "glide", 0.05f }); auto m = make (mono); float leg = 0; fine = sound (render (*m, { { 0, 48, 100 }, { 0.1, 60, 100 }, { 0.2, 43, 100 }, { 0.3, 43, 0 }, { 0.35, 60, 0 } }, 0.5, 512), leg) && fine;
    report (fine, "%s: 40 notes on %d voices and legato with glide stay finite (peaks %.2f, %.2f)", what, SynthEngine::kNumVoices, hard, leg);
}
// One control torn between two settings while a note is held: no step that neither of the steady sounds has
static float torn (const char* what, const Settings& base, const Settings& a, const Settings& b, double limitDb = 3.0, int note = 45, const std::vector<Settings>& between = {}, float least = 0.0f)
{
    const std::vector<Ev> ev { { 0.0, note, 100 } }; Settings sa = base, sb = base; sa.insert (sa.end(), a.begin(), a.end()); sb.insert (sb.end(), b.begin(), b.end());
    auto pa = make (sa), pb = make (sb); const auto x = render (*pa, ev, 0.8, 512), y = render (*pb, ev, 0.8, 512); float calm = std::max ({ least, bend (x.l, 4800, 38400), bend (y.l, 4800, 38400), 1.0e-4f });
    for (auto& m : between) { Settings sm = base; sm.insert (sm.end(), m.begin(), m.end()); auto pm = make (sm); calm = std::max (calm, bend (render (*pm, ev, 0.4, 512).l, 4800, 19200)); }      // a sound that is sharper on the way than at both ends, held still there
    std::vector<std::pair<double, Settings>> turns; for (int k = 0; k < 12; ++k) turns.push_back ({ 0.12 + 0.0517 * k, k % 2 == 0 ? b : a }); auto p = make (sa); const auto z = render (*p, ev, 0.8, 512, turns); const float most = bend (z.l, 4800, 38400);
    if (what != nullptr) report (db (most / calm) <= limitDb, "%s: largest bend of the wave %.4f, in the steady sounds %.4f (%+.1f dB, limit %+.1f)", what, most, calm, db (most / calm), limitDb);
    return most;
}

// ------------------------------------------------ step 1: parameters and targets
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumHyParams; int bad = 0, names = 0;
    static const int lengths[] = { 32, 0, 32, 0, 32, 0, 32, 0, 16, 0, 0, 4, 0, 0, 32, 0, 32, 0, 8, 0, 8, 8, 8, 8, 8, 8, 8, -1, 0, 8 }; static_assert (std::size (lengths) == kNumHyParams);
    static const char* const ids[] = { "o1_w1", "o1_w1a", "o1_w2", "o1_w2a", "o2_w1", "o2_w1a", "o2_w2", "o2_w2a", "vs_type", "vs_amt", "vs_bias", "vs_pos", "vs_mix", "vs_hp", "f1_ext", "f1_var", "f2_ext", "f2_var", "flt_route", "flt_bal", "way_o1", "way_o2", "way_o3", "way_spc", "way_noise", "sub_ext", "uni_stack", "o1_tbl_b", "o1_morph", "o_fund" };
    auto* wt = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("wt_table"));
    for (int k = 0; k < kNumHyParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kHyParams[k]; if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; }
        const int want = lengths[k] >= 0 ? lengths[k] : 1 + wt->choices.size() + kTableSpare; bad += (d.kind == FxKind::choice) != (want > 0) || (want > 0 && q->getNumSteps() != want) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); names += (int) s.size() != c->choices.size(); }
    }
    auto* b = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("o1_tbl_b")); bool list = b != nullptr && b->choices[0] == "Aus"; for (int i = 0; list && i < wt->choices.size(); ++i) list = b->choices[i + 1] == wt->choices[i];
    report (bad == 0 && names == 0 && list, "30 parameters at the very end, in the order of the plan, lists 32/32/16/4/8 long, table B names the list of wt_table behind \"Aus\" (%d wrong)", bad);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); int spare = 0, named = 0; std::set<juce::String> unique (dst->choices.begin(), dst->choices.end());
    for (int t = 73; t <= 85; ++t) spare += dst->choices[t].startsWith ("(frei"); for (int k = 0; k < kNumHyMod; ++k) named += dst->choices[kHyModTarget[k]] == kHyModNames[k];
    report (dst->choices.size() == 128 && (int) unique.size() == 128 && spare == 13 && named == kNumHyMod && kHyModTarget[0] == 64 && kHyModTarget[8] == 72 && kHyModTarget[9] == 86, "targets: 64 to 72 and 86 have their names (%d), 73 to 85 stay free (%d)", named, spare);
}
static void silentWhileOff()
{
    // everything that belongs to a function that is off may stand anywhere; connections to the new targets change nothing then
    Settings wild, routed; for (const char* id : { "o1_w1a", "o1_w2a", "o2_w1a", "o2_w2a", "vs_amt", "vs_bias", "o1_morph", "f1_var", "f2_var", "flt_bal" }) wild.push_back ({ id, 0.83f });
    wild.push_back ({ "vs_mix", 0.3f }); wild.push_back ({ "vs_pos", 2.0f });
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

// ------------------------------------------------ step 2: shapers
// Share of everything up to 16 kHz that is no partial of the note, in dB, of one held note through the whole plugin
static double residue (const Settings& s, int note)
{
    auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 1.75, 512); constexpr int n = 65536; const auto m = fxtest::spectrum (o.l, 16000, n, true); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0) * n / 48000.0;
    double all = 0, off = 0; const int top = (int) (16000.0 * n / 48000.0); for (int k = 12; k < top; ++k) { const double h = std::round (k / f0), d = std::abs (k - h * f0); all += m[(size_t) k]; if (h < 1.0 || d > 6.0) off += m[(size_t) k]; } return 10.0 * std::log10 (off / all + 1.0e-20);
}
static const Settings kSteady { { "wt_table", 0 }, { "wt_pos", 0.667f }, { "drift_cents", 0 }, { "timbre_drift", 0 }, { "voice_var", 0 }, { "out_trim", -12 } };
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static void shaperAlias()
{
    struct Goal { const char* what; int kind; float amount; double db[3]; };      // docs/Hybrid-Plan.md 4.1, measured with the prototype at twice the rate: at most 3 dB worse through the plugin
    static const Goal goals[] = { { "bent to the middle, k = 4", wkBendIn, 0.8f, { -101, -82, -62 } }, { "bent to the edge, k = 4", wkBendOut, 0.8f, { -101, -82, -62 } }, { "skew 0.8", wkSkew, 0.8333f, { -56, -49, -41 } }, { "sine folder x5", wkSineFold, 0.5f, { -70, -63, -54 } } };
    const int notes[3] { 48, 72, 96 }; double plain[3]; for (int i = 0; i < 3; ++i) plain[i] = residue (kSteady, notes[i]);
    for (auto& g : goals)
    {
        double got[3]; bool ok = true; for (int i = 0; i < 3; ++i) { got[i] = residue (with (kSteady, { { "o1_w1", (float) g.kind }, { "o1_w1a", g.amount } }), notes[i]); ok = ok && got[i] <= std::max (g.db[i] + 3.0, plain[i] + 3.0); }
        report (ok, "%s: residue C3 %.1f, C5 %.1f, C7 %.1f dB (goal %.0f / %.0f / %.0f + 3; without a shaper %.1f / %.1f / %.1f)", g.what, got[0], got[1], got[2], g.db[0], g.db[1], g.db[2], plain[0], plain[1], plain[2]);
    }
    juce::String all; double worst = -200; int at = 0; for (int k = 1; k < kNumWarpKinds; ++k) for (float a : { 0.4f, 1.0f }) for (int note : { 60, 96 }) { const double d = residue (with (kSteady, { { "o1_w1", (float) k }, { "o1_w1a", a } }), note); if (k != wkFlip && k != wkSteps && d > worst) { worst = d; at = k; } }
    report (worst < -30.0, "every kind but the two rough ones at 0.4 and 1.0, C4 and C7: residue at most %.1f dB (%s)", worst, hyn::warp[at]);
}
static double loudness (const Settings& s, int note) { auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 0.7, 512); return loud::momentaryMaxLu (o.l.data(), o.r.data(), (int) o.l.size()); }
static void shaperLevel()
{
    for (int k = wkSineFold; k <= wkHard; ++k)
    {
        double lo = 99, hi = -99; for (float pos : { 0.0f, 0.667f }) for (int note : { 36, 48, 60, 72 }) { const Settings base = with (kSteady, { { "wt_pos", pos } }); const double ref = loudness (base, note); for (float a : { 0.05f, 0.2f, 0.45f, 0.7f, 1.0f }) { const double d = loudness (with (base, { { "o1_w1", (float) k }, { "o1_w1a", a } }), note) - ref; if (std::abs (d) > 1.0) std::printf ("    position %.2f, note %d, amount %.2f: %+.2f LU\n", pos, note, a, d); lo = std::min (lo, d); hi = std::max (hi, d); } }
        report (lo > -1.0 && hi < 1.0, "%s: as loud as the original at every amount, sine and saw, C2 to C5 (%+.2f .. %+.2f LU)", hyn::warp[k], lo, hi);
    }
}
static void nothingOn() { everywhere ("test sound without any of it", {}); }
static void shaperTables()      // generated tables: the level match is measured on each of them
{
    double lo = 99, hi = -99; juce::String at; WTSynthProcessor names; auto* wt = dynamic_cast<juce::AudioParameterChoice*> (names.apvts.getParameter ("wt_table"));
    for (int t = 1; t < wt->choices.size(); t += 7) for (int k : { (int) wkSineFold, (int) wkTube }) for (int note : { 40, 64 })
    {
        const Settings base = with (kSteady, { { "wt_table", (float) t }, { "wt_pos", 0.4f } }); const double ref = loudness (base, note);
        for (float a : { 0.3f, 0.8f }) { const double d = loudness (with (base, { { "o1_w1", (float) k }, { "o1_w1a", a } }), note) - ref; if (std::abs (d) > std::max (std::abs (lo), std::abs (hi)) || lo > hi) at = wt->choices[t] + ", " + hyn::warp[k]; lo = std::min (lo, d); hi = std::max (hi, d); if (std::abs (d) > 1.0) std::printf ("    %s, %s, note %d, amount %.1f: %+.2f LU\n", wt->choices[t].toRawUTF8(), hyn::warp[k], note, a, d); }
    }
    report (lo > -1.0 && hi < 1.0, "folder and tube on every seventh table: as loud as the original (%+.2f .. %+.2f LU, furthest %s)", lo, hi, at.toRawUTF8());
}
static const Settings kTwo[] = { { { "o1_w1", wkBendIn }, { "o1_w1a", 0.7f }, { "o1_w2", wkSineFold }, { "o1_w2a", 0.5f } },
                                 { { "o1_w1", wkMirror }, { "o1_w1a", 0.6f }, { "o1_w2", wkSync }, { "o1_w2a", 0.4f }, { "unison", 2 }, { "detune", 20 }, { "spread", 0.6f }, { "timbre_drift", 0.5f } },
                                 { { "osc2_level", 0.8f }, { "osc2_table", 0 }, { "o2_w1", wkTube }, { "o2_w1a", 0.5f }, { "o2_w2", wkDark }, { "o2_w2a", 0.4f }, { "o1_w1", wkBright }, { "o1_w1a", 0.5f } },
                                 { { "osc2_level", 0.8f }, { "osc2_table", 1 }, { "osc2_route", 3 }, { "osc2_semi", 7 }, { "sync_ratio", 1.7f }, { "o1_w1", wkSkew }, { "o1_w1a", 0.6f }, { "o2_w1", wkReorder }, { "o2_w1a", 0.9f }, { "o2_w2", wkHard }, { "o2_w2a", 0.6f } },
                                 { { "osc2_level", 0.5f }, { "osc2_table", 1 }, { "osc2_route", 1 }, { "o2_w1", wkTriFold }, { "o2_w1a", 0.6f }, { "osc_warp", 0.4f }, { "ring_mix", 0.3f }, { "o1_w1", wkSteps }, { "o1_w1a", 0.5f }, { "o1_w2", wkFlip }, { "o1_w2a", 0.3f } },
                                 { { "osc2_level", 0.8f }, { "osc2_table", 1 }, { "osc2_unison", 3 }, { "osc2_detune", 15 }, { "osc2_spread", 0.5f }, { "o2_w1", wkBendOut }, { "o2_w1a", 0.7f }, { "o2_w2", wkPulse }, { "o2_w2a", 0.5f }, { "timbre_drift", 0.5f } } };
static const char* const kTwoNames[] = { "bent and folded", "mirror and window sync, unison 3", "pulse through the tube, one-pole filters", "both oscillators synced and shaped", "shaped modulator, warp, ring", "oscillator 2 in unison, shaped" };
template <int K> static void shaperEverywhere() { everywhere (kTwoNames[K], kTwo[K]); }
static void shaperTorn (int from, int to)
{
    for (int k = from; k < to; ++k)
    {
        char what[80]; std::snprintf (what, sizeof what, "%s: amount torn from 0 to 1", hyn::warp[k]);
        std::vector<Settings> way; for (float a = 0.05f; a < 0.99f; a += 0.075f) way.push_back ({ { "o1_w1", (float) k }, { "o1_w1a", a } });
        torn (what, with (kSteady, { { "wt_pos", 0.0f }, { "o1_w1", (float) k } }), { { "o1_w1a", 0.0f } }, { { "o1_w1a", 1.0f } }, k == wkFlip ? 6.0 : 3.0, 45, way);      // the edge of the flip runs against the phase while its amount rises: up to twice as steep all by itself
        std::snprintf (what, sizeof what, "%s: switched on and off", hyn::warp[k]); torn (what, with (kSteady, { { "wt_pos", 0.0f }, { "o1_w1a", 0.7f } }), { { "o1_w1", 0.0f } }, { { "o1_w1", (float) k } }, 3.0, 45, way);
    }
}
static void shaperSwitch()
{
    torn ("oscillator 1, another kind (sine folder and mirror)", with (kSteady, { { "wt_pos", 0.0f }, { "o1_w1a", 0.7f } }), { { "o1_w1", wkSineFold } }, { { "o1_w1", wkMirror } });
    torn ("oscillator 2, switched on and off", with (kSteady, { { "wt_pos", 0.0f }, { "osc1_level", 0.0f }, { "osc2_level", 1.0f }, { "osc2_table", 1 }, { "osc2_pos", 0.0f }, { "o2_w2a", 0.7f } }), { { "o2_w2", 0.0f } }, { { "o2_w2", wkBendIn } });
    // switched on with amount 0 it must not be heard at all: the doubled rate comes and goes under a sounding note
    for (int osc : { 1, 2 }) for (int uni : { 1, 3 })
    {
        const Settings base = with (kSteady, { { "wt_pos", 0.3f }, { "timbre_drift", 0.4f }, { "osc2_level", osc == 2 ? 1.0f : 0.0f }, { "osc1_level", osc == 2 ? 0.0f : 1.0f }, { "osc2_table", 1 }, { "osc2_pos", 0.3f }, { "unison", (float) (uni - 1) }, { "osc2_unison", (float) uni }, { "detune", 12 }, { "osc2_detune", 12 }, { "spread", 0.7f }, { "osc2_spread", 0.7f } });
        const char* id = osc == 1 ? "o1_w1" : "o2_w1"; const std::vector<Ev> ev { { 0.0, 52, 100 } }; auto a = make (base), b = make (base); const auto x = render (*a, ev, 0.7, 512), y = render (*b, ev, 0.7, 512, { { 0.2, { { id, wkSineFold } } }, { 0.45, { { id, 0.0f } } } });
        Vec d (x.l.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = y.l[i] - x.l[i]; const double err = db (fxtest::rms (d, 9700, 33000) / fxtest::rms (x.l, 9700, 33000)), bend0 = bend (x.l, 4800, 33000), bend1 = bend (y.l, 4800, 33000);
        report (err < -45.0 && bend1 < 1.4 * bend0, "oscillator %d (unison %d): a shaper at amount 0 comes and goes unheard (difference %.1f dB, largest bend %.4f against %.4f)", osc, uni, err, bend1, bend0);
    }
}

// ------------------------------------------------ step 3: drive per note
static Settings driven (int kind, float amount, const Settings& more = {}) { return with (with (kSteady, { { "vs_type", (float) kind }, { "vs_amt", amount } }), more); }
static const float kSix = (float) (std::log2 (6.0) / std::log2 (24.0));      // factor 6, the listening example
static void driveNotes()
{
    // What a chord has beyond its notes played one by one, 0.35 s of it: the drive may not make any
    const int notes[3] { 48, 51, 55 };
    auto between = [&] (const Settings& s)
    {
        std::vector<Ev> chord; Vec sum; for (int n : notes) { chord.push_back ({ 0.0, n, 100 }); auto p = make (s); const auto o = render (*p, { { 0.0, n, 100 } }, 0.5, 512); if (sum.empty()) sum = o.l; else for (size_t i = 0; i < sum.size(); ++i) sum[i] += o.l[i]; }
        auto p = make (s); const auto o = render (*p, chord, 0.5, 512); Vec d (sum.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = o.l[i] - sum[i]; return db (fxtest::rms (d, 7200, 24000) / fxtest::rms (o.l, 7200, 24000));
    };
    const Settings quiet { { "out_trim", -24 } }; const double plain = between (with (kSteady, quiet));
    for (int k = 1; k < kNumVoiceDrives; ++k) { const double a = between (driven (k, kSix, quiet)), b = between (driven (k, 1.0f, with (quiet, { { "vs_bias", 0.6f }, { "cutoff", 3000 } }))); report (a < -70.0 && b < -70.0, "%s: C3 Eb3 G3 against the three notes one by one: %.1f dB at factor 6, %.1f dB at factor 24 (limit -70, without the drive %.1f)", hyn::drive[k], a, b, plain); }
    const double summed = between (with (kSteady, with (quiet, { { "drive", 0.6f } }))); report (summed > -40.0, "the same measure on the drive behind the voices, which is meant to mix: %.1f dB (the measure hears it)", summed);
}
static void driveAlias()
{
    // docs/Hybrid-Plan.md 4.2: factor 24, saw, C5. The other notes and kinds are measured, their goals follow from the same table of the prototype.
    const double tube = residue (driven (vdTube, 1.0f), 72), hard = residue (driven (vdHard, 1.0f), 72); report (tube <= -55.0 && hard <= -53.0, "factor 24, saw at C5: residue tube %.1f dB (goal -58 + 3), hard %.1f dB (goal -56 + 3)", tube, hard);
    for (int k = 1; k < kNumVoiceDrives; ++k) { double r[3]; int i = 0; for (int n : { 48, 60, 84 }) r[i++] = residue (driven (k, kSix, { { "cutoff", 3000 } }), n); report (std::max ({ r[0], r[1], r[2] }) < -60.0, "%s, factor 6 behind a filter at 3 kHz: residue C3 %.1f, C4 %.1f, C6 %.1f dB", hyn::drive[k], r[0], r[1], r[2]); }
}
static void driveLevel (int from, int to)
{
    for (int k = from; k < to; ++k)
    {
        double lo = 99, hi = -99; for (float pos : { 0.0f, 0.667f }) for (int note : { 36, 48, 60, 72 }) { const Settings base = with (kSteady, { { "wt_pos", pos } }); const double ref = loudness (base, note); for (float a : { 0.0f, 0.25f, kSix, 1.0f }) for (float bias : { 0.0f, 0.7f })
        { const double d = loudness (with (base, { { "vs_type", (float) k }, { "vs_amt", a }, { "vs_bias", bias } }), note) - ref; lo = std::min (lo, d); hi = std::max (hi, d); } }
        report (lo > -1.0 && hi < 1.0, "%s: as loud as without it, sine and saw, C2 to C5, factor 1 to 24, bias 0 and 0.7 (%+.2f .. %+.2f LU)", hyn::drive[k], lo, hi);
    }
}
static void driveLate()
{
    // Below its limit the hard curve is a straight line: the whole voice has to come 15 samples later and otherwise as it was, whatever goes around the drive
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "osc1_level", 0.5f }, { "sub_level", 0.4f }, { "noise_level", 0.3f }, { "noise_post", 1 }, { "click_level", 0.5f }, { "click_pre_flt", 0 }, { "amp_a", 0.001f } }), on { { "vs_type", vdHard }, { "vs_amt", 0.0f }, { "vs_mix", 0.0f } };
    const std::vector<Ev> ev { { 0.0, 45, 100 } }; auto a = make (base), b = make (with (base, on)); const auto x = render (*a, ev, 0.5, 512), y = render (*b, ev, 0.5, 512);
    auto late = [&] (int from, int to) { double e = 0, all = 0; for (int i = from; i < to; ++i) { const double d = (double) y.l[(size_t) (i + drive::kLate)] - (double) x.l[(size_t) i]; e += d * d; all += (double) x.l[(size_t) i] * (double) x.l[(size_t) i]; } return 10.0 * std::log10 (e / all + 1.0e-20); };
    const double hold = late (9600, 23000), start = late (0, 2400); report (hold < -45.0 && start < -25.0, "sub, noise and click behind the filters keep their place beside the drive: held %.1f dB, first 50 ms %.1f dB off the sound 15 samples earlier", hold, start);
    double worst = -200; for (int k = 1; k < kNumVoiceDrives; ++k) { auto p = make (driven (k, 0.6f, { { "vs_bias", 1.0f } })); const auto o = render (*p, { { 0.0, 57, 100 } }, 0.6, 512); double m = 0; for (int i = 9600; i < 28800; ++i) m += (double) o.l[(size_t) i]; worst = std::max (worst, (double) db ((float) (std::abs (m) / 19200.0) / fxtest::rms (o.l, 9600, 28800))); }
    report (worst < -40.0, "full bias leaves no offset behind (%.1f dB against the sound)", worst);
    auto p = make ({}); report (p->getLatencySamples() == 38, "the plugin still reports %d samples", p->getLatencySamples());
}
static void driveHighpass()
{
    auto level = [] (const Settings& s, int note) { auto p = make (s); return db (fxtest::rms (render (*p, { { 0.0, note, 100 } }, 0.6, 512).l, 9600, 28800)); };
    const Settings sine = with (kSteady, { { "wt_pos", 0.0f } }); auto hz = [] (int n) { return (float) (440.0 * std::exp2 ((n - 69) / 12.0)); };
    double off = 0; for (int n : { 24, 33, 45, 57, 69 }) { const double r = (double) hz (n) / 110.0, want = -10.0 * std::log10 (1.0 + std::pow (r, -8.0)), got = (double) (level (with (sine, { { "vs_hp", 110.0f } }), n) - level (sine, n)); off = std::max (off, std::abs (got - want)); }
    report (off < 0.5, "high-pass at 110 Hz, without a drive: 24 dB per octave from C1 to A4 (at most %.2f dB off)", off);
    const Settings both = with (sine, { { "sub_level", 0.6f } }); const double sub = (double) level (with (both, { { "vs_hp", 400.0f } }), 33), alone = (double) level (with (both, { { "osc1_level", 0.0f } }), 33); report (std::abs (sub - alone) < 0.3, "the sub goes around it: A1 with the high-pass at 400 Hz %.1f dB, the sub alone %.1f dB", sub, alone);
}
static const Settings kDriven[] = { { { "vs_type", vdTube }, { "vs_amt", kSix }, { "vs_bias", 0.3f }, { "cutoff", 500 }, { "flt_env_amt", 0.5f }, { "flt_d", 0.3f }, { "unison", 1 }, { "detune", 12 }, { "spread", 0.6f }, { "f2_type", 1 }, { "f2_cutoff", 6000 }, { "vs_hp", 90 } },
                                    { { "vs_type", vdHard }, { "vs_amt", 0.8f }, { "vs_pos", vpBefore }, { "vs_mix", 0.6f }, { "noise_level", 0.4f }, { "noise_post", 1 }, { "sub_level", 0.5f }, { "click_level", 0.6f }, { "click_pre_flt", 0 }, { "cutoff", 1500 }, { "resonance", 0.6f }, { "osc2_level", 0.6f }, { "osc2_table", 1 }, { "osc2_semi", 7 } },
                                    { { "vs_type", vdDiode }, { "vs_amt", 0.4f }, { "vs_pos", vpBehind }, { "vs_bias", 0.8f }, { "voice_width", 0.7f }, { "f2_type", 3 }, { "f2_cutoff", 2500 }, { "f2_res", 0.5f }, { "spc_level", 0.5f }, { "spc_model", 1 }, { "spc_route", 1 }, { "m1_src", 3 }, { "m1_dst", 68 }, { "m1_amt", 0.8f } } };
static const char* const kDrivenNames[] = { "tube between two filters, unison, high-pass", "hard in front, sub, noise and click around it", "diode behind both, moved by the matrix" };
template <int K> static void driveEverywhere() { everywhere (kDrivenNames[K], kDriven[K]); }
static void driveTorn()
{
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "vs_type", vdTube }, { "vs_amt", kSix }, { "sub_level", 0.3f } });
    std::vector<Settings> way; for (float a = 0.05f; a < 0.99f; a += 0.1f) way.push_back ({ { "vs_amt", a } });
    torn ("drive: amount torn from 0 to 1", base, { { "vs_amt", 0.0f } }, { { "vs_amt", 1.0f } }, 3.0, 45, way);
    torn ("drive: bias torn", base, { { "vs_bias", 0.0f } }, { { "vs_bias", 1.0f } }); torn ("drive: mix torn", base, { { "vs_mix", 0.0f } }, { { "vs_mix", 1.0f } });
    torn ("high-pass torn from 20 to 400 Hz", base, { { "vs_hp", 20.0f } }, { { "vs_hp", 400.0f } });
}
static void driveSwitch()
{
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "vs_amt", kSix }, { "sub_level", 0.3f }, { "f2_type", 1 }, { "f2_cutoff", 3000 }, { "cutoff", 4000 } });
    torn ("drive switched on and off", base, { { "vs_type", 0.0f } }, { { "vs_type", vdTube } }); torn ("drive: tube and hard", base, { { "vs_type", vdTube } }, { { "vs_type", vdHard } });
    torn ("drive: in front of and behind the filters", with (base, { { "vs_type", vdTape } }), { { "vs_pos", vpBefore } }, { { "vs_pos", vpBehind } }); torn ("drive: between and behind", with (base, { { "vs_type", vdDiode } }), { { "vs_pos", vpBetween } }, { { "vs_pos", vpBehind } });
}

// ------------------------------------------------ step 4: filter kinds
static const Settings kThin { { "osc1_level", 0.12f }, { "out_trim", 0 } };      // small enough for the saturations inside to stay straight
static float level (const Settings& s, int note, double from = 0.25, double to = 0.6) { auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, to, 512); return db (fxtest::rms (o.l, (size_t) (from * 48000), (size_t) (to * 48000))); }
static void kindAnswers()
{
    // The answer of the picture (ext::answer) against a sine through the plugin, both filters
    double worst = 0; juce::String where; const Settings sine = with (with (kSteady, kThin), { { "wt_pos", 0.0f }, { "svf_res_comp", 0 }, { "mod_key_cut", 0 }, { "f2_key", 0 } });
    for (int k : { (int) fkNotch, (int) fkBell, (int) fkLow24, (int) fkHigh24, (int) fkBand24, (int) fkMorph, (int) fkVowel, (int) fkPhaser }) for (int slot : { 0, 1 }) for (int note : { 45, 69, 88 })
    {
        const bool warm = k >= fkLow24 && k <= fkBand24; const float var = warm ? 0.0f : 0.35f, res = 0.4f; const double off = (double) level (sine, note);
        const double got = (double) level (with (sine, { { slot == 0 ? "f1_ext" : "f2_ext", (float) k }, { slot == 0 ? "f1_var" : "f2_var", var }, { slot == 0 ? "cutoff" : "f2_cutoff", 900.0f }, { slot == 0 ? "resonance" : "f2_res", res } }), note) - off;
        ext::Coefs c; ext::make (c, k, std::log2 (900.0), (double) res, (double) var, (double) note, 48000.0); const double want = 20.0 * std::log10 (std::abs (ext::answer (k, c, 440.0 * std::exp2 ((note - 69) / 12.0), 48000.0)));
        if (want > -50.0 && std::abs (got - want) > worst) { worst = std::abs (got - want); where = juce::String (hyn::filter[k]) + ", filter " + juce::String (slot + 1) + ", note " + juce::String (note); }
    }
    report (worst < 0.5, "eight kinds in both filters do what their picture shows (at most %.2f dB off: %s)", worst, where.toRawUTF8());
}
static void kindComb()
{
    // Plucked: 10 ms of noise into the comb, the note must be in tune with the key
    double worst = 0; juce::String all; for (int k : { (int) fkCombBright, (int) fkCombHollow }) for (int note : { 33, 45, 57, 69, 81, 96 })
    {
        const Settings s = with (kSteady, { { "f1_ext", (float) k }, { "resonance", 0.8f }, { "f1_var", 0.5f }, { "cutoff", 20000 }, { "mod_key_cut", 0 }, { "osc1_level", 0 }, { "click_level", 1 }, { "click_pre_flt", 1 }, { "click_ms", 10 }, { "voice_var", 0 } });
        auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 1.3, 512); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0); double best = 0, at = 0;
        for (double ct = -20; ct <= 20; ct += 0.25) { const double w = -2.0 * kPi * f0 * std::exp2 (ct / 1200.0) / 48000.0; std::complex<double> h = 0; const std::complex<double> st = std::polar (1.0, w); std::complex<double> ph = 1.0; for (int i = 0; i < 48000; ++i) { h += (double) o.l[(size_t) (i + 9600)] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / 48000.0)) * ph; ph *= st; } if (std::abs (h) > best) { best = std::abs (h); at = ct; } }
        all << juce::String (at, 2) << " "; worst = std::max (worst, std::abs (at));
    }
    report (worst <= 2.0, "comb, bright and hollow, A1 to C7: %sct off (limit 2)", all.toRawUTF8());
    // no hum: a sawtooth with an offset of its own through a loop that rings for 20 s
    auto p = make (with (kSteady, { { "f1_ext", fkCombBright }, { "resonance", 1.0f }, { "wt_table", 3 } })); const auto o = render (*p, { { 0.0, 45, 100 } }, 1.0, 512); double m = 0; for (int i = 24000; i < 48000; ++i) m += (double) o.l[(size_t) i]; const float dc = db ((float) (std::abs (m) / 24000.0) / fxtest::rms (o.l, 24000, 48000));
    report (dc < -40.0f, "comb at full decay collects no offset (%.1f dB)", dc);
}
static void kindDiffusor()
{
    double worst = 0; const Settings sine = with (with (kSteady, kThin), { { "wt_pos", 0.0f }, { "mod_key_cut", 0 } });
    for (float var : { 0.0f, 0.545f, 1.0f }) for (int note : { 40, 57, 69, 81, 93 }) worst = std::max (worst, (double) std::abs (level (with (sine, { { "f1_ext", fkDiffusor }, { "f1_var", var }, { "cutoff", 440 }, { "resonance", 0.3f }, { "svf_res_comp", 0 } }), note, 0.35) - level (sine, note, 0.35)));
    report (worst < 0.1, "diffusor, 4, 28 and 48 stages: level of a sine unchanged from E2 to A6 (at most %.3f dB)", worst);
}
static void kindDiode()
{
    // sings by itself at full resonance: the note is let go into the loop and has to stay
    const Settings s = with (kSteady, { { "f1_ext", fkDiode }, { "resonance", 1.0f }, { "f1_var", 0.3f }, { "cutoff", 880 }, { "mod_key_cut", 0 }, { "osc1_level", 0 }, { "click_level", 1 }, { "click_pre_flt", 1 } }); auto p = make (s); const auto o = render (*p, { { 0.0, 45, 100 } }, 1.4, 512); const float early = db (fxtest::rms (o.l, 19200, 24000)), late = db (fxtest::rms (o.l, 60000, 66000));
    double best = 0, at = 0; for (double f = 600; f < 1200; f += 2) { std::complex<double> h = 0; for (int i = 0; i < 24000; ++i) h += (double) o.l[(size_t) (i + 38400)] * std::polar (1.0, -2.0 * kPi * f * i / 48000.0); if (std::abs (h) > best) { best = std::abs (h); at = f; } }
    report (late > -50.0f && std::abs (late - early) < 1.0f && std::abs (1200.0 * std::log2 (at / 880.0)) < 60.0, "diode at full resonance sings on: %.1f dB after 0.4 s, %.1f dB after 1.3 s, at %.0f Hz for 880", early, late, at);
}
static const Settings kKinds[] = { { { "f1_ext", fkCombBright }, { "f1_var", 0.62f }, { "resonance", 0.7f }, { "cutoff", 5000 }, { "f2_ext", fkNotch }, { "f2_cutoff", 900 }, { "f2_res", 0.5f }, { "vs_type", vdTube }, { "vs_amt", 0.4f } },
                                   { { "f1_ext", fkDiffusor }, { "cutoff", 420 }, { "resonance", 0.3f }, { "f2_ext", fkVowel }, { "f2_var", 0.4f }, { "f2_cutoff", 1100 }, { "f2_res", 0.5f }, { "unison", 1 }, { "spread", 0.7f }, { "detune", 14 }, { "m1_src", 3 }, { "m1_dst", 69 }, { "m1_amt", 0.6f }, { "m2_src", 3 }, { "m2_dst", 70 }, { "m2_amt", 0.9f } },
                                   { { "f1_ext", fkDiode }, { "f1_var", 0.6f }, { "cutoff", 600 }, { "resonance", 0.95f }, { "flt_env_amt", 0.5f }, { "f2_ext", fkPhaser }, { "f2_cutoff", 1500 }, { "f2_res", 0.8f }, { "f2_env", 1.0f } },
                                   { { "f1_ext", fkSampler }, { "f1_var", 0.6f }, { "cutoff", 3000 }, { "resonance", 0.4f }, { "f2_ext", fkRing }, { "f2_var", 1.0f }, { "f2_cutoff", 1500 }, { "f2_res", 0.7f }, { "voice_width", 0.6f } },
                                   { { "f1_ext", fkLow24 }, { "f1_var", 0.8f }, { "cutoff", 700 }, { "resonance", 0.8f }, { "flt_env_amt", 0.6f }, { "f2_ext", fkBand24 }, { "f2_cutoff", 1800 }, { "f2_res", 0.4f }, { "noise_level", 0.3f }, { "noise_post", 1 }, { "svf_res_comp", 1 } },
                                   { { "f1_ext", fkMorph }, { "f1_var", 0.3f }, { "cutoff", 1200 }, { "resonance", 0.7f }, { "f2_ext", fkHigh24 }, { "f2_cutoff", 200 }, { "f2_res", 0.6f }, { "m1_src", 3 }, { "m1_dst", 69 }, { "m1_amt", 1.0f } },
                                   { { "f1_ext", fkCombHollow }, { "f1_var", 0.3f }, { "resonance", 0.9f }, { "cutoff", 9000 }, { "f2_ext", fkBell }, { "f2_cutoff", 2000 }, { "f2_res", 0.8f }, { "f2_var", 0.3f }, { "noise_level", 0.2f }, { "unison", 1 }, { "spread", 1.0f } } };
static const char* const kKindNames[] = { "bright comb, tube, notch", "diffusor and vowel, stereo, both moved", "diode singing, phaser", "sampler and ring, wide", "low-pass and band-pass 24 dB", "morph and high-pass 24 dB", "hollow comb and bell, stereo" };
template <int K> static void kindEverywhere() { everywhere (kKindNames[K], kKinds[K]); }
static void kindSwitch (int from, int to)
{
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "cutoff", 900 }, { "resonance", 0.4f }, { "f2_cutoff", 900 }, { "f2_res", 0.4f }, { "mod_key_cut", 0 } });
    for (int k = from; k < to; ++k) { char what[90]; std::snprintf (what, sizeof what, "filter %d: %s comes and goes", 1 + k % 2, hyn::filter[k]); torn (what, base, { { k % 2 == 0 ? "f1_ext" : "f2_ext", 0.0f } }, { { k % 2 == 0 ? "f1_ext" : "f2_ext", (float) k } }); }
    if (to == kNumFilterKinds) { torn ("from the bright comb to the hollow one", base, { { "f1_ext", fkCombBright } }, { { "f1_ext", fkCombHollow } }); torn ("from the vowel to the ladder", base, { { "f1_ext", fkVowel } }, { { "f1_ext", fkDiode } }); }
}
// Limit: the cutoff of the old low-pass, torn the same way (it glides within 10 ms and so do these). The diffusor holds a sixth of a second of sound when its corner is this low;
// torn open it lets go of all of that as a chirp, which is what it is for: measured against 12 dB more.
static void kindTorn (int from, int to)
{
    const Settings old = with (kSteady, { { "wt_pos", 0.0f }, { "cutoff", 900 }, { "resonance", 0.4f }, { "mod_key_cut", 0 } }); const float least = torn (nullptr, old, { { "cutoff", 100.0f } }, { { "cutoff", 6000.0f } });
    for (int k = from; k < to; ++k)
    {
        const Settings base = with (old, { { "f1_ext", (float) k } }); std::vector<Settings> way; for (float a = 0.1f; a < 0.99f; a += 0.1f) way.push_back ({ { "f1_var", a } });
        char what[90]; std::snprintf (what, sizeof what, "%s: Var torn from 0 to 1", hyn::filter[k]); torn (what, base, { { "f1_var", 0.0f } }, { { "f1_var", 1.0f } }, 3.0, 45, way, least);
        way.clear(); for (float hz : { 200.0f, 400.0f, 800.0f, 1600.0f, 3000.0f }) way.push_back ({ { "cutoff", hz } }); std::snprintf (what, sizeof what, "%s: cutoff torn from 100 to 6000 Hz", hyn::filter[k]); torn (what, base, { { "cutoff", 100.0f } }, { { "cutoff", 6000.0f } }, k == fkDiffusor ? 12.0 : 3.0, 45, way, least);
    }
}

// ------------------------------------------------ step 5: ways
static const Settings kPair { { "wt_pos", 0.0f }, { "mod_key_cut", 0 }, { "f2_key", 0 }, { "f1_ext", fkBell }, { "cutoff", 700 }, { "resonance", 0.8f }, { "f1_var", 0.5f }, { "f2_ext", fkHigh24 }, { "f2_cutoff", 1000 }, { "f2_res", 0.3f }, { "f2_var", 0.0f } };
static void wayLevels()
{
    // A sine through the plugin against the answers of the two filters, put together the way the switches say
    const Settings sine = with (with (kSteady, kThin), kPair); Settings bare = with (sine, { { "f1_ext", 0 }, { "f2_ext", 0 }, { "f2_type", 0 }, { "cutoff", 20000 }, { "resonance", 0.0f } }); double worst = 0; juce::String where;
    const struct { const char* name; float route, way, bal; } cases[] { { "series, as before", 0, wyAsBefore, 0.5f }, { "series, filter 1", 0, wyFilter1, 0.5f }, { "series, filter 2", 0, wyFilter2, 0.5f }, { "series, both", 0, wyBoth, 0.5f }, { "series, past", 0, wyDirect, 0.5f }, { "beside, balance 0", 1, 0, 0 }, { "beside, balance 0.5", 1, 0, 0.5f },
                                                                         { "beside, balance 1", 1, 0, 1 }, { "beside, filter 1", 1, wyFilter1, 0.3f }, { "beside, filter 2", 1, wyFilter2, 0.3f }, { "beside, past", 1, wyDirect, 0.3f } };
    for (int note : { 57, 76, 88 })
    {
        const double hz = 440.0 * std::exp2 ((note - 69) / 12.0), open = (double) level (with (bare, { { "way_o1", wyDirect } }), note); ext::Coefs a, b; ext::make (a, fkBell, std::log2 (700.0), 0.8, 0.5, note, 48000.0); ext::make (b, fkHigh24, std::log2 (1000.0), 0.3, 0.0, note, 48000.0);
        const std::complex<double> h1 = ext::answer (fkBell, a, hz, 48000.0), h2 = ext::answer (fkHigh24, b, hz, 48000.0);
        for (auto& c : cases)
        {
            const double k1 = std::cos (0.5 * kPi * c.bal), k2 = std::sin (0.5 * kPi * c.bal); const int way = (int) c.way; std::complex<double> want;
            if (way == wyDirect) want = 1.0; else if (c.route == 0) want = way == wyFilter2 ? h2 : h1 * h2; else want = (way == wyFilter2 ? 0.0 : k1) * h1 + (way == wyFilter1 ? 0.0 : k2) * h2;
            const double got = (double) level (with (sine, { { "flt_route", c.route }, { "way_o1", c.way }, { "flt_bal", c.bal } }), note) - open, off = std::abs (got - 20.0 * std::log10 (std::abs (want))); if (20.0 * std::log10 (std::abs (want)) > -45.0 && off > worst) { worst = off; where = juce::String (c.name) + ", note " + juce::String (note); }
        }
    }
    report (worst < 0.1, "eleven ways through two filters are as loud as their answers say (at most %.3f dB off: %s)", worst, where.toRawUTF8());
}
static void waySources()
{
    // Every source on its own, both filters shut: past them it is as loud as with the filters open; "modulator only" is silent; the others are held back
    struct Source { const char* name; Settings on; const char* way; }; const Source all[] {
        { "oscillator 1", { { "osc1_level", 0.5f } }, "way_o1" }, { "oscillator 2", { { "osc1_level", 0 }, { "osc2_table", 1 }, { "osc2_level", 0.5f } }, "way_o2" }, { "oscillator 3", { { "osc1_level", 0 }, { "osc3_level", 0.5f } }, "way_o3" }, { "noise", { { "osc1_level", 0 }, { "noise_level", 0.5f } }, "way_noise" } };
    for (auto& src : all)
    {
        const float held = std::string (src.way) == "way_noise" ? 28.0f : 60.0f;      // white noise keeps the share of its band below 20 Hz: 10 log (25 / 24000) = -30 dB
        const Settings open = with (with (kSteady, { { "cutoff", 20000 }, { "resonance", 0 }, { "f2_type", 0 }, { "svf_res_comp", 0 } }), src.on), shut = with (open, { { "f1_ext", fkLow24 }, { "f2_ext", fkLow24 }, { "f1_var", 0 }, { "f2_var", 0 }, { "cutoff", 20 }, { "f2_cutoff", 20 } });
        const float full = level (with (open, { { src.way, wyDirect } }), 57), past = level (with (shut, { { src.way, wyDirect } }), 57), mute = level (with (open, { { src.way, wyModOnly } }), 57), f1 = level (with (shut, { { src.way, wyFilter1 } }), 57), f2 = level (with (shut, { { src.way, wyFilter2 } }), 57);
        report (full > -60.0f && std::abs (past - full) < 0.05f && mute < -120.0f && f1 < full - held && f2 < full - held, "%s: past the shut filters %.2f dB (open %.2f), modulator only %.0f, through filter 1 %.0f, through filter 2 %.0f", src.name, past, full, mute, f1, f2);
    }
    // the resonance compensation of filter 1 must not touch what goes past it
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "way_o1", wyDirect }, { "svf_res_comp", 1 }, { "cutoff", 900 } }); const float a = level (with (base, { { "resonance", 0 } }), 57), b = level (with (base, { { "resonance", 0.95f } }), 57);
    report (std::abs (a - b) < 0.01f, "resonance compensation stays with filter 1: past it %.2f dB at resonance 0, %.2f at 0.95", a, b);
    // naming the old way changes nothing, not even a bit
    int differs = 0; for (int prog : { 0, 40, 135, 219, 262 }) { Stereo o[2]; for (int k : { 0, 1 }) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (prog); const bool sp = p->apvts.getRawParameterValue ("spc_route")->load() > 0.5f, no = p->apvts.getRawParameterValue ("noise_post")->load() > 0.5f; if (k == 1) putAll (*p, { { "way_o1", wyBoth }, { "way_o2", wyBoth }, { "way_o3", wyBoth }, { "way_spc", (float) (sp ? wyDirect : wyBoth) }, { "way_noise", (float) (no ? wyDirect : wyBoth) } }); p->syncWavetable(); p->prepareToPlay (48000.0, 512); o[k] = render (*p, kSong, 0.45, 512); } differs += ! (o[0] == o[1]); }
    report (differs == 0, "the old way under its new name: %d of five programs differ", differs);
}
static void wayNeutral()
{
    // The new way of mixing against the old one: one silent source is sent elsewhere, so every other one takes the new way without being meant to change
    double worst = -200; for (int k = 0; k < 4; ++k)
    {
        const Settings many = with (kSteady, { { "osc2_table", 1 }, { "osc2_level", 0.4f }, { "osc3_level", 0.4f }, { "spc_level", 0 }, { "noise_level", 0.2f }, { "noise_post", (float) (k & 1) }, { "cutoff", 1500 }, { "resonance", 0.6f }, { "svf_res_comp", 0 }, { "f2_type", 1 }, { "f2_cutoff", 3000 }, { "unison", 1 }, { "spread", 0.8f }, { "detune", 12 }, { "voice_width", k >= 2 ? 0.7f : 0.0f }, { "pre_sat", 0.4f }, { "sub_level", 0.3f }, { "click_level", 0.5f } });
        auto a = make (many), b = make (with (many, { { "way_spc", wyFilter2 } })); const auto x = render (*a, kSong, 0.45, 512), y = render (*b, kSong, 0.45, 512); double e = 0, t = 0; for (size_t i = 0; i < x.l.size(); ++i) { e += std::pow ((double) x.l[i] - y.l[i], 2) + std::pow ((double) x.r[i] - y.r[i], 2); t += std::pow ((double) x.l[i], 2) + std::pow ((double) x.r[i], 2); } worst = std::max (worst, 10.0 * std::log10 (e / t + 1.0e-20));
    }
    report (worst < -100.0, "all sources through the new mixing differ from the old by %.1f dB", worst);
}
static const Settings kWays[] = { { { "flt_route", 1 }, { "flt_bal", 0.4f }, { "f1_ext", fkVowel }, { "cutoff", 900 }, { "resonance", 0.6f }, { "f2_ext", fkCombBright }, { "f2_res", 0.6f }, { "f2_cutoff", 6000 }, { "vs_type", vdTube }, { "vs_amt", 0.4f }, { "m1_src", 3 }, { "m1_dst", 71 }, { "m1_amt", 0.8f } },
                                  { { "way_o1", wyFilter2 }, { "osc2_table", 1 }, { "osc2_level", 0.6f }, { "way_o2", wyDirect }, { "osc3_level", 0.5f }, { "way_o3", wyFilter1 }, { "noise_level", 0.3f }, { "way_noise", wyDirect }, { "voice_width", 0.7f }, { "cutoff", 700 }, { "resonance", 0.7f }, { "svf_res_comp", 1 }, { "f2_type", 1 }, { "f2_cutoff", 1500 }, { "vs_type", vdHard }, { "vs_amt", 0.4f }, { "vs_pos", vpBefore }, { "pre_sat", 0.5f }, { "vs_hp", 110 } },
                                  { { "unison", 1 }, { "spread", 0.9f }, { "detune", 15 }, { "way_o1", wyFilter1 }, { "flt_route", 1 }, { "flt_bal", 0.6f }, { "noise_level", 0.4f }, { "way_noise", wyFilter2 }, { "f2_type", 2 }, { "f2_cutoff", 2500 }, { "cutoff", 800 }, { "resonance", 0.5f }, { "sub_level", 0.5f }, { "click_level", 0.6f }, { "click_pre_flt", 1 } } };
template <int K> static void wayEverywhere() { static const char* const names[] { "side by side, balance moved, tube", "each source its own way, hard drive first", "stereo, noise to filter 2" }; everywhere (names[K], kWays[K]); }
static void waySwitch()
{
    const Settings base = with (kSteady, with (kPair, { { "osc1_level", 0.5f } })); auto go = [&] (const char* what, const Settings& more, const Settings& a, const Settings& b) { torn (what, with (base, more), a, b); };
    go ("series and side by side", {}, { { "flt_route", 0 } }, { { "flt_route", 1 } }); go ("oscillator 1: as before and past", {}, { { "way_o1", 0 } }, { { "way_o1", wyDirect } }); go ("oscillator 1: past and filter 2", {}, { { "way_o1", wyDirect } }, { { "way_o1", wyFilter2 } }); go ("oscillator 1: filter 1 and modulator only", {}, { { "way_o1", wyFilter1 } }, { { "way_o1", wyModOnly } });
    go ("oscillator 1 past, the old filter 1 with compensation", { { "f1_ext", 0 }, { "svf_res_comp", 1 } }, { { "way_o1", 0 } }, { { "way_o1", wyDirect } }); go ("balance", { { "flt_route", 1 } }, { { "flt_bal", 0 } }, { { "flt_bal", 1 } });
    go ("oscillator 3 leaves the width", { { "osc1_level", 0 }, { "osc3_level", 0.5f }, { "osc3_table", 0 }, { "osc3_pos", 0 }, { "voice_width", 0.8f } }, { { "way_o3", 0 } }, { { "way_o3", wyDirect } });
    go ("side by side with a drive between", { { "vs_type", vdTube }, { "vs_amt", 0.3f } }, { { "flt_route", 0 } }, { { "flt_route", 1 } }); go ("past the drive and through it", { { "vs_type", vdTube }, { "vs_amt", 0.3f }, { "vs_pos", vpBefore } }, { { "way_o1", wyFilter2 } }, { { "way_o1", wyDirect } });
}

// ------------------------------------------------ step 6: sub shapes, unison stack, table A>B, noise level
static double partial (const Vec& x, double hz, int from = 9600, int n = 24000) { std::complex<double> h = 0; for (int i = 0; i < n; ++i) h += (double) x[(size_t) (from + i)] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)) * std::polar (1.0, -2.0 * kPi * hz * i / 48000.0); return 4.0 * std::abs (h) / n; }
static void subShapes()
{
    const Settings base = with (kSteady, { { "osc1_level", 0 }, { "sub_level", 0.6f }, { "sub_oct", 2 } }); const float sine = level (base, 45);
    for (int k = 1; k < kNumSubKinds; ++k)
    {
        // level, then what is no partial of the note (C4: high for a sub), by taking the partials out
        const Settings s = with (base, { { "sub_ext", (float) k } }); const float same = level (s, 45) - sine; auto p = make (s); const auto o = render (*p, { { 0.0, 60, 100 } }, 0.8, 512); const double f0 = 261.6255653; double all = 0, tones = 0; for (int i = 9600; i < 33600; ++i) all += std::pow ((double) o.l[(size_t) i], 2) * std::pow (0.5 - 0.5 * std::cos (2.0 * kPi * (i - 9600) / 24000.0), 2) / 24000.0;
        double strong[4] {}; for (int h = 1; h * f0 < 23000.0; ++h) { const double a = partial (o.l, h * f0); tones += 0.5 * a * a * 0.375; if (h < 4) strong[h] = a; }
        const double rest = 10.0 * std::log10 (std::max (1.0e-12, (all - tones) / all)); report (std::abs (same) < 0.3f && rest < -40.0, "sub %s: %+.2f dB against the sine, %.1f dB beside its partials at C4 (second %.0f dB, third %.0f dB)", hyn::sub[k], same, rest, 20.0 * std::log10 (strong[2] / strong[1] + 1.0e-9), 20.0 * std::log10 (strong[3] / strong[1] + 1.0e-9));
    }
    torn ("sub: sine and saw", with (base, { { "sub_wave", 0 } }), { { "sub_ext", 0 } }, { { "sub_ext", skSaw } }); torn ("sub: triangle and pulse", base, { { "sub_ext", skTriangle } }, { { "sub_ext", skPulse } });
}
// loudness over three seconds: detuned copies beat, the loudest moment says little
static double longLoudness (const Settings& s, int note) { auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 3.2, 512); double e = 0; int n = 0; for (int at = 9600; at + 19200 <= (int) o.l.size(); at += 9600, ++n) e += std::pow (10.0, 0.1 * loud::momentaryMaxLu (o.l.data() + at, o.r.data() + at, 19200)); return 10.0 * std::log10 (e / n); }
static void stackLevel()
{
    double lo = 9, hi = -9; juce::String where; int wrong = 0; static const double semis[kNumUniStacks][7] { {}, { 12, 0, 0, 0, 12 }, { 12, 7, 0, 7, 12 }, { 0, 0, -12, 0, 0 }, { 0, 0, -24, 0, 0 } };
    for (int k = 1; k < kNumUniStacks; ++k) for (int voices : { 2, 3, 5, 7 }) for (int note : { 36, 48, 60 })
    {
        const Settings base = with (kSteady, { { "unison", (float) (voices - 1) }, { "detune", 25 } }); const double d = longLoudness (with (base, { { "uni_stack", (float) k } }), note) - longLoudness (base, note); if (d < lo) lo = d; if (d > hi) { hi = d; where = juce::String (hyn::stack[k]) + ", " + juce::String (voices) + " voices, note " + juce::String (note); }
    }
    for (int k = 1; k < kNumUniStacks; ++k)      // the intervals of five sines
    {
        auto p = make (with (kSteady, { { "wt_pos", 0.0f }, { "unison", 4 }, { "detune", 0 }, { "uni_stack", (float) k } })); const auto o = render (*p, { { 0.0, 69, 100 } }, 0.8, 512); std::map<int, int> count; for (int u = 0; u < 5; ++u) ++count[(int) semis[k][u]];
        for (int st : { -24, -12, 0, 7, 12 }) { const bool there = partial (o.l, 440.0 * std::exp2 (st / 12.0)) > 1.0e-3; wrong += there != (count.count (st) > 0); }
    }
    report (wrong == 0, "unison stack: the intervals are there and no others (%d wrong)", wrong); report (lo > -1.0 && hi < 1.0, "unison stack: as loud as without it (%+.2f .. %+.2f LU, highest: %s)", lo, hi, where.toRawUTF8());
    for (int k : { usOctave, usFifthOctave, usMiddle24 }) torn ("unison stack comes and goes", with (kSteady, { { "wt_pos", 0.0f }, { "unison", 2 } }), { { "uni_stack", 0 } }, { { "uni_stack", (float) k } });
}
static void morphLine()
{
    // Partials 1 to 16 on the way from A to B, against the straight line between their two ends. The goal: nowhere more than 1 dB below it.
    double worst = 0, before = 0; juce::String where; int rand = 1; const int last = dynamic_cast<juce::AudioParameterChoice*> (std::make_unique<WTSynthProcessor>()->apvts.getParameter ("wt_table"))->choices.size() - 1;
    for (int pair = 0; pair < 10; ++pair)
    {
        rand = (rand * 48271) % 2147483647; const int a = pair == 0 ? 0 : 1 + rand % last; rand = (int) (((long long) rand * 48271) % 2147483647); const int b = 1 + (rand & 0xffff) % last; const float pos = 0.1f + 0.2f * (float) (pair % 5);
        std::vector<std::array<double, 17>> at; for (float m : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) { auto p = make (with (kSteady, { { "wt_table", (float) a }, { "o1_tbl_b", (float) (b + 1) }, { "o1_morph", m }, { "wt_pos", pos } })); const auto o = render (*p, { { 0.0, 48, 100 } }, 0.72, 512); std::array<double, 17> v {}; for (int h = 1; h <= 16; ++h) v[(size_t) h] = partial (o.l, 130.8127827 * h); at.push_back (v); }
        double top = 0; for (auto& v : at) for (double x : v) top = std::max (top, x);
        for (int k = 1; k < 4; ++k) for (int h = 1; h <= 16; ++h) { const double line = at[0][(size_t) h] + (at[4][(size_t) h] - at[0][(size_t) h]) * 0.25 * k; if (line < top * 1.0e-3) continue; const double under = 20.0 * std::log10 (line / at[(size_t) k][(size_t) h]); if (under > worst) { worst = under; where = "tables " + juce::String (a) + " and " + juce::String (b) + ", partial " + juce::String (h); } }
    }
    juce::ignoreUnused (before); report (worst < 1.0, "table A to B, ten pairs: no partial of 1 to 16 falls more than %.2f dB below the line between its ends (limit 1; %s)", worst, where.toRawUTF8());
    // the ends are the tables themselves: same partials as the table alone
    double off = 0; for (int t : { 0, 5, 12, 20, last }) { const Settings s = with (kSteady, { { "wt_table", (float) t }, { "wt_pos", t == 0 ? 0.667f : 0.0f } }); auto p = make (s), q = make (with (s, { { "o1_tbl_b", 3 }, { "o1_morph", 0 } })), r = make (with (kSteady, { { "wt_table", 2 }, { "o1_tbl_b", (float) (t + 1) }, { "o1_morph", 1 }, { "wt_pos", t == 0 ? 0.667f : 0.0f } }));
        const auto x = render (*p, { { 0.0, 48, 100 } }, 0.72, 512), y = render (*q, { { 0.0, 48, 100 } }, 0.72, 512), z = render (*r, { { 0.0, 48, 100 } }, 0.72, 512); double top = 0; for (int h = 1; h <= 16; ++h) top = std::max (top, partial (x.l, 130.8127827 * h)); for (int h = 1; h <= 16; ++h) { const double w = partial (x.l, 130.8127827 * h); if (w > 0.01 * top) for (auto* o : { &y, &z }) off = std::max (off, std::abs (20.0 * std::log10 (partial (o->l, 130.8127827 * h) / w))); } }
    report (off < 0.5, "at both ends of the way stand the tables themselves (partials at most %.2f dB off)", off);
    torn ("A to B torn", with (kSteady, { { "wt_table", 3 }, { "o1_tbl_b", 9 } }), { { "o1_morph", 0 } }, { { "o1_morph", 1 } });
}
static void noiseTarget()
{
    const Settings base = with (kSteady, { { "osc1_level", 0 }, { "cutoff", 20000 }, { "m1_src", 13 }, { "m1_dst", (float) htNoise }, { "m1_amt", 0.5f } }); auto p = make (with (base, { { "env3_a", 0.001f }, { "env3_d", 0.1f }, { "env3_s", 0 } })); const auto o = render (*p, { { 0.0, 57, 100 } }, 1.0, 512);
    const float early = db (fxtest::rms (o.l, 200, 2000)), late = db (fxtest::rms (o.l, 40000, 48000)); report (early > -60.0f && late < early - 40.0f, "noise level as a target: envelope 3 opens it for a moment (%.1f dB, later %.1f dB)", early, late);
}
static const Settings kMore[] = { { { "wt_table", 4 }, { "o1_tbl_b", 11 }, { "o1_morph", 0.3f }, { "m1_src", 3 }, { "m1_dst", 72 }, { "m1_amt", 0.9f }, { "unison", 4 }, { "spread", 0.8f }, { "detune", 14 }, { "uni_stack", usFifthOctave }, { "sub_level", 0.5f }, { "sub_ext", skTriangle }, { "timbre_drift", 0.6f } },
                                 { { "wt_table", 0 }, { "o1_tbl_b", 7 }, { "o1_morph", 0.6f }, { "o1_w1", wkBendIn }, { "o1_w1a", 0.5f }, { "o1_w2", wkSineFold }, { "o1_w2a", 0.4f }, { "timbre_drift", 0.5f }, { "sub_level", 0.4f }, { "sub_ext", skPulse }, { "vs_type", vdTube }, { "vs_amt", 0.3f }, { "m1_src", 13 }, { "m1_dst", 86 }, { "m1_amt", 0.6f } },
                                 { { "wt_table", 6 }, { "o1_tbl_b", 1 }, { "o1_morph", 0.5f }, { "osc2_level", 0.5f }, { "osc2_route", 3 }, { "sync_ratio", 2.3f }, { "unison", 2 }, { "uni_stack", usMiddle12 }, { "fund_remove", 1 } } };
template <int K> static void moreEverywhere() { static const char* const names[] { "A to B, stack of seven semitones and an octave, triangle sub", "A to B through shapers and drive, noise by envelope", "A to B in the sync path, middle an octave down" }; everywhere (names[K], kMore[K]); }

// ------------------------------------------------ o_fund: the wave without its fundamental, behind the shapers
static const struct { const char* name; Settings set; } kFund[] {
    { "saw", {} }, { "bent and folded", { { "o1_w1", wkBendIn }, { "o1_w1a", 0.6f }, { "o1_w2", wkSineFold }, { "o1_w2a", 0.4f } } }, { "windowed sync", { { "o1_w1", wkSync }, { "o1_w1a", 0.5f } } },
    { "skewed tube", { { "o1_w1", wkSkew }, { "o1_w1a", 0.7f }, { "o1_w2", wkTube }, { "o1_w2a", 0.6f } } }, { "synced to the note", { { "osc1_level", 0 }, { "osc2_level", 1 }, { "osc2_route", 3 }, { "osc2_semi", 9 }, { "osc2_table", 1 }, { "osc2_pos", 0.667f } } },
    { "narrow pulse", { { "osc1_level", 0 }, { "osc2_level", 1 }, { "osc2_table", 0 }, { "osc2_pw", 0.2f } } } };
static void fundGone()
{
    double worst = -200, start = -200, others = 0; juce::String where, whereOther, whereStart;
    for (auto& c : kFund) for (int note : { 33, 48, 72, 96 })
    {
        const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0); const Settings base = with (kSteady, c.set); auto p = make (base), q = make (with (base, { { "o_fund", foBoth } }));
        const auto x = render (*p, { { 0.0, note, 100 } }, 0.8, 512), y = render (*q, { { 0.0, note, 100 } }, 0.8, 512); const double was = partial (x.l, f0), now = partial (y.l, f0), d = 20.0 * std::log10 (now / was + 1.0e-10);
        if (d > worst) { worst = d; where = juce::String (c.name) + ", note " + juce::String (note); }
        const int turns = (int) std::lround (3.0 * 48000.0 / f0); const double early = 20.0 * std::log10 (partial (y.l, f0, 60, turns) / partial (x.l, f0, 60, turns) + 1.0e-10); if (early > start) { start = early; whereStart = juce::String (c.name) + ", note " + juce::String (note); }      // the first three turns: the window is blind for all other partials
        double top = 0; for (int h = 2; h <= 10; ++h) top = std::max (top, partial (x.l, h * f0));
        for (int h = 2; h <= 10 && h * f0 < 16000.0; ++h) { const double a = partial (x.l, h * f0); if (a < 0.03 * top) continue; const double o = std::abs (20.0 * std::log10 (partial (y.l, h * f0) / a)); if (o > others) { others = o; whereOther = juce::String (c.name) + ", note " + juce::String (note) + ", partial " + juce::String (h); } }
    }
    report (worst < -40.0, "fundamental away: at least %.1f dB weaker (six waves, A1 to C7; worst: %s)", -worst, where.toRawUTF8());
    report (start < -20.0, "it is gone from the first turn on: %.1f dB weaker there (worst: %s)", -start, whereStart.toRawUTF8());
    report (others < 0.1, "partials 2 to 10 stay as they are (%.3f dB, %s)", others, whereOther.toRawUTF8());
}
static void fundWithSub()
{
    // the reason for it: a saw next to a clean sub. The fundamental is the one of the sub alone, and the peak stays low.
    const Settings sub { { "sub_level", 0.55f }, { "sub_wave", 0 }, { "sub_oct", 2 }, { "sub_bypass", 1 } }; const double f0 = 55.0; double off = 0; float peak[3] {};
    for (int way = 0; way < 3; ++way)
    {
        const Settings base = with (with (kSteady, sub), way == 1 ? Settings { { "vs_hp", 110 } } : way == 2 ? Settings { { "o_fund", foOsc1 } } : Settings { { "osc1_level", 0 } }); auto p = make (base); const auto o = render (*p, { { 0.0, 33, 100 } }, 0.8, 512);
        for (float x : o.l) peak[way] = std::max (peak[way], std::abs (x)); static double alone = 0; const double a = partial (o.l, f0, 9600, 48000 / 55 * 22); if (way == 0) alone = a; else if (way == 2) off = 20.0 * std::log10 (a / alone);
    }
    report (std::abs (off) < 1.0 && peak[2] < 0.75f * peak[1], "saw beside a sub at A1: the fundamental is the sub's (%+.2f dB, goal 1), peak %.2f instead of %.2f with the high-pass", off, peak[2], peak[1]);
}
static void fundTorn()
{
    std::vector<Settings> way; for (float a : { 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f }) way.push_back ({ { "o1_w1a", a } });      // a folder bends the wave most somewhere in between, with or without its fundamental
    torn ("fundamental: off and on", kSteady, { { "o_fund", 0 } }, { { "o_fund", foOsc1 } }); torn ("shaper torn, for comparison", with (kSteady, { { "o1_w1", wkSineFold } }), { { "o1_w1a", 0.1f } }, { { "o1_w1a", 0.9f } }, 3.0, 45, way);
    torn ("fundamental away, shaper torn", with (kSteady, { { "o_fund", foOsc1 }, { "o1_w1", wkSineFold } }), { { "o1_w1a", 0.1f } }, { { "o1_w1a", 0.9f } }, 3.0, 45, way);
    torn ("fundamental away, bend torn", with (kSteady, { { "o_fund", foOsc1 }, { "o1_w1", wkBendIn } }), { { "o1_w1a", 0 } }, { { "o1_w1a", 1 } }, 3.0, 45, way);
}
static const Settings kFundSets[] = { { { "o_fund", foBoth }, { "unison", 4 }, { "spread", 0.8f }, { "detune", 25 }, { "o1_w1", wkBendIn }, { "o1_w1a", 0.5f }, { "o1_w2", wkSineFold }, { "o1_w2a", 0.3f }, { "osc2_level", 0.6f }, { "osc2_unison", 1 }, { "osc2_fine", 11 }, { "sub_level", 0.5f }, { "m1_src", 3 }, { "m1_dst", 64 }, { "m1_amt", 0.8f }, { "timbre_drift", 0.5f } },
                                     { { "o_fund", foBoth }, { "osc2_level", 0.6f }, { "osc2_route", 3 }, { "osc2_semi", 7 }, { "sync_ratio", 2.3f }, { "o2_w1", wkTube }, { "o2_w1a", 0.5f }, { "vs_type", vdTube }, { "vs_amt", 0.4f }, { "vs_hp", 110 }, { "osc_warp", 0.3f } } };
template <int K> static void fundEverywhere() { static const char* const names[] { "no fundamental, unison and two oscillators", "no fundamental, both kinds of sync" }; everywhere (names[K], kFundSets[K]); }

// ------------------------------------------------ the 12 presets "Welle 5"
static Stereo playPreset (int program, const std::vector<Ev>& notes, double secs, const Settings& more)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program);
    putAll (*p, { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 }, { "phase_mode", 1 }, { "uni_rand_phase", 0 } }); putAll (*p, more); p->syncWavetable(); settle (*p); return render (*p, notes, secs, 512);
}
static void presetRules()
{
    int kinds[4] {}, count = 0, plain = 0, silent = 0, shapers = 0, drive = 0, filters = 0, ways = 0, morph = 0, bare = 0; double worst = -200, side = 0, chord = -200, quiet = 200; std::string at, sideAt, chordAt;
    for (int k = 0; k < kNumFactoryPresets; ++k)
    {
        const auto& fp = kFactoryPresets[k]; if (std::string (kPresetCategories[fp.category]) != "Welle 5") continue;
        ++count; const std::string n = fp.name, kind = n.substr (0, 3); ++kinds[kind == "BAS" ? 0 : kind == "LED" ? 1 : kind == "PLK" ? 2 : 3]; const bool bass = kind == "BAS";
        auto has = [&] (const char* id) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return 0.0f; };
        shapers += has ("o1_w1") > 0 || has ("o2_w1") > 0; drive += has ("vs_type") > 0; filters += has ("f1_ext") > 0 || has ("f2_ext") > 0; ways += has ("way_o1") > 0; morph += has ("o1_tbl_b") > 0; bare += has ("o_fund") > 0;
        bool wheel = false, motion = false, moves = has ("flt_env_amt") > 0; for (int q = 1; q <= 16; ++q) { const auto id = "m" + std::to_string (q); const int src = (int) has ((id + "_src").c_str()); wheel |= src == 8; motion |= src == 10; moves |= src >= 2 && src != 8 && src != 9 && src != 10; } plain += ! (wheel && motion && moves);
        auto peakOf = [] (const Stereo& o) { double x = 1e-10; for (size_t i = 0; i < o.l.size(); ++i) x = std::max ({ x, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) }); return 20.0 * std::log10 (x); };
        const auto a = playPreset (3 + k, { { 0.0, bass ? 36 : 60, 110 }, { 1.5, bass ? 36 : 60, 0 } }, 2.5, {}); double l = 1e-12, r = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; }
        const double pk = peakOf (a), lr = std::abs (10.0 * std::log10 (l / r)), level = 10.0 * std::log10 ((l + r) / (double) (2 * a.l.size())); silent += pk < -40.0; quiet = std::min (quiet, level); if (pk > worst) { worst = pk; at = n; } if (lr > side) { side = lr; sideAt = n; }
        double cp = -200; if (! bass) { cp = peakOf (playPreset (3 + k, { { 0.0, 48, 110 }, { 0.0, 55, 110 }, { 0.0, 60, 110 }, { 0.0, 64, 110 } }, 2.5, {})); if (cp > chord) { chord = cp; chordAt = n; } }
        std::printf ("    %-24s peak %.1f dBFS, rms %.1f dB, left/right %.2f dB, four keys %.1f dBFS\n", n.c_str(), pk, level, lr, cp);
    }
    report (count == 12 && kinds[0] == 4 && kinds[1] == 3 && kinds[2] == 3 && kinds[3] == 2, "presets \"Welle 5\": %d, basses %d, leads %d, plucked %d, pads %d", count, kinds[0], kinds[1], kinds[2], kinds[3]);
    report (plain == 0 && silent == 0, "%d without wheel, Motion or a movement of its own, %d silent", plain, silent);
    report (shapers >= 4 && drive >= 2 && filters >= 4 && ways >= 2 && morph >= 1 && bare >= 2, "shapers in %d, drive per note in %d, new filters in %d, ways of their own in %d, A to B in %d, no fundamental in %d", shapers, drive, filters, ways, morph, bare);
    report (worst <= -5.0 && side <= 1.5 && chord <= 0.0, "peak at most %.1f dBFS (%s, goal -5), left against right %.2f dB (%s, goal 1.5), four keys without the limiter %.1f dBFS (%s, goal 0)", worst, at.c_str(), side, sideAt.c_str(), chord, chordAt.c_str());
}

// ------------------------------------------------ found by the independent check: the block size may not matter while a control moves either
// Largest difference between blocks of 512 and of 1, 17 and 64 samples
static float blockMatters (const Settings& s, const Settings& base, const std::vector<Ev>& notes, const std::vector<std::pair<double, Settings>>& turns, double secs, int program = -1)
{
    Stereo first; float most = 0;
    for (int blk : { 512, 1, 17, 64 })
    {
        std::unique_ptr<WTSynthProcessor> p; if (program < 0) p = make (s, 48000.0, blk, base);
        else { p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setCurrentProgram (program); putAll (*p, s); p->syncWavetable(); p->prepareToPlay (48000.0, blk); settle (*p); }
        const auto o = render (*p, notes, secs, blk, turns); if (blk == 512) { first = o; continue; }
        for (size_t i = 0; i < o.l.size(); ++i) most = std::max ({ most, std::abs (o.l[i] - first.l[i]), std::abs (o.r[i] - first.r[i]) });
    }
    return most;
}
static void blocksTurned()
{
    // everything in use, then each new control jumps while two notes sound
    const Settings full { { "o1_w1", wkBendIn }, { "o1_w1a", 0.4f }, { "o2_w1", wkSineFold }, { "o2_w1a", 0.2f }, { "osc2_level", 0.5f }, { "vs_type", vdTube }, { "vs_amt", 0.5f }, { "vs_bias", 0.2f }, { "f1_ext", fkVowel }, { "f2_ext", fkDiffusor }, { "cutoff", 2000 }, { "sub_level", 0.4f }, { "noise_level", 0.2f }, { "o1_tbl_b", 5 }, { "unison", 1 } };
    int wrong = 0; float worst = 0; std::string at;
    for (int k = 0; k < kNumHyParams; ++k)
    {
        const auto& q = kHyParams[k]; const bool list = q.kind == FxKind::choice; const float to = std::string (q.id) == "vs_hp" ? 300.0f : list ? (std::string (q.id) == "vs_type" ? 0.0f : 3.0f) : 0.9f;
        const float d = blockMatters (full, {}, { { 0.0043, 45, 100 }, { 0.0312, 57, 80 } }, { { 0.1007, { { q.id, to } } } }, 0.2); wrong += d > 0; if (d > worst) { worst = d; at = q.id; }
    }
    report (wrong == 0, "a new control jumps under sounding notes: %d of %d depend on the block size (most %.2g, %s)", wrong, kNumHyParams, worst, at.c_str());
}
static void blocksKinds()
{
    int wrong = 0, count = 0; float worst = 0; std::string at; auto take = [&] (float d, const char* what, int k, int note) { ++count; wrong += d > 0; if (d > worst) { worst = d; at = std::string (what) + " " + std::to_string (k) + ", note " + std::to_string (note); } };
    for (int k = 1; k < kNumFilterKinds; ++k) for (int note : { 31, 60 }) take (blockMatters ({ { "f1_ext", (float) k } }, {}, { { 0.1874, note, 96 }, { 0.2855, note, 0 } }, {}, 0.32), "filter", k, note);      // the start sound: its filter envelope moves the corner
    for (int k = 1; k < kNumVoiceDrives; ++k) { take (blockMatters ({ { "vs_type", (float) k }, { "vs_amt", 0.6f }, { "vs_bias", 0.1f } }, kPlain, { { 0.0137, 45, 100 } }, { { 0.0991, { { "vs_bias", 0.9f } } } }, 0.15), "bias", k, 45);
        take (blockMatters ({ { "vs_amt", 0.6f }, { "noise_level", 0.3f }, { "sub_level", 0.4f } }, kPlain, { { 0.0137, 45, 100 } }, { { 0.0991, { { "vs_type", (float) k } } } }, 0.15), "drive comes", k, 45); }
    report (wrong == 0, "filters under their envelope, bias torn, drive switched: %d of %d depend on the block size (most %.2g, %s)", wrong, count, worst, at.c_str());
}
template <int K> static void blocksDice()
{
    juce::Random r (7100 + K); int wrong = 0; float worst = 0; int at = -1; constexpr int runs = 12;
    auto any = [&r] (bool all) { Settings s; for (int k = 0; k < kNumHyParams; ++k) if (all ? r.nextFloat() < 0.4f : r.nextFloat() < 0.08f) { const auto& q = kHyParams[k]; s.push_back ({ q.id, q.kind == FxKind::choice ? (float) r.nextInt (15) : std::string (q.id) == "vs_hp" ? 20.0f + 400.0f * r.nextFloat() : r.nextFloat() }); }
                                 if (all) for (int m = 9; m <= 12; ++m) { static char names[4][3][8]; for (int j = 0; j < 3; ++j) std::snprintf (names[m - 9][j], 8, "m%d_%s", m, j == 0 ? "src" : j == 1 ? "dst" : "amt"); s.push_back ({ names[m - 9][0], (float) (1 + r.nextInt (17)) }); s.push_back ({ names[m - 9][1], (float) (64 + r.nextInt (9)) }); s.push_back ({ names[m - 9][2], 2.0f * r.nextFloat() - 1.0f }); } return s; };
    for (int run = 0; run < runs; ++run)
    {
        const int program = r.nextInt (kNumFactoryPresets + 3); const Settings s = any (true); std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 3; ++t) turns.push_back ({ 0.05 + 0.05 * t + 0.03 * r.nextFloat(), any (false) });
        const int key = 33 + r.nextInt (36); const float d = blockMatters (s, {}, { { 0.0043, key, 100 }, { 0.0312, key + 7, 80 }, { 0.1277, key, 0 } }, turns, 0.25, program); wrong += d > 0; if (d > worst) { worst = d; at = run; }
    }
    report (wrong == 0, "random settings on random programs, controls jumping: %d of %d depend on the block size (most %.2g, run %d)", wrong, runs, worst, at);
}

// A comb with damping loses its tone fast, and a tone that decays is turned less by the low-pass in the loop than a steady one: its pitch from the phase of the ringing itself
static void combDamped()
{
    double worst = 0; char at[80] = {}; int count = 0; constexpr int runs = 32000; std::vector<float> mem ((size_t) (2 * 8192)), x ((size_t) runs), one (16);
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int kind : { (int) fkCombBright, (int) fkCombHollow }) for (double cut : { 20000.0, 8000.0, 5000.0, 3000.0, 1000.0 }) for (int note : { 33, 45, 57, 69, 81, 96 })
    {
        ext::Coefs c; ext::make (c, kind, std::log2 (cut), 0.8, 0.5, note, sr); auto state = std::make_unique<ext::State>(); state->reset (1); std::fill (mem.begin(), mem.end(), 0.0f); const double hz = 440.0 * std::exp2 ((note - 69) / 12.0), period = sr / hz;
        for (int i = 0; i < runs; i += 16) { for (int k = 0; k < 16; ++k) one[(size_t) k] = i + k < (int) (0.5 * period) ? 0.001f * (float) std::sin (2.0 * 3.14159265358979 * hz * (i + k) / sr) : 0.0f; ext::Runner::run (kind, *state, c, c, mem.data(), 8191, sr, one.data(), one.data(), 0, 16); std::copy (one.begin(), one.end(), x.begin() + i); }
        // phase of the fundamental over whole turns, twice: early (when the partials above are gone) and later
        auto phase = [&] (int from, double& size) { double re = 0, im = 0; const int len = (int) std::lround (4.0 * period); for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * (i + 0.5) / len), a = 2.0 * 3.14159265358979 * hz * (from + i) / sr; re += w * x[(size_t) (from + i)] * std::cos (a); im -= w * x[(size_t) (from + i)] * std::sin (a); } size = std::hypot (re, im) / len; return std::atan2 (im, re); };
        const int first = (int) (6.0 * period), step = (int) std::lround (6.0 * period); double s0, s1; const double p0 = phase (first, s0), p1 = phase (first + step, s1); const double ring = -6.9 * c.c[0] / sr / std::log (std::abs (c.c[2]) * c.c[1] / std::abs (1.0 - (1.0 - c.c[1]) * std::polar (1.0, -2.0 * 3.14159265358979 * hz / sr))); if (ring < 0.01) continue;      // from the loss of one round: 60 dB down within 10 ms is a knock, no pitch
        const double cents = 1200.0 * std::log2 (1.0 + std::remainder (p1 - p0, 2.0 * 3.14159265358979) / (2.0 * 3.14159265358979) * sr / step / hz); ++count;
        if (std::abs (cents) > std::abs (worst)) { worst = cents; std::snprintf (at, sizeof at, "%s, %.0f Hz, note %d at %.1f kHz", kind == fkCombBright ? "bright" : "hollow", cut, note, sr / 1000.0); }
    }
    report (std::abs (worst) <= 2.0 && count > 120, "comb with damping from 1 to 20 kHz, A1 to C7: within %.2f cents where it rings for 10 ms or longer (%d of 180 combs; worst: %s)", std::abs (worst), count, at);
}
static void syncGentle()
{
    double worst = -200; float where = 0; int key = 0; const float amounts[] { 0.005f, 0.01f, 0.02f, 0.03f, 0.05f, 0.08f, 0.12f, 0.16f, 0.2f, 0.5f };
    for (float a : amounts) for (int note : { 60, 72 }) { const double d = residue (with (kSteady, { { "o1_w1", wkSync }, { "o1_w1a", a } }), note); std::printf ("    windowed sync %.3f, note %d: %.1f dB\n", a, note, d); if (d > worst) { worst = d; where = a; key = note; } }
    report (worst < -45.0, "windowed sync from 0.005 to 0.5, C4 and C5: residue at most %.1f dB (amount %.3f, note %d)", worst, where, key);
}

// Keys held while the voice mode changes (a preset change does that): every one of them has to end when it is let go
static void heldAcrossModes()
{
    struct Step { int key = -1, vel = 0, mode = -1, prog = -1, pedal = -1; };
    auto on = [] (int key) { Step s; s.key = key; s.vel = 100; return s; }; auto off = [] (int key) { Step s; s.key = key; return s; };
    auto mode = [] (int m) { Step s; s.mode = m; return s; }; auto prog = [] (int k) { Step s; s.prog = k; return s; }; auto pedal = [] (int k) { Step s; s.pedal = k; return s; };
    std::vector<Step> salvo; for (int k = 0; k < 20; ++k) salvo.push_back (on (40 + k)); salvo.push_back (mode (1)); for (int k = 0; k < 20; ++k) salvo.push_back (off (40 + k));      // more keys than voices: some still wait for theirs
    const std::pair<const char*, std::vector<Step>> cases[] {
        { "poly to mono", { on (60), on (64), mode (1), off (60), off (64) } }, { "poly to legato, a new key on top", { on (60), on (64), on (67), mode (2), on (48), off (64), off (67), off (60), off (48) } },
        { "poly to mono with the pedal", { pedal (127), on (60), on (64), mode (1), off (60), off (64), pedal (0) } }, { "20 keys, poly to mono", salvo },
        { "mono to poly and back", { mode (1), on (60), mode (0), off (60), mode (1), on (64), off (64) } }, { "program 0 to 48", { on (60), on (64), prog (48), off (60), off (64) } }, { "program 48 to 0", { prog (48), on (60), on (64), prog (0), off (64), off (60) } } };
    int hang = 0; for (auto& [name, steps] : cases)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setCurrentProgram (0); p->syncWavetable(); p->prepareToPlay (48000.0, 256); juce::AudioBuffer<float> b (2, 256); float loud = 0, late = 0;
        auto play = [&] (juce::MidiBuffer m, int blocks) { float most = 0; for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); most = std::max (most, b.getMagnitude (0, 256)); } return most; };
        for (auto& s : steps) { juce::MidiBuffer m; if (s.prog >= 0) { p->setCurrentProgram (s.prog); p->syncWavetable(); } if (s.mode >= 0) set (*p, "voice_mode", (float) s.mode); if (s.pedal >= 0) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, s.pedal), 0);
                                if (s.key >= 0) m.addEvent (s.vel > 0 ? juce::MidiMessage::noteOn (1, s.key, (juce::uint8) s.vel) : juce::MidiMessage::noteOff (1, s.key), 0); loud = std::max (loud, play (m, s.vel > 0 && steps.size() > 30 ? 1 : 20)); }
        play ({}, 750); late = play ({}, 40); const bool ok = loud > 0.01f && late < 1.0e-4f; if (! ok) { ++hang; std::printf ("    %s: %.4f while played, still %.4f four seconds after the last key\n", name, loud, late); }
    }
    report (hang == 0, "keys held across a change of the voice mode all end when let go: %d of %d cases keep sounding", hang, (int) std::size (cases));
}

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { silentWhileOff }, { shaperAlias }, { shaperLevel }, { shaperEverywhere<0> }, { shaperEverywhere<1> }, { shaperEverywhere<2> }, { shaperEverywhere<3> }, { shaperEverywhere<4> }, { shaperEverywhere<5> },
                              { [] { shaperTorn (1, 6); } }, { [] { shaperTorn (6, 11); } }, { [] { shaperTorn (11, 16); } }, { shaperSwitch }, { nothingOn }, { shaperTables },
                              { driveNotes }, { driveAlias }, { [] { driveLevel (1, 3); } }, { [] { driveLevel (3, 5); } }, { driveLate }, { driveHighpass }, { driveEverywhere<0> }, { driveEverywhere<1> }, { driveEverywhere<2> }, { driveTorn }, { driveSwitch },
                              { kindAnswers }, { kindComb }, { kindDiffusor }, { kindDiode }, { kindEverywhere<0> }, { kindEverywhere<1> }, { kindEverywhere<2> }, { kindEverywhere<3> }, { kindEverywhere<4> }, { kindEverywhere<5> }, { kindEverywhere<6> },
                              { [] { kindSwitch (1, 8); } }, { [] { kindSwitch (8, kNumFilterKinds); } }, { [] { kindTorn (1, 8); } }, { [] { kindTorn (8, 13); } },      // sampler and ring are rough on purpose
                              { wayLevels }, { waySources }, { wayNeutral }, { wayEverywhere<0> }, { wayEverywhere<1> }, { wayEverywhere<2> }, { waySwitch },
                              { subShapes }, { stackLevel }, { morphLine }, { noiseTarget }, { moreEverywhere<0> }, { moreEverywhere<1> }, { moreEverywhere<2> },
                              { fundGone }, { fundWithSub }, { fundTorn }, { fundEverywhere<0> }, { fundEverywhere<1> },
                              { presetRules }, { blocksTurned }, { blocksKinds }, { blocksDice<0> }, { blocksDice<1> }, { blocksDice<2> }, { blocksDice<3> }, { combDamped }, { syncGentle }, { heldAcrossModes } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
