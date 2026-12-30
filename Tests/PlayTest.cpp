// Tests of the order "Hybrid 4: Bewegung und Spiel" (docs/Hybrid-Plan.md, section 7): the parameters at the very end, connections 17 to 24, chaos, LFO 4 to 6, the drawn path, macros, sound cards, envelopes, moving
// points, maps, arpeggiator patterns, places for melodies, zones, tunings, playing in the scale. "WTSynthHostTests play <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PlayTest.h"
#include "Arpeggiator.h"
#include <map>
#include <random>

namespace playtest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using fxtest::kPi; using namespace synthrig;
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static float plain (WTSynthProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q == nullptr ? -99.0f : q->convertFrom0to1 (q->getValue()); }
static bool stays (int k) { return std::string (kPlParams[k].id) == "play_scale" || std::string (kPlParams[k].id) == "gen_mem"; }      // belong to the playing, not to the sound
static bool atDefault (WTSynthProcessor& p, int k) { const auto& d = kPlParams[k]; return std::abs (plain (p, d.id) - d.def) <= 1.0e-3f * std::max (1.0f, std::abs (d.def)); }
static float chance (std::mt19937& rng, int k)      // any value of a parameter, spare entries of lists included
{
    const auto& d = kPlParams[k]; if (d.kind == FxKind::choice) return (float) (rng() % (unsigned) (rng() % 4 == 0 || d.numNames < 1 ? d.listLength : d.numNames)); if (d.kind == FxKind::toggle) return (float) (rng() % 2);
    const float x = std::uniform_real_distribution<float> (d.lo, d.hi) (rng); return d.kind == FxKind::whole ? std::round (x) : x;
}
struct Song : juce::AudioPlayHead { double ppq = 0, bpm = 120; bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setPpqPositionOfLastBarStart (4.0 * std::floor (ppq / 4.0 + 1.0e-9)); i.setIsPlaying (on); return i; } };
struct Act { double at; double ppq = -1, bpm = -1; int on = -1; };      // the host jumps, changes its tempo, stops or starts
static Stereo renderSong (WTSynthProcessor& p, const std::vector<Ev>& ev, double seconds, int block, const std::vector<std::pair<double, Settings>>& turns, const std::vector<Act>& acts, double from = 0.0, bool empty = false)
{
    const double sr = p.getSampleRate(); const int n = (int) (seconds * sr); Song song; song.ppq = from; p.setPlayHead (&song); Stereo o; std::set<int> cuts; for (auto& t : turns) cuts.insert ((int) (t.first * sr)); for (auto& a : acts) cuts.insert ((int) (a.at * sr)); juce::AudioBuffer<float> b (2, block), none (2, 0); int at = 0;
    double base = from; int since = 0; while (at < n)
    {
        for (auto& t : turns) if ((int) (t.first * sr) == at) putAll (p, t.second);
        for (auto& a : acts) if ((int) (a.at * sr) == at) { base += (at - since) * (song.on ? song.bpm : 0.0) / (60.0 * sr); since = at; if (a.ppq >= 0) base = a.ppq; if (a.bpm > 0) song.bpm = a.bpm; if (a.on >= 0) song.on = a.on != 0; }
        song.ppq = base + (at - since) * (song.on ? song.bpm : 0.0) / (60.0 * sr); if (empty) { juce::MidiBuffer m; p.processBlock (none, m); }
        int m = std::min (block, n - at); if (auto c = cuts.upper_bound (at); c != cuts.end()) m = std::min (m, *c - at); juce::MidiBuffer mb; for (auto& e : ev) { const int k = (int) (e.at * sr); if (k >= at && k < at + m) mb.addEvent (e.vel > 0 ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), k - at); }
        b.setSize (2, m, false, false, true); p.processBlock (b, mb); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + m); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + m); at += m;
    }
    p.setPlayHead (nullptr); return o;
}
static double hzOf (const Vec& x, double sr, int from)      // the fundamental of a held note, by its rising zero crossings
{
    double first = -1, last = -1; int n = 0; float lo = 0; for (size_t i = (size_t) from; i < x.size(); ++i) lo = std::max (lo, std::abs (x[i])); bool armed = false;
    for (size_t i = (size_t) from + 1; i < x.size(); ++i) { if (x[i] < -0.3f * lo) armed = true; if (armed && x[i - 1] < 0 && x[i] >= 0) { armed = false; const double t = (double) (i - 1) + x[i - 1] / (x[i - 1] - x[i]); if (first < 0) first = t; else ++n; last = t; } } return n > 0 ? sr * n / (last - first) : 0;
}

// ------------------------------------------------ step 1: parameters, and the three narrow places of the matrix
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumPlParams - kNumC5Params - kNumC6Params - kNumPzParams; int bad = 0, names = 0; std::set<juce::String> ids; std::map<std::string, int> length { { "path_form", 32 }, { "arp_pat", 64 }, { "arp_pmode", 4 }, { "gen_mem", 16 }, { "tuning", 32 }, { "tuning_root", 12 }, { "bend_dn", 32 }, { "steal", 8 } };
    for (int m = 17; m <= 24; ++m) { const auto n = "m" + std::to_string (m); length[n + "_src"] = 64; length[n + "_dst"] = 128; length[n + "_via"] = 64; length[n + "_map"] = 16; } for (int k = 1; k <= 2; ++k) { length["cha" + std::to_string (k) + "_type"] = 8; length["cha" + std::to_string (k) + "_voice"] = 4; } for (int k = 4; k <= 6; ++k) { const auto n = "lfo" + std::to_string (k); length[n + "_shape"] = 32; length[n + "_sync"] = 16; length[n + "_mode"] = 8; } length["path_sync"] = 16; length["path_mode"] = 8;
    for (int k = 0; k < kNumPlParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kPlParams[k]; if (q == nullptr || q->paramID != d.id) { ++bad; continue; } ids.insert (q->paramID); const auto l = length.find (d.id); const int want = l == length.end() ? 0 : l->second;
        const bool wrong = (d.kind == FxKind::choice) != (want > 0) || (want > 0 && q->getNumSteps() != want) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); if (wrong) { ++bad; std::printf ("    %s: %d steps, wanted %d, starts at %g, wanted %g\n", d.id, q->getNumSteps(), want, q->convertFrom0to1 (q->getDefaultValue()), d.def); }
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); names += (int) s.size() != c->choices.size(); }
    }
    report (bad == 0 && names == 0 && (int) ids.size() == kNumPlParams, "%d parameters at the very end, in the order of the table, new lists with their reserve (%d wrong, %d with a name twice)", kNumPlParams, bad, names);
    auto* oldSrc = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_src")); auto* oldVia = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m16_via")); report (oldSrc->choices.size() == 18 && oldVia->choices.size() == 18, "the lists of the connections 1 to 16 are as long as before (%d and %d sources)", oldSrc->choices.size(), oldVia->choices.size());
}
static void carried()
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); auto elsewhere = [] (WTSynthProcessor& a) { for (const auto& d : kPlParams) { auto* q = a.apvts.getParameter (d.id); q->setValueNotifyingHost (d.kind == FxKind::choice ? q->convertTo0to1 (1.0f) : q->getDefaultValue() > 0.5f ? 0.0f : 1.0f); } };
    int left = 0, moved = 0; for (int prog : { 0, 2, 3, 200 }) { elsewhere (*p); for (int k = 0; k < kNumPlParams; ++k) moved += atDefault (*p, k); p->setCurrentProgram (prog); for (int k = 0; k < kNumPlParams; ++k) if (! atDefault (*p, k) && ! stays (k)) { ++left; std::printf ("    program %d leaves %s\n", prog, kPlParams[k].id); } }
    report (moved == 0 && left == 0, "every new parameter off its default (%d were not), then four programs: %d stay where they were", moved, left);
    std::mt19937 rng (5); for (int k = 0; k < kNumPlParams; ++k) set (*p, kPlParams[k].id, chance (rng, k)); p->changePlay ([] (WTSynthProcessor::Play& a) { a.arp[2] = suggestArp (0, 3, 13); GenSettings g; g.profile = 2; g.rs = 77; g.hold = 0.4f; a.melodies[5] = g; a.macroNames[1] = juce::String::fromUTF8 ("Glut \xc3\xbc"); a.scale.name = "Test"; a.scale.cents = { 100.5, 1200.0 }; });
    juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setStateInformation (state.getData(), (int) state.getSize()); int other = 0; for (const auto& d : kPlParams) other += std::abs (plain (*p, d.id) - plain (*q, d.id)) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); report (other == 0 && q->playState() == p->playState(), "saved and loaded: %d of the new parameters differ, own patterns, melodies, names and scale %s", other, q->playState() == p->playState() ? "are the same" : "are lost");
    p->diceUndo(); report (p->playState() == WTSynthProcessor::Play(), "one step back takes the drawn pattern, the stored melody, the name and the scale away again"); p->redo(); report (p->playState() == q->playState(), "and forward brings them back");
    juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); elsewhere (*q); q->setStateInformation (old.getData(), (int) old.getSize()); int wrong = 0; for (int k = 0; k < kNumPlParams; ++k) wrong += ! atDefault (*q, k); report (wrong == 0 && q->playState() == WTSynthProcessor::Play(), "a project from before: all new parameters on their defaults (%d are not), nothing drawn or stored", wrong);
}
static float moveOf (WTSynthProcessor& p, int target) { return p.uiMoves[target].load(); }
// One connection to the level of oscillator 2 (nothing else goes there), read while a note sounds
static std::vector<float> values (const Settings& s, int note, double seconds, int target, int step = 512) { auto p = make (s); juce::AudioBuffer<float> b (2, step); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0); std::vector<float> v; for (int at = 0; at < (int) (seconds * 48000.0); at += step) { p->processBlock (b, m); m.clear(); v.push_back (moveOf (*p, target)); } return v; }
static constexpr int kProbe = 30;      // a target that adds plainly: found by name below
static int probeTarget() { static const int t = [] { auto p = std::make_unique<WTSynthProcessor>(); auto* c = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); for (int i = 0; i < c->choices.size(); ++i) if (c->choices[i] == "Osc 2 Level") return i; return kProbe; }(); return t; }
static void narrow()
{
    // 1: more than 32 sources. Every one of the new ones reaches its connection, the ones above 31 too, and none of them wakes the source 32 places below it
    const float on = 1.0f; int silent = 0; std::string which; const Settings moving { { "cha1_rate", 6 }, { "cha2_rate", 6 }, { "lfo4_rate", 5 }, { "lfo5_rate", 5 }, { "lfo6_rate", 5 }, { "path_rate", 5 }, { "macro3", 1 }, { "macro4", 1 }, { "macro5", 1 }, { "macro6", 1 }, { "macro7", 1 }, { "macro8", 1 } };
    for (int s = kOldModSources; s < kNumModSources; ++s)
    {
        float most = 0; auto p = make (with (moving, { { "m17_src", (float) s }, { "m17_dst", (float) probeTarget() }, { "m17_amt", on } })); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int k = 0; k < 30; ++k) { if (k % 10 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + k, (juce::uint8) 100), 0); p->processBlock (b, m); m.clear(); most = std::max (most, std::abs (moveOf (*p, probeTarget()))); }
        if (most < 0.02f) { ++silent; which += " " + std::string (pln::source[s]); }
    }
    report (silent == 0, "all %d new sources, up to number %d, move the target of a connection (%d do not:%s)", kNumModSources - kOldModSources, kNumModSources - 1, silent, which.c_str());
    // 2: which side a source swings to. "Via" takes a two-sided one as 0..1: at rest it stands in the middle; a macro at rest closes the way
    auto rest = [] (int via, const Settings& more) { return values (with (with (kSteady, { { "macro3", 1 }, { "m17_src", srcMacro3 }, { "m17_dst", (float) probeTarget() }, { "m17_amt", 1 }, { "m17_via", (float) via } }), more), 48, 0.2, probeTarget()).back(); };
    const float lfo = rest (srcLfo4, { { "lfo4_rate", 0.01f } }), macro = rest (srcMacro3 + 1, {}), full = rest (0, {}), card = rest (srcCard, {}); report (std::abs (lfo / full - 0.5f) < 0.1f && macro == 0.0f && std::abs (card / full - 0.5f) < 0.01f, "as \"via\" an LFO at rest leaves half (%.2f), a macro at zero nothing (%.2f), the first sound card half (%.2f)", lfo / full, macro / full, card / full);
    float lo = 1, hi = -1; for (float x : values (with (kSteady, { { "m17_src", srcLfo5 }, { "m17_dst", (float) probeTarget() }, { "m17_amt", 1 }, { "lfo5_rate", 5 } }), 48, 0.6, probeTarget())) { lo = std::min (lo, x); hi = std::max (hi, x); } report (lo < -0.9f && hi > 0.9f, "LFO 5 swings to both sides (%.2f to %.2f)", lo, hi);
    // 3: the dice knows the place of its connection: two connections get different numbers, and the same note of the same song always the same ones
    int same = 0; double xy = 0, xx = 0, yy = 0; constexpr int kNotes = 48; std::vector<float> first; bool again = true;
    for (int round = 0; round < 2; ++round)
    {
        auto p = make (with (kSteady, { { "m17_src", srcDice }, { "m17_dst", (float) probeTarget() }, { "m17_amt", 1 }, { "m18_src", srcDice }, { "m18_dst", 1 }, { "m18_amt", 1 } })); juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; float scale = 0; std::vector<std::pair<float, float>> v;
        for (int k = 0; k < kNotes; ++k) { m.addEvent (juce::MidiMessage::noteOff (1, 48), 0); m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 1); p->processBlock (b, m); m.clear(); p->processBlock (b, m); v.push_back ({ moveOf (*p, probeTarget()), moveOf (*p, 1) }); scale = std::max (scale, std::abs (v.back().second)); }
        for (int k = 0; k < kNotes; ++k) { const float a = v[(size_t) k].first, c = v[(size_t) k].second / std::max (1.0e-6f, scale); if (round == 0) { first.push_back (a); xy += a * c; xx += a * a; yy += c * c; same += std::abs (a - c) < 1.0e-4f; } else again = again && first[(size_t) k] == a; }
    }
    report (same < 4 && std::abs (xy / std::sqrt (xx * yy + 1e-12)) < 0.45 && xx / kNotes > 0.05 && again, "two connections with the dice roll for themselves (%d of %d equal, likeness %.2f), a second run rolls the same", same, kNotes, xy / std::sqrt (xx * yy + 1e-12));
}

