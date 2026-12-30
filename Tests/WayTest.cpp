// Tests of the order "Hybrid 3: Wege und Effekte" (docs/Hybrid-Plan.md, section 6): the appended parameters, filter FM, drive "Oktave", detune by pitch, the two ways beside the main one,
// what a place works on, the new modules, the mono switch. Linked into WTSynthHostTests: every part is one more block at the end ("WTSynthHostTests way <n>" runs one of them).
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FxTemplates.h"
#include "WayTest.h"

namespace waytest
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using fxtest::kPi; using fxtest::Rig;
using namespace synthrig;

static float plain (WTSynthProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static bool atDefault (WTSynthProcessor& p, int k) { const auto& d = kWaParams[k]; return std::abs (plain (p, d.id) - d.def) <= 1.0e-3f * std::max (1.0f, std::abs (d.def)); }
static void allElsewhere (WTSynthProcessor& p) { for (const auto& d : kWaParams) { auto* q = p.apvts.getParameter (d.id); q->setValueNotifyingHost (d.kind == FxKind::choice ? q->convertTo0to1 (1.0f) : q->getDefaultValue() > 0.5f ? 0.0f : 1.0f); } }

// ------------------------------------------------ step 1: parameters, targets, ten places
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumWaParams - kNumPlParams - kNumC5Params - kNumC6Params - kNumPzParams; int bad = 0, names = 0;
    static const char* const ids[] = { "fx_slot6", "fx_slot7", "fx_slot8", "fx_slot9", "fx_on6", "fx_on7", "fx_on8", "fx_on9", "fx_way0", "fx_way1", "fx_way2", "fx_way3", "fx_way4", "fx_way5", "fx_way6", "fx_way7", "fx_way8", "fx_way9",
        "fx_band0", "fx_band1", "fx_band2", "fx_band3", "fx_band4", "fx_band5", "fx_band6", "fx_band7", "fx_band8", "fx_band9", "fx_split", "way_a", "way_b", "way_a_hp", "way_b_hp",
        "sa_o1", "sa_o2", "sa_o3", "sa_spc", "sa_korn", "sa_noise", "sa_sum", "sb_o1", "sb_o2", "sb_o3", "sb_spc", "sb_korn", "sb_noise", "sb_sum",
        "ffx_kind", "ffx_hz", "ffx_res", "ffx_var", "ffx_drv", "ffx_mix", "util_hp", "util_lp", "util_mono", "util_width", "util_pan", "util_flipl", "util_flipr", "util_gain",
        "zr2_type", "zr2_amt", "zr2_bias", "zr2_mix", "zr2_hp", "zr2_gain", "eqb_on", "eqb_b1_hz", "eqb_b1_db", "eqb_b2_hz", "eqb_b2_db", "eqb_b2_q", "eqb_b3_hz", "eqb_b3_db", "eqb_b3_q", "eqb_b4_hz", "eqb_b4_db",
        "f1_fm", "f1_fm_src", "f1_fm_ratio", "uni_low" }; static_assert (std::size (ids) == kNumWaParams);
    std::map<std::string, int> length { { "ffx_kind", 32 }, { "zr2_type", 16 }, { "f1_fm_src", 8 } }; for (int k = 0; k < kFxSlots; ++k) { const auto n = std::to_string (k); if (k >= kFxOldSlots) length["fx_slot" + n] = 32; length["fx_way" + n] = 8; length["fx_band" + n] = 8; }
    for (int k = 0; k < kNumWaParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kWaParams[k]; if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; }
        const auto l = length.find (ids[k]); const int want = l == length.end() ? 0 : l->second;
        bad += (d.kind == FxKind::choice) != (want > 0) || (want > 0 && q->getNumSteps() != want) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def));
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); names += (int) s.size() != c->choices.size(); }
    }
    report (bad == 0 && names == 0, "%d parameters in front of those of \"Hybrid 4\", in the order of the plan, lists 8, 16 and 32 long (%d wrong, %d with a name twice)", kNumWaParams, bad, names);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); int named = 0; for (int t = kFirstNewGlobal; t <= kLastNewGlobal; ++t) named += dst->choices[t] == juce::String::fromUTF8 (kFxModNames[kNumOldFxMod + t - kFirstNewGlobal]) && kFxModTarget[kNumOldFxMod + t - kFirstNewGlobal] == t;
    report (dst->choices.size() == 128 && named == 6 && dst->choices[kFmDepthTarget] == kFmDepthName && kNumModTargets == 88, "targets 79 to 84 and 87 have their names (%d of 6), the list stays 128 long", named);
    auto* r = p->apvts.getParameter ("f1_fm_ratio"); int snapped = 0; for (int k = 0; k <= 2000; ++k) { const float x = r->convertFrom0to1 ((float) k / 2000.0f), n = std::round (x); snapped += n >= 1.0f && x != n && std::abs (x - n) < 0.0299f * n; }
    float way = 0; for (float x : { 0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 7.0f, 8.0f }) way = std::max (way, std::abs (r->convertFrom0to1 (r->convertTo0to1 (x)) - x)); report (snapped == 0 && way < 1.0e-4f, "the ratio of the filter FM snaps to whole numbers (%d beside one), typed values come back (within %.2g)", snapped, way);
}
static void routing()
{
    auto from = [] (std::initializer_list<int> w, std::initializer_list<int> ways, int src = 0, int entry = 0) { int s[kFxSlots] {}, a[kFxSlots] {}; std::copy (w.begin(), w.end(), s); std::copy (ways.begin(), ways.end(), a); return FxRouting::from (s, src, entry, a); };
    const auto a = from ({ fxEcho, fxOff, fxOff, fxDrive, fxOff, fxOff, fxHall, fxEcho, fxMelody, fxEq }, { 1, 2, 7, 0, 0, 0, 2, 2, 1, 5 });
    report (a.slot[0] == fxEcho && a.slot[7] == fxOff && a.slot[9] == fxEq && a.placeOf (fxHall) == 6 && a.uses (fxEq), "ten places: the first of two equal ones counts, also across the old and the new places");
    report (a.way[0] == wayA && a.way[1] == wayMain && a.way[2] == wayMain && a.way[6] == wayB && a.way[7] == wayMain && a.way[9] == wayMain && a.wayOf (fxHall) == wayB && a.wayOf (fxPhaser) == wayMain, "ways: a spare entry and an empty place stand in the main way");
    report (a.way[8] == wayMain && a.slot[8] == fxMelody, "the melody echo stays in the main way");
    const auto b = from ({ fxOff, fxOff, fxOff, fxOff, fxOff, fxOff, fxOff, fxHall }, { 0, 0, 0, 0, 0, 0, 0, 1 }, 1, 1); report (b.send == fxHall && b.slot[7] == fxOff && b.way[7] == wayMain, "a module in the send way is silent on the new places too");
    report (from ({ fxEcho }, { 1 }) != from ({ fxEcho }, { 2 }) && from ({ fxEcho }, { 1 }) == from ({ fxEcho }, { 1 }), "another way is another routing");
}
// Presets, templates, undo and swapping know the new places
static void carried()
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
    auto off = [&] { int n = 0; for (int k = 0; k < kNumWaParams; ++k) n += ! atDefault (*p, k); return n; };
    int left[4] {}, moved = 0; int at = 0; for (int prog : { 0, 2, 3, 200 }) { allElsewhere (*p); moved = std::max (moved, kNumWaParams - off()); p->setCurrentProgram (prog); left[at++] = off(); }
    report (moved == 0 && left[0] + left[1] + left[2] + left[3] == 0, "every new parameter off its default (%d were not), then programs 0, 2, 3 and 200: %d, %d, %d and %d stay where they were", moved, left[0], left[1], left[2], left[3]);
    // a template of our own and one of the user from an older version leave the new places empty and the voice alone
    allElsewhere (*p); p->loadEffects (fxSetOf (kFxTemplates[1])); int bad = 0; for (int k = 0; k < kNumWaParams; ++k) bad += atDefault (*p, k) != (k + kNumFxParams < kFirstVoiceWa); report (bad == 0, "an effect template sets everything back but the four parameters of the voice (%d wrong)", bad);
    p->setCurrentProgram (0); set (*p, "fx_slot8", (float) fxPhaser); set (*p, "fx_way8", wayB); set (*p, "fx_band8", bandSide); set (*p, "sa_o1", 0.7f); set (*p, "f1_fm", 0.4f); const auto kept = p->currentEffects(); p->setCurrentProgram (1); p->loadEffects (kept);
    report (plain (*p, "fx_slot8") == (float) fxPhaser && plain (*p, "fx_way8") == (float) wayB && plain (*p, "fx_band8") == (float) bandSide && std::abs (plain (*p, "sa_o1") - 0.7f) < 1.0e-4f && plain (*p, "f1_fm") == 0.0f, "a stored template brings back place, way, band and feed, not the filter FM");
    p->swapEffects (8, 0); const int first = (int) plain (*p, "fx_slot0"); report (first == fxPhaser && plain (*p, "fx_way0") == (float) wayB && plain (*p, "fx_band0") == (float) bandSide && plain (*p, "fx_way8") == 0.0f, "a module that is moved takes its way and its band along");
    p->diceUndo(); report ((int) plain (*p, "fx_slot8") == fxPhaser && plain (*p, "fx_way8") == (float) wayB && plain (*p, "fx_way0") == 0.0f, "one step back: it stands where it stood");
    p->plugEffect (9, fxPhaser); report ((int) plain (*p, "fx_slot9") == fxPhaser && (int) plain (*p, "fx_slot8") == fxOff, "choosing a module that stands elsewhere moves it, new places included");
    juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setStateInformation (state.getData(), (int) state.getSize()); int other = 0; for (const auto& d : kWaParams) other += std::abs (plain (*p, d.id) - plain (*q, d.id)) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); report (other == 0, "saved and loaded: %d of the new parameters differ", other);
    juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); allElsewhere (*q); q->setStateInformation (old.getData(), (int) old.getSize()); int wrong = 0; for (int k = 0; k < kNumWaParams; ++k) wrong += ! atDefault (*q, k); report (wrong == 0, "a project from before: all new parameters on their defaults (%d are not)", wrong);
}
// What belongs to a function that is off may stand anywhere
static void silentWhileOff()
{
    Settings wild { { "fx_split", 900 }, { "way_a", 0.3f }, { "way_b", 0 }, { "way_a_hp", 700 }, { "way_b_hp", 20 }, { "ffx_kind", 5 }, { "ffx_hz", 300 }, { "ffx_mix", 1 }, { "util_width", 0 }, { "util_gain", 12 }, { "util_flipl", 1 }, { "zr2_type", 3 }, { "zr2_amt", 1 }, { "eqb_on", 1 }, { "eqb_b2_db", 12 }, { "f1_fm_src", 2 }, { "f1_fm_ratio", 3 },
                    { "fx_way6", 1 }, { "fx_way7", 2 }, { "fx_band8", 1 }, { "fx_band9", 4 }, { "fx_on9", 0 } }, routed;
    static const char* const slots[][3] = { { "m10_src", "m10_dst", "m10_amt" }, { "m11_src", "m11_dst", "m11_amt" }, { "m12_src", "m12_dst", "m12_amt" }, { "m13_src", "m13_dst", "m13_amt" }, { "m14_src", "m14_dst", "m14_amt" }, { "m15_src", "m15_dst", "m15_amt" }, { "m16_src", "m16_dst", "m16_amt" } };
    for (int k = 0; k < 7; ++k) { routed.push_back ({ slots[k][0], 3.0f }); routed.push_back ({ slots[k][1], k < 6 ? (float) (kFirstNewGlobal + k) : (float) kFmDepthTarget }); routed.push_back ({ slots[k][2], k == 6 ? 0.0f : 0.9f }); }      // the depth of the filter FM is the one that a connection alone switches on
    int differs[2] {}; for (int prog : { 0, 40, 135, 219, 262 }) for (int way : { 0, 1 })
    {
        Stereo o[2]; for (int k : { 0, 1 }) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (prog); for (int m = 10; way == 1 && m <= 16; ++m) set (*p, ("m" + std::to_string (m) + "_src").c_str(), 0.0f); if (k == 1) putAll (*p, way == 0 ? wild : routed); p->syncWavetable(); p->prepareToPlay (48000.0, 512); settle (*p); o[k] = render (*p, kSong, 0.45, 512); }
        differs[way] += ! (o[0] == o[1]);
    }
    report (differs[0] == 0 && differs[1] == 0, "off is off: values of the new functions (%d differ) and connections to their targets (%d differ) leave five programs bit-identical", differs[0], differs[1]);
}

