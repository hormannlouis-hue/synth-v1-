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
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumWaParams; int bad = 0, names = 0;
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
    report (bad == 0 && names == 0, "%d parameters at the very end, in the order of the plan, lists 8, 16 and 32 long (%d wrong, %d with a name twice)", kNumWaParams, bad, names);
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
    auto far = [] (const std::vector<double>& a, const std::vector<double>& b) { double e = 0, all = 0; for (size_t k = 10; k < 8000; ++k) { const double d = std::sqrt (a[k]) - std::sqrt (b[k]); e += d * d; all += a[k]; } return 10.0 * std::log10 (e / all + 1.0e-20); };
    const auto still = sum (moved (0, fsSine, 1)); double least = 0; for (int k = 0; k < kNumFmSources; ++k) { const double d = far (still, sum (moved (0.6f, k, 1, { { "osc2_semi", 7 } }))); least = std::min (least, d); std::printf ("    %s: %.1f dB off the still filter\n", wan::fm[k], d); } const double nothing = far (still, sum (moved (1.0e-4f, fsSine, 1)));
    report (least > nothing + 30.0 && least > -20.0, "every source moves the filter, oscillators 2 and 3 also with their level at 0 (the weakest %.1f dB off the still filter, a ten-thousandth of the depth %.1f)", least, nothing);
    // "Nur Modulator" takes the source out of the sound, so only its movement is left: the level knob must not matter
    const Settings sine2 { { "osc2_table", 1 }, { "osc2_pos", 0 }, { "way_o2", wyModOnly }, { "way_o1", wyBoth }, { "way_o3", wyBoth } }; const auto a = sum (moved (0.5f, fsOsc2, 1, with (sine2, { { "osc2_level", 0.0f } }))), b = sum (moved (0.5f, fsOsc2, 1, with (sine2, { { "osc2_level", 1.0f } }))), c = sum (moved (0.5f, fsSine, 1, sine2));
    report (far (a, b) < -40.0, "the level of oscillator 2 changes nothing in how it moves the filter (%.1f dB)", far (a, b)); std::printf ("    oscillator 2 as a sine against the sine of its own: %.1f dB\n", far (a, c));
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

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { routing }, { carried }, { silentWhileOff },
                              { fmCorner }, { fmLate }, { fmAlias }, { fmSources }, { fmTorn }, { octave }, { narrower }, { soundEverywhere<0> }, { soundEverywhere<1> }, { soundEverywhere<2> }, { soundEverywhere<3> }, { voiceBlocks<0> }, { voiceBlocks<1> }, { voiceBlocks<2> }, { voiceBlocks<3> }, { heldVoice } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