// ------------------------------------------------ everything new sounds, at every block size, after reset, saved, at other rates
#define WTS_CONNECT(n, s, d, a) { "m" #n "_src", (float) (s) }, { "m" #n "_dst", (float) (d) }, { "m" #n "_amt", a }
static const Settings kMoving = with (kSteady, { { "osc2_level", 0.4f }, { "osc2_table", 1 }, { "osc2_semi", 7 }, { "cutoff", 1500 }, { "resonance", 0.4f }, { "amp_d", 0.2f }, { "amp_s", 0.6f }, { "flt_env_amt", 1.5f } });
static const std::pair<const char*, Settings> kKinds[] {
    { "chaos for all", with (kMoving, { { "cha1_rate", 4 }, { "cha2_type", 1 }, { "cha2_rate", 9 }, WTS_CONNECT (17, srcChaos1X, 1, 0.5f), WTS_CONNECT (18, srcChaos1Y, 2, 0.5f), WTS_CONNECT (19, srcChaos2X, 3, 0.3f), WTS_CONNECT (20, srcChaos2Y, 1, 0.3f) }) },
    { "chaos per note", with (kMoving, { { "cha1_rate", 4 }, { "cha1_voice", 1 }, { "cha2_type", 1 }, { "cha2_voice", 1 }, { "cha2_rate", 9 }, WTS_CONNECT (17, srcChaos1X, 1, 0.5f), WTS_CONNECT (18, srcChaos1Y, 2, 0.5f), WTS_CONNECT (19, srcChaos2X, 3, 0.3f), WTS_CONNECT (20, srcChaos2Y, 1, 0.3f) }) },
    { "LFO 4 to 6", with (kMoving, { { "lfo4_shape", 5 }, { "lfo4_rate", 7 }, { "lfo5_shape", 2 }, { "lfo5_sync", 5 }, { "lfo5_mode", 1 }, { "lfo6_shape", 4 }, { "lfo6_mode", 2 }, { "lfo6_rate", 3 }, { "lfo6_fade", 90 }, WTS_CONNECT (17, srcLfo4, 1, 0.6f), WTS_CONNECT (18, srcLfo5, 2, 0.5f), WTS_CONNECT (24, srcLfo6, 3, 0.4f) }) },
    { "path", with (kMoving, { { "path_form", 3 }, { "path_rate", 5 }, WTS_CONNECT (17, srcPathX, 1, 0.6f), WTS_CONNECT (18, srcPathY, 2, 0.6f), { "m17_crv", 0.7f }, { "m18_map", smSteps8 } }) },
    { "own line per note", with (kMoving, { { "path_form", pfOwn }, { "path_mode", 1 }, { "path_n", 7 }, { "path_closed", 0 }, { "path_x5", 0.9f }, { "path_y6", -0.8f }, { "path_b2", 0.7f }, { "path_rate", 6 }, WTS_CONNECT (17, srcPathX, 1, 0.6f), WTS_CONNECT (18, srcPathY, 2, 0.6f) }) },
    { "macros, dice, counters", with (kMoving, { { "macro3", 0.4f }, { "macro8", 0.7f }, WTS_CONNECT (17, srcMacro3, 1, 0.6f), WTS_CONNECT (18, srcMacro8, 2, 0.6f), WTS_CONNECT (19, srcAlternate, 1, 0.3f), WTS_CONNECT (20, srcDice, 2, 0.3f), WTS_CONNECT (21, srcVoice, 3, 0.1f), WTS_CONNECT (22, srcActive, 1, -0.4f), WTS_CONNECT (23, srcCard, 1, 0.4f) }) },
    { "sound cards and envelopes", with (kMoving, { { "karten", 1 }, { "env_rate", 1.7f }, { "amp_hold", 0.06f }, { "flt_hold", 0.04f }, { "amp_rel_crv", 0.6f }, { "flt_rel_crv", -0.6f }, { "env_tempo", 1 }, { "flt_leg", 1 }, WTS_CONNECT (17, 5, ptFltDecay, 0.8f) }) },
    { "moving points", with (kMoving, { { "curve1_pt", 2 }, { "curve2_pt", 1 }, WTS_CONNECT (17, srcLfo4, ptCurve1X, 0.9f), WTS_CONNECT (18, srcLfo4, ptCurve1Y, 0.5f), WTS_CONNECT (19, srcChaos1X, ptCurve2Y, 0.5f), WTS_CONNECT (20, 15, 1, 0.7f), WTS_CONNECT (21, 16, 2, 0.5f), { "lfo4_rate", 8 }, { "m20_map", smCurve2 } }) },
    { "zones", with (kMoving, { { "sub_level", 0.5f }, { "osc3_level", 0.4f }, { "z_o1_kh", 50 }, { "z_o2_kl", 48 }, { "z_o3_vl", 90 }, { "z_sub_vh", 100 }, { "z_o2_vh", 95 } }) },
    { "tuning, bend, voices", with (kMoving, { { "tuning", tnMajor }, { "tuning_root", 2 }, { "bend_dn", 12 }, { "poly_max", 2 }, { "steal", stLowest }, { "glide", 0.05f } }) },
    { "pattern", with (kMoving, { { "arp_on", 1 }, { "arp_pat", 1 }, { "arp_rate", 0 } }) },
    { "pattern with ties and strums", with (kMoving, { { "arp_on", 1 }, { "arp_pat", 21 }, { "arp_rate", 0 }, { "arp_prob", 0.8f }, { "arp_pmode", 1 }, { "arp_oct", 2 }, { "arp_shift", 7 }, { "arp_plen", 11 } }) } };
template <int K> static void soundEverywhere() { for (size_t i = (size_t) K; i < std::size (kKinds); i += 6) everywhere (kKinds[i].first, kKinds[i].second); }

// Every new control is turned while notes sound; and chance mixtures of all of them
static const std::vector<Ev> kNotes { { 0.0, 38, 100 }, { 0.03, 50, 60 }, { 0.15, 38, 0 }, { 0.17, 57, 110 }, { 0.24, 62, 30 }, { 0.3, 50, 0 } };
static const Settings kAllOn = with (kMoving, { { "osc3_level", 0.3f }, { "sub_level", 0.3f }, { "echo_mix", 0.2f }, { "fx_slot0", fxEcho }, { "fx_way0", 1 }, { "sa_o1", 0.5f }, WTS_CONNECT (17, srcChaos1X, 1, 0.4f), WTS_CONNECT (18, srcLfo4, 2, 0.4f), WTS_CONNECT (19, srcPathX, 1, 0.3f), WTS_CONNECT (20, srcMacro3, 3, 0.2f), WTS_CONNECT (21, srcLfo5, ptCurve1X, 0.5f), WTS_CONNECT (22, 15, 2, 0.5f), WTS_CONNECT (23, srcLfo6, 1, 0.3f), WTS_CONNECT (24, srcPathY, 3, 0.2f),
                                                { "cha1_rate", 5 }, { "cha2_rate", 5 }, { "lfo4_rate", 5 }, { "lfo5_rate", 7 }, { "lfo6_rate", 9 }, { "path_rate", 5 }, { "path_form", pfOwn }, { "curve1_pt", 1 }, { "arp_rate", 0 } });
static float songMatters (const Settings& s, const std::vector<std::pair<double, Settings>>& turns, const std::vector<Act>& acts, double secs, const Settings& base = kPlain)
{
    Stereo first; float most = 0; for (int blk : { 512, 1, 17, 64 }) { auto p = make (s, 48000.0, blk, base); const auto o = renderSong (*p, kNotes, secs, blk, turns, acts, 3.4); if (blk == 512) { first = o; continue; } for (size_t i = 0; i < o.l.size(); ++i) most = std::max ({ most, std::abs (o.l[i] - first.l[i]), std::abs (o.r[i] - first.r[i]) }); } return most;
}
template <int K> static void eachBlocks()
{
    std::mt19937 rng (400u + (unsigned) K); float most = 0; int turned = 0; std::string which; std::vector<int> mine; for (int k = K; k < kNumPlParams; k += 8) mine.push_back (k);
    for (size_t at = 0; at < mine.size(); at += 12)
    {
        std::vector<std::pair<double, Settings>> turns; int j = 0; for (size_t i = at; i < std::min (at + 12, mine.size()); ++i, ++j) for (int twice : { 0, 1 }) turns.push_back ({ 0.01 + 0.0141 * (2 * j + twice), { { kPlParams[mine[i]].id, chance (rng, mine[i]) } } }); turned += j;
        const float d = songMatters (at % 24 == 0 ? kAllOn : with (kAllOn, { { "arp_on", 1 }, { "arp_pat", 20 } }), turns, {}, 0.4); if (d > most) { most = d; which = std::string (kPlParams[mine[at]].id) + " and the 11 after it"; }
    }
    report (most == 0.0f, "%d of the new controls turned twice each while notes sound: blocks of 1, 17, 64 and 512 give the same bits (largest difference %.2g%s%s)", turned, most, most > 0 ? ", " : "", which.c_str());
}
template <int K> static void mixedBlocks()
{
    std::mt19937 rng (900u + (unsigned) K); float most = 0; for (int r = 0; r < 3; ++r)
    {
        Settings s = kAllOn; for (int k = 0; k < kNumPlParams; ++k) if (rng() % 3 == 0) s.push_back ({ kPlParams[k].id, chance (rng, k) }); if (rng() % 2 == 0) s.push_back ({ "arp_on", 1 }); std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 22; ++t) { const int k = (int) (rng() % (unsigned) kNumPlParams); turns.push_back ({ 0.01 + 0.0167 * t, { { kPlParams[k].id, chance (rng, k) } } }); }
        most = std::max (most, songMatters (s, turns, { { 0.11, -1, 171, -1 }, { 0.2, 1.93, -1, -1 }, { 0.29, -1, -1, 0 }, { 0.33, -1, 90, 1 } }, 0.42));
    }
    report (most == 0.0f, "three chance mixtures of all new controls, 22 turns each, tempo, jump, stop and start: the same bits in blocks of 1, 17, 64 and 512 (largest difference %.2g)", most);
}