// ------------------------------------------------ step 2: filter FM, drive "Oktave", detune by pitch
static float apart (const Stereo& a, const Stereo& b, int late, int from, int to) { double e = 0, all = 0; for (int i = from; i < to; ++i) { const double d = (double) b.l[(size_t) (i + late)] - (double) a.l[(size_t) i]; e += d * d; all += (double) a.l[(size_t) i] * (double) a.l[(size_t) i]; } return (float) (10.0 * std::log10 (e / all + 1.0e-20)); }
static Settings moved (float depth, int source, float ratio, const Settings& more = {}) { return with (with (kSteady, { { "f1_fm", depth }, { "f1_fm_src", (float) source }, { "f1_fm_ratio", ratio }, { "cutoff", 1000 }, { "resonance", 0.3f } }), more); }
static void fmCorner()
{
    // the corner itself: sine 100 Hz, depth 1 and 0.5
    drive::HalfBand h; h.centre = 0.5f; h.side[0] = 0.25f; for (double depth : { 1.0, 0.5 })
    {
        ffm::Voice v; double lo = 1.0e9, hi = 0; for (int at = 0; at < 4800; at += 16) { float in[16]; double g[32]; for (int i = 0; i < 16; ++i) in[i] = (float) std::sin (2 * kPi * 100.0 * (at + i) / 48000.0); v.corners (h, depth, 0.0, std::log2 (800.0), 48000.0, in, 0, 16, g); if (at >= 960) for (double x : g) { const double hz = std::atan (x) * 96000.0 / kPi; lo = std::min (lo, hz); hi = std::max (hi, hz); } }
        report (std::abs (std::log2 (hi / 800.0) - 3.0 * depth) < 0.08 && std::abs (std::log2 (800.0 / lo) - 3.0 * depth) < 0.08, "depth %.1f moves a corner at 800 Hz between %.0f and %.0f Hz: %.2f octaves up, %.2f down", depth, lo, hi, std::log2 (hi / 800.0), std::log2 (800.0 / lo));
    }
    double worst = 0; for (double x = -6.0; x < 6.0; x += 0.0137) worst = std::max (worst, std::abs (ffm::exp2Of (x) / std::exp2 (x) - 1.0)); double tanWorst = 0; for (double x = 1.0e-4; x < kPi * 0.42; x += 0.001) tanWorst = std::max (tanWorst, std::abs (ffm::tanOf (x) / std::tan (x) - 1.0));
    report (worst < 1.0e-6 && tanWorst < 1.0e-3, "its own 2^x and tan x are right to %.1e and %.1e of the value", worst, tanWorst);
}
static void fmLate()
{
    // Nearly no movement: the whole voice has to come 15 samples later and otherwise as it was, whatever goes around filter 1
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "cutoff", 3000 }, { "osc1_level", 0.5f }, { "sub_level", 0.4f }, { "noise_level", 0.3f }, { "noise_post", 1 }, { "click_level", 0.5f }, { "click_pre_flt", 0 }, { "osc2_level", 0.4f }, { "osc2_semi", 12 }, { "amp_a", 0.001f } });
    const std::vector<Ev> ev { { 0.0, 45, 100 } }; for (int way = 0; way < 3; ++way)
    {
        const Settings b = with (base, way == 0 ? Settings {} : way == 1 ? Settings { { "way_o2", wyDirect } } : Settings { { "way_o2", wyFilter2 }, { "flt_route", 1 } }); auto p = make (b), q = make (with (b, { { "f1_fm", 1.0e-4f } })); const auto x = render (*p, ev, 0.5, 512), y = render (*q, ev, 0.5, 512);
        const float hold = apart (x, y, drive::kLate, 9600, 23000), start = apart (x, y, drive::kLate, 0, 2400), early = apart (x, y, 0, 9600, 23000); report (hold < -40.0 && start < -25.0 && early > hold + 10.0, "filter FM, oscillator 2 %s: everything around the filter waits with it: held %.1f dB, first 50 ms %.1f dB off the sound 15 samples earlier (without waiting %.1f)", way == 0 ? "in filter 1" : way == 1 ? "past both" : "in filter 2 beside it", hold, start, early);
    }
    auto p = make (moved (1.0f, fsSine, 1)); report (p->getLatencySamples() == 38, "the plugin still reports %d samples", p->getLatencySamples());
}
static void fmAlias()
{
    static const char* const names[] { "low-pass", "high-pass", "band-pass" };
    for (int mode = 0; mode < 3; ++mode)
    {
        double r[4][3]; int i = 0; for (int note : { 48, 72, 84 }) { const Settings m { { "filter_mode", (float) mode } }; r[0][i] = residue (moved (1.0f, fsSine, 1, m), note); r[1][i] = residue (moved (1.0f, fsSine, 1, with (m, { { "cutoff", 4000 } })), note); r[2][i] = residue (moved (1.0f, fsOsc1, 1, m), note); r[3][i++] = residue (moved (0.0f, fsSine, 1, m), note); }
        report (std::max ({ r[0][0], r[0][1], r[0][2], r[1][0], r[1][1], r[1][2], r[2][0], r[2][1], r[2][2] }) < -70.0, "%s, three octaves: residue C3 C5 C6, sine at 1 kHz %.0f %.0f %.0f, at 4 kHz %.0f %.0f %.0f, saw at 1 kHz %.0f %.0f %.0f dB (limit -70, without FM %.0f %.0f %.0f)", names[mode], r[0][0], r[0][1], r[0][2], r[1][0], r[1][1], r[1][2], r[2][0], r[2][1], r[2][2], r[3][0], r[3][1], r[3][2]);
    }
}
static void fmSources()
{
    const std::vector<Ev> ev { { 0.0, 48, 100 } }; auto sum = [&] (const Settings& s) { auto p = make (s); const auto o = render (*p, ev, 1.0, 512); return fxtest::spectrum (o.l, 8192, 32768, true); };
    auto gapOf = [] (const std::vector<double>& a, const std::vector<double>& b) { double e = 0, all = 0; for (size_t k = 10; k < 8000; ++k) { const double d = std::sqrt (a[k]) - std::sqrt (b[k]); e += d * d; all += a[k]; } return 10.0 * std::log10 (e / all + 1.0e-20); };
    const auto still = sum (moved (0, fsSine, 1)); double least = 0; for (int k = 0; k < kNumFmSources; ++k) { const double d = gapOf (still, sum (moved (0.6f, k, 1, { { "osc2_semi", 7 } }))); least = std::min (least, d); std::printf ("    %s: %.1f dB off the still filter\n", wan::fm[k], d); } const double nothing = gapOf (still, sum (moved (1.0e-4f, fsSine, 1)));
    report (least > nothing + 30.0 && least > -20.0, "every source moves the filter, oscillators 2 and 3 also with their level at 0 (the weakest %.1f dB off the still filter, a ten-thousandth of the depth %.1f)", least, nothing);
    // "Nur Modulator" takes the source out of the sound, so only its movement is left: the level knob must not matter
    const Settings sine2 { { "osc2_table", 1 }, { "osc2_pos", 0 }, { "way_o2", wyModOnly }, { "way_o1", wyBoth }, { "way_o3", wyBoth } }; const auto a = sum (moved (0.5f, fsOsc2, 1, with (sine2, { { "osc2_level", 0.0f } }))), b = sum (moved (0.5f, fsOsc2, 1, with (sine2, { { "osc2_level", 1.0f } }))), c = sum (moved (0.5f, fsSine, 1, sine2));
    report (gapOf (a, b) < -40.0, "the level of oscillator 2 changes nothing in how it moves the filter (%.1f dB)", gapOf (a, b)); std::printf ("    oscillator 2 as a sine against the sine of its own: %.1f dB\n", gapOf (a, c));
    int same = 0, all = 0; for (int kind = 1; kind < kNumFilterKinds; ++kind) { auto p = make (moved (0.0f, fsSine, 1, { { "f1_ext", (float) kind } })), q = make (moved (1.0f, fsSine, 1, { { "f1_ext", (float) kind } })); ++all; same += render (*p, ev, 0.2, 512) == render (*q, ev, 0.2, 512); } report (same == all, "the further filter kinds stay as they are (%d of %d bit-identical)", same, all);
    auto p = make (moved (0.0f, fsSine, 1, { { "m1_src", 3 }, { "m1_dst", (float) kFmDepthTarget }, { "m1_amt", 1 } })), q = make (moved (0.0f, fsSine, 1)); report (apart (render (*q, ev, 0.5, 512), render (*p, ev, 0.5, 512), 0, 4800, 23000) > -12.0f, "target 87 opens the depth from 0");
}
static const Settings kFmSounds[] = { moved (0.7f, fsSine, 2, { { "unison", 2 }, { "detune", 12 }, { "spread", 0.6f }, { "flt_env_amt", 0.5f }, { "f2_type", 1 }, { "f2_cutoff", 6000 }, { "m1_src", 3 }, { "m1_dst", 87 }, { "m1_amt", 0.4f }, { "sub_level", 0.4f } }),
                                      moved (1.0f, fsOsc2, 1, { { "filter_mode", 2 }, { "osc2_table", 2 }, { "osc2_semi", -12 }, { "vs_type", vdTube }, { "vs_amt", 0.5f }, { "vs_pos", vpBefore }, { "noise_level", 0.3f }, { "noise_post", 1 }, { "svf_res_comp", 1 }, { "resonance", 0.7f } }),
                                      moved (0.5f, fsOsc3, 1, { { "filter_mode", 1 }, { "cutoff", 400 }, { "osc3_level", 0.4f }, { "osc3_table", 0 }, { "flt_route", 1 }, { "way_o3", wyFilter2 }, { "voice_width", 0.5f }, { "f2_type", 3 }, { "f2_cutoff", 2500 }, { "uni_low", 0.8f }, { "unison", 4 }, { "detune", 20 } }),
                                      with (kSteady, { { "vs_type", vdOctave }, { "vs_amt", 0.4f }, { "vs_mix", 0.8f }, { "vs_bias", 0.2f }, { "unison", 1 }, { "detune", 10 }, { "spread", 0.5f }, { "cutoff", 2500 }, { "resonance", 0.4f }, { "f2_type", 1 }, { "sub_level", 0.4f }, { "uni_low", 1 } }) };
template <int K> static void soundEverywhere() { static const char* const names[] { "filter FM: sine an octave above, unison, envelope", "filter FM: oscillator 2 through a band-pass behind the tube", "filter FM: oscillator 3, filters side by side, unison narrower below", "octave between the filters, unison narrower below" }; everywhere (names[K], kFmSounds[K]); }
static void fmTorn()
{
    const Settings base = moved (0.5f, fsSine, 1, { { "wt_pos", 0.0f }, { "sub_level", 0.3f } }); std::vector<Settings> way, ratios; for (float a = 0.1f; a < 0.99f; a += 0.1f) way.push_back ({ { "f1_fm", a } }); for (float r : { 1.3f, 1.6f, 2.4f, 2.8f }) ratios.push_back ({ { "f1_fm_ratio", r } });
    torn ("filter FM: depth torn from 0 to 1", base, { { "f1_fm", 0.0f } }, { { "f1_fm", 1.0f } }, 3.0, 45, way); torn ("filter FM: ratio torn from 1 to 3", base, { { "f1_fm_ratio", 1 } }, { { "f1_fm_ratio", 3 } }, 3.0, 45, ratios);
    for (int k = 1; k < kNumFmSources; ++k) torn ((std::string ("filter FM: sine and ") + wan::fm[k]).c_str(), with (base, { { "osc2_table", 0 }, { "osc3_table", 0 } }), { { "f1_fm_src", 0 } }, { { "f1_fm_src", (float) k } });
    torn ("filter FM: into another filter kind and back", base, { { "f1_ext", 0 } }, { { "f1_ext", fkLow24 } }); torn ("filter FM: with and without the octave", base, { { "vs_type", 0 } }, { { "vs_type", vdOctave } });
}
static void octave()
{
    // the four waves of the order, A1 to C6, open filter: fundamental against its octave; two oscillator tables hold them all (pulse: oscillator 2 alone)
    double worst = -200, tidy = -200; std::string at; const std::pair<const char*, Settings> waves[] { { "triangle", { { "wt_pos", 0.333f } } }, { "saw", { { "wt_pos", 0.667f } } }, { "square", { { "wt_pos", 1.0f } } }, { "pulse", { { "osc1_level", 0 }, { "osc2_level", 1 }, { "osc2_table", 0 }, { "osc2_pw", 0.25f } } } };
    for (auto& [name, wave] : waves) for (int note : { 33, 45, 60, 84 }) for (float amt : { 0.0f, 0.5f, 1.0f })
    {
        auto p = make (with (with (kSteady, wave), { { "vs_type", vdOctave }, { "vs_amt", amt } })); const auto o = render (*p, { { 0.0, note, 100 } }, 1.0, 512); const auto m = fxtest::spectrum (o.l, 12000, 32768, true); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0) * 32768 / 48000.0;
        auto line = [&] (double f) { double e = 0; for (int k = (int) (f - 5); k <= (int) (f + 6); ++k) e += m[(size_t) std::max (1, k)]; return 10.0 * std::log10 (e + 1.0e-20); }; const double d = line (f0) - line (2 * f0); if (d > worst) { worst = d; at = std::string (name) + " " + std::to_string (note); }
        if (note == 60) tidy = std::max (tidy, residue (with (with (kSteady, wave), { { "vs_type", vdOctave }, { "vs_amt", amt } }), note));
    }
    report (worst < -15.0, "octave: triangle, saw, square and pulse from A1 to C6, amount 0 to 1: the fundamental stays %.1f dB below the octave (limit 15, worst %s)", -worst, at.c_str()); report (tidy < -70.0, "octave: residue at C4 at most %.1f dB", tidy);
    double lo = 99, hi = -99; for (float pos : { 0.0f, 0.667f }) for (int note : { 36, 48, 60, 72 }) { const Settings base = with (kSteady, { { "wt_pos", pos } }); const double ref = loudness (base, note); for (float a : { 0.0f, 0.5f, 1.0f }) { const double d = loudness (with (base, { { "vs_type", vdOctave }, { "vs_amt", a } }), note) - ref; lo = std::min (lo, d); hi = std::max (hi, d); } }
    report (lo > -3.5 && hi < 3.5, "octave: about as loud as without it, sine and saw, C2 to C5 (%+.2f .. %+.2f LU)", lo, hi);
    // the half wave keeps the fundamental, the mix brings the original back
    auto low = [&] (const Settings& s) { auto p = make (with (kSteady, s)); const auto o = render (*p, { { 0.0, 45, 100 } }, 1.0, 512); const auto m = fxtest::spectrum (o.l, 12000, 32768, true); double a = 0, b = 0; for (int k = 68; k < 83; ++k) a += m[(size_t) k]; for (int k = 143; k < 158; ++k) b += m[(size_t) k]; return 10.0 * std::log10 (a / b); };
    const double half = low ({ { "vs_type", vdOctave }, { "vs_amt", 0 }, { "vs_bias", 1 } }), dry = low ({ { "vs_type", vdOctave }, { "vs_mix", 0 } }), off = low ({}); report (half > 0.0 && std::abs (dry - off) < 0.3, "octave: bias 1 is a half wave (fundamental %+.1f dB against the octave), mix 0 the original (%+.1f, without it %+.1f)", half, dry, off);
    const Settings base = with (kSteady, { { "wt_pos", 0.0f }, { "vs_type", vdOctave }, { "vs_amt", 0.3f }, { "sub_level", 0.3f } }); torn ("octave switched on and off", base, { { "vs_type", 0 } }, { { "vs_type", vdOctave } }); torn ("octave and tube", base, { { "vs_type", vdTube } }, { { "vs_type", vdOctave } });
    torn ("octave: amount torn", base, { { "vs_amt", 0 } }, { { "vs_amt", 1 } }, 3.0, 45, { { { "vs_amt", 0.3f } }, { { "vs_amt", 0.6f } } }); torn ("octave: mix torn", base, { { "vs_mix", 0 } }, { { "vs_mix", 1 } }); torn ("octave: bias torn", base, { { "vs_bias", 0 } }, { { "vs_bias", 1 } }, 3.0, 45, { { { "vs_bias", 0.25f } }, { { "vs_bias", 0.5f } }, { { "vs_bias", 0.75f } } });
}
static void narrower()
{
    const std::vector<Ev> low { { 0.0, 33, 100 } }, high { { 0.0, 60, 100 } }; const float cents = 20.0f * (float) std::exp2 (-27.0 / 12.0);
    for (int osc : { 1, 2 }) for (float shape : { 0.0f, 0.5f })
    {
        if (osc == 2 && shape > 0) continue; const char* det = osc == 1 ? "detune" : "osc2_detune"; const Settings base = with (kSteady, { { "unison", osc == 1 ? 2.0f : 0.0f }, { "osc2_unison", osc == 2 ? 3.0f : 1.0f }, { "osc1_level", osc == 1 ? 1.0f : 0.0f }, { "osc2_level", osc == 2 ? 1.0f : 0.0f }, { "uni_rand_phase", 0 }, { "uni_shape", shape } });
        auto run = [&] (float c, float keep, const std::vector<Ev>& ev, double secs) { auto p = make (with (base, { { det, c }, { "uni_low", keep } })); return render (*p, ev, secs, 512); };
        if (shape == 0.0f) { const auto a = run (20, 1, low, 1.0), b = run (cents, 0, low, 1.0), c = run (20, 0, low, 1.0); const float d = apart (b, a, 0, 4800, 47000), was = apart (c, a, 0, 4800, 47000); report (d < -40.0f && was > -20.0f, "oscillator %d: at A1 20 cents become %.1f (%.1f dB off a detune of that much, %.1f dB off the full one)", osc, cents, d, was); }
        report (run (20, 1, high, 0.4) == run (20, 0, high, 0.4), "oscillator %d%s: from C4 on nothing changes, bit for bit", osc, shape > 0 ? " with a shape" : "");
    }
    auto beat = [&] (float keep) { auto p = make (with (kSteady, { { "wt_pos", 0.0f }, { "unison", 1 }, { "detune", 20 }, { "uni_rand_phase", 0 }, { "uni_low", keep } })); const auto o = render (*p, low, 4.0, 512); double least = 1.0e9; int at = 0; for (int i = 4800; i + 1746 < (int) o.l.size(); i += 480) { const double r = fxtest::rms (o.l, i, i + 1746); if (r < 0.98 * least) { least = r; at = i; } else if (r > 4.0 * least) break; } return at / 48000.0; };
    const double wide = beat (0), slim = beat (1); std::printf ("    two voices, A1, 20 cents: quietest after %.2f s, with \"Unten schmaler\" after %.2f s\n", wide, slim); report (slim > 3.5 * wide, "the first cancellation at A1 comes %.1f times later (calculated 4.8)", slim / wide);
    const Settings glide = with (kSteady, { { "wt_pos", 0.0f }, { "unison", 3 }, { "detune", 30 }, { "voice_mode", 2 }, { "glide", 0.3f }, { "uni_rand_phase", 0 } }); const std::vector<Ev> slide { { 0, 72, 100 }, { 0.2, 36, 100 }, { 0.8, 67, 100 } }; float b[2]; for (int k : { 0, 1 }) { auto p = make (with (glide, { { "uni_low", (float) k } })); b[k] = bend (render (*p, slide, 1.4, 512).l, 4800, 67000); } report (b[1] < 1.3f * b[0], "gliding across C4 stays smooth (largest bend %.5f, without it %.5f)", b[1], b[0]);
    torn ("\"Unten schmaler\" torn from 0 to 1", with (glide, {}), { { "uni_low", 0 } }, { { "uni_low", 1 } });
}
// All of them turned while notes sound, alone and in chance mixtures, in blocks of 512, 1, 17 and 64
struct Knob { const char* id; float lo, hi; bool list; };
static const Knob kVoiceKnobs[] = { { "f1_fm", 0, 1, false }, { "f1_fm_src", 0, 3, true }, { "f1_fm_ratio", 0.25f, 8, false }, { "uni_low", 0, 1, false }, { "vs_type", 0, 5, true }, { "vs_amt", 0, 1, false }, { "vs_bias", 0, 1, false }, { "vs_mix", 0, 1, false }, { "vs_pos", 0, 2, true } };
static const Knob kAround[] = { { "f1_ext", 0, 14, true }, { "filter_mode", 0, 2, true }, { "way_o2", 0, 5, true }, { "flt_route", 0, 1, true }, { "unison", 0, 6, true }, { "osc2_level", 0, 1, false }, { "osc2_route", 0, 3, true }, { "osc3_level", 0, 1, false }, { "resonance", 0, 1, false }, { "cutoff", 60, 9000, false }, { "detune", 0, 60, false }, { "spread", 0, 1, false } };
static float pull (std::mt19937& rng, const Knob& k) { const float x = std::uniform_real_distribution<float> (k.lo, k.hi) (rng); return k.list ? std::round (x) : x; }
template <int K> static void voiceBlocks()
{
    std::mt19937 rng (7100u + (unsigned) K); float most = 0; int rounds = 0; const std::vector<Ev> notes { { 0.0, 38, 100 }, { 0.03, 50, 90 }, { 0.15, 38, 0 }, { 0.17, 57, 110 }, { 0.3, 50, 0 } };
    for (int r = 0; r < 5; ++r, ++rounds)
    {
        Settings s = with (kSteady, { { "osc2_table", 1 }, { "sub_level", 0.3f }, { "noise_level", 0.2f }, { "noise_post", 1 }, { "flt_env_amt", 1 }, { "f2_type", 1 }, { "f2_cutoff", 5000 } }); for (auto& k : kVoiceKnobs) s.push_back ({ k.id, pull (rng, k) }); for (auto& k : kAround) if (rng() % 3 == 0) s.push_back ({ k.id, pull (rng, k) });
        std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 14; ++t) { Settings one; const auto& k = rng() % 3 != 0 ? kVoiceKnobs[rng() % std::size (kVoiceKnobs)] : kAround[rng() % std::size (kAround)]; one.push_back ({ k.id, pull (rng, k) }); turns.push_back ({ 0.02 + 0.0253 * t, one }); }
        const float d = blockMatters (s, kPlain, notes, turns, 0.42); if (d > most) most = d;
    }
    report (most == 0.0f, "voice: %d chance mixtures of the new controls, 14 turns each while notes sound: blocks of 1, 17, 64 and 512 give the same bits (largest difference %.2g)", rounds, most);
}

// Notes held, something changed underneath, the notes let go: afterwards it has to be still. The changes are made one by one while the same two keys stay down.
struct Under { const char* what; Settings change; int program = -1; };
static int hanging (const Settings& start, const std::vector<Under>& list)
{
    int hang = 0; for (auto& u : list) for (int pedal : { 0, 1 })
    {
        auto p = make (start); juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; auto play = [&] (int blocks) { float most = 0; for (int k = 0; k < blocks; ++k) { p->processBlock (b, m); m.clear(); most = std::max (most, b.getMagnitude (0, 256)); } return most; };
        if (pedal) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0); for (int key : { 45, 57 }) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 100), 1); const float loud = play (40);
        if (u.program >= 0) p->setCurrentProgram (u.program); putAll (*p, u.change); p->syncWavetable(); play (40); for (int key : { 45, 57 }) m.addEvent (juce::MidiMessage::noteOff (1, key), 0); if (pedal) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 3);
        play (2300); const float late = play (40); if (loud < 0.003f || late > 1.0e-4f || ! std::isfinite (late)) { ++hang; std::printf ("    %s%s: %.4f before, still %.5f twelve seconds after the last key\n", u.what, pedal ? " with the pedal" : "", loud, late); }
    }
    return hang;
}
static void heldVoice()
{
    const Settings base = moved (0.6f, fsOsc2, 1, { { "vs_type", vdOctave }, { "vs_amt", 0.4f }, { "uni_low", 1 }, { "unison", 2 }, { "detune", 15 } });
    const std::vector<Under> list { { "filter FM off", { { "f1_fm", 0 } } }, { "source off", { { "f1_fm_src", 0 } } }, { "other filter kind", { { "f1_ext", fkLow24 } } }, { "octave off", { { "vs_type", 0 } } }, { "octave to hard", { { "vs_type", vdHard } } }, { "narrower off", { { "uni_low", 0 } } }, { "mono", { { "voice_mode", 1 } } },
                                    { "program 0", {}, 0 }, { "program 48", {}, 48 }, { "program 135", {}, 135 }, { "back to all of it from program 0", base, 0 } };
    const int hang = hanging (base, list); report (hang == 0, "keys held while filter FM, octave, unison or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}

// ------------------------------------------------ step 3: the ways A and B
static Settings plugged (std::initializer_list<std::array<int, 3>> places, const Settings& more = {})      // { place, module, way }: everything else empty
{
    static const char* const slot[] { "fx_slot0", "fx_slot1", "fx_slot2", "fx_slot3", "fx_slot4", "fx_slot5", "fx_slot6", "fx_slot7", "fx_slot8", "fx_slot9" }; static const char* const way[] { "fx_way0", "fx_way1", "fx_way2", "fx_way3", "fx_way4", "fx_way5", "fx_way6", "fx_way7", "fx_way8", "fx_way9" };
    static const char* const on[] { "fx_on0", "fx_on1", "fx_on2", "fx_on3", "fx_on4", "fx_on5", "fx_on6", "fx_on7", "fx_on8", "fx_on9" };
    Settings s; for (const char* id : slot) s.push_back ({ id, 0 }); for (auto& p : places) { s.push_back ({ slot[p[0]], (float) p[1] }); s.push_back ({ way[p[0]], (float) p[2] }); s.push_back ({ on[p[0]], 1 }); } return with (s, more);
}
static void wayImpulse()
{
    // the chain by itself: one impulse into the main way and one into way A or B
    for (int drive : { -1, 0, 1, 2 }) for (int w : { 0, 1 })
    {
        int at[2] { -1, -1 }; float height[2] {}; for (int from : { 0, 1 })
        {
            fxtest::Rig r (48000.0, drive < 0 ? fxOff : fxDrive); r.v[wWay0] = (float) std::max (0, drive); r.v[wWayAHp] = r.v[wWayBHp] = 20.0f; r.c.tone = 20000; r.c.drive = 0; Vec l (2048, 0.0f), rr (2048, 0.0f), x (2048, 0.0f); (from == 0 ? l : x)[500] = 0.25f; if (from == 0) rr[500] = 0.25f;
            FxBlock b; b.v = r.v; b.l = l.data(); b.r = rr.data(); b.n = 2048; b.wayL[w] = b.wayR[w] = x.data(); r.chain.process (b, r.c); for (int i = 0; i < 2048; ++i) if (std::abs (l[(size_t) i]) > height[from]) { height[from] = std::abs (l[(size_t) i]); at[from] = i; }
        }
        report (at[0] == 538 && at[1] == 538 && height[0] > 0.2f && height[1] > 0.2f, "an impulse at sample 500 through the main way and the empty way %c, distortion %s: both come at %d and %d (%.3f, %.3f)", 'A' + w, drive < 0 ? "nowhere" : drive == 0 ? "in the main way" : drive == w + 1 ? "in this way" : "in the other way", at[0], at[1], height[0], height[1]);
    }
}
static int lagOf (const Vec& a, const Vec& b, int from, int n) { double best = -1; int lag = 99; for (int d = -40; d <= 40; ++d) { double c = 0; for (int i = from; i < from + n; ++i) c += (double) a[(size_t) i] * (double) b[(size_t) (i + d)]; if (c > best) { best = c; lag = d; } } return lag; }
static const char* const kSendNames[] { "sa_o1", "sa_o2", "sa_o3", "sa_spc", "sa_korn", "sa_noise", "sa_sum" };
static void wayArrives()
{
    const std::vector<Ev> ev { { 0.0, 45, 100 } }; const Settings bare = plugged ({}, { { "way_a_hp", 20 }, { "way_b_hp", 20 }, { "side_mono_hz", 0 }, { "limiter", 0 } });
    // the finished voice on a way: exactly twice the sound, sample by sample
    for (int w : { 0, 1 }) { const Settings base = with (with (kSteady, bare), { { "unison", 2 }, { "spread", 0.8f }, { "detune", 12 }, { "click_level", 0.4f }, { "sub_level", 0.3f }, { "sub_bypass", 0 }, { "cutoff", 900 } }); auto p = make (base), q = make (with (base, { { w == 0 ? "sa_sum" : "sb_sum", 1.0f } })); const auto x = render (*p, ev, 0.4, 512), y = render (*q, ev, 0.4, 512); double e = 0; for (size_t i = 0; i < x.l.size(); ++i) e = std::max ({ e, (double) std::abs (y.l[i] - 2.0f * x.l[i]), (double) std::abs (y.r[i] - 2.0f * x.r[i]) }); report (e < 2.0e-6 && fxtest::rms (x.l, 4800, 19000) > 0.01, "the finished voice on the empty way %c: twice the sound, sample by sample (largest difference %.1e)", 'A' + w, e); }
    // every single source: gone from the main way, heard on way A, in the same moment and as loud as past the filters
    struct Src { const char* name; const char* way; Settings on; }; const Src sources[] { { "oscillator 1", "way_o1", {} }, { "oscillator 2", "way_o2", { { "osc1_level", 0 }, { "osc2_level", 0.8f }, { "osc2_table", 1 } } }, { "oscillator 3", "way_o3", { { "osc1_level", 0 }, { "osc3_level", 0.8f }, { "osc3_table", 1 } } }, { "noise", "way_noise", { { "osc1_level", 0 }, { "noise_level", 0.6f } } } };
    static const int which[] { 0, 1, 2, 5 }; for (int k = 0; k < 4; ++k) for (int late = 0; late < 4; ++late)
    {
        const Settings around = late == 0 ? Settings {} : late == 1 ? Settings { { "vs_type", vdTube }, { "vs_mix", 0 } } : late == 2 ? Settings { { "f1_fm", 1.0e-4f } } : Settings { { "vs_type", vdTube }, { "vs_mix", 0 }, { "f1_fm", 1.0e-4f } };
        const Settings base = with (with (with (kSteady, bare), sources[k].on), around); auto p = make (with (base, { { sources[k].way, wyDirect } })), q = make (with (base, { { sources[k].way, wyModOnly }, { kSendNames[which[k]], 1 } })); const auto x = render (*p, ev, 0.4, 512), y = render (*q, ev, 0.4, 512);
        const int lag = lagOf (x.l, y.l, 9600, 4800); const float d = apart (x, y, 0, 4800, 19000); report (lag == 0 && d < -60.0f, "%s alone on way A%s: the sound past the filters at the same moment (shift %d, difference %.1f dB)", sources[k].name, late == 0 ? "" : late == 1 ? ", drive per note on" : late == 2 ? ", filter FM on" : ", both on", lag, d);
    }
}
static void wayWet()
{
    // a module with a tail gives its wet signal alone, whatever its mix says: nothing comes before its first repeat. Switched off, the place lets the sound pass
    const std::vector<Ev> hit { { 0.0, 57, 110 }, { 0.05, 57, 0 } }; const Settings only { { "way_o1", wyModOnly }, { "sa_o1", 1 }, { "way_a_hp", 20 }, { "amp_r", 0.01f }, { "limiter", 0 } };
    struct Mod { const char* name; int id; Settings s; double quiet; };      // quiet: seconds in which nothing may come yet, 0 = not judged
    const std::vector<Ev> hold { { 0.0, 57, 110 }, { 0.8, 57, 0 } }; const Mod mods[] { { "echo, Classic", fxEcho, { { "echo_sync", 0 }, { "echo_time", 200 }, { "echo_fb", 0.3f } }, 0.195 }, { "echo, tape", fxEcho, { { "echo_engine", 1 }, { "echo_sync", 0 }, { "echo_time", 200 }, { "echo_fb", 0.3f } }, 0.17 }, { "reverb", fxHall, { { "reverb_pre", 100 }, { "reverb_time", 1.5f } }, 0.09 }, { "spectral", fxSpectral, {}, 0 }, { "grains", fxGranular, {}, 0 }, { "body", fxBody, {}, 0 }, { "chord", fxChord, {}, 0 } };
    for (auto& m : mods)
    {
        const Settings base = with (with (kSteady, only), plugged ({ { 7, m.id, 1 } }, m.s)); auto p = make (base), off = make (with (base, { { "fx_on7", 0 } })), plain = make (with (with (kSteady, only), plugged ({}))); const auto& ev = m.quiet > 0 ? hit : hold; const auto x = render (*p, ev, 1.2, 512), y = render (*off, ev, 1.2, 512), z = render (*plain, ev, 1.2, 512);
        const double before = m.quiet > 0 ? fxtest::rms (x.l, 0, m.quiet * 48000.0) : 0.0, later = fxtest::rms (x.l, 0.1 * 48000, 0.6 * 48000), whole = fxtest::rms (z.l, 0, 0.06 * 48000); report (db (later / whole) > -30.0 && before < 1.0e-4 && y == z, "%s on way A with mix 0: heard (%.5f), nothing of the plain sound in front of it (%.6f, the sound %.4f); switched off the place lets the sound pass (%d)", m.name, later, before, whole, y == z);
    }
}
static const Settings kWaySounds[] = {
    with (kSteady, plugged ({ { 0, fxDrive, 0 }, { 1, fxShifter, 1 }, { 2, fxEcho, 1 }, { 6, fxHall, 1 }, { 9, fxPhaser, 2 }, { 7, fxGranular, 2 } }, { { "drive", 0.4f }, { "sa_o1", 1 }, { "sb_noise", 0.8f }, { "sb_o1", 0.3f }, { "noise_level", 0.3f }, { "fshift_mix", 1 }, { "fshift_hz", 7 }, { "echo_fb", 0.45f }, { "phaser_mix", 0.6f }, { "way_a", 0.7f }, { "m1_src", 3 }, { "m1_dst", 81 }, { "m1_amt", -0.4f }, { "m2_src", 3 }, { "m2_dst", 82 }, { "m2_amt", 0.5f } })),
    with (kSteady, plugged ({ { 8, fxDrive, 1 }, { 9, fxBody, 1 }, { 3, fxSpectral, 2 }, { 4, fxSpace, 0 } }, { { "drive", 0.7f }, { "xover_dry", 1 }, { "sa_sum", 0.8f }, { "sb_o2", 1 }, { "osc2_level", 0.5f }, { "osc2_table", 1 }, { "unison", 2 }, { "detune", 12 }, { "spread", 0.7f }, { "sub_level", 0.4f }, { "sub_bypass", 1 }, { "chorus_mode", 1 }, { "chorus_mix", 0.4f }, { "way_a_hp", 20 }, { "way_b_hp", 400 }, { "vs_type", vdTube }, { "vs_amt", 0.4f }, { "body_decay", 2 } })),      // body_decay: its starting value loses the last digit when saved (-138 dB), since long before the ways
   
    with (kSteady, plugged ({ { 0, fxDrive, 2 }, { 1, fxEq, 2 }, { 5, fxRoom, 1 }, { 6, fxChord, 2 } }, { { "drive", 0.3f }, { "eq_on", 1 }, { "sa_o3", 1 }, { "sb_o3", 0.5f }, { "sb_sum", 0.4f }, { "osc3_level", 0.6f }, { "osc3_table", 1 }, { "way_o3", wyModOnly }, { "f1_fm", 0.4f }, { "cutoff", 1200 }, { "fx_send_src", 1 }, { "fx_send_slot", 1 }, { "fx_send_lvl", 0.5f } })) };
template <int K> static void waysEverywhere() { static const char* const names[] { "way A: shifter, echo, reverb; way B: grains, phaser", "way A: distortion, body; way B: spectral; clean sub in the main way", "way A: room; way B: distortion, EQ, chord; old send beside them" }; everywhere (names[K], kWaySounds[K]); }
static void wayTorn()
{
    const Settings base = with (with (kSteady, { { "wt_pos", 0.0f } }), plugged ({ { 6, fxPhaser, 1 }, { 7, fxHall, 1 } }, { { "sa_o1", 0.8f }, { "phaser_mix", 0.5f }, { "way_a_hp", 20 }, { "reverb_time", 1 } }));
    torn ("send of oscillator 1 torn from 0 to 1", base, { { "sa_o1", 0 } }, { { "sa_o1", 1 } }); torn ("level of way A torn", base, { { "way_a", 0 } }, { { "way_a", 1 } }); torn ("high-pass of way A torn", base, { { "way_a_hp", 20 } }, { { "way_a_hp", 800 } }); torn ("sum torn", base, { { "sa_sum", 0 } }, { { "sa_sum", 1 } });
    torn ("reverb of way A switched off and on", base, { { "fx_on7", 1 } }, { { "fx_on7", 0 } }); torn ("reverb from way A to the main way and back", base, { { "fx_way7", 1 } }, { { "fx_way7", 0 } }); torn ("phaser from way A to way B and back", base, { { "fx_way6", 1 } }, { { "fx_way6", 2 } }); torn ("place 7 emptied and filled", base, { { "fx_slot7", 0 } }, { { "fx_slot7", (float) fxHall } });
    torn ("another module on place 6", base, { { "fx_slot6", (float) fxPhaser } }, { { "fx_slot6", (float) fxShifter } }); torn ("distortion from the main way to way A", base, { { "fx_slot0", (float) fxDrive }, { "fx_way0", 0 } }, { { "fx_slot0", (float) fxDrive }, { "fx_way0", 1 } });
    torn ("oscillator 1 taken out of the main way", base, { { "way_o1", 0 } }, { { "way_o1", wyModOnly } });
}
static const Knob kWayKnobs[] = { { "sa_o1", 0, 1, false }, { "sa_o2", 0, 1, false }, { "sa_o3", 0, 1, false }, { "sa_noise", 0, 1, false }, { "sa_sum", 0, 1, false }, { "sb_o1", 0, 1, false }, { "sb_o2", 0, 1, false }, { "sb_noise", 0, 1, false }, { "sb_sum", 0, 1, false }, { "way_a", 0, 1, false }, { "way_b", 0, 1, false }, { "way_a_hp", 20, 900, false }, { "way_b_hp", 20, 900, false },
                                  { "fx_way0", 0, 2, true }, { "fx_way1", 0, 2, true }, { "fx_way2", 0, 2, true }, { "fx_way6", 0, 2, true }, { "fx_way7", 0, 2, true }, { "fx_way9", 0, 2, true }, { "fx_slot1", 0, 25, true }, { "fx_slot6", 0, 25, true }, { "fx_slot7", 0, 25, true }, { "fx_slot9", 0, 25, true }, { "fx_on6", 0, 1, true }, { "fx_on7", 0, 1, true } };
template <int K> static void wayBlocks()
{
    std::mt19937 rng (7300u + (unsigned) K); float most = 0; int rounds = 0; const std::vector<Ev> notes { { 0.0, 38, 100 }, { 0.03, 50, 90 }, { 0.15, 38, 0 }, { 0.17, 57, 110 }, { 0.3, 50, 0 } };
    for (int r = 0; r < 4; ++r, ++rounds)
    {
        Settings s = with (kWaySounds[(K + r) % 3], { { "osc2_table", 1 }, { "osc2_level", 0.3f }, { "osc3_level", 0.3f }, { "reverb_mix", 0.3f }, { "echo_mix", 0.3f }, { "noise_level", 0.2f } }); for (auto& k : kWayKnobs) if (rng() % 2 == 0) s.push_back ({ k.id, pull (rng, k) });
        std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 12; ++t) { const auto& k = kWayKnobs[rng() % std::size (kWayKnobs)]; turns.push_back ({ 0.02 + 0.0303 * t, { { k.id, pull (rng, k) } } }); }
        const float d = blockMatters (s, kPlain, notes, turns, 0.42); if (d > most) most = d;
    }
    report (most == 0.0f, "ways: %d chance mixtures, 12 turns each while notes sound: blocks of 1, 17, 64 and 512 give the same bits (largest difference %.2g)", rounds, most);
}
static void heldWays()
{
    const Settings base = with (kWaySounds[0], { { "reverb_time", 1 }, { "echo_fb", 0.2f } });
    const std::vector<Under> list { { "reverb to the main way", { { "fx_way6", 0 } } }, { "echo to way B", { { "fx_way2", 2 } } }, { "reverb unplugged", { { "fx_slot6", 0 } } }, { "place switched off", { { "fx_on2", 0 } } }, { "sends closed", { { "sa_o1", 0 }, { "sb_o1", 0 }, { "sb_noise", 0 } } }, { "ways closed", { { "way_a", 0 }, { "way_b", 0 } } }, { "distortion to way A", { { "fx_way0", 1 } } }, { "program 0", {}, 0 }, { "program 40", {}, 40 }, { "program 135", {}, 135 } };
    const int hang = hanging (base, list); report (hang == 0, "keys held while ways, places or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}
static void wayTail()
{
    // what the plugin says about its tail holds for a module that stands on a way, and after the silence a note sounds as before
    struct Case { const char* name; int id; Settings s; }; const Case cases[] { { "reverb 3 s", fxHall, { { "reverb_time", 3 }, { "reverb_mix", 0 } } }, { "echo", fxEcho, { { "echo_mix", 0 }, { "echo_fb", 0.7f }, { "echo_sync", 0 }, { "echo_time", 300 } } }, { "body", fxBody, { { "body_mix", 0 }, { "body_decay", 3 } } }, { "grains", fxGranular, { { "gran_mix", 0 }, { "gran_fb", 0.6f } } } };
    for (auto& k : cases)
    {
        auto p = make (with (with (kSteady, { { "sa_o1", 1 }, { "way_o1", wyModOnly }, { "amp_r", 0.01f } }), plugged ({ { 8, k.id, 1 } }, k.s))); const double tail = p->getTailLengthSeconds(); const double secs = std::min (30.0, tail) + 1.0; const auto o = render (*p, { { 0.0, 57, 110 }, { 0.3, 57, 0 } }, 0.3 + secs, 512); const double loud = fxtest::rms (o.l, 9600, 19200), end = fxtest::rms (o.l, (double) o.l.size() - 24000, (double) o.l.size());
        const auto again = render (*p, { { 0.0, 57, 110 }, { 0.3, 57, 0 } }, 0.5, 512); const double back = fxtest::rms (again.l, 9600, 19200); report (tail > 0.5 && db (end / loud) < -55.0 && std::abs (db (back / loud)) < 3.0, "%s on way A with mix 0: tail given as %.1f s, there %.1f dB left; after the silence the next note is there again (%+.1f dB)", k.name, tail, db (end / loud), db (back / loud));
    }
}

// ------------------------------------------------ step 4: what a place works on
struct Quiet { const char* name; int id; std::function<void (fxtest::Rig&)> set; };      // every module at work, but with next to nothing of its effect
static const std::vector<Quiet>& quiet()
{
    using R = fxtest::Rig; static const std::vector<Quiet> all { { "distortion", fxDrive, [] (R&) {} }, { "distortion with dry bass", fxDrive, [] (R& r) { r.c.dryBass = true; } }, { "echo, Classic", fxEcho, [] (R& r) { r.c.echo.mix = 0.001f; } }, { "echo, tape", fxEcho, [] (R& r) { r.c.echo.mix = 0.001f; r.set ("echo_engine", 1); } }, { "echo, pitch", fxEcho, [] (R& r) { r.c.echo.mix = 0.001f; r.set ("echo_engine", 7); } },
        { "chorus", fxSpace, [] (R& r) { r.c.chorusMode = 1; r.c.chorusMix = 0.001f; } }, { "chorus 2", fxSpace, [] (R& r) { r.c.chorusMix = 0.001f; r.set ("chorus_ext", 1); } }, { "reverb", fxHall, [] (R& r) { r.c.revMix = 0.001f; } }, { "reverb 2", fxHall, [] (R& r) { r.c.revMix = 0.001f; r.set ("rev_engine", 1); } },
        { "three-band distortion", fxMultiDrive, [] (R& r) { r.set ("mbd_on", 1); r.set ("mbd_mix", 0.001f); } }, { "crusher", fxCrush, [] (R& r) { r.set ("crush_mix", 0.001f); } }, { "phaser", fxPhaser, [] (R& r) { r.set ("phaser_mix", 0.001f); } }, { "flanger", fxFlanger, [] (R& r) { r.set ("flang_mix", 0.001f); } }, { "rotor", fxRotor, [] (R& r) { r.set ("rotor_mix", 0.001f); } },
        { "shifter", fxShifter, [] (R& r) { r.set ("fshift_mix", 0.001f); } }, { "tremolo", fxTremolo, [] (R& r) { r.set ("trem_depth", 0.001f); } }, { "compressor", fxComp, [] (R& r) { r.set ("comp_mix", 0.001f); } }, { "press", fxPress, [] (R& r) { r.set ("mbc_depth", 0.001f); } }, { "transients", fxTransient, [] (R& r) { r.set ("trans_on", 1); r.set ("trans_att", 0); r.set ("trans_sus", 0); } }, { "EQ", fxEq, [] (R& r) { r.set ("eq_on", 1); } },
        { "body", fxBody, [] (R& r) { r.set ("body_mix", 0.001f); } }, { "chord", fxChord, [] (R& r) { r.set ("chord_mix", 0.001f); } }, { "spectral", fxSpectral, [] (R& r) { r.set ("specfx_mix", 0.001f); } }, { "grains", fxGranular, [] (R& r) { r.set ("gran_mix", 0.001f); } }, { "room", fxRoom, [] (R& r) { r.set ("conv_mix", 0.001f); } },
        { "filter", fxFilter, [] (R& r) { r.set ("ffx_mix", 0.001f); } }, { "tool", fxTool, [] (R& r) { r.set ("util_gain", 0.01f); } }, { "drive 2", fxDrive2, [] (R& r) { r.set ("zr2_type", 1); r.set ("zr2_mix", 0.001f); } }, { "EQ 2", fxEq2, [] (R& r) { r.set ("eqb_on", 1); } } }; return all;
}
static const char* const kBandNames[] { "everything", "highs", "lows", "middle", "sides" };
static void bandFlat()
{
    // an impulse on the left only (middle and side alike): what comes out on the left is as strong at every frequency, on the right nothing
    double worst = 0, leak = -200; std::string where; int bad = 0;
    for (auto& q : quiet()) for (int band = 1; band < kNumFxBands; ++band) for (float split : { 120.0f, 200.0f, 2000.0f })
    {
        if (band >= bandMid && split != 200.0f) continue;
        auto answer = [&] (int which, Vec& other) { fxtest::Rig r (48000.0, q.id); r.c.tone = 20000; q.set (r); if (which == bandAll) r.c.dryBass = false; r.v[wBand0] = (float) which; r.v[wSplit] = split; Vec l (36864, 0.0f); other.assign (36864, 0.0f); l[2000] = 0.05f; r.run (l, other); return fxtest::spectrum (l, 1900, 32768, false); };
        Vec rr, unused; const auto a = answer (band, rr), was = answer (bandAll, unused), b = fxtest::spectrum (rr, 1900, 32768, false);
        double most = 0, over = -200; int at = 0; for (int k = 14; k < 10900; ++k) { const double x = 10.0 * std::log10 (a[(size_t) k] / 0.0025 + 1e-20), d = std::min (std::abs (x), std::abs (x - 10.0 * std::log10 (was[(size_t) k] / 0.0025 + 1e-20))), e = 10.0 * std::log10 (b[(size_t) k] / 0.0025 + 1e-20); if (d > most) { most = d; at = k; } over = std::max (over, e); }
        if (most > 0.3) { ++bad; std::printf ("    %s on the %s, split %.0f Hz: %.2f dB at %.0f Hz\n", q.name, kBandNames[band], split, most, at * 48000.0 / 32768.0); } if (most > worst) { worst = most; where = std::string (q.name) + " on the " + kBandNames[band]; } leak = std::max (leak, over);
    }
    report (bad == 0 && leak < -30.0, "%d modules with next to nothing of their effect, on highs, lows, middle and sides, splits at 120, 200 and 2000 Hz: 20 Hz to 16 kHz flat, or as without a band (the distortion takes off 0.9 dB at 21 Hz with its DC filter), within %.2f dB (limit 0.3, worst: %s), the other channel stays empty (%.1f dB)", (int) quiet().size(), worst, where.c_str(), leak);
}
static double tone (const Vec& x, double hz, int from, int n) { double c = 0, s = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * fxtest::kPi * i / n), p = 2 * fxtest::kPi * hz * (from + i) / 48000.0; c += w * x[(size_t) (from + i)] * std::cos (p); s += w * x[(size_t) (from + i)] * std::sin (p); } return 4.0 * std::sqrt (c * c + s * s) / n; }
static void bandSub()
{
    // the clean sub and the same tone in the main way: as loud together with the band as without. The band stands in front of the distortion, on it, or there is none
    double worst = 0; std::string where; int cases = 0; double bare = 0;
    for (auto& q : quiet()) for (int place : { 0, 1 }) for (int band = 1; band < kNumFxBands; ++band) for (float split : { 120.0f, 200.0f }) for (int note : { 28, 33, 38, 41, 45 })
    {
        if ((band >= bandMid && split != 200.0f) || (q.id == fxDrive && place == 0) || q.name == std::string ("distortion with dry bass")) continue;      // dry bass: without a band it turns the phase itself, the clean sub does not follow, and up to 7.6 dB are missing at A2. An old sound, left alone; a band goes round that split
       
        const double hz = 440.0 * std::exp2 ((note - 69) / 12.0); double level[2]; const int n = 24000;
        for (int with2 : { 0, 1 })
        {
            fxtest::Rig r (48000.0, q.id); r.c.tone = 20000; q.set (r); if (place == 1 && q.id != fxDrive) r.v[slotAt (3)] = (float) fxDrive; r.v[wBand0] = (float) (with2 ? band : 0); r.v[wSplit] = split; if (q.id != fxDrive) r.v[onAt (0)] = with2 ? 1.0f : 0.0f;
            Vec l ((size_t) n), rr, sub; for (int i = 0; i < n; ++i) l[(size_t) i] = 0.1f * (float) std::sin (2 * fxtest::kPi * hz * i / 48000.0); rr = l; sub = l; r.chain.provide (r.v);
            for (int at = 0; at < n; at += 500) { FxBlock b; b.v = r.v; b.l = l.data() + at; b.r = rr.data() + at; b.n = 500; auto c = r.c; c.cleanSub = sub.data() + at; r.chain.process (b, c); } level[with2] = tone (l, hz, 7200, 16000);
        }
        ++cases; const double d = std::abs (db (level[1] / level[0])); bare = std::max (bare, std::abs (db (level[0] / 0.2))); if (d > 0.5) std::printf ("    %s %s on the %s, split %.0f Hz, note %d: %+.2f dB\n", q.name, place == 1 ? "in front of the distortion" : "alone", kBandNames[band], split, note, db (level[1] / level[0])); if (d > worst) { worst = d; where = std::string (q.name) + " on the " + kBandNames[band]; }
    }
    report (worst <= 0.5, "clean sub plus the same tone in the main way, E1 to A2, %d cases: with the band as loud as without within %.2f dB (limit 0.5, worst: %s; without any band the two add up within %.2f dB)", cases, worst, where.c_str(), bare);
}
static Settings banded (int place, int module, int way, int band, float split, const Settings& more) { static const char* const id[] { "fx_band0", "fx_band1", "fx_band2", "fx_band3" }; return with (plugged ({ { place, module, way } }), with ({ { id[place], (float) band }, { "fx_split", split } }, more)); }
static void bandWorks()
{
    // the distortion on the highs leaves a low tone alone, on the lows a high one; on the sides nothing changes in mono, on the middle nothing on the sides
    auto run = [] (int band, double hz, float left, float right) { fxtest::Rig r (48000.0, fxDrive); r.c.tone = 20000; r.c.drive = 0.8f; r.v[wBand0] = (float) band; r.v[wSplit] = 1000; Stereo o; o.l.resize (24000); o.r.resize (24000); for (int i = 0; i < 24000; ++i) { const float x = 0.5f * (float) std::sin (2 * fxtest::kPi * hz * i / 48000.0); o.l[(size_t) i] = left * x; o.r[(size_t) i] = right * x; } r.run (o.l, o.r); return o; };
    auto third = [&] (int band, double hz) { const auto o = run (band, hz, 1, 1); return db (tone (o.l, 3 * hz, 4800, 16000) / tone (o.l, hz, 4800, 16000)); }; const double a = third (bandHigh, 100), b = third (bandAll, 100), c = third (bandLow, 4000), d = third (bandAll, 4000), e = third (bandLow, 100), f = third (bandHigh, 4000);
    report (a < -60 && c < -60 && b > -30 && d > -30 && e > -30 && f > -30, "distortion split at 1 kHz, third harmonic: 100 Hz on the highs %.0f dB, on the lows %.0f, on everything %.0f; 4 kHz on the lows %.0f, on the highs %.0f, on everything %.0f", a, e, b, c, f, d);
    const auto mid = run (bandMid, 1000, 1, -1), side = run (bandSide, 1000, 1, 1), both = run (bandSide, 1000, 1, 0.2f); Vec sum (24000); for (size_t i = 0; i < sum.size(); ++i) sum[i] = 0.5f * (both.l[i] + both.r[i]);
    const double m3 = db (tone (mid.l, 3000, 4800, 16000) / tone (mid.l, 1000, 4800, 16000)), s3 = db (tone (side.l, 3000, 4800, 16000) / tone (side.l, 1000, 4800, 16000)), x3 = db (tone (sum, 3000, 4800, 16000) / tone (sum, 1000, 4800, 16000)), l3 = db (tone (both.l, 3000, 4800, 16000) / tone (both.l, 1000, 4800, 16000));
    report (m3 < -60 && s3 < -60 && x3 < -60 && l3 > -40, "a tone on the sides only through the middle %.0f dB, a tone in the middle through the sides %.0f; a tone further left through the sides: heard left %.0f dB, in mono %.0f", m3, s3, l3, x3);
    // rumble: reverb 2 on the lows of way A
    const Settings hit = with (kSteady, { { "wt_pos", 0.0f }, { "way_o1", wyModOnly }, { "sa_o1", 1 }, { "way_a_hp", 20 }, { "amp_r", 0.01f }, { "reverb_time", 2.5f }, { "reverb_low", 20 }, { "limiter", 0 }, { "reverb_mix", 0 } }); const std::vector<Ev> low { { 0.0, 31, 110 }, { 0.3, 31, 0 } }, high { { 0.0, 79, 110 }, { 0.3, 79, 0 } };
    auto tail = [&] (int band, const std::vector<Ev>& ev) { auto p = make (with (hit, banded (1, fxHall, 1, band, 150, {}))); const auto o = render (*p, ev, 1.0, 512); return db (fxtest::rms (o.l, 0.35 * 48000, 0.9 * 48000)); }; const double lo2 = tail (bandLow, low), lo0 = tail (bandAll, low), hi2 = tail (bandLow, high), hi0 = tail (bandAll, high);
    report (lo2 > lo0 + 6.0 && lo2 > -50.0 && hi2 < hi0 - 30.0, "reverb 2 on way A, lows under 150 Hz only: G1 (49 Hz) rings on at %.1f dB (without the band %.1f), G5 at %.1f (without %.1f)", lo2, lo0, hi2, hi0);
}
static const Settings kBandSounds[] = {
    with (kSteady, with (plugged ({ { 0, fxPhaser, 0 }, { 1, fxDrive, 0 }, { 2, fxHall, 1 }, { 3, fxMultiDrive, 0 } }), { { "fx_band0", bandSide }, { "fx_band1", bandHigh }, { "fx_band2", bandLow }, { "fx_band3", bandLow }, { "fx_split", 300 }, { "phaser_mix", 0.6f }, { "drive", 0.6f }, { "sa_o1", 1 }, { "way_a_hp", 20 }, { "mbd_on", 1 }, { "mbd_mix", 0.6f }, { "unison", 2 }, { "detune", 12 }, { "spread", 0.8f }, { "sub_level", 0.4f }, { "sub_bypass", 1 }, { "m1_src", 3 }, { "m1_dst", 84 }, { "m1_amt", 0.4f } })),
    with (kSteady, with (plugged ({ { 0, fxSpace, 0 }, { 1, fxPress, 0 }, { 2, fxTremolo, 1 }, { 3, fxGranular, 1 } }), { { "fx_band0", bandMid }, { "fx_band1", bandHigh }, { "fx_band2", bandSide }, { "fx_band3", bandHigh }, { "fx_split", 900 }, { "chorus_mode", 1 }, { "chorus_mix", 0.5f }, { "disp_amt", 0.4f }, { "mbc_depth", 0.5f }, { "trem_depth", 0.7f }, { "sa_sum", 0.7f }, { "unison", 2 }, { "detune", 12 }, { "spread", 0.8f }, { "sub_level", 0.4f }, { "sub_bypass", 1 } })) };
template <int K> static void bandsEverywhere() { static const char* const names[] { "bands: phaser on the sides, distortion on the highs, reverb on the lows of way A, three-band distortion on the lows", "bands: chorus in the middle, press on the highs, tremolo and grains on way A" }; everywhere (names[K], kBandSounds[K]); }
static void bandTorn()
{
    const Settings base = with (with (kSteady, { { "wt_pos", 0.0f }, { "sub_level", 0.3f }, { "sub_bypass", 1 } }), banded (1, fxPhaser, 0, bandHigh, 300, { { "phaser_mix", 0.5f } }));
    torn ("phaser: highs to lows", base, { { "fx_band1", bandHigh } }, { { "fx_band1", bandLow } }); torn ("phaser: sides to everything", base, { { "fx_band1", bandSide } }, { { "fx_band1", bandAll } }); torn ("split torn from 80 to 5000 Hz", base, { { "fx_split", 80 } }, { { "fx_split", 5000 } }, 3.0, 45, { { { "fx_split", 200 } }, { { "fx_split", 600 } } }); torn ("bass line torn under a band on the middle", with (base, { { "fx_band1", bandMid } }), { { "fx_bass_hz", 60 } }, { { "fx_bass_hz", 400 } });
    torn ("place with a band switched off and on", base, { { "fx_on1", 1 } }, { { "fx_on1", 0 } }); torn ("the module of a place with a band taken out", base, { { "fx_slot1", (float) fxPhaser } }, { { "fx_slot1", 0 } });
    for (int m : { fxMultiDrive, fxPress, fxTremolo }) torn (kFxModuleNames[m], with (base, { { "fx_slot1", (float) m }, { "mbd_mix", 0.4f }, { "mbd_on", 1 }, { "mbc_depth", 0.4f }, { "trem_depth", 0.4f } }), { { "fx_on1", 1 } }, { { "fx_on1", 0 } });
}
static const Knob kBandKnobs[] = { { "fx_band0", 0, 4, true }, { "fx_band1", 0, 4, true }, { "fx_band2", 0, 4, true }, { "fx_band3", 0, 4, true }, { "fx_split", 60, 6000, false }, { "fx_bass_hz", 60, 400, false }, { "fx_on0", 0, 1, true }, { "fx_on1", 0, 1, true }, { "fx_on2", 0, 1, true }, { "fx_on3", 0, 1, true }, { "fx_way0", 0, 2, true }, { "fx_way2", 0, 2, true }, { "fx_way3", 0, 2, true },
                                   { "fx_slot0", 0, 25, true }, { "fx_slot1", 0, 25, true }, { "fx_slot2", 0, 25, true }, { "fx_slot3", 0, 25, true }, { "mbd_mix", 0, 1, false }, { "trem_depth", 0, 1, false }, { "mbc_depth", 0, 1, false }, { "sa_sum", 0, 1, false }, { "sub_bypass", 0, 1, true } };
template <int K> static void bandBlocks()
{
    std::mt19937 rng (8400u + (unsigned) K); float most = 0; int rounds = 0; const std::vector<Ev> notes { { 0.0, 38, 100 }, { 0.03, 50, 90 }, { 0.15, 38, 0 }, { 0.17, 57, 110 }, { 0.3, 50, 0 } };
    for (int r = 0; r < 4; ++r, ++rounds)
    {
        Settings s = with (kBandSounds[(K + r) % 2], { { "reverb_mix", 0.3f }, { "echo_mix", 0.3f }, { "gran_mix", 0.4f }, { "crush_mix", 0.3f }, { "flang_mix", 0.4f }, { "comp_mix", 0.5f } }); for (auto& k : kBandKnobs) if (rng() % 2 == 0) s.push_back ({ k.id, pull (rng, k) });
        std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 12; ++t) { const auto& k = kBandKnobs[rng() % std::size (kBandKnobs)]; turns.push_back ({ 0.02 + 0.0303 * t, { { k.id, pull (rng, k) } } }); }
        const float d = blockMatters (s, kPlain, notes, turns, 0.42); if (d > most) most = d;
    }
    report (most == 0.0f, "bands: %d chance mixtures, 12 turns each while notes sound: blocks of 1, 17, 64 and 512 give the same bits (largest difference %.2g)", rounds, most);
}
static void heldBands()
{
    const std::vector<Under> list { { "phaser to everything", { { "fx_band0", 0 } } }, { "distortion to the lows", { { "fx_band1", bandLow } } }, { "reverb to the sides", { { "fx_band2", bandSide } } }, { "place 3 emptied", { { "fx_slot3", 0 } } }, { "split moved", { { "fx_split", 4000 } } }, { "program 0", {}, 0 }, { "program 61", {}, 61 } };
    const int hang = hanging (with (kBandSounds[0], { { "reverb_time", 1 } }), list); report (hang == 0, "keys held while bands, places or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}

// ------------------------------------------------ the page "Effekte" with ten places
static juce::Component* byId (juce::Component& c, const juce::String& id) { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* r = byId (*k, id)) return r; return nullptr; }
struct Page      // an open editor and a hand
{
    std::unique_ptr<WTSynthProcessor> p; std::unique_ptr<juce::AudioProcessorEditor> ed;
    Page (const Settings& s, int page) : p (make (s)) { p->uiPage.store (page); ed.reset (p->createEditor()); now(); }
    void now() { dynamic_cast<WTSynthEditor*> (ed.get())->updateNow(); }
    juce::Component* at (const juce::String& id) { return byId (*ed, id); }
    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> to, juce::Point<float> from) { const auto t = juce::Time::getCurrentTime(); return { juce::Desktop::getInstance().getMainMouseSource(), to, juce::ModifierKeys::leftButtonModifier, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, t, from, t, 1, to != from }; }
    void click (const juce::String& id, juce::Point<float> to = { 8, 8 }) { if (auto* c = at (id)) { c->mouseDown (mouse (*c, to, to)); c->mouseUp (mouse (*c, to, to)); now(); } }
    void shot (const char* name) { now(); if (const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR")) { const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f); juce::File f (juce::String (dir) + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); } }
};
static void effectPage()
{
    Page g (with (kBandSounds[0], { { "fx_slot6", (float) fxEcho }, { "fx_way6", 2 }, { "fx_slot9", (float) fxGranular }, { "fx_way9", 1 }, { "fx_band9", 4 } }), 12); bool inside = true, apart2 = true; juce::Rectangle<int> last;
    for (int k = 0; k < kFxSlots; ++k) { auto* t = g.at ("fxTile" + juce::String (k)); if (t == nullptr) { inside = false; break; } const auto r = t->getBounds(); inside = inside && t->getParentComponent()->getLocalBounds().contains (r) && r.getRight() <= 926; apart2 = apart2 && ! r.intersects (last); last = r; }
    report (inside && apart2, "ten places stand side by side inside the page"); g.shot ("fx10_kette");
    if (auto* t = g.at ("fxTile0")) { t->mouseDown (Page::mouse (*t, { 20, 20 }, { 20, 20 })); const float dx = (float) (g.at ("fxTile9")->getX() - t->getX()); t->mouseDrag (Page::mouse (*t, { 20 + dx, 30 }, { 20, 20 })); g.shot ("fx10_ziehen"); t->mouseUp (Page::mouse (*t, { 20 + dx, 30 }, { 20, 20 })); g.now(); }
    report (plain (*g.p, "fx_slot9") == (float) fxPhaser && plain (*g.p, "fx_band9") == 4.0f && plain (*g.p, "fx_way9") == 0.0f && plain (*g.p, "fx_slot0") == (float) fxGranular && plain (*g.p, "fx_way0") == 1.0f, "the first tile dragged onto the tenth: the two change places and take their way and their band along");
    g.click ("fxTile6"); g.shot ("fx10_platz7"); auto* sheet = g.at ("fxWays"); report (sheet != nullptr && sheet->isVisible(), "the button \"Wege\" is there"); g.click ("fxWays"); g.shot ("fx10_wege"); g.click ("fxWays"); g.click ("fxTile4"); g.shot ("fx10_liste");
    { Page k (kSteady, 14); k.shot ("arten"); Page o (kSteady, 9); o.shot ("osz23"); }
}

// ------------------------------------------------ step 5: filter, tool, drive 2, EQ 2, four curves, mono switch
static void curves()
{
    // every curve against the slope of its area, and the drawn one at both ends
    double worst = 0; int at = 0; for (int k = 3; k <= 5; ++k) for (double u = -9.0; u <= 9.0; u += 0.0137) { const double h = 1.0e-5, d = std::abs ((DirtCurve::anti (k, u + h) - DirtCurve::anti (k, u - h)) / (2 * h) - DirtCurve::shape (k, u)); if (d > worst) { worst = d; at = k; } }
    CurveShape c; c.n = 5; const float xs[] { 0, 0.2f, 0.45f, 0.7f, 1 }, ys[] { -1, 0.4f, -0.3f, 0.9f, 0.2f }; for (int i = 0; i < 5; ++i) { c.x[i] = xs[i]; c.y[i] = ys[i]; } c.bend[1] = 0.6f; auto d = std::make_unique<DrawnCurve>(); d->make ([&c] (float p) { return c.at (p); });
    double own = 0; for (double u = -3.0; u <= 3.0; u += 0.00317) { const double h = 1.0e-6; own = std::max (own, std::abs ((d->anti (u + h) - d->anti (u - h)) / (2 * h) - d->shape (u))); }
    report (worst < 1.0e-4 && own < 1.0e-3 && d->shape (-5) == -1.0 && std::abs (d->shape (5) - 0.2) < 1.0e-6, "sine folder, rectifier and zero crossing: the area fits the curve within %.1e (worst: kind %d), a drawn one within %.1e, flat beyond both ends", worst, at, own);
    // a straight line drawn by hand changes nothing (full drive, the level is taken back)
    auto line = [] (float x0) { CurveShape s; s.n = 2; s.y[0] = -x0; s.y[1] = x0; return s; }; auto through = [&] (const CurveShape* drawn, float drive, Vec& l) { fxtest::Rig r (48000.0, fxDrive); r.c.drive = drive; r.c.tone = 20000; r.v[pDriveExt] = 7; r.chain.provide (r.v); Vec rr = l; for (int i = 0; i < (int) l.size(); i += 64) { FxBlock b; b.l = l.data() + i; b.r = rr.data() + i; b.n = 64; b.v = r.v; b.drawn = drawn; r.chain.process (b, r.c); } };
    Vec x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.08f * (float) std::sin (2 * fxtest::kPi * 440.0 * (double) i / 48000.0); Vec y = x, z = x; const auto straight = line (1), flat = line (0); through (&straight, 1.0f, y); through (&flat, 1.0f, z);
    const double g = db (fxtest::rms (y, 12000, 24000) / fxtest::rms (x, 12000, 24000)); const auto m = fxtest::spectrum (y, 12000, 8192, true); double all = 0, off = 0; for (int k = 4; k < 4000; ++k) { all += m[(size_t) k]; if (std::abs (k - 75.1) > 5) off += m[(size_t) k]; }
    report (std::abs (g - 20.0) < 0.1 && 10 * std::log10 (off / all) < -80 && fxtest::rms (z, 12000, 24000) < 1.0e-5, "drawn curve: a straight line only makes it louder (drive 1: %+.2f dB, wanted +20), nothing added (%.0f dB); a flat one is silence", g, 10 * std::log10 (off / all));
}
static double lone (int module, std::initializer_list<std::pair<const char*, float>> set, double hz, double amp = 0.1) { fxtest::Rig r (48000.0, module); for (auto& [id, v] : set) r.set (id, v); Vec l (36000); for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (amp * std::sin (2 * fxtest::kPi * hz * (double) i / 48000.0)); Vec rr = l; r.run (l, rr); return db (tone (l, hz, 12000, 24000) / amp); }
static void filterModule()
{
    const double pass = lone (fxFilter, { { "ffx_mix", 1 }, { "ffx_hz", 2000 }, { "ffx_res", 0 } }, 200), stop = lone (fxFilter, { { "ffx_mix", 1 }, { "ffx_hz", 500 }, { "ffx_res", 0 } }, 8000), high = lone (fxFilter, { { "ffx_mix", 1 }, { "ffx_kind", (float) fkHigh24 }, { "ffx_hz", 2000 }, { "ffx_res", 0 } }, 250);
    const double heat = lone (fxFilter, { { "ffx_mix", 1 }, { "ffx_hz", 20000 }, { "ffx_res", 0 }, { "ffx_drv", 0.5f } }, 300, 0.2);
    report (std::abs (pass) < 0.5 && stop < -40 && high < -60 && std::abs (heat) < 3, "filter: low-pass leaves 200 Hz (%+.2f dB) and takes 8 kHz (%.0f dB), high-pass takes 250 Hz (%.0f dB); half the drive keeps the level (%+.1f dB)", pass, stop, high, heat);
    // comb: Var is the note, C2 to C6. The loudest partial of noise tells
    double cents = 0; for (float v : { 0.0f, 0.25f, 0.5f, 1.0f })
    {
        fxtest::Rig r (48000.0, fxFilter); r.set ("ffx_mix", 1); r.set ("ffx_kind", (float) fkCombBright); r.set ("ffx_var", v); r.set ("ffx_res", 0.97f); r.set ("ffx_hz", 16000); std::mt19937 rng (5); Vec l (120000), rr; for (auto& q : l) q = 0.05f * ((float) rng() / 2.1474836e9f - 1.0f); rr = l; r.run (l, rr); const auto m = fxtest::spectrum (l, 48000, 65536, true);
        const double want = 440.0 * std::exp2 ((36.0 + 48.0 * v - 69.0) / 12.0); double best = 0, sum = 0, weight = 0; int at = 0; for (int k = (int) (want * 0.7 * 65536 / 48000); k < want * 1.4 * 65536 / 48000; ++k) { double e = 0; for (int h = 1; h <= 3; ++h) for (int j = -1; j <= 1; ++j) e += m[(size_t) (k * h + j)]; if (e > best) { best = e; at = k; } }
        for (int k = at - 12; k <= at + 12; ++k) { sum += k * m[(size_t) k]; weight += m[(size_t) k]; } cents = std::max (cents, std::abs (1200 * std::log2 (sum / weight * 48000 / 65536 / want)));
    }
    report (cents < 15, "filter: the comb rings at C2 to C6 as Var says, within %.1f cents", cents);
}
static void toolModule()
{
    // what "Mono below" leaves: the middle to the bit, of the sides nothing in the lows
    auto run = [] (std::initializer_list<std::pair<const char*, float>> set, double hz, float left, float right, int blk = 512) { fxtest::Rig r (48000.0, fxTool); for (auto& [id, v] : set) r.set (id, v); Stereo o; o.l.resize (36000); o.r.resize (36000); for (size_t i = 0; i < o.l.size(); ++i) { const float s = (float) (0.1 * std::sin (2 * fxtest::kPi * hz * (double) i / 48000.0)); o.l[i] = left * s; o.r[i] = right * s; } r.run (o.l, o.r, blk); return o; };
    auto part = [] (const Stereo& o, double hz, bool side) { Vec x (o.l.size()); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * (o.l[i] + (side ? -o.r[i] : o.r[i])); return db (tone (x, hz, 12000, 24000) / 0.1 + 1e-9); };
    const auto lowSide = run ({ { "util_mono", 120 } }, 40, 1, -1), highSide = run ({ { "util_mono", 120 } }, 2000, 1, -1), lowMid = run ({ { "util_mono", 120 } }, 40, 1, 1); Stereo in = lowMid; auto idle = [] (Vec& l, Vec& r) { fxtest::Rig bare (48000.0, fxOff); bare.run (l, r); };      // the chain itself is 38 samples late
    for (size_t i = 0; i < in.l.size(); ++i) in.l[i] = in.r[i] = (float) (0.1 * std::sin (2 * fxtest::kPi * 40 * (double) i / 48000.0)); idle (in.l, in.r); double turn = 0; for (size_t i = 12000; i < in.l.size(); ++i) turn = std::max (turn, (double) std::abs (in.l[i] - lowMid.l[i]));
    report (part (lowSide, 40, true) < -35 && std::abs (part (highSide, 2000, true)) < 0.1 && turn < 1.0e-6, "tool, mono below 120 Hz: 40 Hz of the sides %.0f dB, 2 kHz %+.2f dB; a bass in the middle passes untouched (difference %.1g, so nothing turns against the clean sub)", part (lowSide, 40, true), part (highSide, 2000, true), turn);
    const auto narrow = run ({ { "util_width", 0 } }, 500, 1, 0.2f), left = run ({ { "util_pan", -1 } }, 500, 1, 1), flip = run ({ { "util_flipl", 1 } }, 500, 1, 1); const double hp = part (run ({ { "util_hp", 400 } }, 100, 1, 1), 100, false), lp = part (run ({ { "util_lp", 1000 } }, 8000, 1, 1), 8000, false), up = part (run ({ { "util_gain", 6 } }, 500, 1, 1), 500, false);
    float same = 0; for (size_t i = 12000; i < 36000; ++i) same = std::max (same, std::abs (narrow.l[i] - narrow.r[i])); const auto still = run ({}, 500, 1, 1); Stereo raw = still; for (size_t i = 0; i < 36000; ++i) raw.l[i] = raw.r[i] = (float) (0.1 * std::sin (2 * fxtest::kPi * 500 * (double) i / 48000.0)); idle (raw.l, raw.r); const bool untouched = still == raw;
    report (same < 1.0e-7f && fxtest::rms (left.r, 12000, 36000) < 1e-6 && std::abs (part (flip, 500, true)) < 0.05 && part (flip, 500, false) < -100 && hp < -20 && lp < -30 && std::abs (up - 6) < 0.05 && untouched, "tool: width 0 is mono, pan to the left empties the right, a flipped left leaves only the sides, high-pass %.0f and low-pass %.0f dB, gain %+.2f dB; in its start position it passes everything to the bit", hp, lp, up);
}
static void drive2Module()
{
    // a chord in C minor with bias: the difference tones below the bass line. Aliasing with a high tone. The dry share keeps its place in time
    std::string t; double worst = -200, bad = -200; for (int kind = 1; kind <= 4; ++kind) { double low[2]; for (int lop : { 0, 1 }) { fxtest::Rig r (48000.0, fxDrive2); r.set ("zr2_type", (float) kind); r.set ("zr2_amt", 0.7f); r.set ("zr2_bias", lop ? 0.7f : 0.0f); r.set ("zr2_hp", 150); Vec l (120000), rr; for (size_t i = 0; i < l.size(); ++i) { double v = 0; for (double hz : { 130.81, 155.56, 196.0 }) for (int h = 1; h < 12; ++h) v += std::sin (2 * fxtest::kPi * hz * h * (double) i / 48000.0) / h; l[i] = (float) (0.07 * v); } rr = l; r.run (l, rr); const auto m = fxtest::spectrum (l, 48000, 65536, true); double all = 0, deep = 0; for (int k = 12; k < 20000; ++k) { all += m[(size_t) k]; if (k * 48000.0 / 65536 < 60) deep += m[(size_t) k]; } low[lop] = 10 * std::log10 (deep / all + 1e-20); } worst = std::max (worst, low[1]); char s[60]; std::snprintf (s, sizeof s, " %s %.0f (without bias %.0f)", wan::drive[kind], low[1], low[0]); t += s; }
    report (worst < -45, "drive 2, C minor, bias 0.7, high-pass at 150 Hz: everything below 60 Hz against the whole:%s dB", t.c_str());
    t.clear(); for (int kind = 1; kind <= 4; ++kind) { fxtest::Rig r (48000.0, fxDrive2); r.set ("zr2_type", (float) kind); r.set ("zr2_amt", 0.7f); Vec l (90000), rr; const double hz = 2093.0; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.2 * std::sin (2 * fxtest::kPi * hz * (double) i / 48000.0)); rr = l; r.run (l, rr); const auto m = fxtest::spectrum (l, 20000, 65536, true); double all = 0, off = 0; for (int k = 12; k < 21845; ++k) { const double f = k * 48000.0 / 65536, h = std::round (f / hz); all += m[(size_t) k]; if (h < 1 || std::abs (f - h * hz) > 6) off += m[(size_t) k]; } const double d = 10 * std::log10 (off / all + 1e-20); bad = std::max (bad, d); char s[40]; std::snprintf (s, sizeof s, " %s %.0f", wan::drive[kind], d); t += s; }
    report (bad < -40, "drive 2 at 0.7 with a sine at C7: aliases up to 16 kHz:%s dB", t.c_str());
    fxtest::Rig r (48000.0, fxDrive2); r.set ("zr2_type", 1); r.set ("zr2_mix", 0); r.set ("zr2_mix", 1.0e-4f); Vec l (36864, 0.0f), rr; l[2000] = 1; rr = l; r.run (l, rr); const auto m = fxtest::spectrum (l, 1900, 32768, false); double off = 0; for (int k = 14; k < 10240; ++k) off = std::max (off, std::abs (10 * std::log10 (m[(size_t) k]))); double a = 0, b = 0; for (int i = 2028; i < 2048; ++i) { a += (i - 38) * (double) l[(size_t) i]; b += l[(size_t) i]; }
    r.set ("zr2_mix", 1); r.set ("zr2_amt", 0); r.set ("zr2_hp", 20); Vec w (36864, 0.0f), wr; w[2000] = 0.01f; wr = w; r.run (w, wr); double wa = 0, wb = 0; for (int i = 2018; i < 2058; ++i) { wa += (i - 2038) * (double) w[(size_t) i]; wb += w[(size_t) i]; }
    report (off < 0.05 && std::abs (a / b - 2000) < 0.01 && std::abs (wa / wb) < 0.2, "drive 2: the wet share is %.2f samples late against the dry one, which is flat within %.2f dB up to 15 kHz and %.2f samples late", wa / wb, off, a / b - 2000);
}
static void eq2Module()
{
    std::mt19937 rng (9); Vec x (48000); for (auto& q : x) q = 0.1f * ((float) rng() / 2.1474836e9f - 1.0f); Vec a = x, b = x, ar = x, br = x;
    { fxtest::Rig r (48000.0, fxEq); for (auto& [id, v] : std::vector<std::pair<const char*, float>> { { "eq_on", 1 }, { "eq_b1_db", 6 }, { "eq_b2_db", -9 }, { "eq_b2_q", 3 }, { "eq_b3_db", 5 }, { "eq_b3_hz", 1700 }, { "eq_b4_db", -4 } }) r.set (id, v); r.run (a, ar); }
    { fxtest::Rig r (48000.0, fxEq2); for (auto& [id, v] : std::vector<std::pair<const char*, float>> { { "eqb_on", 1 }, { "eqb_b1_db", 6 }, { "eqb_b2_db", -9 }, { "eqb_b2_q", 3 }, { "eqb_b3_db", 5 }, { "eqb_b3_hz", 1700 }, { "eqb_b4_db", -4 } }) r.set (id, v); r.run (b, br); }
    report (a == b && a != x, "EQ 2 with the same settings is the first EQ to the bit");
}
static const Settings kNewSounds[] = {
    with (plugged ({ { 0, fxDrive, 0 }, { 1, fxFilter, 0 }, { 2, fxTool, 0 }, { 3, fxEq2, 0 } }), { { "drive_ext", 7 }, { "drive", 0.4f }, { "ffx_mix", 1 }, { "ffx_kind", (float) fkVowel }, { "ffx_hz", 900 }, { "ffx_drv", 0.4f }, { "util_width", 140 }, { "util_mono", 120 }, { "eqb_on", 1 }, { "eqb_b4_db", -4 } }),
    with (plugged ({ { 0, fxFilter, 0 }, { 1, fxDrive2, 0 }, { 2, fxDrive, 1 }, { 3, fxTool, 1 } }), { { "sa_o1", 0.6f }, { "ffx_mix", 1 }, { "ffx_kind", (float) fkCombBright }, { "ffx_var", 0.4f }, { "zr2_type", 1 }, { "zr2_bias", 0.5f }, { "drive_ext", 4 }, { "drive", 0.5f }, { "util_hp", 200 }, { "util_pan", -0.4f } }) };
template <int K> static void newEverywhere() { static const char* const names[] { "own curve, vowel filter, tool, EQ 2", "comb, drive 2; way A: sine folder, tool" }; everywhere (names[K], kNewSounds[K]); }
static Settings curve2 (std::initializer_list<float> ys) { Settings s { { "curve2_n", (float) ys.size() } }; int k = 0; static std::vector<std::string> ids; if (ids.empty()) { ids.reserve (32); for (int i = 0; i < kCurvePoints; ++i) ids.push_back ("c2_y" + std::to_string (i + 1)); } for (float y : ys) s.push_back ({ ids[(size_t) k++].c_str(), y }); return s; }
template <int K> static void newTorn()
{
    auto on = [] (int m, Settings s) { return with (with (kSteady, { { "wt_pos", 0.0f } }), with (plugged ({ { 0, m, 0 } }), s)); };
    if (K == 0)
    {
        const Settings f = on (fxFilter, { { "ffx_mix", 1 }, { "ffx_hz", 800 }, { "ffx_res", 0.4f } }); torn ("filter off and on", f, { { "fx_on0", 1 } }, { { "fx_on0", 0 } }); torn ("filter: mix", f, { { "ffx_mix", 0 } }, { { "ffx_mix", 1 } }); torn ("filter: corner", f, { { "ffx_hz", 200 } }, { { "ffx_hz", 6000 } }); torn ("filter: drive", f, { { "ffx_drv", 0 } }, { { "ffx_drv", 0.8f } });
        for (int k : { (int) fkVowel, (int) fkCombBright, (int) fkRing, (int) fkHigh24 }) torn (wan::filter[k], f, { { "ffx_kind", 0 } }, { { "ffx_kind", (float) k } }); torn ("comb: mix from 0", with (f, { { "ffx_kind", (float) fkCombBright } }), { { "ffx_mix", 0 } }, { { "ffx_mix", 1 } }); torn ("comb: Var", with (f, { { "ffx_kind", (float) fkCombBright } }), { { "ffx_var", 0.3f } }, { { "ffx_var", 0.6f } });
        const Settings e = on (fxEq2, { { "eqb_on", 1 }, { "eqb_b2_db", 9 } }); torn ("EQ 2 off and on", e, { { "eqb_on", 1 } }, { { "eqb_on", 0 } });
    }
    if (K == 1)
    {
        const Settings t = on (fxTool, { { "util_width", 150 }, { "spread", 0.6f }, { "unison", 2 } }); torn ("tool off and on", t, { { "fx_on0", 1 } }, { { "fx_on0", 0 } }); torn ("tool: flip", t, { { "util_flipl", 0 } }, { { "util_flipl", 1 } }); torn ("tool: high-pass from off", t, { { "util_hp", 20 } }, { { "util_hp", 500 } }); torn ("tool: low-pass from off", t, { { "util_lp", 20000 } }, { { "util_lp", 400 } }); torn ("tool: mono below", t, { { "util_mono", 0 } }, { { "util_mono", 300 } }); torn ("tool: pan", t, { { "util_pan", -1 } }, { { "util_pan", 1 } }); torn ("tool: gain", t, { { "util_gain", -24 } }, { { "util_gain", 6 } });
        const Settings z = on (fxDrive2, { { "zr2_type", 1 }, { "zr2_amt", 0.5f } }); torn ("drive 2: tube to off", z, { { "zr2_type", 1 } }, { { "zr2_type", 0 } }); torn ("drive 2: tube to hard", z, { { "zr2_type", 1 } }, { { "zr2_type", 4 } }); torn ("drive 2: bias", z, { { "zr2_bias", 0 } }, { { "zr2_bias", 1 } }); torn ("drive 2: high-pass", z, { { "zr2_hp", 20 } }, { { "zr2_hp", 600 } }); torn ("drive 2 off and on", z, { { "fx_on0", 1 } }, { { "fx_on0", 0 } });
    }
    if (K == 2)
    {
        const Settings d = on (fxDrive, { { "drive", 0.3f }, { "tone", 20000 } }); for (int k = 4; k <= 7; ++k) torn (fxn::drive[k], d, { { "drive_ext", 0 } }, { { "drive_ext", (float) k } });
        const Settings own = with (d, { { "drive_ext", 7 } }); torn ("the drawn curve redrawn while it sounds", own, curve2 ({ -1, 0.2f, 1 }), curve2 ({ -0.6f, -0.4f, 0.8f })); torn ("own curve to rectifier", own, { { "drive_ext", 7 } }, { { "drive_ext", 5 } });
    }
}
static const Knob kNewKnobs[] = { { "ffx_kind", 0, 14, true }, { "ffx_hz", 60, 12000, false }, { "ffx_res", 0, 1, false }, { "ffx_var", 0, 1, false }, { "ffx_drv", 0, 1, false }, { "ffx_mix", 0, 1, false }, { "util_hp", 20, 900, false }, { "util_lp", 300, 20000, false }, { "util_mono", 0, 400, false }, { "util_width", 0, 200, false }, { "util_pan", -1, 1, false }, { "util_flipl", 0, 1, true }, { "util_gain", -12, 6, false },
                                  { "zr2_type", 0, 4, true }, { "zr2_amt", 0, 1, false }, { "zr2_bias", 0, 1, false }, { "zr2_mix", 0, 1, false }, { "zr2_hp", 20, 900, false }, { "zr2_gain", -12, 6, false }, { "eqb_on", 0, 1, true }, { "eqb_b2_db", -12, 12, false }, { "eqb_b4_hz", 2000, 15000, false }, { "drive_ext", 0, 7, true }, { "drive_ext", 6, 7, true }, { "drive", 0, 1, false }, { "c2_y2", -1, 1, false }, { "c2_y1", -1, 1, false }, { "curve2_n", 2, 6, true },
                                  { "fx_slot1", 21, 25, true }, { "fx_slot2", 21, 25, true }, { "fx_band1", 0, 4, true }, { "fx_way1", 0, 2, true } };
template <int K> static void newBlocks()
{
    std::mt19937 rng (9100u + (unsigned) K); float most = 0; int rounds = 0; const std::vector<Ev> notes { { 0.0, 38, 100 }, { 0.03, 50, 90 }, { 0.15, 38, 0 }, { 0.17, 57, 110 }, { 0.3, 50, 0 } };
    for (int r = 0; r < 4; ++r, ++rounds)
    {
        // the last two rows of the matrix move filter, Var and drive 2
        Settings s = with (kNewSounds[(K + r) % 2], { { "m15_src", 1 }, { "m15_dst", 79 }, { "m15_amt", 0.4f }, { "m16_src", 2 }, { "m16_dst", (float) (r % 2 == 0 ? 83 : 80) }, { "m16_amt", 0.5f } }); for (auto& k : kNewKnobs) if (rng() % 2 == 0) s.push_back ({ k.id, pull (rng, k) });
        std::vector<std::pair<double, Settings>> turns; for (int t = 0; t < 24; ++t) { const auto& k = kNewKnobs[rng() % std::size (kNewKnobs)]; turns.push_back ({ 0.02 + 0.0153 * t, { { k.id, pull (rng, k) } } }); }
        const float d = blockMatters (s, kPlain, notes, turns, 0.42); if (d > most) most = d;
    }
    report (most == 0.0f, "new modules and curves: %d chance mixtures, 24 turns each while notes sound: blocks of 1, 17, 64 and 512 give the same bits (largest difference %.2g)", rounds, most);
}
static void heldNew()
{
    const std::vector<Under> list { { "filter to ring", { { "ffx_kind", (float) fkRing } } }, { "filter emptied", { { "fx_slot0", 0 } } }, { "drive 2 off", { { "zr2_type", 0 } } }, { "drive 2 to filter", { { "fx_slot1", (float) fxEq2 } } }, { "own curve", { { "drive_ext", 7 } } }, { "tool to the main way", { { "fx_way3", 0 } } }, { "program 0", {}, 0 }, { "program 61", {}, 61 } };
    const int hang = hanging (kNewSounds[1], list); report (hang == 0, "keys held while filter, drive 2, curve, tool or the program change all end when let go (%d of %d cases keep sounding)", hang, 2 * (int) list.size());
}
static void monoSwitch()
{
    auto wide = [] (int i, float& l, float& r) { l = 0.3f * (float) std::sin (0.031 * i); r = 0.3f * (float) std::sin (0.031 * i + 1.9); };
    auto run = [&] (int blk, bool offline, int onAt, Vec& l, Vec& r) { auto m = std::make_unique<MonoListen>(); m->prepare (48000.0); l.resize (96000); r.resize (96000); for (int i = 0; i < 96000; ++i) wide (i, l[(size_t) i], r[(size_t) i]); for (int at = 0; at < 96000; at += blk) { if (at >= onAt) m->on = true; m->process (l.data() + at, r.data() + at, std::min (blk, 96000 - at), offline); } return m->loss.load(); };
    Vec l, r, l2, r2, a, b; const float loss = run (480, false, 24000, l, r), loss2 = run (1, false, 24000, l2, r2); run (480, true, 24000, a, b); bool mid = true, before = true, off = true; for (int i = 0; i < 96000; ++i) { float x, y; wide (i, x, y); const size_t k = (size_t) i; before = before && (i >= 24000 || (l[k] == x && r[k] == y)); mid = mid && (i < 24600 || (l[k] == 0.5f * (x + y) && r[k] == l[k])); off = off && a[k] == x && b[k] == y; }
    const double want = 10 * std::log10 (std::pow (std::cos (0.95), 2)); report (mid && before && off && l == l2 && r == r2 && bend (l, 23900, 24700) < 1.2f * bend (l, 1000, 23000), "mono switch: untouched before, the middle on both sides after 10 ms, no click, nothing in a mixdown, the same bits in blocks of 1 and 480");
    report (std::abs (loss - loss2) < 0.01f, "mono meter: the reading depends on the block size by %.4f dB at most (it is only drawn, the sound does not know it)", std::abs (loss - loss2));
    MonoListen m; m.prepare (48000.0); Vec x (96000), y (96000), n (96000, 0.0f); for (int i = 0; i < 96000; ++i) wide (i, x[(size_t) i], y[(size_t) i]); for (int k = 0; k < 4; ++k) m.process (x.data(), y.data(), 96000, false); const float shown = m.loss; for (int i = 0; i < 96000; ++i) y[(size_t) i] = -x[(size_t) i]; for (int k = 0; k < 8; ++k) m.process (x.data(), y.data(), 96000, false); const float turned = m.loss; for (int k = 0; k < 16; ++k) { std::fill (n.begin(), n.end(), 0.0f); m.process (n.data(), n.data(), 96000, false); }
    report (std::abs (shown - want) < 0.05 && turned < -30 && m.loss == MonoListen::kNothing, "mono meter: %.2f dB for two sides 1.9 rad apart (calculated %.2f), %.0f dB when they cancel, empty in silence", shown, want, turned);
    // in the plugin: behind the limiter, not saved, off after loading
    auto p = make (with (kSteady, { { "unison", 3 }, { "detune", 20 }, { "spread", 1 } })); p->mono.on = true; const auto o = render (*p, { { 0.0, 57, 100 } }, 0.5, 512); float apart2 = 0; for (size_t i = 2400; i < o.l.size(); ++i) apart2 = std::max (apart2, std::abs (o.l[i] - o.r[i])); juce::MemoryBlock on, offState; p->getStateInformation (on); p->mono.on = false; p->getStateInformation (offState); p->mono.on = true; p->setStateInformation (on.getData(), (int) on.getSize());
    report (apart2 == 0.0f && on == offState && ! p->mono.on.load() && fxtest::rms (o.l, 4800, 24000) > 0.001, "mono in the plugin: both sides equal to the bit, the saved state does not know it, a loaded one switches it off");
}
static void newPictures()
{
    const Settings s = with (kNewSounds[0], { { "fx_slot4", (float) fxDrive2 }, { "zr2_type", 1 }, { "unison", 4 }, { "spread", 1 }, { "detune", 25 } }); bool there = true; std::string hit;
    for (int page : { 0, 1, 2, 3, 6, 11, 12, 15 })
    {
        Page g (s, page); g.p->mono.loss = page == 12 ? -7.5f : page == 0 ? -1.0f : -4.0f; auto* m = g.at ("mono"); if (m == nullptr || ! m->isVisible()) { there = false; continue; }
        const auto r = m->getBounds(); std::function<void (juce::Component&)> look = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (! k->isVisible() || k == m) continue; const auto b = m->getParentComponent()->getLocalArea (k, k->getLocalBounds()); if (k->getNumChildComponents() == 0 && b.intersects (r.reduced (2)) && b.getHeight() < 300) hit += " page " + std::to_string (page) + ": " + k->getComponentID().toStdString() + " " + b.toString().toStdString() + ";"; look (*k); } }; look (*m->getParentComponent());
        g.click ("mono"); there = there && g.p->mono.on.load(); g.shot (("mono_" + std::to_string (page)).c_str());
        if (page == 12) for (int k = 0; k < 5; ++k) { g.click ("fxTile" + juce::String (k)); g.p->mono.loss = -7.5f; g.shot (("fx5_" + std::to_string (k)).c_str()); }
    }
    report (there, "the switch \"Mono\" stands on every page and reacts to a click"); report (hit.empty(), "it covers no other control (%s)", hit.c_str());
}