// ------------------------------------------------ hanging notes
struct Under { const char* what; Settings change; int program = -1; int own = 0; };
static int hanging (const Settings& start, const std::vector<Under>& list, bool give = false)
{
    int hang = 0; for (auto& u : list) for (int pedal : { 0, 1 })
    {
        auto p = make (start); if (give) p->changePlay ([] (WTSynthProcessor::Play& a) { a.arp[0] = kArpWorks[20]; a.arp[1] = kArpWorks[18]; }); juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; auto play = [&] (int blocks) { float most = 0; for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); most = std::max (most, b.getMagnitude (0, 256)); } return most; };
        if (pedal) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0); for (int key : { 45, 58, 61 }) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 100), 1); const float loud = play (60);
        if (u.program >= 0) p->setCurrentProgram (u.program); putAll (*p, u.change); if (u.own == 1) p->changePlay ([] (WTSynthProcessor::Play& a) { a = {}; }); if (u.own == 2) { tuning::Scale s; s.cents = { 50, 700, 1200 }; p->takeScale (s); }
        p->syncWavetable(); play (40); for (int key : { 45, 58, 61 }) m.addEvent (juce::MidiMessage::noteOff (1, key), 0); if (pedal) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 3);
        play (2300); const float late = play (40); if (loud < 0.003f || late > 1.0e-4f || ! std::isfinite (late)) { ++hang; std::printf ("    %s%s: %.4f before, still %.5f twelve seconds after the last key\n", u.what, pedal ? " with the pedal" : "", loud, late); }
    }
    return hang;
}
static void heldKeys()
{
    const Settings base = with (kMoving, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 }, { "osc3_level", 0.3f } });
    const std::vector<Under> list { { "scale off", { { "play_scale", 0 } } }, { "another scale", { { "gen_scale", 6 } } }, { "another key", { { "gen_root", 7 } } }, { "zone closed above the keys", { { "z_o1_kl", 100 }, { "z_o2_kl", 100 }, { "z_o3_kl", 100 } } }, { "tuning", { { "tuning", tnMeantone } } }, { "own tuning", {}, -1, 2 }, { "two voices", { { "poly_max", 2 } } }, { "one voice", { { "poly_max", 1 }, { "steal", stHighest } } },
                                    { "arpeggiator with a pattern on", { { "arp_on", 1 }, { "arp_pat", 20 } } }, { "long hold", { { "amp_hold", 2 } } }, { "mono", { { "voice_mode", 1 } } }, { "program 0", {}, 0 }, { "program 48", {}, 48 } };
    const int hang = hanging (base, list); report (hang == 0, "keys held in the scale while scale, zone, tuning, number of voices or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}
static void heldPattern()
{
    const Settings base = with (kMoving, { { "arp_on", 1 }, { "arp_pat", kNumArpWorks + 1 }, { "arp_rate", 0 } });
    const std::vector<Under> list { { "pattern emptied", {}, -1, 1 }, { "other own pattern", { { "arp_pat", kNumArpWorks + 2 } } }, { "pattern off", { { "arp_pat", 0 } } }, { "empty place", { { "arp_pat", kNumArpWorks + 4 } } }, { "spare entry", { { "arp_pat", 50 } } }, { "arpeggiator off", { { "arp_on", 0 } } }, { "length 1", { { "arp_plen", 1 } } }, { "no chance", { { "arp_prob", 0 } } }, { "waits", { { "arp_prob", 0.3f }, { "arp_pmode", 1 } } }, { "scale on", { { "play_scale", 1 }, { "gen_scale", 3 } } }, { "program 48", {}, 48 } };
    const int hang = hanging (base, list, true); report (hang == 0, "keys held under a pattern with ties while pattern, chance or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}

// ------------------------------------------------ clicks while a note sounds
static const Settings kCalm = with (kSteady, { { "osc2_level", 0.4f }, { "osc2_table", 1 }, { "osc2_semi", 7 }, { "cutoff", 1500 }, { "resonance", 0.3f } });
static void clicksMoves()
{
    const Settings on = with (kCalm, { WTS_CONNECT (17, srcMacro3, 7, 0.4f) }); torn ("macro 3 torn from 0 to 1", on, { { "macro3", 0 } }, { { "macro3", 1 } });
    for (int k : { (int) smSteps3, (int) smGate, (int) smReverse }) torn (("map \"" + std::string (pln::map[k]) + "\" on and off").c_str(), with (on, { { "macro3", 0.3f } }), { { "m17_map", 0 } }, { { "m17_map", (float) k } }); torn ("bend of a connection torn", with (on, { { "macro3", 0.5f } }), { { "m17_crv", -1 } }, { { "m17_crv", 1 } });
    torn ("source of a connection taken out", with (on, { { "macro3", 1 } }), { { "m17_src", srcMacro3 } }, { { "m17_src", 0 } }); torn ("macro torn under \"Schwelle\"", with (on, { { "m17_map", smGate } }), { { "macro3", 0 } }, { { "macro3", 1 } });
    const Settings chaos = with (kCalm, { { "cha1_rate", 0.5f }, WTS_CONNECT (17, srcChaos1X, 7, 0.4f) }); torn ("the other chaos", chaos, { { "cha1_type", 0 } }, { { "cha1_type", 1 } }, 4.5); torn ("chaos for all or per note", chaos, { { "cha1_voice", 0 } }, { { "cha1_voice", 1 } }, 4.5);
    const Settings path = with (kCalm, { { "path_rate", 0.3f }, WTS_CONNECT (17, srcPathX, 7, 0.4f), WTS_CONNECT (18, srcPathY, 7, 0.3f) }); torn ("circle to star", path, { { "path_form", 0 } }, { { "path_form", 3 } }, 4.5); torn ("a point of the own line torn", with (path, { { "path_form", pfOwn } }), { { "path_x2", 1 } }, { { "path_x2", -1 } }, 4.5);
    const Settings lfo = with (kCalm, { { "lfo4_rate", 0.3f }, { "lfo4_phase", 0.25f }, WTS_CONNECT (17, srcLfo4, 7, 0.4f) }); torn ("shape of LFO 4", lfo, { { "lfo4_shape", 0 } }, { { "lfo4_shape", 2 } }, 4.5); torn ("LFO 4 to an own table that is empty", lfo, { { "lfo4_shape", 1 } }, { { "lfo4_shape", nlOwn1 } }, 4.5);
    torn ("moving point of a curve torn", with (kCalm, { { "curve1_rate", 0.4f }, { "macro3", 0.5f }, WTS_CONNECT (17, srcMacro3, ptCurve1Y, 1.0f), WTS_CONNECT (18, 15, 7, 0.4f) }), { { "curve1_pt", 1 } }, { { "curve1_pt", 3 } }, 4.5);
}
static void clicksPlaying()
{
    const Settings base = with (kCalm, { { "osc3_level", 0.3f }, { "sub_level", 0.3f } }); torn ("zone of oscillator 1 closed and opened", base, { { "z_o1_kl", 0 } }, { { "z_o1_kl", 90 } }); torn ("zones of oscillator 2 and 3", base, { { "z_o2_vh", 127 }, { "z_o3_vh", 127 } }, { { "z_o2_vh", 20 }, { "z_o3_vh", 20 } }); torn ("zone of the sub", base, { { "z_sub_kh", 127 } }, { { "z_sub_kh", 20 } });
    torn ("tuning equal to meantone", base, { { "tuning", 0 } }, { { "tuning", tnMeantone } }, 3.0, 45); torn ("root of the tuning", with (base, { { "tuning", tnMajor } }), { { "tuning_root", 0 } }, { { "tuning_root", 5 } }); torn ("sound cards torn from 0 to 1", base, { { "karten", 0 } }, { { "karten", 1 } }); torn ("envelope speed torn", base, { { "env_rate", 0.25f } }, { { "env_rate", 4 } });
    torn ("arpeggiator pattern while the arpeggiator is off", base, { { "arp_pat", 0 } }, { { "arp_pat", 5 } }); torn ("bend range downwards", base, { { "bend_dn", 0 } }, { { "bend_dn", 24 } });
    const Settings way = with (kSteady, { { "out_trim", -18 }, { "cutoff", 2500 }, { "fx_slot0", fxEcho }, { "fx_way0", 1 }, { "fx_slot1", fxHall }, { "fx_way1", 1 }, { "sa_o1", 0.6f }, { "echo_mix", 0.6f }, { "reverb_mix", 0.4f }, { "way_a", 1 } }); torn ("own mix of the echo on way A", way, { { "fx_thru0", 0 } }, { { "fx_thru0", 1 } }); torn ("own mix of the reverb on way A", way, { { "fx_thru1", 0 } }, { { "fx_thru1", 1 } });
}

// ------------------------------------------------ chaos, path, curves, maps, tunings: the calculations by themselves
static void chaosTurns()
{
    // Turns by the crossings of the plane that every loop runs through: Roessler round its middle (phase of x and y), Lorenz by the tops of x
    for (int kind : { (int) ckLorenz, (int) ckRoessler })
    {
        moves::Orbit o { 1, 1, kind == ckLorenz ? 20.0 : 0.5 }; o.run (kind, 50.0 * moves::kTurn[kind]); const double tick = 0.02 * moves::kTurn[kind]; int turns = 0; float lo[2] { 9, 9 }, hi[2] { -9, -9 }; double a = o.x, b = o.x, sum[2] {}; const int n = 50 * 2000; double wasAt = std::atan2 (o.y, o.x), all = 0;
        for (int k = 0; k < n; ++k) { o.run (kind, tick); const float v[2] { o.outX (kind), o.outY (kind) }; for (int c = 0; c < 2; ++c) { lo[c] = std::min (lo[c], v[c]); hi[c] = std::max (hi[c], v[c]); sum[c] += (double) v[c] * v[c]; } if (kind == ckLorenz) { if (b > a && b >= o.x) ++turns; a = b; b = o.x; } else { double at = std::atan2 (o.y, o.x), d = at - wasAt; if (d > fxtest::kPi) d -= 2 * fxtest::kPi; if (d < -fxtest::kPi) d += 2 * fxtest::kPi; all += d; wasAt = at; } }
        const double per = (kind == ckLorenz ? turns : std::abs (all) / (2 * fxtest::kPi)) / (0.02 * n); report (std::abs (per - 1.0) < 0.03 && lo[0] > -1.0001f && hi[0] < 1.0001f && hi[0] > 0.85f && lo[0] < -0.85f && hi[1] > 0.85f && lo[1] < -0.85f, "%s: %.3f turns per turn asked for, X from %.2f to %.2f, Y from %.2f to %.2f", pln::chaos[kind], per, lo[0], hi[0], lo[1], hi[1]);
    }
    auto rate = [] (float hz) { auto p = make (with (kSteady, { { "cha1_rate", hz }, WTS_CONNECT (17, srcChaos1X, probeTarget(), 1) })); juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; int cross = 0; float was = 0; double sum = 0; for (int k = 0; k < 48000 * 20 / 256; ++k) { p->processBlock (b, m); const float x = p->uiMore[0].load(); sum += std::abs (x - was); cross += k > 0; was = x; } return sum; }; const double one = rate (0.7f), two = rate (1.4f); report (two / one > 1.8 && two / one < 2.2, "twice the rate, twice the way in the same time (%.2f)", two / one);
}
static void pathEven()
{
    int bad = 0; for (int form = 0; form < kNumPathForms; ++form) { moves::Drawing d; d.n = 6; d.closed = false; for (int k = 0; k < 6; ++k) { d.x[k] = -1 + 0.4f * (float) k; d.y[k] = k % 2 ? 0.9f : -0.3f; d.b[k] = 0.5f - 0.2f * (float) k; } const auto line = moves::Path::of (form, d); double lo = 9, hi = 0, all = 0; std::vector<double> s; for (int k = 1; k <= moves::Path::kPieces; ++k) { const double e = std::hypot (line.x[(size_t) k] - line.x[(size_t) k - 1], line.y[(size_t) k] - line.y[(size_t) k - 1]); s.push_back (e); all += e; } std::sort (s.begin(), s.end()); lo = s[s.size() / 10]; hi = s.back(); const double mean = all / moves::Path::kPieces; const bool shut = std::hypot (line.x.front() - line.x.back(), line.y.front() - line.y.back()) < 1.0e-4; const bool ok = hi < 1.02 * mean && lo > 0.93 * mean && line.closed == shut; if (! ok) { ++bad; std::printf ("    %s: pieces from %.5f to %.5f, mean %.5f, closed %d %d\n", pln::form[form], lo, hi, mean, line.closed, shut); } }
    report (bad == 0, "the point runs along all %d lines at an even speed (%d do not)", kNumPathForms, bad);
    moves::Drawing broken; broken.n = 99; for (int k = 0; k < kPathPoints; ++k) { broken.x[k] = 0.3f; broken.y[k] = 0.3f; broken.b[k] = 7; } const auto spot = moves::Path::of (pfOwn, broken); bool still = true; for (float x : spot.x) still = still && std::abs (x - 0.3f) < 1.0e-6f; float x = 0, y = 0; spot.at (1.0e9 + 0.25, false, x, y); report (still && std::isfinite (x + y), "all points on one spot, too many of them, a bend out of range: it stands still there");
    auto p = make (with (kSteady, { { "path_form", pfOwn }, { "path_closed", 0 }, { "path_n", 2 }, { "path_x1", -1 }, { "path_y1", 0 }, { "path_x2", 1 }, { "path_y2", 0 }, { "path_rate", 1 }, { "path_mode", 1 }, WTS_CONNECT (17, srcPathX, probeTarget(), 1), WTS_CONNECT (18, srcPathY, 3, 0.1f) })); juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 0); std::vector<float> v; for (int k = 0; k < 200; ++k) { p->processBlock (b, m); m.clear(); v.push_back (p->uiMore[7].load()); }
    report (std::abs (v[49]) < 0.05f && v[99] > 0.94f && std::abs (v[149]) < 0.05f && v[199] < -0.94f, "an open line of two points: in one second there, in the next one back (%.2f, %.2f, %.2f, %.2f)", v[49], v[99], v[149], v[199]);
}
static void pointsAndMaps()
{
    CurveShape c; c.n = 5; const float xs[] { 0, 0.2f, 0.5f, 0.7f, 1 }, ys[] { 0, 1, -0.5f, 0.3f, 0 }; for (int k = 0; k < 5; ++k) { c.x[k] = xs[k]; c.y[k] = ys[k]; } bool same = true; for (int q = 1; q <= 5; ++q) { const auto m = moves::moved (c, q, 0, 0); for (int k = 0; k <= 1000; ++k) same = same && m.at (0.001f * (float) k) == c.at (0.001f * (float) k); } const auto near1 = moves::moved (c, 3, 0.1f, 0.2f); same = same && near1.x[1] == 0.2f && near1.x[3] == 0.7f && std::abs (near1.x[2] - 0.6f) < 1e-6f && std::abs (near1.y[2] + 0.3f) < 1e-6f;
    const auto past = moves::moved (c, 3, 0.3f, 0); report (same && std::abs (past.x[2] - 0.75f) < 1e-6f && std::abs (past.x[3] - 0.75f) < 1e-6f && past.x[1] == 0.2f, "a moved point: without a crossing the curve is exactly what it was; past its neighbour both melt in the middle (%.3f, %.3f)", past.x[2], past.x[3]);
    int wild = 0; std::mt19937 rng (3); std::uniform_real_distribution<float> any (-2, 2); for (int r = 0; r < 4000; ++r) { const auto m = moves::moved (c, 1 + r % 5, any (rng), any (rng)); for (int k = 1; k < 5; ++k) wild += m.x[k] < m.x[k - 1]; for (int k = 0; k <= 20; ++k) { const float y = m.at (0.05f * (float) k); wild += ! std::isfinite (y) || std::abs (y) > 1.0001f; } } report (wild == 0, "4000 chance moves far beyond the edges: always in order, always between -1 and 1 (%d wrong)", wild);
    auto at = [] (float macro, int map, float crv = 0) { return values (with (kSteady, { { "macro3", macro }, { "m17_map", (float) map }, { "m17_crv", crv }, { "curve1_n", 2 }, WTS_CONNECT (17, srcMacro3, probeTarget(), 1) }), 48, 0.12, probeTarget()).back(); };
    const float full = at (1, 0); std::set<int> three, eight; for (int k = 0; k <= 20; ++k) { three.insert ((int) std::lround (100 * at (0.05f * (float) k, smSteps3) / full)); eight.insert ((int) std::lround (100 * at (0.05f * (float) k, smSteps8) / full)); } report (three == std::set<int> { 0, 50, 100 } && eight.size() == 8, "a macro through \"Treppe 3\" knows 0, 50 and 100 percent, through \"Treppe 8\" %d places", (int) eight.size());
    report (at (0.49f, smGate) == 0 && std::abs (at (0.51f, smGate) - full) < 1e-4f && std::abs (at (0.2f, smReverse) - 0.8f * full) < 2e-3f && std::abs (at (0.7f, 20) - at (0.7f, 0)) < 1e-5f, "\"Schwelle\" opens at one half, \"Umgekehrt\" turns round, a spare entry does nothing"); const float half = at (0.5f, 0), up = at (0.5f, 0, 1), down = at (0.5f, 0, -1); report (std::abs (up - half) > 0.1f * full && (up - half) * (down - half) < 0 && std::abs (at (1, 0, 1) - full) < 1e-4f && std::abs (at (0, 0, 1)) < 1e-5f, "the bend moves the middle to both sides (%.2f, %.2f, %.2f) and leaves the ends", down / full, half / full, up / full);
}

// ------------------------------------------------ envelopes
static int firstUnder (const Vec& x, int from, float level) { int last = from; for (int i = from; i < (int) x.size(); ++i) if (std::abs (x[(size_t) i]) > level) last = i; return last; }
static void envelopes()
{
    auto end = [] (const Settings& s, double bpm = 0) { auto p = make (with (with (kSteady, { { "amp_a", 0.001f }, { "amp_d", 0.2f }, { "amp_s", 0 } }), s)); Song song; song.bpm = bpm > 0 ? bpm : 120; p->setPlayHead (&song); const auto o = render (*p, { { 0, 57, 100 } }, 1.6, 256); p->setPlayHead (nullptr); return (double) firstUnder (o.l, 0, 0.002f) / 48000.0; };
    const double plain = end ({}), held = end ({ { "amp_hold", 0.3f } }), fast = end ({ { "env_rate", 2 } }), slow = end ({ { "env_rate", 0.5f } }), song = end ({ { "env_tempo", 1 } }, 240), sameTempo = end ({ { "env_tempo", 1 } }, 120); report (std::abs (held - plain - 0.3) < 0.02, "holding for 0.3 s makes a short tone %.3f s longer", held - plain);
    report (std::abs (fast / plain - 0.5) < 0.05 && std::abs (slow / plain - 2) < 0.1 && std::abs (song / plain - 0.5) < 0.05 && std::abs (sameTempo - plain) < 0.01, "envelope speed 2 and 0.5: %.2f and %.2f times as long; following the tempo at 240 BPM %.2f, at 120 %.2f", fast / plain, slow / plain, song / plain, sameTempo / plain);
    auto rel = [] (float crv) { auto p = make (with (kSteady, { { "amp_r", 0.5f }, { "amp_rel_crv", crv } })); const auto o = render (*p, { { 0, 57, 100 }, { 0.2, 57, 0 } }, 1.6, 256); float a = 0, b = 0; for (int i = 4800; i < 9000; ++i) a = std::max (a, std::abs (o.l[(size_t) i])); for (int i = 9600 + 9600; i < 9600 + 9600 + 1000; ++i) b = std::max (b, std::abs (o.l[(size_t) i])); return std::pair<float, float> (b / a, o.l.back()); };
    const auto lo = rel (-1), mid = rel (0), hi = rel (1); report (std::abs (lo.first - mid.first) > 0.05f && (lo.first - mid.first) * (hi.first - mid.first) < 0 && std::abs (lo.second) < 1e-3f && std::abs (hi.second) < 1e-3f, "the form of the release: 0.2 s after letting go %.2f, %.2f and %.2f of the level at -1, 0 and 1, and all of them end", lo.first, mid.first, hi.first);
    // k keys that the zone keeps silent take the first voices, the one that is heard takes the next
    auto cards = [] (float amount) { double lowest = 1e9, highest = 0; for (int k = 0; k < 6; ++k) { auto p = make (with (kSteady, { { "karten", amount }, { "z_o1_kl", 57 } })); std::vector<Ev> e; for (int j = 0; j < k; ++j) e.push_back ({ 0, 40 + j, 100 }); e.push_back ({ 0.05, 57, 100 }); const auto o = render (*p, e, 0.9, 256); const double f = hzOf (o.l, 48000, 9600); lowest = std::min (lowest, f); highest = std::max (highest, f); } return 1200 * std::log2 (highest / lowest); }; const double none = cards (0), some = cards (1);
    report (none < 0.2 && some > 1.0 && some < 60, "sound cards: the voices stand %.1f ct apart at full amount, %.2f ct without", some, none);
}

// ------------------------------------------------ patterns of the arpeggiator
struct Played { double at; int note, vel; double off = -1; };
// The arpeggiator alone, in blocks of `block`, with the tempo and the place of the song from `where`
struct Leap { double at; double ppq = -1, bpm = -1; };
static std::vector<ArpEvent> arpRun (ArpParams p, const std::vector<ArpEvent>& in, double bpm, double secs, int block, bool host, const std::vector<Leap>& leaps = {}, bool empties = false)
{
    auto a = std::make_unique<Arpeggiator>(); a->reset(); std::vector<ArpEvent> out; const int n = (int) (secs * 48000); std::set<int> cuts; for (auto& l : leaps) cuts.insert ((int) (l.at * 48000)); double ppq = 0; ArpEvent buf[2048]; int at = 0;
    while (at < n) { for (auto& l : leaps) if ((int) (l.at * 48000) == at) { if (l.ppq >= 0) ppq = l.ppq; if (l.bpm > 0) bpm = l.bpm; } int m = std::min (block, n - at); if (auto c = cuts.upper_bound (at); c != cuts.end()) m = std::min (m, *c - at); if (empties) { const int g = a->process (p, host, ppq, bpm, 48000, 0, nullptr, 0, buf, 2048); for (int i = 0; i < g; ++i) { auto e = buf[i]; e.sample += at; out.push_back (e); } } ArpEvent mine[32]; int k = 0; for (auto& e : in) if (e.sample >= at && e.sample < at + m) { mine[k] = e; mine[k++].sample -= at; } const int got = a->process (p, host, ppq, bpm, 48000, m, mine, k, buf, 2048); for (int i = 0; i < got; ++i) { auto e = buf[i]; e.sample += at; out.push_back (e); } ppq += m * bpm / (60.0 * 48000); at += m; }
    p.on = false; const int got = a->process (p, host, ppq, bpm, 48000, 64, nullptr, 0, buf, 2048); for (int i = 0; i < got; ++i) { auto e = buf[i]; e.sample += at; out.push_back (e); } return out;
}
static bool balanced (const std::vector<ArpEvent>& e, std::vector<Played>* notes = nullptr) { std::map<int, int> open; bool good = true; std::vector<Played> v; int was = 0; for (auto& x : e) { good = good && x.sample >= was; was = x.sample; if ((x.d[0] & 0xF0) == 0x90 && x.d[2] > 0) { good = good && open[x.d[1]] == 0; open[x.d[1]] = 1; v.push_back ({ x.sample / 48000.0, x.d[1], x.d[2] }); } else if ((x.d[0] & 0xF0) == 0x80) { good = good && open[x.d[1]] == 1; open[x.d[1]] = 0; for (size_t i = v.size(); i-- > 0;) if (v[i].note == x.d[1] && v[i].off < 0) { v[i].off = x.sample / 48000.0; break; } } } for (auto& o : open) good = good && o.second == 0; if (notes != nullptr) *notes = v; return good; }
static bool alike (const std::vector<ArpEvent>& a, const std::vector<ArpEvent>& b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); ++i) if (a[i].sample != b[i].sample || std::memcmp (a[i].d, b[i].d, 3) != 0) return false; return true; }
static const std::vector<ArpEvent> kChord { { 0, { 0x90, 52, 100 } }, { 0, { 0x90, 55, 100 } }, { 0, { 0x90, 48, 100 } }, { 0, { 0x90, 60, 100 } } };
static void arpHeard()
{
    ArpParams p; p.on = true; p.pattern = &kArpWorks[0]; std::vector<Played> got; const bool whole = balanced (arpRun (p, kChord, 130, 64 * 0.25 * 60 / 130 - 0.001, 512, true), &got);
    // the prototype that Louis has heard (Tools/hybrid_prototyp/notes.py, "P"), written down again
    struct P { int tone, oct, vel, roll; double len; }; static const P proto[14] { { 0, 0, 122, 1, .9 }, { 2, 0, 64, 1, .6 }, { -1, 0, 0, 0, 0 }, { 1, 12, 96, 1, .6 }, { 3, 0, 80, 1, .6 }, { -1, 0, 0, 0, 0 }, { 0, 12, 118, 2, .5 }, { 2, 0, 60, 1, .6 }, { 1, 0, 88, 1, .9 }, { -1, 0, 0, 0, 0 }, { 3, 12, 110, 1, .6 }, { 2, 12, 70, 1, .6 }, { 0, 0, 100, 3, .5 }, { 3, 0, 76, 1, .6 } };
    std::vector<Played> want; static const int keys[] { 48, 52, 55, 60 }; for (int i = 0; i < 64; ++i) { const auto& q = proto[i % 14]; if (q.tone < 0) continue; for (int j = 0; j < q.roll; ++j) { const double at = (i * .25 + j * .25 / q.roll) * 60 / 130; want.push_back ({ at, keys[q.tone] + q.oct, std::max (30, q.vel - 14 * j), at + .25 / q.roll * q.len * 60 / 130 }); } }
    int wrong = 0; double late = 0; if (got.size() == want.size()) for (size_t i = 0; i < got.size(); ++i) { late = std::max ({ late, std::abs (got[i].at - want[i].at), i + 1 < got.size() ? std::abs (got[i].off - want[i].off) : 0.0 }); wrong += got[i].note != want[i].note || got[i].vel != want[i].vel; } report (whole && got.size() == want.size() && wrong == 0 && late < 0.0001, "pattern \"Vierzehn\" against the prototype over four bars: %d of %d notes, %d wrong, at most %.3f ms apart", (int) got.size(), (int) want.size(), wrong, 1000 * late);
}
static void arpSong()
{
    std::mt19937 rng (21); int torn = 0, open = 0, runs = 0; std::string which;
    for (int k = 0; k < kNumArpWorks + 12; ++k)
    {
        ArpPattern own; own.n = 1 + (int) (rng() % 32); for (auto& w : own.s) w = ArpStep::from (((uint64_t) rng() << 32) | rng()).packed(); ArpParams p; p.on = true; p.pattern = k < kNumArpWorks ? &kArpWorks[(size_t) k] : &own; p.rate = (int) (rng() % 5); p.swingPct = 50 + (float) (rng() % 26); p.octaves = 1 + (int) (rng() % 4); p.shift = 1 + (int) (rng() % 24); p.chance = k % 3 == 0 ? 0.7f : 1; p.waits = k % 2 == 0; p.latch = k % 5 == 0;
        auto in = kChord; in.push_back ({ 40000, { 0x80, 55, 0 } }); in.push_back ({ 52001, { 0x90, 63, 40 } }); in.push_back ({ 90000, { 0x80, 48, 0 } }); in.push_back ({ 90001, { 0x80, 52, 0 } }); in.push_back ({ 100000, { 0x80, 60, 0 } }); in.push_back ({ 100000, { 0x80, 63, 0 } });
        const std::vector<Leap> leaps { { 0.31, -1, 173 }, { 0.63, 1.0, -1 }, { 0.94, 1.0, 95 }, { 1.27, 7.3, -1 }, { 1.4, -1, 180 } }; const auto one = arpRun (p, in, 124, 2.4, 512, true, leaps); ++runs; open += ! balanced (one);
        for (int b : { 1, 17, 64 }) if (! alike (one, arpRun (p, in, 124, 2.4, b, true, leaps, b == 17))) { ++torn; which = std::to_string (k); }
        const auto free = arpRun (p, in, 124, 2.4, 512, false, { { 0.5, -1, 150 } }); open += ! balanced (free); if (! alike (free, arpRun (p, in, 124, 2.4, 17, false, { { 0.5, -1, 150 } }, true))) { ++torn; which = std::to_string (k) + " without a song"; }
    }
    report (torn == 0 && open == 0, "%d patterns (24 of the house, 12 of chance) through tempo changes, a loop, a jump, empty blocks and keys that come and go: %d differ between blocks of 1, 17, 64 and 512%s%s, %d leave a note open", runs, torn, torn ? ", last " : "", which.c_str(), open);
    ArpPattern quarter; quarter.n = 4; quarter.s[0] = ArpStep { true, 0, 0, 100, 10 }.packed(); quarter.s[2] = ArpStep { true, 1, 0, 100, 10 }.packed(); ArpParams p; p.on = true; p.pattern = &quarter; std::vector<Played> a, b; balanced (arpRun (p, kChord, 120, 4, 256, true, { { 1.0, 0.0, -1 }, { 2.0, 0.0, -1 } }), &a); bool loop = a.size() == 16; for (size_t i = 0; loop && i + 4 < 12; ++i) loop = std::abs (a[i + 4].at - a[i].at - 1.0) < 1e-4 && a[i + 4].note == a[i].note; report (loop, "a loop of two quarters plays the same notes every time round (%d notes)", (int) a.size());
    auto many = [&] (float chance, bool waits) { p.chance = chance; p.waits = waits; std::vector<Played> v; balanced (arpRun (p, kChord, 120, 30, 512, true), &v); return v; }; const auto silent = many (0.5f, false), waits = many (0.5f, true); bool order = true; for (size_t i = 1; i < waits.size(); ++i) order = order && waits[i].note != waits[i - 1].note; bool stands = false; for (size_t i = 1; i < silent.size(); ++i) stands = stands || silent[i].note == silent[i - 1].note;
    report (std::abs ((int) silent.size() - 60) < 16 && order && stands && ! waits.empty(), "half the chance: %d of 120 notes sound; \"Muster wartet\" keeps the order of the notes (%d), \"Schritt wird still\" leaves holes in it (%d)", (int) silent.size(), order, stands);
    p.chance = 1; p.waits = false; p.octaves = 3; p.shift = 5; balanced (arpRun (p, kChord, 120, 1.99, 512, true), &b); report (b.size() == 8 && b[2].note == b[0].note + 5 && b[4].note == b[0].note + 10 && b[6].note == b[0].note, "three passes with an interval of 5: %d, %d, %d, %d", b[0].note, b[2].note, b[4].note, b[6].note);
}
static void arpDrawn()
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000, 512); p->prepareToPlay (48000, 512); set (*p, "arp_pat", 3); const int place = p->arpToDraw(); report (place == 0 && plain (*p, "arp_pat") == kNumArpWorks + 1 && p->playState().arp[0] == kArpWorks[2], "drawing in a pattern of the house makes a copy in the first own place"); report (p->arpToDraw() == 0, "and goes on there");
    for (int k = 1; k < kNumArpOwn; ++k) { set (*p, "arp_pat", 5); p->arpToDraw(); } set (*p, "arp_pat", 7); report (p->arpToDraw() == -1 && plain (*p, "arp_pat") == 7, "with four own patterns full it says so and changes nothing"); p->diceUndo(); const bool one = p->playState().arp[3] == ArpPattern() && ! (p->playState().arp[2] == ArpPattern()); report (one, "one step back takes the last copy away");
    int odd = 0; for (int s = 0; s < kNumStepSequences; ++s) for (int v = 0; v < 6; ++v) for (int n : { 1, 7, 16, 32 }) { const auto a = suggestArp (s, v, n); odd += ! a.sounds (a.n) || a.n < 1 || a.n > 32; } report (odd == 0, "every suggestion has something to play (%d have not)", odd);
}