// ------------------------------------------------ step 6: the templates with ways, the 12 presets "Welle 7"
static int wave7() { for (int k = 0; k < kNumFactoryPresets; ++k) if (std::string (kPresetCategories[kFactoryPresets[k].category]) == "Welle 7") return 3 + k; return -1; }
static int programOf (const char* name) { for (int k = 0; k < kNumFactoryPresets; ++k) if (std::string (kFactoryPresets[k].name) == name) return 3 + k; return -1; }
static Stereo fromProgram (int program, const Settings& s, const std::vector<Ev>& notes, double secs)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program); putAll (*p, { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 } }); putAll (*p, s); p->syncWavetable(); settle (*p); return render (*p, notes, secs, 512);
}
static double levelOf (const Stereo& o, double from, double to) { double e = 1e-15; const size_t a = (size_t) (from * 48000.0), b = std::min (o.l.size(), (size_t) (to * 48000.0)); for (size_t i = a; i < b; ++i) e += (double) o.l[i] * o.l[i] + (double) o.r[i] * o.r[i]; return 10.0 * std::log10 (e / (double) (2 * (b - a))); }
static Stereo minus (const Stereo& a, const Stereo& b) { Stereo d = a; for (size_t i = 0; i < d.l.size(); ++i) { d.l[i] -= b.l[i]; d.r[i] -= b.r[i]; } return d; }
static void wave7Rules()
{
    const int first = wave7(); int count = 0, plainOnes = 0, silent = 0, dead = 0; double worst = -200, side = 0, chord = -200, wheelLeast = 200; std::string at, sideAt, chordAt, wheelAt;
    for (int k = first - 3; k < kNumFactoryPresets; ++k)
    {
        const auto& fp = kFactoryPresets[k]; if (std::string (kPresetCategories[fp.category]) != "Welle 7") continue; ++count; const std::string n = fp.name, kind = n.substr (0, 3); const int key = kind == "BAS" ? 36 : 60;
        auto has = [&] (const char* id) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return 0.0f; };
        bool wheel = false, motion = false, moves = has ("flt_env_amt") > 0; for (int q = 1; q <= 16; ++q) { const auto id = "m" + std::to_string (q); const int src = (int) has ((id + "_src").c_str()); wheel |= src == 8; motion |= src == 10; moves |= src >= 2 && src != 8 && src != 9 && src != 10; } plainOnes += ! (wheel && motion && moves);
        auto peakOf = [] (const Stereo& o) { double x = 1e-10; for (size_t i = 0; i < o.l.size(); ++i) x = std::max ({ x, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) }); return 20.0 * std::log10 (x); };
        const std::vector<Ev> one { { 0.0, key, 110 }, { 3.0, key, 0 } }; const auto a = fromProgram (3 + k, { { "arp_on", 0 } }, one, 4.0); double l = 1e-12, r = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; }
        const double pk = peakOf (a), lr = std::abs (10.0 * std::log10 (l / r)); silent += pk < -40.0; if (pk > worst) { worst = pk; at = n; } if (lr > side) { side = lr; sideAt = n; }
        // the wheel: how much of the sound changes, as energy of the difference in loudness over 24 bands would hide a pure change of level, so level and spectrum are both looked at
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); double lev[2][24]; for (int up : { 0, 1 }) { p->setCurrentProgram (3 + k); putAll (*p, { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 }, { "arp_on", 0 } }); p->syncWavetable(); settle (*p); juce::AudioBuffer<float> b (2, 512); Vec x; for (int q = 0; q < 200; ++q) { juce::MidiBuffer m; if (q == 0) { m.addEvent (juce::MidiMessage::controllerEvent (1, 1, up * 127), 0); } if (q == 12) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 110), 0); p->processBlock (b, m); if (q >= 12) x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); }
            for (int band = 0; band < 24; ++band) { const double f = 40.0 * std::exp2 (band * 8.0 / 23.0), w = std::tan (kPi * f / 48000.0), q = 0.35, g = 1.0 / (1.0 + w * (w + q)); double s1 = 0, s2 = 0, e = 1e-9; for (float v : x) { const double v3 = v - s2, v1 = g * s1 + w * g * v3, v2 = s2 + w * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; e += v1 * v1; } lev[up][band] = 10.0 * std::log10 (e); } }
        double top = -200; for (int b = 0; b < 24; ++b) top = std::max ({ top, lev[0][b], lev[1][b] }); double moved = 0; for (int b = 0; b < 24; ++b) if (std::max (lev[0][b], lev[1][b]) > top - 30.0) moved = std::max (moved, std::abs (lev[1][b] - lev[0][b])); if (moved < wheelLeast) { wheelLeast = moved; wheelAt = n; }
        double cp = -200; if (key == 60) { cp = peakOf (fromProgram (3 + k, {}, { { 0.0, 48, 110 }, { 0.0, 55, 110 }, { 0.0, 60, 110 }, { 0.0, 64, 110 } }, 3.0)); if (cp > chord) { chord = cp; chordAt = n; } }
        // what the effects do: without the ways and the bands it is another sound
        const auto dry = fromProgram (3 + k, { { "arp_on", 0 }, { "way_a", 0 }, { "way_b", 0 }, { "sa_sum", 0 }, { "sb_sum", 0 }, { "sa_noise", 0 }, { "fx_on0", 0 }, { "fx_on1", 0 }, { "fx_on2", 0 }, { "fx_on3", 0 } }, one, 4.0); const double share = levelOf (minus (a, dry), 0.0, 4.0) - levelOf (dry, 0.0, 4.0); dead += share < -15.0;
        std::printf ("    %-24s peak %.1f dBFS, left/right %.2f dB, wheel moves a band by %.1f dB, effects %+.1f dB against the dry sound, four keys or arp %.1f dBFS\n", n.c_str(), pk, lr, moved, share, cp);
    }
    report (count == 12 && plainOnes == 0 && silent == 0, "presets \"Welle 7\": %d, %d without wheel, Motion or a movement of its own, %d silent", count, plainOnes, silent);
    report (dead == 0 && wheelLeast >= 3.0, "%d whose effects are hardly there; the wheel moves at least one strong band by %.1f dB or more (%s, goal 3)", dead, wheelLeast, wheelAt.c_str());
    report (worst <= -5.0 && side <= 1.5 && chord <= 0.0, "peak at most %.1f dBFS (%s, goal -5), left against right %.2f dB (%s, goal 1.5), four keys without the limiter %.1f dBFS (%s, goal 0)", worst, at.c_str(), side, sideAt.c_str(), chord, chordAt.c_str());
}
// The ghost beside "LED Nachtzug": the core is the old preset without its hall and echo, bit for bit, the way lies 5 dB below it
static void ghostWay()
{
    const int ghost = programOf ("LED Geisterzug"), train = programOf ("LED Nachtzug"); const std::vector<Ev> line { { 0.0, 60, 100 }, { 0.45, 60, 0 }, { 0.5, 63, 100 }, { 0.95, 63, 0 }, { 1.0, 67, 100 }, { 1.9, 67, 0 }, { 2.0, 65, 100 }, { 3.4, 65, 0 } };
    const auto whole = fromProgram (ghost, {}, line, 5.0), core = fromProgram (ghost, { { "way_a", 0 } }, line, 5.0);
    auto trimOf = [] (int program) { const auto& fp = kFactoryPresets[program - 3]; for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == "out_trim") return fp.params[q].v; return 0.0f; };
    const auto old = fromProgram (train, { { "reverb_mix", 0 }, { "echo_mix", 0 }, { "fx_on0", 0 }, { "out_trim", trimOf (ghost) } }, line, 5.0); float most = 0; for (size_t i = 0; i < core.l.size(); ++i) most = std::max ({ most, std::abs (core.l[i] - old.l[i]), std::abs (core.r[i] - old.r[i]) });
    const double below = levelOf (minus (whole, core), 0.0, 5.0) - levelOf (core, 0.0, 5.0); report (most < 1.0e-6f && std::abs (below + 5.0) <= 0.5, "the core is \"LED Nachtzug\" without hall and echo (difference %.2g), the ghost %+.1f dB against it (wanted -5)", most, below);
    auto silence = [&] (const Stereo& o) { return levelOf (o, 4.4, 5.0); }; report (silence (whole) > silence (core) + 20.0, "after the last note the ghost goes on alone (%.1f dB, core %.1f)", silence (whole), silence (core));
}
// The kicks: four on the floor at 120. The stroke stands free, the rumble comes up behind it, deep and in the middle
static void kicks()
{
    for (const char* name : { "BAS Kick Tunnelbau", "BAS Kick Walzwerk" })
    {
        std::vector<Ev> four; for (int k = 0; k < 8; ++k) { four.push_back ({ k * 0.5, 31, 110 }); four.push_back ({ k * 0.5 + 0.2, 31, 0 }); }
        const auto all = fromProgram (programOf (name), {}, four, 4.0), dry = fromProgram (programOf (name), { { "way_a", 0 }, { "sa_sum", 0 } }, four, 4.0), roll = minus (all, dry); double on = -200, off = -200, kick = -200;
        for (int k = 4; k < 8; ++k) { const double t = k * 0.5; on = std::max (on, levelOf (roll, t + 0.01, t + 0.07)); off = std::max (off, levelOf (roll, t + 0.25, t + 0.45)); kick = std::max (kick, levelOf (dry, t + 0.01, t + 0.07)); }
        double m = 1e-15, s = 1e-15, low = 1e-15, sum = 1e-15, z = 0, z2 = 0; const double c = 1.0 - std::exp (-2.0 * kPi * 200.0 / 48000.0); for (size_t i = 96000; i < roll.l.size(); ++i) { const double mid = 0.5 * (roll.l[i] + roll.r[i]), sd = 0.5 * (roll.l[i] - roll.r[i]); m += mid * mid; s += sd * sd; z += c * (mid - z); z2 += c * (z - z2); low += z2 * z2; sum += mid * mid; }
        report (on <= kick - 12.0 && off >= on + 6.0 && off >= kick - 16.0, "%s: under the stroke the rumble lies %.1f dB below the kick (goal -12), between the strokes it is %+.1f dB louder than there and %.1f dB below the kick", name, on - kick, off - on, off - kick);
        report (10 * std::log10 (s / m) < -30.0 && 10 * std::log10 (low / sum) > -6.0, "%s: the rumble is mono (sides %.0f dB) and deep (%.1f dB of it under 200 Hz)", name, 10 * std::log10 (s / m), 10 * std::log10 (low / sum));
    }
}
template <int Q> static void wave7Play()
{
    const int first = wave7(); float most = 0; int hang = 0, mute = 0; std::string at;
    for (int k = Q * 3; k < Q * 3 + 3; ++k)
    {
        const int program = first + k; const std::vector<Ev> song { { 0.0, 48, 100 }, { 0.021, 55, 90 }, { 0.053, 60, 110 }, { 0.31, 48, 0 }, { 0.35, 41, 100 } }; const float d = blockMatters ({}, {}, song, { { 0.1503, { { "macro_motion", 0.8f } } }, { 0.2507, { { "way_a", 0.3f }, { "fx_split", 900 } } } }, 0.45, program); if (d > most) { most = d; at = kFactoryPresets[program - 3].name; }
        for (int to : { 48, 283, first + (k + 5) % 12 })
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setCurrentProgram (program); p->syncWavetable(); juce::AudioBuffer<float> b (2, 256); auto play = [&] (juce::MidiBuffer m, int blocks) { float x = 0; for (int q = 0; q < blocks; ++q) { p->processBlock (b, m); m.clear(); x = std::max (x, b.getMagnitude (0, 256)); } return x; };
            auto keys = [] (bool down) { juce::MidiBuffer m; for (int q : { 48, 55, 60 }) m.addEvent (down ? juce::MidiMessage::noteOn (1, q, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, q), 0); return m; }; mute += play (keys (true), 60) < 0.002f; p->setCurrentProgram (to); p->syncWavetable(); play ({}, 40); play (keys (false), 1); play ({}, 5200); hang += play ({}, 20) > 1.0e-4f;
        }
    }
    report (most == 0.0f, "three presets with moving controls: largest difference between block sizes %.2g (%s)", most, at.c_str()); report (hang == 0 && mute == 0, "keys held over a change of preset, then let go: %d of 9 go on sounding, %d silent from the start", hang, mute);
}