// ------------------------------------------------ places for melodies
struct Tap { std::vector<std::pair<double, int>> on; bool balanced = true; };
static void melodies()
{
    auto start = [] (int block) { auto p = make (with (kSteady, { { "gen_on", 1 }, { "gen_profile", 0 }, { "gen_auto", 0 }, { "gen_build", 1 } }), 48000.0, block); p->changePlay ([] (WTSynthProcessor::Play& a) { GenSettings g; g.profile = 1; g.rs = 11; g.ts = 12; a.melodies[0] = g; g.profile = 3; g.rs = 900; a.melodies[4] = g; }); return p; };
    // the change waits for the next bar, an empty place is the melody of the knobs
    auto p = start (480); Song song; song.bpm = 120; p->setPlayHead (&song); juce::AudioBuffer<float> b (2, 480); std::vector<int> places; for (int k = 0; k < 1000; ++k) { if (k == 130) set (*p, "gen_mem", 1); if (k == 350) set (*p, "gen_mem", 5); if (k == 530) set (*p, "gen_mem", 3); song.ppq = k * 0.02; juce::MidiBuffer m; p->processBlock (b, m); places.push_back (p->uiMelodyPlace.load()); } p->setPlayHead (nullptr);
    auto when = [&] (int from, int is) { for (int k = from; k < (int) places.size(); ++k) if (places[(size_t) k] == is) return k; return -1; }; const int a = when (130, 1), c = when (350, 5), d = when (530, 0); report (std::abs (a - 200) <= 1 && std::abs (c - 400) <= 1 && std::abs (d - 600) <= 1, "places 1, 5 and an empty one asked for in the middle of a bar: they come with blocks %d, %d and %d (bars at 200, 400, 600)", a, c, d);
    // the same bits whatever the blocks, with tempo, loop, jump and empty blocks
    Stereo first; float most = 0; for (int blk : { 512, 1, 17, 64 }) { auto q = start (blk); const auto o = renderSong (*q, {}, 2.2, blk, { { 0.2, { { "gen_mem", 1 } } }, { 0.9, { { "gen_mem", 5 } } }, { 1.5, { { "gen_mem", 0 } } } }, { { 0.4, -1, 220, -1 }, { 0.8, 0.0, -1, -1 }, { 1.3, 7.21, -1, -1 }, { 1.7, -1, -1, 0 }, { 1.8, -1, -1, 1 } }, 3.0, blk == 17); if (blk == 512) { first = o; continue; } for (size_t i = 0; i < o.l.size(); ++i) most = std::max (most, std::abs (o.l[i] - first.l[i])); } float peak = 0; const bool heard = sound (first, peak); report (most == 0 && heard, "melody places through tempo change, loop, jump, stop and empty blocks: the same bits in all blocks (largest difference %.2g, peak %.2f)", most, peak);
    auto q = start (512); Song s2; q->setPlayHead (&s2); juce::AudioBuffer<float> c2 (2, 512); auto play = [&] (int n) { float m = 0; for (int k = 0; k < n; ++k) { juce::MidiBuffer e; q->processBlock (c2, e); if (s2.on) s2.ppq += 512 * 120.0 / (60 * 48000); m = std::max (m, c2.getMagnitude (0, 512)); } return m; }; int hang = 0; for (int k = 0; k < 4; ++k) { s2.on = true; set (*q, "gen_on", 1); set (*q, "gen_mem", (float) (k == 3 ? 0 : 1 + 4 * (k % 2))); play (150 + 13 * k); if (k == 1) q->changePlay ([] (WTSynthProcessor::Play& x) { x.melodies = {}; }); if (k == 2) q->setCurrentProgram (100); play (10); set (*q, "gen_on", 0); s2.on = false; play (900); hang += play (30) > 1e-4f; } q->setPlayHead (nullptr); report (hang == 0, "places changed, emptied, the preset changed while the melody plays: quiet after it stops (%d of 4 keep sounding)", hang);
    { auto x = start (512); auto bytes = [&] (float place) { set (*x, "gen_mem", place); juce::MemoryBlock b; const auto f = x->writeMidiExport(); f.loadFileAsData (b); f.deleteFile(); return b; }; const auto knobs = bytes (0), first1 = bytes (1), empty1 = bytes (3); report (knobs.getSize() > 50 && ! (first1 == knobs) && empty1 == knobs, "the MIDI file holds the melody that plays: that of the place, or of the knobs"); }
    // back into the knobs
    auto r = start (512); set (*r, "gen_mem", 5); r->melodyToKnobs(); const auto g = r->currentGenSettings(); report (g == *r->playState().melodies[4] && plain (*r, "gen_mem") == 0, "\"In die Regler\" brings the melody of the place back into the knobs"); r->diceUndo(); report (plain (*r, "gen_mem") == 5 && r->currentGenSettings().profile == 0, "as one step for undo");
}

// ------------------------------------------------ zones, tuning, scale, voices
static float level (const Settings& s, int note, int vel) { auto p = make (s); const auto o = render (*p, { { 0, note, vel } }, 0.4, 512); double e = 0; for (int i = 9600; i < (int) o.l.size(); ++i) e += (double) o.l[(size_t) i] * o.l[(size_t) i]; return (float) std::sqrt (e / (o.l.size() - 9600)); }
static void zones()
{
    struct Z { const char* what; const char* pre; Settings sounds; }; const Settings none { { "osc1_level", 0 }, { "vel_amp", 0 } }; int bad = 0;
    for (auto& z : { Z { "oscillator 1", "z_o1", { { "osc1_level", 1 } } }, Z { "oscillator 2", "z_o2", { { "osc2_level", 0.6f } } }, Z { "oscillator 3", "z_o3", { { "osc3_level", 0.6f } } }, Z { "sub", "z_sub", { { "sub_level", 0.6f } } } })
    {
        const auto kl = std::string (z.pre) + "_kl", kh = std::string (z.pre) + "_kh", vl = std::string (z.pre) + "_vl", vh = std::string (z.pre) + "_vh"; const auto base = with (with (kSteady, none), z.sounds), cut = with (base, { { kl.c_str(), 48 }, { kh.c_str(), 59 } }), soft = with (base, { { vl.c_str(), 64 } }), hard = with (base, { { vh.c_str(), 63 } });
        const float full = level (base, 50, 100); const bool keys = level (cut, 47, 100) < 1e-5f && std::abs (level (cut, 48, 100) / level (base, 48, 100) - 1) < 1e-3f && std::abs (level (cut, 59, 100) / level (base, 59, 100) - 1) < 1e-3f && level (cut, 60, 100) < 1e-5f; const bool ends = level (soft, 50, 30) < 1e-5f && std::abs (level (soft, 50, 110) / full - 1) < 1e-3f && level (hard, 50, 110) < 1e-5f && std::abs (level (hard, 50, 30) / full - 1) < 1e-3f;
        bool even = true; for (int v = 56; v <= 71; v += 3) { const float a = level (soft, 50, v) / full, c = level (hard, 50, v) / full; even = even && std::abs (a * a + c * c - 1) < 0.02f; } if (! (full > 0.001f && keys && ends && even)) { ++bad; std::printf ("    %s: level %.4f, keys %d, strokes %d, equal power %d\n", z.what, full, keys, ends, even); }
    }
    report (bad == 0, "zones of oscillators and sub: silent beside their keys, untouched inside, strokes cross over with the same power (%d wrong)", bad);
}
static void tunings()
{
    auto hz = [] (const Settings& s, int note, const char* scl = nullptr) { auto p = make (with (kSteady, s)); if (scl != nullptr) { tuning::Scale t; tuning::read (scl, t); p->takeScale (t); settle (*p); } const auto o = render (*p, { { 0, note, 100 } }, 1.2, 512); return hzOf (o.l, 48000, 9600); }; auto ct = [] (double a, double b) { return 1200 * std::log2 (a / b); };
    const double c = hz ({ { "tuning", tnMajor } }, 48), third = ct (hz ({ { "tuning", tnMajor } }, 52), c), fifth = ct (hz ({ { "tuning", tnMajor } }, 55), c), same = ct (c, hz ({}, 48)), mean = ct (hz ({ { "tuning", tnMeantone } }, 52), hz ({ { "tuning", tnMeantone } }, 48)), moved = ct (hz ({ { "tuning", tnMajor }, { "tuning_root", 2 } }, 54), hz ({}, 50));
    report (std::abs (third - 386.314) < 0.3 && std::abs (fifth - 701.955) < 0.3 && std::abs (same) < 0.2 && std::abs (mean - 386.314) < 0.3 && std::abs (moved - 386.314) < 0.3, "just major: third %.1f ct, fifth %.1f ct, the root where it was (%.2f); meantone third %.1f; on the root D the third over D %.1f", third, fifth, same, mean, moved);
    const char* five = "! five.scl\n!\nFive equal\n 5\n!\n 240.0\n 480.\n 720.0 cents\n960.0\n2/1\n"; const double k0 = hz ({}, 60, five), k1 = hz ({}, 61, five), k5 = hz ({}, 65, five), kDown = hz ({}, 59, five); report (std::abs (ct (k0, hz ({}, 60))) < 0.3 && std::abs (ct (k1, k0) - 240) < 0.4 && std::abs (ct (k5, k0) - 1200) < 0.4 && std::abs (ct (kDown, k0) + 240) < 0.4, "five equal tones from a file: next key %.1f ct, five keys %.1f, one key down %.1f", ct (k1, k0), ct (k5, k0), ct (kDown, k0));
    struct T { const char* what; std::string text; bool good; int tones; }; std::string many = "x\n200\n"; for (int k = 0; k < 200; ++k) many += "100.0\n"; const T files[] { { "ratios", "a\r\n3\r\n9/8\r\n3/2 fifth\r\n2/1\r\n", true, 3 }, { "no line end after the last tone", "a\n1\n2/1", true, 1 }, { "a negative tone inside", "a\n2\n-5.0\n1200.0\n", true, 2 }, { "nothing", "", false, 0 }, { "only a name", "abc\n", false, 0 }, { "words for the number", "a\nviele\n", false, 0 }, { "too few tones", "a\n5\n100.0\n200.0\n", false, 0 }, { "a word for a tone", "a\n2\nabc\n2/1\n", false, 0 }, { "divided by zero", "a\n1\n3/0\n", false, 0 }, { "negative ratio", "a\n1\n-3/2\n", false, 0 }, { "far too high", "a\n1\n99999999.0\n", false, 0 }, { "200 tones", many, false, 0 }, { "no period", "a\n2\n100.0\n0.0\n", false, 0 }, { "a song", std::string (3000, '\x01'), false, 0 }, { "a very large file", std::string (100000, '7'), false, 0 } };
    int bad = 0; for (auto& f : files) { tuning::Scale s; s.cents = { 7 }; const auto e = tuning::read (f.text, s); const bool ok = f.good ? e.empty() && (int) s.cents.size() == f.tones : ! e.empty() && s.cents == std::vector<double> { 7 }; if (! ok) { ++bad; std::printf ("    %s: \"%s\", %d tones\n", f.what, e.c_str(), (int) s.cents.size()); } } report (bad == 0, "%d Scala files, good and broken: the good ones are read, the others refused with a reason and change nothing (%d wrong)", (int) std::size (files), bad);
    std::mt19937 rng (8); for (int r = 0; r < 3000; ++r) { std::string t = "x\n3\n"; for (int k = 0; k < (int) (rng() % 60); ++k) t += "0123456789./-\n \r!e"[rng() % 18]; tuning::Scale s; if (tuning::read (t, s).empty()) for (float x : tuning::keys (s, (int) (rng() % 12))) bad += ! std::isfinite (x) || x < -200 || x > 400; } report (bad == 0, "3000 chance files: no key without a pitch");
}
static void inScale()
{
    // C major (bits 0 2 4 5 7 9 11): between two tones downwards
    constexpr unsigned major = 0b101010110101; report (PlayScale::nearest (61, 0, major) == 60 && PlayScale::nearest (66, 0, major) == 65 && PlayScale::nearest (62, 2, major) == 62 && PlayScale::nearest (0, 1, major) >= 0 && PlayScale::nearest (127, 0, 1) <= 127, "nearest tone, downwards when two are equally near");
    std::mt19937 rng (4); int bad = 0; for (int r = 0; r < 300; ++r) { PlayScale s; std::map<int, int> sounding; std::set<int> keys; unsigned scale = major; bool on = true; for (int k = 0; k < 200; ++k) { if (rng() % 10 == 0) scale = 1u | (unsigned) (rng() & 0xFFF); if (rng() % 15 == 0) on = ! on; const int key = 55 + (int) (rng() % 14); const bool down = rng() % 2 == 0; if (down) { const int left = s.leaves (key, on, 0, scale); if (left >= 0) sounding[left] = 0; keys.insert (key); } else keys.erase (key); unsigned char d[3] { (unsigned char) (down ? 0x90 : 0x80), (unsigned char) key, (unsigned char) (down ? 90 : 0) }; if (s.take (d, on, 0, scale)) sounding[d[1]] = down ? 1 : 0; } for (int key : keys) { unsigned char d[3] { 0x80, (unsigned char) key, 0 }; if (s.take (d, on, 0, scale)) sounding[d[1]] = 0; } for (auto& x : sounding) bad += x.second != 0; bad += s.busy(); } report (bad == 0, "300 runs with keys that share tones while scale and switch change: every tone ends with its last key (%d left)", bad);
    auto p = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); const auto o = render (*p, { { 0, 61, 100 } }, 0.6, 512); auto q = make (kSteady); const auto& pat = p->displayPatternRef(); juce::ignoreUnused (pat); const double f = hzOf (o.l, 48000, 9600), semi = 12 * std::log2 (f / hzOf (render (*q, { { 0, 60, 100 } }, 0.6, 512).l, 48000, 9600)); report (std::abs (semi - std::round (semi)) < 0.01 && std::abs (semi) < 2.01, "through the plugin C sharp becomes a tone of the scale (%.2f semitones over C)", semi);
    // two keys on one tone: it stops with the last one
    auto r = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); int a = -1, b = -1; { auto t = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); juce::ignoreUnused (t); } for (int k = 60; k < 72 && a < 0; ++k) { auto t = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); const double x = hzOf (render (*t, { { 0, k, 100 } }, 0.3, 512).l, 48000, 4800); auto u = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); const double y = hzOf (render (*u, { { 0, k + 1, 100 } }, 0.3, 512).l, 48000, 4800); if (std::abs (x / y - 1) < 1e-3) { a = k; b = k + 1; } }
    const auto two = render (*r, { { 0, a, 100 }, { 0.1, b, 100 }, { 0.3, a, 0 }, { 0.6, b, 0 } }, 1.0, 512); auto rms = [&] (double t) { double e = 0; for (int i = (int) (t * 48000); i < (int) ((t + 0.05) * 48000); ++i) e += two.l[(size_t) i] * two.l[(size_t) i]; return std::sqrt (e / 2400); }; report (a > 0 && rms (0.5) > 0.01 && rms (0.9) < 1e-4, "keys %d and %d on the same tone: it goes on with the second one (%.3f) and ends with it (%.5f)", a, b, rms (0.5), rms (0.9));
}
static void voicesAndBend()
{
    auto wheel = [] (float dn, int pos) { auto p = make (with (kSteady, { { "bend_range", 1 }, { "bend_dn", dn } })); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); m.addEvent (juce::MidiMessage::pitchWheel (1, pos), 1); Vec v; for (int k = 0; k < 90; ++k) { p->processBlock (b, m); m.clear(); v.insert (v.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); } return hzOf (v, 48000, 14400); };
    auto semis = [&] (float dn, int pos) { return 12 * std::log2 (wheel (dn, pos) / wheel (dn, 8192)); }; const double up = semis (0, 16383), down = semis (0, 0), far = semis (12, 0), stays = semis (12, 16383); report (std::abs (up + down) < 0.05 && std::abs (far + 12) < 0.05 && std::abs (stays - up) < 0.01, "pitch wheel: %.2f up and %.2f down as before; with 12 downwards %.2f, upwards still %.2f", up, down, far, stays);
    auto count = [] (float most, float steal, std::vector<int> keys) { auto p = make (with (kSteady, { { "poly_max", most }, { "steal", steal }, { "amp_r", 0.02f } })); std::vector<Ev> e; for (size_t k = 0; k < keys.size(); ++k) e.push_back ({ 0.05 * (double) k, keys[k], 100 }); const auto o = render (*p, e, 1.2, 512); const auto m = fxtest::spectrum (o.l, 20000, 32768, true); std::set<int> there; for (int k : keys) { const double f = 440 * std::exp2 ((k - 69) / 12.0) * 32768 / 48000; float x = 0; for (int i = (int) f - 2; i <= (int) f + 3; ++i) x = std::max (x, (float) m[(size_t) i]); float top = 0; for (int i = 20; i < 400; ++i) top = std::max (top, (float) m[(size_t) i]); if (x > 0.05f * top) there.insert (k); } return there; };
    using Keys = std::set<int>; const std::vector<int> keys { 61, 45, 68, 54 }; const auto all = count (16, 0, keys), oldest = count (3, stOldest, keys), lowest = count (3, stLowest, keys), highest = count (3, stHighest, keys), one = count (1, stOldest, keys); report (all == Keys { 45, 54, 61, 68 } && oldest == Keys { 45, 54, 68 } && lowest == Keys { 54, 61, 68 } && highest == Keys { 45, 54, 61 } && one == Keys { 54 }, "four keys on three voices: the oldest, the lowest or the highest makes room; on one voice the last one stays (%d, %d, %d, %d, %d sound)", (int) all.size(), (int) oldest.size(), (int) lowest.size(), (int) highest.size(), (int) one.size());
}
static void ownMix()
{
    // On a way the switch gives a module its own mix, as in the main way: echo at mix 0 is then the untouched sound
    const Settings way = with (kSteady, { { "way_o1", (float) wyModOnly }, { "sa_o1", 1 }, { "way_a", 1 }, { "fx_slot0", fxEcho }, { "fx_way0", 1 }, { "echo_mix", 0 } }); const auto off = level (way, 50, 100), on = level (with (way, { { "fx_thru0", 1 } }), 50, 100), bare = level (with (way, { { "fx_slot0", 0 } }), 50, 100); report (on > 0.5f * bare && std::abs (on / bare - 1) < 0.01f && off < 0.9f * bare, "echo at mix 0 on way A: %.4f with its own mix, %.4f without the module, %.4f as before", on, bare, off);
    const auto main = with (kSteady, { { "fx_slot0", fxEcho }, { "echo_mix", 0.4f }, { "fx_slot1", fxHall }, { "reverb_mix", 0.4f } }); auto a = make (main), b = make (with (main, { { "fx_thru0", 1 }, { "fx_thru1", 1 }, { "fx_thru2", 1 } })); report (render (*a, kSong, 0.45, 512) == render (*b, kSong, 0.45, 512), "in the main way the switch does nothing");
    auto p = make ({ { "fx_slot0", fxEcho }, { "fx_way0", 1 }, { "fx_thru0", 1 }, { "fx_slot1", fxPhaser } }); p->swapEffects (0, 1); report (plain (*p, "fx_thru1") == 1 && plain (*p, "fx_thru0") == 0, "two places changed round: the switch goes with its module"); 
}
// Exported twice is twice the same: the same instance plays the song again from its beginning
static void exportedTwice()
{
    int other = 0; std::string which; for (auto& k : kKinds)
    {
        auto p = make (k.second); auto once = [&] { auto o = renderSong (*p, kNotes, 0.9, 512, {}, {}, 0.0); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; Song s; s.on = false; p->setPlayHead (&s); for (int n = 0; n < 200; ++n) { p->processBlock (b, m); m.clear(); if (n == 0) for (auto& e : kNotes) if (e.vel == 0 || n == 0) m.addEvent (juce::MidiMessage::noteOff (1, e.note), 0); } p->setPlayHead (nullptr); p->reset(); return o; };
        const auto a = once(), b = once(), c = once(); if (! (b == a) || ! (c == a)) { ++other; which += std::string (" ") + k.first + ","; }
    }
    report (other == 0, "%d kinds of movement and playing, the song three times from its beginning: the same bits (%d are not:%s)", (int) std::size (kKinds), other, which.c_str());
}