// ------------------------------------------------ after the review: what nothing ends must end by itself
// One held note, let go after a second, then: is it silent (under -60 dBFS) a second after the tail that the plug-in reports? Returns the loudest sample in the half second after that.
static double afterTail (WTSynthProcessor& p, const Settings& later, double laterAt, double& tail)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; int at = 0; bool turned = false; tail = 0; double most = 0;
    for (int k = 0;; ++k)
    {
        const double t = at / 48000.0; m.clear(); if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
        if (! turned && laterAt >= 0 && t >= laterAt) { putAll (p, later); turned = true; }
        if (at <= 48000 && at + 512 > 48000) { m.addEvent (juce::MidiMessage::noteOff (1, 48), 48000 - at); tail = p.getTailLengthSeconds(); }
        p.processBlock (b, m); at += 512;
        if (tail > 0 && t > 2.0 + tail) most = std::max (most, (double) b.getMagnitude (0, b.getNumSamples()));
        if (tail > 0 && t > 2.5 + tail) return most;
    }
}
static void filterEnds()
{
    int on = 0, tried = 0; double most = 0; std::string which;
    for (int kind = 0; kind < wts::kNumFilterKinds; ++kind) for (float var : { 0.0f, 0.5f, 1.0f })
    {
        auto p = make (plugged ({ { 4, fxFilter, 0 } }, { { "ffx_kind", (float) kind }, { "ffx_res", 1 }, { "ffx_var", var }, { "ffx_hz", 800 }, { "ffx_mix", 1 } })); double tail = 0; const double left = afterTail (*p, {}, -1, tail); ++tried;
        if (left > 0.001) { ++on; if (left > most) { most = left; which = "kind " + std::to_string (kind) + " Var " + std::to_string (var).substr (0, 3); } }
    }
    report (on == 0, "the filter module at full resonance ends after the reported tail, all kinds (%d of %d still sound, loudest %.1f dB: %s)", on, tried, db (most + 1e-12), which.c_str());
}
static void spectralLetsGo()
{
    int on = 0; double most = 0;
    for (double when : { 0.03, 0.06, 0.09, 0.12 }) { auto p = make (plugged ({ { 4, fxSpectral, 0 } }, { { "specfx_mix", 0.6f }, { "specfx_when", 2 } })); double tail = 0; const double left = afterTail (*p, { { "specfx_when", 0 } }, when, tail); most = std::max (most, left); on += left > 0.001; }
    report (on == 0, "spectral: \"Wann\" turned to the hand shortly after a key leaves no picture standing (%d of 4 still sound, loudest %.1f dB)", on, db (most + 1e-12));
}

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { routing }, { carried }, { silentWhileOff },
                              { fmCorner }, { fmLate }, { fmAlias }, { fmSources }, { fmTorn }, { octave }, { narrower }, { soundEverywhere<0> }, { soundEverywhere<1> }, { soundEverywhere<2> }, { soundEverywhere<3> }, { voiceBlocks<0> }, { voiceBlocks<1> }, { voiceBlocks<2> }, { voiceBlocks<3> }, { heldVoice },
                              { wayImpulse }, { wayArrives }, { wayWet }, { waysEverywhere<0> }, { waysEverywhere<1> }, { waysEverywhere<2> }, { wayTorn }, { wayBlocks<0> }, { wayBlocks<1> }, { wayBlocks<2> }, { wayBlocks<3> }, { heldWays }, { wayTail },
                              { bandFlat }, { bandSub }, { bandWorks }, { bandsEverywhere<0> }, { bandsEverywhere<1> }, { bandTorn }, { bandBlocks<0> }, { bandBlocks<1> }, { bandBlocks<2> }, { bandBlocks<3> }, { heldBands }, { effectPage },
                              { curves }, { filterModule }, { toolModule }, { drive2Module }, { eq2Module }, { newEverywhere<0> }, { newEverywhere<1> }, { newTorn<0> }, { newTorn<1> }, { newTorn<2> }, { newBlocks<0> }, { newBlocks<1> }, { newBlocks<2> }, { newBlocks<3> }, { heldNew }, { monoSwitch }, { newPictures },
                              { wave7Rules }, { ghostWay }, { kicks }, { wave7Play<0> }, { wave7Play<1> }, { wave7Play<2> }, { wave7Play<3> }, { filterEnds }, { spectralLetsGo } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