// ------------------------------------------------ the window: every page with the mouse
struct Window
{
    std::unique_ptr<WTSynthProcessor> p; std::unique_ptr<juce::AudioProcessorEditor> ed; WTSynthEditor* we = nullptr;
    explicit Window (const Settings& s = {}, int page = 0) : p (make (s)) { open (page); }
    void open (int page) { ed.reset(); p->uiPage.store (page); ed.reset (p->createEditor()); we = dynamic_cast<WTSynthEditor*> (ed.get()); we->updateNow(); }
    static juce::Component* find (juce::Component& c, const juce::String& id) { if (! c.isVisible() && c.getParentComponent() != nullptr) return nullptr; if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f; return nullptr; }
    juce::Component& at (const juce::String& id) { auto* c = find (*ed, id); if (c == nullptr) { report (false, "nothing called %s is to be seen", id.toRawUTF8()); static juce::Component none; return none; } return *c; }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> down, bool right, int clicks) { const auto now = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 0, 0, 0, 0, 0, &c, &c, now, down, now, clicks, at != down }; }
    void drag (juce::Component& c, juce::Point<float> a, juce::Point<float> b, bool right = false) { c.mouseDown (mouse (c, a, a, right, 1)); if (a != b) for (int i = 1; i <= 8; ++i) c.mouseDrag (mouse (c, a + (b - a) * (0.125f * (float) i), a, right, 1)); c.mouseUp (mouse (c, b, a, right, 1)); p->commitEdit(); }
    void click (const juce::String& id, juce::Point<float> a = { 6, 6 }, bool right = false) { drag (at (id), a, a, right); }
    void twice (juce::Component& c, juce::Point<float> a) { c.mouseDoubleClick (mouse (c, a, a, false, 2)); p->commitEdit(); }
    void play (int blocks) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 0); for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); } }
    void shot (const char* name) { we->updateNow(); if (const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR")) { ed->setSize (1440, 900); auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); ed->setSize (960, 600); } }
};
static constexpr int kPageMod = 5, kPageArp = 6, kPageCurves = 10, kPageChaos = 18, kPagePath = 19, kPageMacros = 20, kPageZones = 21, kPageTuning = 22, kPageFm = 23;
static void pagesComplete()
{
    Window w (with (kMoving, { WTS_CONNECT (17, srcChaos1X, 7, 0.4f), WTS_CONNECT (18, srcPathX, 2, 0.4f), WTS_CONNECT (19, srcMacro3, 11, 0.4f), WTS_CONNECT (20, srcLfo5, ptCurve1X, 0.4f), { "arp_pat", 1 }, { "arp_on", 1 }, { "z_o2_kl", 60 }, { "z_sub_kh", 59 }, { "z_o3_vl", 90 }, { "tuning", tnMajor } })); w.play (60); std::set<juce::String> shown;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c) { shown.insert (c.getComponentID()); for (auto* k : c.getChildren()) collect (*k); }; collect (*w.ed); for (const char* c : { "path_x", "path_y", "path_b" }) for (int i = 1; i <= kPathPoints; ++i) if (Window::find (*w.ed, "pathPad") != nullptr || shown.count ("pathPad")) shown.insert (c + juce::String (i)); if (shown.count ("zonePad")) for (int k = plZone; k <= plZoneEnd; ++k) shown.insert (kPlParams[k].id); if (shown.count ("melodyPlaces")) shown.insert ("gen_mem"); if (shown.count ("fxThru")) for (int k = 0; k < kFxSlots; ++k) shown.insert (fxDef (thruAt (k)).id);
    int missing = 0; for (auto& d : kPlParams) if (! shown.count (d.id)) { ++missing; std::printf ("    no control for %s\n", d.id); } report (missing == 0, "every new parameter has a place in the window (%d have not)", missing);
    const std::pair<int, const char*> pages[] { { kPageFm, "h5_fm_formen" }, { kPageMod, "h4_verbindungen" }, { kPageArp, "h4_arp" }, { kPageCurves, "h4_kurven" }, { kPageChaos, "h4_chaos" }, { kPagePath, "h4_weg" }, { kPageMacros, "h4_makros" }, { kPageZones, "h4_zonen" }, { kPageTuning, "h4_stimmung" }, { 1, "h4_melodie" } }; for (auto& [n, name] : pages) { w.open (n); if (n == kPageMod) { w.click ("slotPager"); w.click ("slotPager"); } w.shot (name); }
}
static void ownMixShown()
{
    Window w; w.p->setCurrentProgram (312); int page = -1; for (int k = 2; k <= 22 && page < 0; ++k) { w.open (k); if (Window::find (*w.ed, "fxTile1") != nullptr) page = k; } report (page > 0, "the page of the effects (%d)", page); if (page < 0) return;
    auto shown = [&] (int k) { auto* c = Window::find (*w.ed, "fx_thru" + juce::String (k)); return c != nullptr && c->isVisible(); };
    w.click ("fxTile1"); const bool echo = shown (1) && ! shown (0) && ! shown (2); w.shot ("h4_original"); w.click ("fxTile3"); const bool tool = shown (3); set (*w.p, "fx_way1", 0); w.click ("fxTile1"); const bool mainWay = shown (1);
    report (echo && ! tool && ! mainWay, "\"Original mitgeben\" shows for the echo on way A (%d), not for a module without an effect of its own (%d), not in the main way (%d)", echo, tool, mainWay);
}
static void drawingPath()
{
    Window w ({}, kPagePath); auto& pad = w.at ("pathPad"); const float half = 0.5f * (float) pad.getWidth() - 14, mid = 0.5f * (float) pad.getWidth(); auto pos = [&] (float x, float y) { return juce::Point<float> (mid + x * half, mid - y * half); }; const char* const drawn[] { "path_n", "path_closed", "path_form", "path_x1", "path_y1" }; juce::ignoreUnused (drawn);
    w.click ("pathPad", pos (0, 1)); report (plain (*w.p, "path_form") == pfCircle, "a mere click on a form of the house leaves it as it is"); w.drag (pad, pos (0, 1), pos (0.4f, 0.6f)); report (plain (*w.p, "path_form") == pfOwn && plain (*w.p, "path_n") == 8 && std::abs (plain (*w.p, "path_x1") - 0.4f) < 0.02f && std::abs (plain (*w.p, "path_y1") - 0.6f) < 0.02f && std::abs (plain (*w.p, "path_y3")) < 0.01f, "drawing in the circle makes it the own line: eight points, the dragged one at %.2f, %.2f", plain (*w.p, "path_x1"), plain (*w.p, "path_y1"));
    moves::Drawing d; d.n = 8; for (int k = 0; k < 8; ++k) { d.x[k] = plain (*w.p, ("path_x" + std::to_string (k + 1)).c_str()); d.y[k] = plain (*w.p, ("path_y" + std::to_string (k + 1)).c_str()); d.b[k] = plain (*w.p, ("path_b" + std::to_string (k + 1)).c_str()); } d.x[0] = 0; d.y[0] = 1; const auto line = moves::Path::of (pfOwn, d); float off = 0; for (size_t k = 0; k < line.x.size(); ++k) off = std::max (off, std::abs (std::hypot (line.x[k], line.y[k]) - 1)); report (off < 0.02f, "its other points still lie on the circle (%.3f off)", off);
    w.p->undo(); report (plain (*w.p, "path_form") == pfCircle && plain (*w.p, "path_n") == 4, "one step back: the circle again"); w.p->redo(); w.twice (pad, pos (0, -0.55f)); report (plain (*w.p, "path_n") == 9, "a double click sets a point (%g)", plain (*w.p, "path_n")); for (int k = 0; k < 20; ++k) w.twice (pad, pos (plain (*w.p, "path_x1"), plain (*w.p, "path_y1"))); report (plain (*w.p, "path_n") == 2, "and takes one away, down to two (%g)", plain (*w.p, "path_n"));
    set (*w.p, "path_n", 2); for (auto [id, v] : Settings { { "path_x1", -0.8f }, { "path_y1", 0 }, { "path_x2", 0.8f }, { "path_y2", 0 }, { "path_b1", 0 }, { "path_closed", 0 } }) set (*w.p, id, v); w.drag (pad, pos (0, 0), pos (0, 0.4f)); report (std::abs (plain (*w.p, "path_b1") - 0.5f) < 0.03f, "pulling the line bends it: its middle follows the mouse (%.2f)", plain (*w.p, "path_b1"));
}
static void drawingArp()
{
    Window w ({ { "arp_on", 1 }, { "arp_pat", 1 } }, kPageArp); auto& pad = w.at ("arpPad"); const float left = 78, cell = ((float) pad.getWidth() - left - 10) / 14; auto spot = [&] (int step, int tone) { return juce::Point<float> (left + (step + 0.5f) * cell, 6 + (7 - tone + 0.5f) * 16); }; auto step = [&] (int k) { return ArpStep::from (w.p->playState().arp[0].s[(size_t) k]); };
    w.drag (pad, spot (2, 5), spot (2, 5)); report (plain (*w.p, "arp_pat") == kNumArpWorks + 1 && step (2).on && step (2).tone == 5 && step (0).tone == 0 && step (0).vel == 122, "a click into a pattern of the house copies it and sets the note there"); w.p->undo(); report (plain (*w.p, "arp_pat") == 1 && w.p->playState().arp[0] == ArpPattern(), "both are one step for undo"); w.p->redo();
    w.drag (pad, spot (2, 5), spot (2, 5)); report (! step (2).on, "a click on a note takes it away"); w.drag (pad, spot (3, 0), spot (9, 6)); int on = 0; for (int k = 3; k <= 9; ++k) on += step (k).on; report (on == 7 && step (3).tone <= 1 && step (9).tone == 6 && step (6).tone >= 3 && step (6).tone <= 4, "drawing across sets every step on the way");
    auto lane = [&] (int k, int s, float v) { w.click ("arpLane" + juce::String (k)); const float h = (float) pad.getHeight() - 148; w.drag (pad, { left + (s + 0.5f) * cell, 140 + h * (1 - v) }, { left + (s + 0.5f) * cell, 140 + h * (1 - v) }); }; lane (0, 4, 0.5f); lane (1, 4, 1.0f); lane (2, 4, 0.7f); lane (3, 4, 0.5f); lane (4, 4, 0.95f); lane (5, 4, 0.5f); lane (6, 4, 0.5f); const auto s = step (4); report (std::abs (s.vel - 64) < 3 && s.len == ArpStep::kTie && s.roll == 3 && s.prob == 50 && s.oct == 2 && s.chord == 1 && std::abs (s.strum - 30) < 2, "the seven values of a step: %d, %d, %d, %d, %d, %d, %d", s.vel, s.len, s.roll, s.prob, s.oct, s.chord, s.strum);
    w.shot ("h4_arp_eigen"); w.click ("arpSuggest"); report (w.p->playState().arp[0].sounds (14), "\"Vorschlagen\" fills the pattern"); w.click ("arpClear"); report (! w.p->playState().arp[0].sounds (32), "\"Leer\" empties it"); w.p->undo(); report (w.p->playState().arp[0].sounds (14), "and one step back it is there again");
    set (*w.p, "arp_pat", 0); w.open (kPageArp); w.shot ("h4_arp_aus"); for (int k = 1; k < kNumArpOwn; ++k) { set (*w.p, "arp_pat", 0); w.drag (w.at ("arpPad"), { 300, 60 }, { 300, 60 }); } const auto before = w.p->playState(); set (*w.p, "arp_pat", 5); w.drag (w.at ("arpPad"), { 300, 60 }, { 300, 60 }); report (w.p->playState() == before && plain (*w.p, "arp_pat") == 5, "all four own patterns in use: nothing is lost, the window says why"); w.shot ("h4_arp_voll");
}
static void drawingRest()
{
    Window w ({}, kPageZones); auto& pad = w.at ("zonePad"); const float row = ((float) pad.getHeight() - 32) / 6; auto spot = [&] (float key, int k) { return juce::Point<float> (122 + 520 * key / 128, 26 + (k + 0.5f) * row); }; w.drag (pad, spot (2, 1), spot (62, 1)); report (plain (*w.p, "z_o2_kl") == 60 && plain (*w.p, "z_o2_kh") == 127, "the lower end of oscillator 2 pulled up to key %g", plain (*w.p, "z_o2_kl")); w.drag (pad, spot (95, 1), spot (75, 1)); report (plain (*w.p, "z_o2_kl") == 40 && plain (*w.p, "z_o2_kh") == 107, "its middle moves the whole zone (%g to %g)", plain (*w.p, "z_o2_kl"), plain (*w.p, "z_o2_kh"));
    w.p->undo(); report (plain (*w.p, "z_o2_kl") == 60 && plain (*w.p, "z_o2_kh") == 127, "one step back"); w.drag (pad, spot (125, 0), spot (-60, 0)); report (plain (*w.p, "z_o1_kh") == 0, "an end cannot be pulled past the other one"); w.twice (pad, spot (5, 0)); report (plain (*w.p, "z_o1_kh") == 127, "a double click opens the zone again");
    w.open (1); auto& places = w.at ("melodyPlaces"); auto place = [] (int k) { return juce::Point<float> (112 + 40 * (float) k + 18, 16); }; const auto knobs = w.p->currentGenSettings(); w.drag (places, place (2), place (2)); const bool kept = w.p->playState().melodies[2] && *w.p->playState().melodies[2] == knobs && plain (*w.p, "gen_mem") == 0; set (*w.p, "gen_rs", 4711); w.drag (places, place (2), place (2)); report (kept && plain (*w.p, "gen_mem") == 3 && w.p->shownMelody() == knobs, "\"+\" keeps the melody, a click plays it"); w.we->updateNow(); report (w.at ("gen_profile").getAlpha() < 0.6f && w.at ("gen_rs").getAlpha() < 0.6f, "while a place plays the knobs of the melody step back"); w.shot ("h4_melodie_platz"); w.drag (places, { 490, 16 }, { 490, 16 }); report (plain (*w.p, "gen_mem") == 0 && w.p->currentGenSettings() == knobs, "\"In die Regler\" brings it back"); w.drag (places, place (2), place (2), true); report (! w.p->playState().melodies[2], "a right click empties the place");
    w.open (kPageMacros); w.p->changePlay ([] (WTSynthProcessor::Play& a) { a.macroNames[0] = "Glut"; }); w.shot ("h4_makro_name"); w.click ("macroName3"); auto* box = dynamic_cast<juce::TextEditor*> (w.at ("macroName3").getChildComponent (0)); if (box != nullptr) { box->setText ("Nebel  ", false); box->onReturnKey(); } report (box != nullptr && w.p->playState().macroNames[0] == "Nebel", "the name of a macro typed in"); w.p->undo(); report (w.p->playState().macroNames[0] == "Glut", "one step back it is the old one"); { const auto one = w.p->beginEdit(); w.p->setCurrentProgram (150); } report (w.p->playState().macroNames[0].isEmpty(), "another preset: its macros have no names from before"); w.p->undo(); report (w.p->playState().macroNames[0] == "Glut", "and one step back the name returns with the sound");
}
// What the window asks of the thread it runs on while something is drawn. Against the clock: runs alone (judgesTimes)
static void quickPages()
{
    Window w (with (kMoving, { WTS_CONNECT (17, srcPathX, 7, 0.4f) })); auto now = [] { return juce::Time::getMillisecondCounterHiRes(); }; auto middle = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; }; std::vector<double> a, b, c, d, e; w.p->changePlay ([] (WTSynthProcessor::Play& x) { for (int k = 0; k < 8; ++k) { GenSettings g; g.rs = k; g.source = 1; x.melodies[(size_t) k] = g; } });
    for (int k = 0; k < 41; ++k) { double t = now(); w.p->changePlay ([&] (WTSynthProcessor::Play& x) { x.arp[0].s[3] = ArpStep { true, k % 8 }.packed(); }); a.push_back (now() - t); t = now(); set (*w.p, "path_form", pfOwn); set (*w.p, "path_x3", 0.02f * (float) k); ((juce::Timer&) *w.p).timerCallback(); b.push_back (now() - t); t = now(); w.p->changePlay ([&] (WTSynthProcessor::Play& x) { GenSettings g; g.rs = 100 + k; g.source = 1; x.melodies[1] = g; }); c.push_back (now() - t); t = now(); tuning::Scale s; s.cents = { 100.0 + k, 1200.0 }; w.p->takeScale (s); d.push_back (now() - t); }
    std::string slow; for (int page : { kPageMod, kPageArp, kPageChaos, kPagePath, kPageMacros, kPageZones, kPageTuning, kPageFm, 1 }) { w.open (page); w.play (4); std::vector<double> v; for (int k = 0; k < 15; ++k) { const double t = now(); w.we->updateNow(); v.push_back (now() - t); } if (middle (v) > 5) slow += " " + std::to_string (page); e.push_back (middle (v)); }
    report (middle (a) < 5 && middle (b) < 5 && middle (c) < 5 && middle (d) < 5 && slow.empty(), "on the thread of the window, median: a step of a pattern %.2f ms, a point of the path %.2f, a melody kept %.2f, a tuning %.2f, one look at a page at most %.2f (limit 5%s%s)", middle (a), middle (b), middle (c), middle (d), *std::max_element (e.begin(), e.end()), slow.empty() ? "" : ", too slow: page", slow.c_str());
}

// ------------------------------------------------ the 12 presets "Welle 8"
static int wave8() { for (int k = 0; k < kNumFactoryPresets; ++k) if (std::string (kPresetCategories[kFactoryPresets[k].category]) == "Welle 8") return 3 + k; return -1; }
static double dbOf (const Stereo& o, double from, double to) { double e = 1e-15; const size_t a = (size_t) (from * 48000.0), b = std::min (o.l.size(), (size_t) (to * 48000.0)); for (size_t i = a; i < b; ++i) e += (double) o.l[i] * o.l[i] + (double) o.r[i] * o.r[i]; return 10.0 * std::log10 (e / (double) (2 * (b - a))); }
static std::unique_ptr<WTSynthProcessor> preset (int program, const Settings& s) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program); putAll (*p, { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 } }); putAll (*p, s); p->syncWavetable(); settle (*p); return p; }
static void wave8Count()
{
    const int first = wave8(); int count = 0, plainOnes = 0, chaosPads = 0, patterns = 0, zoned = 0, formula = 0, drawn = 0;
    for (int k = first - 3; k >= 0 && k < kNumFactoryPresets; ++k)
    {
        const auto& fp = kFactoryPresets[k]; if (std::string (kPresetCategories[fp.category]) != "Welle 8") continue; ++count; const std::string kind = std::string (fp.name).substr (0, 3); auto has = [&] (const std::string& id) { for (int q = 0; q < fp.count; ++q) if (id == fp.params[q].id) return fp.params[q].v; return 0.0f; };
        bool wheel = false, motion = false, chaos = false, limits = false, full = false; for (int q = 1; q <= kNumModSlots; ++q) { const auto id = "m" + std::to_string (q); const int src = (int) has (id + "_src"); wheel |= src == 8; motion |= src == 10; chaos |= src >= srcChaos1X && src <= srcChaos2Y; full |= src == srcActive && has (id + "_dst") == 18 && has (id + "_amt") < 0; formula += src == srcLfo4 && has (id + "_dst") == 7 && has ("lfo4_shape") == 11; drawn += src == srcPathX && has (id + "_dst") == 2 && has ("path_form") == pfOwn; } for (int q = 0; q < fp.count; ++q) limits |= std::string (fp.params[q].id).rfind ("z_", 0) == 0;
        plainOnes += ! (wheel && motion); chaosPads += kind == "PAD" && chaos && full; patterns += kind == "ARP" && has ("arp_pat") > 0 && has ("arp_on") > 0; zoned += kind == "KEY" && limits;
    }
    report (count == 12 && plainOnes == 0 && chaosPads == 4 && patterns == 4 && zoned == 4 && formula == 1 && drawn == 1, "presets \"Welle 8\": %d, %d without wheel or Motion; pads with chaos that get softer with more keys %d, arps with a pattern %d, layered ones %d, with a formula as movement %d, with a drawn way %d", count, plainOnes, chaosPads, patterns, zoned, formula, drawn);
}
template <int Q> static void wave8Rules()
{
    for (int k = Q; k < 12; k += 4)
    {
        const int program = wave8() + k; const std::string n = kFactoryPresets[program - 3].name; const bool pad = n.substr (0, 3) == "PAD"; auto peakOf = [] (const Stereo& o) { double x = 1e-10; for (size_t i = 0; i < o.l.size(); ++i) x = std::max ({ x, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) }); return 20.0 * std::log10 (x); };
        auto one = preset (program, { { "arp_on", 0 } }); const auto a = render (*one, { { 0.0, 60, 110 }, { 3.0, 60, 0 } }, 4.0, 512); double l = 1e-12, r = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; } const double pk = peakOf (a), lr = std::abs (10.0 * std::log10 (l / r));
        double lev[2][24]; for (int up : { 0, 1 }) { auto p = preset (program, { { "arp_on", 0 } }); juce::AudioBuffer<float> b (2, 512); Vec x; for (int q = 0; q < 200; ++q) { juce::MidiBuffer m; if (q == 0) m.addEvent (juce::MidiMessage::controllerEvent (1, 1, up * 127), 0); if (q == 12) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110), 0); p->processBlock (b, m); if (q >= 12) x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); }
            for (int band = 0; band < 24; ++band) { const double f = 40.0 * std::exp2 (band * 8.0 / 23.0), w = std::tan (fxtest::kPi * f / 48000.0), q = 0.35, g = 1.0 / (1.0 + w * (w + q)); double s1 = 0, s2 = 0, e = 1e-9; for (float v : x) { const double v3 = v - s2, v1 = g * s1 + w * g * v3, v2 = s2 + w * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; e += v1 * v1; } lev[up][band] = 10.0 * std::log10 (e); } }
        double top = -200, moved = 0; for (int b = 0; b < 24; ++b) top = std::max ({ top, lev[0][b], lev[1][b] }); for (int b = 0; b < 24; ++b) if (std::max (lev[0][b], lev[1][b]) > top - 30.0) moved = std::max (moved, std::abs (lev[1][b] - lev[0][b]));
        auto four = preset (program, {}); const double cp = peakOf (render (*four, { { 0.0, 48, 110 }, { 0.0, 55, 110 }, { 0.0, 60, 110 }, { 0.0, 64, 110 } }, 3.0, 512));
        // a dense chord of the pads: how much louder seven keys are than three. Without the connection they would be 10 log (7/3) = 3.7 dB louder
        const auto& fp = kFactoryPresets[program - 3]; const char* full = "m24_amt"; for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id).size() == 7 && std::string (fp.params[q].id).substr (3) == "_dst" && fp.params[q].v == 18) for (int w = 0; w < fp.count; ++w) if (std::string (fp.params[w].id) == std::string (fp.params[q].id).substr (0, 3) + "_amt") full = fp.params[w].id;
        double more = 0, plainMore = 0; if (pad) for (int with1 : { 1, 0 }) { double v[2]; for (int dense : { 0, 1 }) { std::vector<Ev> e; for (int key : dense ? std::vector<int> { 48, 52, 55, 59, 62, 64, 67 } : std::vector<int> { 48, 55, 64 }) e.push_back ({ 0, key, 100 }); auto p = preset (program, with1 ? Settings {} : Settings { { full, 0 } }); v[dense] = dbOf (render (*p, e, 4.0, 512), 1.0, 4.0); } (with1 ? more : plainMore) = v[1] - v[0]; }
        report (pk <= -5.0 && pk > -40.0 && lr <= 1.5 && cp <= 0.0 && moved >= 3.3 && more <= 2.0, "%s: peak %.1f dBFS (goal -5), left/right %.2f dB (1.5), the wheel moves a band by %.1f dB (3.3), four keys or arp %.1f dBFS (0)%s%s", n.c_str(), pk, lr, moved, cp, pad ? ", seven keys against three " : "", pad ? (juce::String (more, 1) + " dB (goal 2, without \"Aktive Stimmen\" " + juce::String (plainMore, 1) + ")").toRawUTF8() : "");
    }
}
template <int Q> static void wave8Play()
{
    const int first = wave8(); float most = 0; int hang = 0, mute = 0; std::string at;
    for (int k = Q; k < 12; k += 4)
    {
        const int program = first + k; const std::vector<Ev> song { { 0.0, 48, 100 }, { 0.021, 55, 90 }, { 0.053, 60, 110 }, { 0.31, 48, 0 }, { 0.35, 41, 100 } }; const float d = blockMatters ({}, {}, song, { { 0.1503, { { "macro_motion", 0.8f }, { "karten", 0.3f } } }, { 0.2507, { { "z_o1_kh", 50 }, { "cha1_type", 1 } } } }, 0.45, program); if (d > most) { most = d; at = kFactoryPresets[program - 3].name; }
        for (int to : { 48, 283, first + (k + 5) % 12 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setCurrentProgram (program); p->syncWavetable(); juce::AudioBuffer<float> b (2, 256); auto play = [&] (juce::MidiBuffer m, int blocks) { float x = 0; for (int q = 0; q < blocks; ++q) { p->processBlock (b, m); m.clear(); x = std::max (x, b.getMagnitude (0, 256)); } return x; };
            auto keys = [] (bool down) { juce::MidiBuffer m; for (int q : { 48, 55, 60 }) m.addEvent (down ? juce::MidiMessage::noteOn (1, q, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, q), 0); return m; }; mute += play (keys (true), 60) < 0.002f; p->setCurrentProgram (to); p->syncWavetable(); play ({}, 40); play (keys (false), 1); play ({}, 4200); hang += play ({}, 20) > 1.0e-4f;
        }
    }
    report (most == 0.0f, "three presets with moving controls: largest difference between block sizes %.2g (%s)", most, at.c_str()); report (hang == 0 && mute == 0, "keys held over a change of preset, then let go: %d of 9 go on sounding, %d silent from the start", hang, mute);
}

// What follows from the connections alone is kept from tick to tick: against an engine that works it out anew in every block, while connections begin, end, fade, move and go to nothing
static void wiringKept()
{
    auto run = [] (int block, bool anew)
    {
        auto eng = std::make_unique<SynthEngine>(); Params p; p.unison = 3; p.detuneCents = 9.0f; p.stereoSpread = 0.5f; p.cutoffHz = 900.0f; p.osc2Level = 0.4f; eng->setParams (p); eng->prepare (48000.0);
        std::vector<float> tab (2048 * 4); for (int f = 0; f < 4; ++f) for (int i = 0; i < 2048; ++i) { const double w = 2.0 * fxtest::kPi * i / 2048.0; tab[(size_t) (f * 2048 + i)] = (float) (std::sin (w) + 0.3 * f * std::sin ((2.0 + f) * w)); } eng->spareWavetables().buildFromFrames (tab.data(), 4);
        std::mt19937 g (11), cut (5); constexpr int total = 48000; Vec out; juce::AudioBuffer<float> buf (2, 1024); juce::MidiBuffer midi; int next = 700;
        const int src[] { 0, 1, 3, 8, 12, 13, 14, 16, srcChaos1X, srcChaos2Y, srcLfo4, srcMacro3, srcActive, srcPathX }, dst[] { 0, 1, 2, 7, 14, 18, 19, 26, 42, 70, ptFltDecay, ptCurve1X };
        for (int done = 0; done < total;)
        {
            const int n = std::min ({ block > 0 ? block : 1 + (int) (cut() % 90), total - done, next - done }); buf.clear(); midi.clear();
            if (done == 0) for (int k : { 43, 55, 62 }) midi.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 100), 0); if (done <= 30011 && done + n > 30011) midi.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 80), 30011 - done);
            eng->setParams (p); if (anew) eng->forgetAll(); eng->render (buf, midi, 0, n); out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + n); done += n;
            if (done == next) { auto& sl = p.slots[g() % (unsigned) kNumModSlots]; switch (g() % 4) { case 0: sl.depth = 0.0f; break; case 1: sl.src = 0; sl.dst = 0; break; default: sl.src = src[g() % std::size (src)]; sl.dst = dst[g() % std::size (dst)]; sl.via = g() % 3 == 0 ? src[g() % std::size (src)] : 0; sl.depth = 0.5f * ((float) (g() % 201) / 100.0f - 1.0f); } next = done + 40 + (int) (g() % 900); }
        }
        return out;
    };
    const Vec want = run (512, true); double e = 0; for (float x : want) e += (double) x * x; bool same = true; for (int b : { 512, 64, 17, 1, 0 }) same = same && run (b, false) == want;
    report (same && e > 1.0, "connections moved some 100 times while three notes sound: an engine that remembers them equals one that does not (blocks of 512, 64, 17, 1 and mixed)");
}

// ------------------------------------------------ found by the independent review of "Hybrid 4"
static void resetForgetsKeys()
{
    auto p = make (with (kSteady, { { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 2 } })); juce::AudioBuffer<float> b (2, 512); float last = 0;
    auto block = [&] (int status, int note) { juce::MidiBuffer m; if (status != 0) m.addEvent (status == 1 ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, note), 0); b.clear(); p->processBlock (b, m); last = b.getMagnitude (0, 0, 512); };
    block (1, 61); for (int k = 0; k < 20; ++k) block (0, 0); p->reset(); block (1, 60); for (int k = 0; k < 20; ++k) block (0, 0); block (2, 60); for (int k = 0; k < 500; ++k) block (0, 0);
    report (last < 1.0e-5f, "playing in the scale, reset() with a key held: the next release ends its note (what is left %.4f)", last);
}
// Three settings together let two waiting notes start inside one stretch; which voice was older then hung on the block size, and with it the next theft.
static void waitingNotesInOrder()
{
    struct Msg { int at; unsigned char d[3]; };
    const std::vector<Msg> ev { { 842, { 0x90, 72, 88 } }, { 1731, { 0x80, 72, 0 } }, { 2265, { 0x90, 68, 113 } }, { 3903, { 0x80, 68, 0 } }, { 6647, { 0x90, 48, 37 } }, { 7420, { 0x90, 36, 122 } }, { 8026, { 0x90, 40, 62 } }, { 8640, { 0x90, 61, 42 } }, { 10553, { 0x80, 36, 0 } }, { 10588, { 0x80, 40, 0 } },
                                { 11040, { 0x90, 83, 124 } }, { 11050, { 0x90, 65, 36 } }, { 13118, { 0xB0, 64, 127 } }, { 15116, { 0x90, 48, 91 } }, { 17141, { 0x90, 33, 34 } }, { 17193, { 0x90, 59, 58 } } };
    auto run = [&] (int block)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, block); p->prepareToPlay (48000.0, block); p->setCurrentProgram (87); putAll (*p, { { "karten", 0.720863f }, { "amp_rel_crv", -0.808531f }, { "poly_max", 4 } }); p->syncWavetable(); p->prepareToPlay (48000.0, block); settle (*p);
        Vec out; juce::AudioBuffer<float> b (2, block); for (int done = 0; done < 24000; done += block) { juce::MidiBuffer m; for (const auto& e : ev) if (e.at >= done && e.at < done + block) m.addEvent (e.d, 3, e.at - done); b.clear(); p->processBlock (b, m); out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + block); }
        out.resize (24000); return out;
    };
    const auto a = run (512); float most = 0; for (int block : { 1, 17, 64 }) { const auto o = run (block); for (size_t i = 0; i < a.size(); ++i) most = std::max (most, std::abs (o[i] - a[i])); }
    report (most == 0.0f, "stolen voices with sound cards, a bent release and four voices: the same in all blocks (largest difference %.2g)", most);
}
static void duckOfStolenVoices()
{
    // sixteen notes die away, the echo is loud again; the seventeenth takes the voice of one of them over, and only when that one is silent does a key count as held
    std::vector<Ev> ev; for (int k = 0; k < 16; ++k) { ev.push_back ({ 0.002 * k, 40 + k, 100 }); ev.push_back ({ 0.15 + 0.002 * k, 40 + k, 0 }); } ev.push_back ({ 0.6, 72, 100 }); ev.push_back ({ 0.75, 72, 0 });
    const float most = blockMatters (with (kSteady, { { "fx_slot0", fxEcho }, { "echo_mix", 0.5f }, { "echo_fb", 0.6f }, { "echo_duck", 12 }, { "amp_r", 4 } }), kPlain, ev, {}, 0.9);
    report (most == 0.0f, "a stolen voice and the ducking of the echo: the same in all blocks (largest difference %.2g)", most);
}
// How far a sound swings within 2 ms: the DC blocker lets the end of any note ring out as a smooth slope for some 30 ms, and that is no tone
static float swing (const Vec& x, size_t from, size_t to) { float most = 0; for (size_t i = from; i + 96 <= to; i += 48) { const auto [lo, hi] = std::minmax_element (x.begin() + (long) i, x.begin() + (long) i + 96); most = std::max (most, *hi - *lo); } return most; }
static void zonesOfStolenVoices()
{
    auto p = make (with (kSteady, { { "z_o1_kh", 59 }, { "poly_max", 1 } })); const auto o = render (*p, { { 0.0, 48, 100 }, { 0.3, 72, 100 } }, 0.5, 512); float held = 0;
    for (size_t i = 4800; i < 14400; ++i) held = std::max (held, std::abs (o.l[i])); const float after = swing (o.l, (size_t) (0.306 * 48000), (size_t) (0.34 * 48000));
    report (held > 0.01f && after < 0.02f * held, "a key outside a zone takes the only voice over: it is silent at once (%.4f, held key %.4f)", after, held);
}
static void sourceAndMapTogether()
{
    const Settings soft = with (kSteady, { { "wt_pos", 0 }, { "cutoff", 400 }, { "macro3", 0.8f }, { "macro4", 0.8f } });
    const Settings from = with (soft, { WTS_CONNECT (17, srcMacro3, 18, -0.9f), { "m17_map", 7 } }), to = with (soft, { WTS_CONNECT (17, srcMacro3 + 1, 18, -0.9f), { "m17_map", smGate } });
    const std::vector<Ev> ev { { 0, 45, 100 } }; float calm = 1.0e-4f, worst = 0;
    for (const auto* s : { &from, &to }) { auto p = make (*s); calm = std::max (calm, bend (render (*p, ev, 0.8, 512).l, 9600, 38400)); }
    for (int k = 0; k < 12; ++k) { auto p = make (from); worst = std::max (worst, bend (render (*p, ev, 0.8, 512, { { 0.3 + 0.013 * k, to } }).l, 9600, 38400)); }
    report (db (worst / calm) < 3.0, "source and map of a connection change in the same moment: no click (%+.1f dB against the steady sound)", db (worst / calm));
}
static void autoScaleOfPlace()
{
    auto run = [] (const Settings& s, bool place) { auto p = make (with (kSteady, s)); if (place) p->changePlay ([] (WTSynthProcessor::Play& a) { GenSettings g; g.profile = 1; g.rs = 11; g.ts = 12; g.root = 0; g.scale = 0; a.melodies[0] = g; });
        std::vector<Ev> ev; for (int k = 0; k < 7; ++k) { ev.push_back ({ 0.1 * k, 60 + k, 100 }); ev.push_back ({ 0.1 * k + 0.08, 60 + k, 0 }); } return render (*p, ev, 0.75, 512); };
    const auto heard = run ({ { "play_scale", 1 }, { "gen_mem", 1 } }, true), meant = run ({ { "play_scale", 1 }, { "gen_root", 1 }, { "gen_scale", 1 } }, false);
    report (heard == meant, "key and scale on Auto follow the chosen place for melodies, also while no melody runs");
}
// What a voice or an instance may not keep: any setting of the new parameters, two songs that differ only in what was played before
static Settings anyPlay (std::mt19937& rng, bool withArp)
{
    Settings s = kSteady; for (int k = 0; k < kNumPlParams; ++k) { const std::string id = kPlParams[k].id; if (id == "poly_max" || (! withArp && id.rfind ("arp_", 0) == 0) || rng() % 3 == 0) continue; s.push_back ({ kPlParams[k].id, chance (rng, k) }); }
    const int from[] { srcChaos1X, srcChaos2Y, srcLfo4, srcLfo5, srcLfo6, srcPathX, srcPathY, srcAlternate, srcDice, srcVoice, 5, 6, 7, 13 }, to[] { 7, 18, 1, 3, 30, 27, 5, 19 };      // the connections go to places that are heard
    for (int m = 17; m <= 24; ++m) { static std::set<std::string> kept; auto id = [&] (const char* tail) { return kept.insert ("m" + std::to_string (m) + tail).first->c_str(); }; s.push_back ({ id ("_src"), (float) from[rng() % std::size (from)] }); s.push_back ({ id ("_dst"), (float) to[rng() % std::size (to)] }); s.push_back ({ id ("_amt"), 0.4f }); }
    return s;
}
static void stolenVoiceForgets()
{
    std::mt19937 rng (41); int differ = 0, heard = 0, at = -1; float most = 0;
    for (int k = 0; k < 40; ++k)
    {
        Settings s = with (anyPlay (rng, false), { { "poly_max", 1 }, { "play_scale", 0 } }); if (k % 4 != 0) for (const char* id : { "z_o1_kl", "z_o1_vl" }) s.push_back ({ id, 0 }); if (k % 4 != 0) for (const char* id : { "z_o1_kh", "z_o1_vh" }) s.push_back ({ id, 127 });      // else most draws are silent
        auto run = [&] (int note, int vel) { auto p = make (s); return render (*p, { { 0, note, vel }, { 0.1, 60, 90 } }, 0.3, 512); }; const auto a = run (43, 120), b = run (74, 30); auto d = a; for (size_t i = 0; i < a.l.size(); ++i) { d.l[i] -= b.l[i]; d.r[i] -= b.r[i]; }
        // compared is the bend of the wave: what the DC blocker lets ring out has none
        const size_t from = 5088, to = a.l.size(); const float top = std::max (bend (a.l, from, to), bend (a.r, from, to)), rel = std::max (bend (d.l, from, to), bend (d.r, from, to)) / std::max (1.0e-5f, top); heard += swing (a.l, from, to) > 0.01f; differ += rel > 0.01f; if (rel > most) { most = rel; at = k; }
    }
    report (differ == 0 && heard > 20, "a voice that was taken over keeps nothing of the note before: %d of 40 draws differ, %d are heard (largest share %.4f, draw %d)", differ, heard, most, at);
}
static void resetForgetsPlay()
{
    std::mt19937 rng (43); int other = 0; double e = 0;
    for (int k = 0; k < 24; ++k)
    {
        const Settings s = with (anyPlay (rng, true), { { "arp_on", (float) (k % 2) }, { "arp_latch", (float) (k / 2 % 2) }, { "gen_on", (float) (k / 4 % 2) }, { "gen_mem", (float) (k % 3) }, { "poly_max", (float) (k % 5) } });
        auto fresh = [&] { auto p = make (s); p->changePlay ([] (WTSynthProcessor::Play& a) { GenSettings g; g.profile = 1; g.rs = 11; g.ts = 12; g.root = 0; g.scale = 0; a.melodies[0] = g; a.arp[0] = suggestArp (0, 3, 13); }); settle (*p); return p; };
        const std::vector<Ev> song { { 0.01, 48, 100 }, { 0.05, 61, 80 }, { 0.12, 66, 110 }, { 0.2, 48, 0 }, { 0.3, 61, 0 }, { 0.33, 66, 0 } };
        auto p = fresh(), q = fresh(); renderSong (*p, { { 0, 49, 100 }, { 0.03, 54, 60 }, { 0.07, 63, 127 }, { 0.1, 63, 0 }, { 0.15, 70, 90 } }, 0.21, 512, {}, {}, 5.3); p->reset(); const auto a = renderSong (*p, song, 0.4, 512, {}, {}), b = renderSong (*q, song, 0.4, 512, {}, {});
        if (! (a == b)) { ++other; float d = 0; size_t first = 0; for (size_t i = 0; i < a.l.size(); ++i) { const float x = std::abs (a.l[i] - b.l[i]); if (x > 0 && first == 0) first = i; d = std::max (d, x); } std::printf ("    draw %d: from sample %d, %.4f\n", k, (int) first, d); } for (float x : a.l) e += (double) x * x;
    }
    report (other == 0 && e > 1.0, "reset() in the middle of the playing, whatever is set: %d of 24 draws differ from a fresh instance", other);
}
// The answers of the melody echo have voices of their own, and they are taken over like the others: where the waiting answer begins must not depend on the block
template <int K> static void answersInOrder()
{
    static constexpr const char* names[] { "Sequenzkanon", "Akkordf\xc3\xa4" "cher", "Skalenkanon" }; int at = -1; for (int k = 0; k < kNumFxTemplates; ++k) if (std::string (kFxTemplates[k].name) == names[K]) at = k; report (at >= 0, "template %s is there", names[K]); if (at < 0) return;
    const std::vector<Ev> notes { { 0, 48, 100 }, { 0.25, 55, 127 }, { 0.6, 48, 0 }, { 0.7, 60, 60 }, { 1.0, 55, 0 }, { 1.1, 60, 0 }, { 1.2, 36, 120 }, { 1.2, 48, 110 }, { 1.3, 52, 110 }, { 1.3, 59, 110 }, { 1.8, 36, 0 }, { 1.8, 48, 0 }, { 1.8, 52, 0 }, { 1.8, 59, 0 } };      // chords: several answers wait at once
    Stereo first; float most = 0; double from = -1, e = 0;
    for (int blk : { 512, 1, 17, 64 })
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setNonRealtime (true); p->setCurrentProgram (40); p->loadEffects (fxSetOf (kFxTemplates[at])); p->syncWavetable(); p->prepareToPlay (48000.0, blk); settle (*p);
        const auto o = render (*p, notes, 2.5, blk); if (blk == 512) { first = o; for (float x : o.l) e += (double) x * x; continue; }
        for (size_t i = 0; i < o.l.size(); ++i) { const float d = std::max (std::abs (o.l[i] - first.l[i]), std::abs (o.r[i] - first.r[i])); if (d > 0 && from < 0) from = (double) i / 48000.0; most = std::max (most, d); }
    }
    report (most == 0.0f && e > 1.0, "%s: many answers one after the other, bit-identical in blocks of 1, 17, 64 and 512 (largest difference %.5f, from %.3f s)", names[K], most, from);
}
struct Part { void (*run)(); };
static const Part parts[] = { { table }, { carried }, { narrow }, { soundEverywhere<0> }, { soundEverywhere<1> }, { soundEverywhere<2> }, { soundEverywhere<3> }, { soundEverywhere<4> }, { soundEverywhere<5> },
                              { eachBlocks<0> }, { eachBlocks<1> }, { eachBlocks<2> }, { eachBlocks<3> }, { eachBlocks<4> }, { eachBlocks<5> }, { eachBlocks<6> }, { eachBlocks<7> }, { mixedBlocks<0> }, { mixedBlocks<1> }, { mixedBlocks<2> }, { mixedBlocks<3> },
                              { heldKeys }, { heldPattern }, { clicksMoves }, { clicksPlaying }, { chaosTurns }, { pathEven }, { pointsAndMaps }, { envelopes }, { arpHeard }, { arpSong }, { arpDrawn }, { melodies }, { zones }, { tunings }, { inScale }, { voicesAndBend }, { ownMix }, { exportedTwice }, { pagesComplete }, { drawingPath }, { drawingArp }, { drawingRest }, { quickPages },
                              { wave8Count }, { wave8Rules<0> }, { wave8Rules<1> }, { wave8Rules<2> }, { wave8Rules<3> }, { wave8Play<0> }, { wave8Play<1> }, { wave8Play<2> }, { wave8Play<3> }, { wiringKept }, { ownMixShown }, { resetForgetsKeys }, { waitingNotesInOrder }, { duckOfStolenVoices }, { zonesOfStolenVoices }, { sourceAndMapTogether }, { autoScaleOfPlace }, { stolenVoiceForgets }, { resetForgetsPlay },
                              { answersInOrder<0> }, { answersInOrder<1> }, { answersInOrder<2> } };
bool judgesTimes (int part) { return parts[part].run == quickPages; }
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
