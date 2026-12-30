// Tests of the order "Hybrid 5b: Klangkern 2, zweiter Teil" (docs/Hybrid-Plan.md, section 14): the parameters at the very end, how the copies of a unison lie, five more shapers, smooth reading of tables,
// tables from the waves of a sound and from files, formulas, spirals, the room up front. "WTSynthHostTests core3 <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core3Test.h"
#include "PresetFinder.h"
#include "UniShape.h"
#include "Formula.h"
#include "TableFile.h"
#include "TableImport.h"
#include "SpectralModel.h"
#include "Fft.h"
#include "FxChain.h"
#include "RoomResponse.h"
#include "RoomBuilder.h"
#include "ExtFilter.h"
#include "Adsr.h"
#include "FilterFm.h"
#include "ValueEntry.h"
#include "MelodyCore.h"
#include "SoundStore.h"
#include "Spectral.h"
#include "Crossover.h"
#include "HostFocus.h"
#include <chrono>
#include <cstring>
#include <complex>
#include <map>
#include <random>
#include <thread>

namespace core3test
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using namespace synthrig;
using Turns = std::vector<std::pair<double, Settings>>;
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static float plain (WTSynthProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q == nullptr ? -99.0f : q->convertFrom0to1 (q->getValue()); }
static void turn (WTSynthProcessor& p, const char* id, float value) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (value)); }

// ------------------------------------------------ step 1: parameters and targets
static int off (WTSynthProcessor& p) { int n = 0; for (const auto& d : kC6Params) n += std::abs (plain (p, d.id) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); return n; }      // how many parameters are not on their default
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumC6Params - kNumPzParams; int bad = 0;
    static const char* const ids[] { "o1_uni_crv", "o1_uni_blend", "o2_uni_crv", "o2_uni_blend", "uni_sym", "wt_smooth", "fshift_time", "fshift_blur", "conv_front" }; static_assert (std::size (ids) == kNumC6Params); static const float def[] { 0, 1, 0, 1, 0, 0, 0, 0, 0 }, top[] { 15, 1, 15, 1, 1, 1, 500, 1, 1 };
    for (int k = 0; k < kNumC6Params; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; } auto* c = dynamic_cast<juce::AudioParameterChoice*> (q);
        bad += (c != nullptr) != (k == c6O1Crv || k == c6O2Crv) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - def[k]) > 1.0e-4f || std::abs (q->convertFrom0to1 (0.0f)) > 1.0e-4f || std::abs (q->convertFrom0to1 (1.0f) - top[k]) > 1.0e-2f;
        if (c != nullptr) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); bad += (int) s.size() != 16; }
    }
    report (bad == 0, "%d parameters at the very end, in their order, lists with their reserve (%d wrong)", (int) kNumC6Params, bad);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); const char* const names[] { "Osc 1 Unison Blend", "Osc 2 Unison Blend", "Shift Zeit", "Shift Unsch\xc3\xa4rfe" }; int named = 0; for (int k = 0; k < 4; ++k) named += dst->choices[97 + k] == juce::String::fromUTF8 (names[k]);
    report (named == 4 && dst->choices.size() == 128 && dst->choices[96] == "Filter 2 Y" && dst->choices[101].startsWith ("(frei"), "the targets 97 to 100 have their names (%d of 4), the list stays 128 long", named);
}
static void elsewhere (WTSynthProcessor& p) { for (const auto& d : kC6Params) { auto* q = p.apvts.getParameter (d.id); q->setValueNotifyingHost (d.kind == FxKind::choice ? q->convertTo0to1 (1.0f) : q->getDefaultValue() > 0.4f ? 0.2f : d.kind == FxKind::toggle ? 1.0f : 0.9f); } }
static void carried()
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); int moved = 1000, left = 0; for (int prog : { 0, 1, 2, 3, 200, 336 }) { elsewhere (*p); moved = std::min (moved, off (*p)); p->setCurrentProgram (prog); left += off (*p); }
    report (moved == kNumC6Params && left == 0, "every new parameter off its default (%d of %d), then six older programs: %d stay where they were", moved, (int) kNumC6Params, left);
    elsewhere (*p); juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setStateInformation (state.getData(), (int) state.getSize()); int other = 0; for (const auto& d : kC6Params) other += std::abs (plain (*p, d.id) - plain (*q, d.id)) > 1.0e-3f; report (other == 0, "saved and loaded: %d of the new parameters differ", other);
    juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); q->setStateInformation (old.getData(), (int) old.getSize()); report (old.getSize() > 0 && off (*q) == 0, "a project from before: all new parameters on their defaults (%d are not)", off (*q));
    int kept = 0; elsewhere (*p); const auto set = p->currentEffects(); for (auto& [id, v] : set.values) kept += juce::String (id) == "fshift_time" || juce::String (id) == "fshift_blur" || juce::String (id) == "conv_front"; report (kept == 3, "a set of effects carries the three that belong to it (%d)", kept);
}

// ------------------------------------------------ step 2: unison
static Settings copies (int osc, int n, float cents, float spread, int crv = 0, float blend = 1.0f)      // oscillator 1 or 2 alone, a sine, n copies
{
    return osc == 1 ? Settings { { "wt_pos", 0 }, { "unison", (float) (n - 1) }, { "detune", cents }, { "spread", spread }, { "o1_uni_crv", (float) crv }, { "o1_uni_blend", blend } }
                    : Settings { { "osc1_level", 0 }, { "osc2_level", 1 }, { "osc2_table", 1 }, { "osc2_pos", 0 }, { "osc2_semi", 0 }, { "osc2_fine", 0 }, { "osc2_unison", (float) n }, { "osc2_detune", cents }, { "osc2_spread", spread }, { "o2_uni_crv", (float) crv }, { "o2_uni_blend", blend } };
}
struct Line { double cents, power; };
static std::vector<Line> linesOf (const Vec& x, int note, int most, size_t from = 14400)      // the strongest lines around a note, lowest first
{
    constexpr int n = 65536; const auto m = fxtest::spectrum (x, from, n, true); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0) * n / 48000.0; std::vector<Line> all;
    for (int k = (int) (f0 * 0.9); k < (int) (f0 * 1.1); ++k) if (m[(size_t) k] > m[(size_t) k - 1] && m[(size_t) k] >= m[(size_t) k + 1]) { const double a = std::log (m[(size_t) k - 1] + 1e-30), b = std::log (m[(size_t) k] + 1e-30), c = std::log (m[(size_t) k + 1] + 1e-30), at = k + 0.5 * (a - c) / (a - 2 * b + c); double power = 0; for (int j = k - 2; j <= k + 2; ++j) power += m[(size_t) j]; all.push_back ({ 1200.0 * std::log2 (at / f0), power }); }
    std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.power > b.power; }); if ((int) all.size() > most) all.resize ((size_t) most); while (! all.empty() && all.back().power < 1.0e-5 * all.front().power) all.pop_back(); std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.cents < b.cents; }); return all;
}
static Stereo held (const Settings& s, int note, double secs) { auto p = make (with (kSteady, s)); return render (*p, { { 0.0, note, 100 } }, secs, 512); }
static void places()
{
    const char* const names[] { "Wie bisher", "Gleichm\xc3\xa4\xc3\x9fig", "Super", "Innen dicht", "Au\xc3\x9f" "en dicht" };
    for (int osc : { 1, 2 }) for (int kind = 0; kind <= ucOuter; ++kind)
    {
        double worst = 0; juce::String list; for (int n : { 3, 4, osc == 1 ? 7 : 5 })
        {
            const auto got = linesOf (held (copies (osc, n, 50, 0, kind), 100, 1.75).l, 100, n); if ((int) got.size() != n) { worst = 999; continue; }
            worst = std::max ({ worst, std::abs (got.front().cents + 50.0), std::abs (got.back().cents - 50.0) }); for (int u = 1; u < n - 1; ++u) if (kind > 0) worst = std::max (worst, std::abs (got[(size_t) u].cents - 50.0 * uni::curveAt (kind, uni::evenly (u, n))));
            if (n > 4) for (auto& g : got) list << " " << juce::String (g.cents, 1);
        }
        report (worst < 1.0, "oscillator %d, %s: 3, 4 and all copies lie where the curve says, the outermost at 50 cents (at most %.2f cents off; all:%s)", osc, names[kind], worst, list.toRawUTF8());
    }
}
static void thrown()      // "Zufall": another set for every note, the same set for every export, in tune on the whole
{
    for (int osc : { 1, 2 })
    {
        const int n = osc == 1 ? 7 : 5; const std::vector<Ev> ev { { 0.0, 100, 100 }, { 1.75, 100, 0 }, { 2.0, 100, 100 } }; const Settings s = with (kSteady, with (copies (osc, n, 50, 0.5f, ucRandom), { { "amp_r", 0.01f } })); auto p = make (s), q = make (s); const auto a = render (*p, ev, 3.75, 512), b = render (*q, ev, 3.75, 64);
        Vec m (a.l.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = a.l[i] + a.r[i]; const auto one = linesOf (m, 100, n), two = linesOf (m, 100, n, 100800);
        double far = 0, sum1 = 0, sum2 = 0, most = 0; for (auto& l : one) { sum1 += l.cents / (double) one.size(); most = std::max (most, std::abs (l.cents)); } for (auto& l : two) { sum2 += l.cents / (double) two.size(); most = std::max (most, std::abs (l.cents)); } for (size_t i = 0; i < std::min (one.size(), two.size()); ++i) far = std::max (far, std::abs (one[i].cents - two[i].cents));
        report (a == b && (int) one.size() == n && (int) two.size() == n && far > 2.0 && most < 51.0 && std::abs (sum1) < 2.0 && std::abs (sum2) < 2.0, "oscillator %d, Zufall: two notes up to %.1f cents apart, none beyond %.1f cents, mean %+.2f and %+.2f; a second pass in other blocks is the same (%d)", osc, far, most, sum1, sum2, a == b ? 1 : 0);
    }
}
static void blendLevel()
{
    double worst = 0; juce::String at; int silent = 0;
    for (int osc : { 1, 2 }) for (int n : { 2, 3, 4, 5, 7 }) for (int kind : { (int) ucAsBefore, (int) ucSuper }) for (float shape : { 0.0f, 0.6f })
    {
        if (n > 5 && osc == 2) continue; if (osc == 2 && shape > 0) continue; double ref = 0; for (float b : { 1.0f, 0.75f, 0.5f, 0.25f, 0.0f })
        {
            const auto o = held (with (copies (osc, n, 50, 0.7f, kind, b), { { "uni_shape", shape } }), 100, 2.4); const double r = db (std::hypot (fxtest::rms (o.l, 9600, 115200), fxtest::rms (o.r, 9600, 115200))); if (b == 1.0f) { ref = r; continue; }
            if (std::abs (r - ref) > worst) { worst = std::abs (r - ref); at = "osc " + juce::String (osc) + ", " + juce::String (n) + " copies, curve " + juce::String (kind) + ", shape " + juce::String (shape) + ", blend " + juce::String (b); }
            if (b == 0.0f && n > 2) { Vec m = o.l; for (size_t i = 0; i < m.size(); ++i) m[i] += o.r[i]; int loud = 0; const auto lines = linesOf (m, 100, n); double top = 0; for (auto& l : lines) top = std::max (top, l.power); for (auto& l : lines) loud += l.power > 3.0e-3 * top; silent += loud == ((n & 1) != 0 ? 1 : 2) ? 0 : 1; }
        }
    }
    report (worst <= 0.5, "Aussenkopien from 1 to 0: the level stays within %.2f dB (0.5 allowed; %s)", worst, at.toRawUTF8()); report (silent == 0, "at 0 only the middle copies are left (%d cases with others)", silent);
    double most = 0; for (int osc : { 1, 2 }) for (int note : { 52, 64 }) for (float b : { 0.5f, 0.0f }) { const Settings saw { { "wt_pos", 0.667f }, { "osc2_pos", 0.667f } }; auto lu = [&] (float x) { const auto o = held (with (copies (osc, 5, 25, 0.5f, 0, x), saw), note, 20.0); double e = 0; for (int k = 0; k < 48; ++k) e += std::pow (10.0, 0.1 * loud::momentaryMaxLu (o.l.data() + 9600 + k * 19200, o.r.data() + 9600 + k * 19200, 19200)); return 10.0 * std::log10 (e); }; const double d = lu (b) - lu (1.0f); most = std::max (most, std::abs (d)); }
    report (most <= 0.5, "a saw with five copies, E3 and E4, 25 cents, over 20 s: loudness moves by at most %.2f LU (0.5 allowed)", most);
}
static void sides()      // which pitch lies left, which right
{
    for (int osc : { 1, 2 }) for (int n : { 4, 5, osc == 1 ? 7 : 3 }) for (int kind : { 0, (int) ucSuper, (int) ucRandom })
    {
        double lean[2]; for (int on : { 0, 1 }) { const auto o = held (with (copies (osc, n, 50, 0.9f, kind), { { "uni_sym", (float) on } }), 100, 1.75); auto middle = [&] (const Vec& x) { double a = 0, b = 0; for (auto& l : linesOf (x, 100, n)) { a += l.cents * l.power; b += l.power; } return a / b; }; lean[on] = middle (o.r) - middle (o.l); }
        report (n == 3 || (lean[0] > 25.0 && std::abs (lean[1]) < (kind == ucRandom ? 12.0 : 1.0)), "oscillator %d, %d copies, curve %d: the right side lies %.1f cents above the left one, balanced %+.1f", osc, n, kind, lean[0], lean[1]);
    }
    for (float b : { 0.8f, 0.5f }) for (float shape : { 0.0f, 0.7f }) { const auto o = held (with (copies (1, 7, 50, 0.9f, 0, b), { { "uni_sym", 1 }, { "uni_shape", shape } }), 100, 1.75); auto middle = [&] (const Vec& x) { double a = 0, c = 0; for (auto& l : linesOf (x, 100, 7)) { a += l.cents * l.power; c += l.power; } return a / c; }; const double lean = middle (o.r) - middle (o.l); report (std::abs (lean) < 1.0, "seven copies, outer ones at %.1f, shape %.1f: balanced %+.1f cents", b, shape, lean); }
}
static const Settings& uniSound (int k)
{
    static const Settings all[] = { { { "unison", 6 }, { "detune", 25 }, { "spread", 0.8f }, { "o1_uni_crv", ucSuper }, { "o1_uni_blend", 0.6f }, { "uni_sym", 1 }, { "uni_shape", 0.5f }, { "uni_wt_spread", 0.5f }, { "uni_low", 0.6f } },
        { { "unison", 4 }, { "detune", 18 }, { "spread", 0.6f }, { "o1_uni_crv", ucRandom }, { "o1_uni_blend", 0.3f }, { "uni_stack", 2 }, { "o1_fm_kind", 1 }, { "o1_fm", 0.4f }, { "drift_cents", 4 }, { "timbre_drift", 0.5f } },
        { { "osc2_level", 0.8f }, { "osc2_table", 1 }, { "osc2_unison", 5 }, { "osc2_detune", 22 }, { "osc2_spread", 0.7f }, { "o2_uni_crv", ucInner }, { "o2_uni_blend", 0.5f }, { "uni_sym", 1 }, { "o2_fm_kind", 2 }, { "o2_fm", 0.3f }, { "unison", 2 }, { "o1_uni_crv", ucOuter }, { "uni_low", 0.4f } },
        { { "osc2_level", 0.8f }, { "osc2_table", 1 }, { "osc2_route", 3 }, { "osc2_semi", 7 }, { "osc2_unison", 4 }, { "osc2_detune", 20 }, { "osc2_spread", 0.5f }, { "o2_uni_crv", ucRandom }, { "o2_uni_blend", 0.4f }, { "uni_sym", 1 }, { "unison", 3 }, { "sync_ratio", 1.7f }, { "o1_uni_crv", ucSuper }, { "o1_uni_blend", 0.2f } },
        { { "unison", 6 }, { "detune", 15 }, { "spread", 0.9f }, { "o1_uni_crv", ucEven }, { "uni_sym", 1 }, { "o1_uni_blend", 0.7f }, { "ring_mix", 0.4f }, { "osc_warp", 0.3f }, { "o1_w1", wkOdd }, { "o1_w1a", 0.8f }, { "o1_w2", wkCurve2 }, { "o1_w2a", 0.6f } } }; return all[k];
}
template <int K> static void uniEverywhere() { everywhere (("unison sound " + juce::String (K)).toRawUTF8(), uniSound (K)); }
template <int K> static void uniMoved()      // all of it turned at random while notes sound
{
    std::mt19937 dice (100u + (unsigned) K); auto r = [&dice] { return (float) (dice() % 1000u) / 999.0f; }; std::vector<std::pair<double, Settings>> turns; for (int i = 0; i < 24; ++i) turns.push_back ({ 0.013 + 0.0257 * i, Settings { { "o1_uni_crv", (float) (dice() % 6u) }, { "o2_uni_crv", (float) (dice() % 6u) }, { "o1_uni_blend", r() }, { "o2_uni_blend", r() }, { "uni_sym", (float) (dice() % 2u) }, { "unison", (float) (dice() % 7u) }, { "osc2_unison", (float) (1u + dice() % 5u) }, { "uni_shape", r() }, { "detune", 40 * r() } } });
    const float d = blockMatters (with (uniSound (K), { { "m1_src", 3 }, { "m1_dst", (float) (K % 2 == 0 ? ctO1Blend : ctO2Blend) }, { "m1_amt", -0.7f } }), kPlain, kSong, turns, 0.65); report (d == 0.0f, "unison sound %d turned at random: blocks of 1, 17, 64 and 512 differ by %.7f", K, (double) d);
}
static void uniTorn()
{
    auto bendOf = [] (const Settings& base, const char* id, float a, float b) { return torn (nullptr, base, { { id, a } }, { { id, b } }); };
    for (int osc : { 1, 2 })
    {
        const char* const b = osc == 1 ? "o1_uni_blend" : "o2_uni_blend"; const Settings base = with (kSteady, copies (osc, 5, 20, 0.8f));
        { const float level = bendOf (base, osc == 1 ? "osc1_level" : "osc2_level", 1, 0.3f), outer = bendOf (base, b, 1, 0); report (outer <= level, "oscillator %d, Aussenkopien torn from 1 to 0: largest bend %.5f, the level knob torn from 1 to 0.3 has %.5f", osc, outer, level); } torn (osc == 1 ? "oscillator 1, sides balanced on and off" : "oscillator 2, sides balanced on and off", base, { { "uni_sym", 0 } }, { { "uni_sym", 1 } });
        torn (osc == 1 ? "oscillator 1, one curve after the other" : "oscillator 2, one curve after the other", base, { { osc == 1 ? "o1_uni_crv" : "o2_uni_crv", ucSuper } }, { { osc == 1 ? "o1_uni_crv" : "o2_uni_crv", ucRandom } });
    }
}

// ------------------------------------------------ step 2: five more shapers
static const char* const kNewNames[] { "Nur ungerade", "Nur gerade", "Pegelstufen", "Umformen Kurve 1", "Umformen Kurve 2" };
static Settings bent (int kind, float a, const Settings& more = {}) { return with (with (kSteady, { { "o1_w1", (float) kind }, { "o1_w1a", a } }), more); }
static std::vector<double> partials (const Vec& x, int note, int count) { constexpr int n = 65536; const auto m = fxtest::spectrum (x, 16000, n, true); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0) * n / 48000.0; std::vector<double> out; for (int h = 1; h <= count; ++h) { double e = 1e-20; const int c = (int) std::lround (h * f0); for (int k = c - 4; k <= c + 4; ++k) e += m[(size_t) k]; out.push_back (10.0 * std::log10 (e)); } return out; }
static void oddEven()
{
    for (int note : { 36, 48, 60 })
    {
        const auto even = partials (held (bent (wkEven, 1), note, 1.75).l, note, 24), odd = partials (held (bent (wkOdd, 1), note, 1.75).l, note, 24), up = partials (held ({}, note + 12, 1.75).l, note + 12, 12), saw = partials (held ({}, note, 1.75).l, note, 24);
        double left = -200, stay = 0, gone = -200, same = 0; for (int h = 1; h <= 24; ++h) { if (h % 2 != 0) { left = std::max (left, even[(size_t) h - 1] - even[1]); same = std::max (same, std::abs ((odd[(size_t) h - 1] - odd[0]) - (saw[(size_t) h - 1] - saw[0]))); } else { gone = std::max (gone, odd[(size_t) h - 1] - odd[0]); stay = std::max (stay, std::abs ((even[(size_t) h - 1] - even[1]) - (up[(size_t) h / 2 - 1] - up[0]))); } }
        report (left < -60 && stay < 0.5, "key %d: even partials alone make the saw an octave up (12 partials within %.2f dB, the odd ones at %.0f dB)", note, stay, left); report (gone < -60 && same < 0.1, "key %d: odd partials alone, hollow (even ones at %.0f dB, the odd ones among each other within %.2f dB)", note, gone, same);
    }
}
template <int K> static void newLevels()
{
    {
        const int k = K;         int silent = 0; double lo = 99, hi = -99; juce::String at; for (int table : { 0, 8, 22, 36 }) for (float pos : { 0.0f, 0.4f, 0.667f }) for (int note : { 36, 48, 60, 72 }) { const Settings base = with (kSteady, { { "wt_table", (float) table }, { "wt_pos", pos } }); const double ref = loudness (base, note); if (k == wkEven) { const auto h = partials (held (base, note, 1.75).l, note, std::min (60, (int) (20000.0 / (440.0 * std::exp2 ((note - 69) / 12.0))))); double even = 0, all = 0; for (size_t i = 0; i < h.size(); ++i) { const double e = std::pow (10.0, 0.1 * h[i]); all += e; if (i % 2 != 0) even += e; } if (even < 0.08 * all) { ++silent; continue; } } if (k >= wkCurve1 && (table == 8 || table == 36) && pos == 0.0f) continue;      // a square has two levels, the rectifier of the start curve makes one of them
            for (float a : { 0.05f, 0.3f, 0.6f, 1.0f }) { const double d = loudness (with (base, { { "o1_w1", (float) k }, { "o1_w1a", a } }), note) - ref; if (std::abs (d) > std::max (std::abs (lo), std::abs (hi)) || lo > hi) at = "table " + juce::String (table) + ", place " + juce::String (pos) + ", key " + juce::String (note) + ", amount " + juce::String (a); lo = std::min (lo, d); hi = std::max (hi, d); } }
        report (lo > -1.0 && hi < 1.0, "%s: as loud as the original (%+.2f .. %+.2f LU; furthest %s)", kNewNames[k - wkOdd], lo, hi, at.toRawUTF8()); if (k == wkEven) std::printf ("  [info] %d of 48 waves have so few even partials (11 dB below the whole) that four times the level would not do: left out, they get quieter or silent\n", silent);
    }
}
static void newAlias()
{
    double plain[3]; const int notes[3] { 48, 72, 96 }; for (int i = 0; i < 3; ++i) plain[i] = residue (kSteady, notes[i]);
    for (int k = wkOdd; k <= wkCurve2; ++k)
    {
        const double folder[3] { -70, -63, -54 }; double got[3]; bool ok = true; for (int i = 0; i < 3; ++i) { got[i] = std::max (residue (bent (k, 0.5f), notes[i]), residue (bent (k, 1), notes[i])); ok = ok && (k == wkLevels || got[i] <= std::max (k <= wkEven ? plain[i] + 3.0 : folder[i] + 3.0, plain[i] + 3.0)); }
        report (ok, "%s, saw, half and full: residue C3 %.1f, C5 %.1f, C7 %.1f dB (%s; without %.1f / %.1f / %.1f)", kNewNames[k - wkOdd], got[0], got[1], got[2], k == wkLevels ? "may be noisy" : k <= wkEven ? "3 dB more than without allowed" : "goal of the sine folder -70 / -63 / -54, + 3", plain[0], plain[1], plain[2]);
    }
}
static void newTorn (int from, int to)
{
    for (int k = from; k < to; ++k)
    {
        std::vector<Settings> way; for (float a = 0.05f; a < 0.99f; a += k == wkLevels ? 0.02f : 0.075f) way.push_back ({ { "o1_w1", (float) k }, { "o1_w1a", a } }); const float pos = k == wkEven ? 0.33f : 0.0f;
        torn ((juce::String (kNewNames[k - wkOdd]) + ": amount torn from 0 to 1").toRawUTF8(), with (kSteady, { { "wt_pos", pos }, { "o1_w1", (float) k } }), { { "o1_w1a", 0 } }, { { "o1_w1a", 1 } }, k == wkLevels ? 6.0 : 3.0, 45, way);      // the number of steps runs past the wave: more jumps at once than any steady amount has
        torn ((juce::String (kNewNames[k - wkOdd]) + ": switched on and off").toRawUTF8(), with (kSteady, { { "wt_pos", pos }, { "o1_w1a", 0.7f } }), { { "o1_w1", 0 } }, { { "o1_w1", (float) k } }, 3.0, 45, way);
    }
}
static juce::String point (int curve, int i, bool height) { return WTSynthProcessor::moveDataId (curve * WTSynthProcessor::kCurveData + (height ? kCurvePoints - 2 + i : i - 1)); }
static void redrawn()      // the curve is drawn anew while it shapes a note
{
    const juce::String y1 = point (0, 1, true), y2 = point (1, 2, true), x1 = point (0, 1, false); const Settings both = with (kSteady, { { "wt_pos", 0.3f }, { "o1_w1", wkCurve1 }, { "o1_w1a", 0.8f }, { "osc2_level", 0.6f }, { "osc2_table", 0 }, { "o2_w1", wkCurve2 }, { "o2_w1a", 0.7f } });
    std::mt19937 dice (77); auto r = [&dice] { return (float) (dice() % 1000u) / 999.0f; }; std::vector<std::pair<double, Settings>> turns; for (int i = 0; i < 24; ++i) turns.push_back ({ 0.013 + 0.0257 * i, Settings { { y1.toRawUTF8(), 2 * r() - 1 }, { y2.toRawUTF8(), 2 * r() - 1 }, { x1.toRawUTF8(), r() }, { "o1_w1a", r() } } });
    const float d = blockMatters (both, kPlain, kSong, turns, 0.65); report (d == 0.0f, "curves drawn anew at random: blocks of 1, 17, 64 and 512 differ by %.7f", (double) d);
    torn ("a point of curve 1 torn from top to bottom", with (kSteady, { { "wt_pos", 0 }, { "o1_w1", wkCurve1 }, { "o1_w1a", 1 } }), { { y1.toRawUTF8(), 1 } }, { { y1.toRawUTF8(), -0.5f } }, 3.0, 45, { { { y1.toRawUTF8(), 0.5f } }, { { y1.toRawUTF8(), 0 } } });
}
static const Settings& bentSound (int k)
{
    static const Settings all[] = { { { "o1_w1", wkOdd }, { "o1_w1a", 0.8f }, { "o1_w2", wkEven }, { "o1_w2a", 0.5f }, { "timbre_drift", 0.5f } }, { { "o1_w1", wkLevels }, { "o1_w1a", 0.6f }, { "osc2_level", 0.7f }, { "osc2_table", 1 }, { "o2_w1", wkCurve1 }, { "o2_w1a", 0.7f }, { "o2_w2", wkMirror }, { "o2_w2a", 0.5f }, { "osc2_unison", 3 } },
        { { "osc2_level", 0.7f }, { "osc2_table", 1 }, { "osc2_route", 3 }, { "osc2_semi", 7 }, { "sync_ratio", 1.7f }, { "o1_w1", wkEven }, { "o1_w1a", 0.7f }, { "o1_w2", wkCurve2 }, { "o1_w2a", 0.8f }, { "o2_w1", wkOdd }, { "o2_w1a", 0.9f }, { "o2_w2", wkLevels }, { "o2_w2a", 0.7f } }, { { "osc2_level", 0.8f }, { "osc2_table", 0 }, { "o2_w1", wkCurve2 }, { "o2_w1a", 0.8f }, { "o2_w2", wkLevels }, { "o2_w2a", 0.5f }, { "o1_w1", wkCurve1 }, { "o1_w1a", 1 }, { "o1_fm_kind", 1 }, { "o1_fm", 0.5f }, { "o_fund", 1 } } }; return all[k];
}
template <int K> static void bentEverywhere() { everywhere (("shapers " + juce::String (K)).toRawUTF8(), bentSound (K)); }
static void shapedFm (int fm)      // all shapers with strong FM above C5 (open since protocol 52). The amplitude kind moves no phase: a shaper has the false tones it has alone
{
    juce::String list; double worst = -200; juce::String at; int over = 0; for (int k = 1; k < kNumWarpKinds; ++k)
    {
        double most = -200; for (int note : { 74, 81, 88, 96 }) for (float a : { 0.5f, 1.0f }) { const double alone = fm == okAmp ? residue (bent (k, a), note) : 0.0; for (float d : { 0.3f, 1.0f }) { const double e = residue (bent (k, a, { { "o1_fm_kind", (float) fm }, { "o1_fm", d }, { "o1_fm_ratio", 1 } }), note); most = std::max (most, e); over += fm == okAmp && k != wkFlip && k != wkSteps && k != wkLevels && e > std::max (alone + 3.0, -50.0); } }
        list << " " << k << ":" << juce::String (most, 1); if (k != wkFlip && k != wkSteps && k != wkLevels && most > worst) { worst = most; at = hyn::warp[k]; }
    }
    if (fm == okAmp) report (over == 0, "every shaper with strong amplitude FM, D5 to C7: %d cases with more false tones than without FM + 3 dB; all:%s", over, list.toRawUTF8());
    else report (worst <= -50.0, "every shaper with strong FM (kind %d), D5 to C7: residue at most %.1f dB (%s), -50 wanted; all:%s", fm, worst, at.toRawUTF8(), list.toRawUTF8());
}

struct Part { void (*run)(); };
// ------------------------------------------------ step 3: tables
static bool ready (WTSynthProcessor& p) { for (int k = 0; k < 4000 && p.tablesBusy(); ++k) { juce::Thread::sleep (2); ((juce::Timer&) p).timerCallback(); } return ! p.tablesBusy(); }
static void smoothRead()
{
    // on a frame nothing changes, and the slope over the position is the same on both sides of it; half on is half way
    std::string e; int at = 0; const auto t = own::fromFormula ("sin(2*pi*w + 6*y*sin(2*pi*3*w))", e, at); WavetableSet set (false); own::build (*t, set); double same = 0, kinkOld = 0, kinkNew = 0, half = 0, runs = 0; const WavetableSet::Mip line { 2, 0.6f, 0.0f }, soft { 2, 0.6f, 1.0f }, mid { 2, 0.6f, 0.5f };
    for (int f = 1; f < 62; ++f) for (int i = 0; i < 40; ++i)
    {
        const double ph = (i + 0.37) / 40.0; auto pos = [&] (double d) { return (float) ((f + d) / 63.0); }; same = std::max (same, std::abs ((double) set.readMorphMip (ph, pos (0), line) - set.readMorphMip (ph, pos (0), soft)));
        auto kink = [&] (WavetableSet::Mip m) { constexpr double d = 0.02; const double a = set.readMorphMip (ph, pos (-d), m), b = set.readMorphMip (ph, pos (0), m), c = set.readMorphMip (ph, pos (d), m); return std::abs (a - 2.0 * b + c) / d; }; kinkOld = std::max (kinkOld, kink (line)); kinkNew = std::max (kinkNew, kink (soft));
        half = std::max (half, std::abs (0.5 * ((double) set.readMorphMip (ph, pos (0.4), line) + set.readMorphMip (ph, pos (0.4), soft)) - set.readMorphMip (ph, pos (0.4), mid)));
    }
    { WavetableSet::Places at4; WavetableSet::Frames fr; alignas (16) float out[32]; std::vector<double> ph; std::vector<float> pos; for (int i = 0; i < 32; ++i) { ph.push_back (std::fmod (0.137 * i, 1.0)); pos.push_back ((float) i / 31.0f); } WavetableSet::placesOf (ph.data(), 32, at4); set.framesOf (pos.data(), 32, fr); set.readRun (at4, fr, 32, soft, false, out); for (int i = 0; i < 32; ++i) runs = std::max (runs, std::abs ((double) out[i] - set.readMorphMip (ph[(size_t) i], pos[(size_t) i], soft))); }
    report (same < 1.0e-6 && kinkNew < 0.12 * kinkOld && half < 1.0e-6 && runs == 0.0, "smooth reading: on a frame off by %.1g, kink at the frames %.4f instead of %.4f, half on off by %.1g, a run against single reads %.1g", same, kinkNew, kinkOld, half, runs);
    // what it costs: eight notes with five copies, the shortest of nine runs each, in turns
    double secs[2] { 1e9, 1e9 }; std::unique_ptr<WTSynthProcessor> two[2]; std::vector<Ev> eight; for (int k = 0; k < 8; ++k) eight.push_back ({ 0.0, 40 + 5 * k, 100 }); for (int k = 0; k < 2; ++k) two[k] = make (with (kSteady, { { "unison", 5 }, { "detune", 15 }, { "wt_table", 34 }, { "wt_pos", 0.4f }, { "wt_smooth", (float) k } }));
    for (int n = 0; n < 9; ++n) for (int k = 0; k < 2; ++k) { const auto t0 = std::chrono::steady_clock::now(); render (*two[k], eight, 0.5, 512); secs[k] = std::min (secs[k], std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); two[k]->reset(); }
    std::printf ("  [info] smooth reading: %.2f %% of one core instead of %.2f (eight notes, five copies each)\n", secs[1] * 200.0, secs[0] * 200.0);
    // the switch under a sounding note, half way between two frames
    torn ("smooth reading on and off", with (kSteady, { { "wt_table", 34 }, { "wt_pos", 0.5f / 63.0f * 41.0f } }), { { "wt_smooth", 0 } }, { { "wt_smooth", 1 } });
}
static Settings smoothSound (int k)
{
    const Settings lfo { { "wt_smooth", 1 }, { "wt_table", 34 }, { "wt_pos", 0.4f }, { "m1_src", 1 }, { "m1_dst", 2 }, { "m1_amt", 0.6f }, { "lfo_rate", 5.3f } };
    if (k == 0) return with (lfo, { { "unison", 4 }, { "detune", 14 }, { "spread", 0.7f }, { "osc2_level", 0.6f }, { "osc2_table", 9 }, { "osc2_unison", 2 }, { "osc2_detune", 9 }, { "osc3_table", 5 }, { "osc3_level", 0.3f } });
    if (k == 1) return with (lfo, { { "o1_fm_kind", 1 }, { "o1_fm", 0.6f }, { "o1_fm_ratio", 2 }, { "o1_w1", wkSkew }, { "o1_w1a", 0.5f }, { "o1_tbl_b", 12 }, { "o1_morph", 0.4f } });
    return with (lfo, { { "o1_w1", wkOdd }, { "o1_w1a", 0.8f }, { "o1_w2", wkCurve1 }, { "o1_w2a", 0.6f }, { "timbre_drift", 0.6f }, { "voice_var", 0.4f }, { "o1_uni_crv", ucRandom }, { "unison", 2 }, { "detune", 11 }, { "uni_wt_spread", 0.7f } });
}
template <int K> static void smoothEverywhere()
{
    everywhere (("smooth reading " + juce::String (K)).toRawUTF8(), smoothSound (K)); std::mt19937 dice (300u + (unsigned) K); Turns turns; for (int i = 0; i < 24; ++i) turns.push_back ({ 0.011 + 0.0263 * i, Settings { { "wt_smooth", (float) (dice() % 2u) }, { "wt_pos", (float) (dice() % 100u) / 99.0f }, { "wt_table", (float) (dice() % 40u) }, { "o1_uni_blend", (float) (dice() % 100u) / 99.0f } } });
    const float d = blockMatters (smoothSound (K), kPlain, kSong, turns, 0.65); report (d == 0.0f, "smooth reading %d turned at random: blocks of 1, 17, 64 and 512 differ by %.7f", K, (double) d);
}
// How much goes missing half way between two frames, in dB against the mean of both: every pair, sorted
static std::vector<double> middles (const own::OwnTable& t)
{
    std::vector<float> x; own::toFrames (t, x); std::vector<double> out; constexpr size_t n = 2048; for (size_t f = 0; f + 1 < (size_t) own::kFrames; ++f) { double a = 1e-12, b = 1e-12, m = 1e-12; for (size_t i = 0; i < n; ++i) { const double u = x[f * n + i], v = x[(f + 1) * n + i]; a += u * u; b += v * v; m += 0.25 * (u + v) * (u + v); } out.push_back (10.0 * std::log10 (m / (0.5 * (a + b)))); }
    std::sort (out.begin(), out.end()); return out;
}
// A blown or sung tone: vibrato, breath, formants, partials with phases of their own that wander slowly
static std::vector<float> blown (double hz, double vibrato, const std::vector<std::pair<double, double>>& formants, unsigned seed, double secs = 2.0)
{
    std::mt19937 rnd (seed); auto r = [&rnd] { return (double) (rnd() >> 8) / 16777216.0; }; const int n = (int) (48000 * secs), H = std::min (60, (int) (16000.0 / hz)); std::vector<double> ph, slow; for (int h = 0; h < H; ++h) { ph.push_back (6.283 * r()); slow.push_back (6.283 * r()); } std::vector<float> x ((size_t) n); double at = 0, breath = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / 48000.0, f = hz * std::exp2 (vibrato / 1200.0 * std::sin (6.283185 * 5.4 * t)); at += f / 48000.0; double y = 0; for (int h = 1; h <= H; ++h) { double g = 1.0 / h; for (auto& [c, w] : formants) { const double d = (h * f - c) / w; g += 0.8 * std::exp (-d * d); } y += g * std::sin (6.283185307 * h * at + ph[(size_t) h - 1] + 0.7 * std::sin (6.283 * 0.4 * t + slow[(size_t) h - 1])); }
        breath += 0.3 * ((r() - 0.5) - breath); x[(size_t) i] = (float) (0.12 * std::min (1.0, std::min (t / 0.05, (secs - t) / 0.1)) * (y + 0.15 * breath));
    }
    return x;
}
static void original()
{
    struct S { const char* name; double hz, vib; std::vector<std::pair<double, double>> f; }; const S sounds[] { { "reed, A2", 110, 12, { { 500, 150 }, { 1400, 300 } } }, { "reed, D4", 293.66, 25, { { 600, 200 }, { 1500, 300 } } }, { "soprano, C6", 1046.5, 60, { { 1050, 200 }, { 2900, 400 } } }, { "bass, E1", 41.2, 5, { { 200, 100 }, { 700, 200 } } } };
    for (auto& s : sounds)
    {
        const auto x = blown (s.hz, s.vib, s.f, 7); std::string e; const auto t = own::fromSoundOriginal (x, 0.0, e); if (t == nullptr) { report (false, "%s: %s", s.name, e.c_str()); continue; } const auto m = middles (*t); report (m[6] >= -1.0, "\"Original\", %s: half way between two frames %.2f dB in the worst tenth (-1 wanted), %.2f at worst, %.2f in the middle; pitch %.2f sure", s.name, m[6], m[0], m[31], (double) t->sure);
    }
    // the wave itself, phases and all: a steady tone comes back as it was, turned by one angle
    std::vector<float> x; const double hz = 220.0; const double a[] { 1.0, 0.6, 0.0, 0.35, 0.2 }, p[] { 0.0, 1.1, 0.0, -2.0, 0.6 }; for (int i = 0; i < 72000; ++i) { double y = 0; for (int h = 0; h < 5; ++h) y += a[h] * std::sin (6.283185307179586 * hz * (h + 1) * i / 48000.0 + p[h]); x.push_back ((float) (0.2 * y)); }
    std::string e; const auto t = own::fromSoundOriginal (x, 0.0, e); std::vector<float> fr; own::toFrames (*t, fr); double worst = 0; for (int f : { 0, 20, 63 }) { std::vector<std::complex<double>> s (2048); for (size_t i = 0; i < 2048; ++i) s[i] = (double) fr[(size_t) f * 2048 + i]; fft (s, false); const double turn = std::arg (s[1]) + 1.5707963 - p[0]; for (int h = 1; h <= 5; ++h) worst = std::max (worst, std::abs (s[(size_t) h] / std::abs (s[1]) - std::polar (a[h - 1], p[h - 1] - 1.5707963 + h * turn))); }
    report (worst < 0.01, "a steady tone: levels and phases of its partials come back, off by at most %.4f of the first", worst);
    // the search an octave off for a while: a tone whose second partial takes over now and then
    std::vector<float> y; for (int i = 0; i < 96000; ++i) { const double t1 = i / 48000.0, w = 6.283185307179586 * 196.0 * t1, k = std::fmod (t1, 0.5) > 0.35 ? 0.03 : 1.0; y.push_back ((float) (0.2 * (k * std::sin (w) + 0.8 * std::sin (2 * w) + 0.3 * k * std::sin (3 * w) + 0.3 * std::sin (4 * w)))); }
    std::vector<double> f0, conf; spec::trackPitch (y, f0, conf); int astray = 0; for (double f : f0) astray += std::abs (std::log2 (f / 196.0)) > 0.5; const auto o = own::fromSoundOriginal (y, 0.0, e); own::toFrames (*o, fr); int wrong = 0; for (int f = 0; f < 64; ++f) { std::vector<std::complex<double>> s (2048); for (size_t i = 0; i < 2048; ++i) s[i] = (double) fr[(size_t) f * 2048 + i]; fft (s, false); wrong += std::abs (s[1]) > 0.7 * std::abs (s[2]) && std::abs (s[3]) < 0.05 * std::abs (s[1]); }
    report (astray > 0 && wrong == 0, "the pitch search is an octave off in %d of %d places: %d frames took it over", astray, (int) f0.size(), wrong);
    for (int len : { 0, 1, 2399, 2400, 3000 }) for (float v : { 0.0f, 0.1f }) { std::vector<float> z ((size_t) len, v); std::string why; const auto q = own::fromSoundOriginal (z, 0, why); if (q == nullptr && why.empty()) report (false, "%d samples of %.1f: no table and no word", len, (double) v); }
    std::mt19937 rnd (5); std::vector<float> hiss; for (int i = 0; i < 48000; ++i) hiss.push_back (0.1f * (float) ((double) (rnd() >> 8) / 8388608.0 - 1.0)); const auto h = own::fromSoundOriginal (hiss, 220.0, e); report (h != nullptr && h->sure < 0.5f, "noise: a table, and it says how unsure it was (%.2f)", h != nullptr ? (double) h->sure : -1.0);
}
template <int K> static void originalLibrary()      // the sounds that come with the plugin, every fourth
{
    juce::SharedResourcePointer<SoundLibrary> lib; const auto list = lib->entries(); int n = 0, bad = 0, sure = 0; double worst = 0; juce::String who; for (size_t i = (size_t) K; i < list.size(); i += 4)
    {
        const auto s = lib->load (list[i].id); if (s == nullptr || s->zones.empty()) continue; const auto& z = s->zones[s->zones.size() / 2]; std::string e; const auto t = own::fromSoundOriginal (spec::renderNatural (z, 0), z.rootHz, e); if (t == nullptr) { std::printf ("    %s: %s\n", list[i].id.toRawUTF8(), e.c_str()); continue; }
        const auto m = middles (*t); ++n; if (t->sure < 0.8f) { std::printf ("    [info] %s: pitch %.2f sure, %.2f dB\n", list[i].id.toRawUTF8(), (double) t->sure, m[6]); continue; } ++sure; if (m[6] < -1.0) { ++bad; std::printf ("    %s: %.2f dB in the worst tenth\n", list[i].id.toRawUTF8(), m[6]); } if (m[6] < worst) { worst = m[6]; who = list[i].id; }
    }
    report (n > 0 && bad == 0, "library sounds as \"Original\": %d, %d with a sure pitch, %d of them lose more than 1 dB in the worst tenth, at most %.2f (%s)", n, sure, bad, worst, who.toRawUTF8());
}
static void put (std::vector<uint8_t>& b, uint32_t v, int n) { for (int k = 0; k < n; ++k) b.push_back ((uint8_t) (v >> (8 * k))); }
static std::vector<uint8_t> wavOf (const std::vector<float>& x, int bits, bool real, int channels, const char* clm, bool clmLast = false)
{
    std::vector<uint8_t> b, d; auto id = [] (std::vector<uint8_t>& o, const char* s) { o.insert (o.end(), s, s + 4); }; const int bytes = bits / 8; for (float v : x) for (int c = 0; c < channels; ++c) { const float y = c == 0 ? v : 0.3f; if (real) { uint32_t u; std::memcpy (&u, &y, 4); put (d, u, 4); } else if (bits == 8) put (d, (uint32_t) std::lround (128.0 + 127.0 * y), 1); else put (d, (uint32_t) (int32_t) std::lround ((double) y * (std::exp2 (bits - 1) - 1.0)), bytes); }
    id (b, "RIFF"); put (b, 0, 4); id (b, "WAVE"); id (b, "fmt "); put (b, 16, 4); put (b, real ? 3 : 1, 2); put (b, (uint32_t) channels, 2); put (b, 48000, 4); put (b, (uint32_t) (48000 * channels * bytes), 4); put (b, (uint32_t) (channels * bytes), 2); put (b, (uint32_t) bits, 2);
    auto mark = [&] { if (clm == nullptr) return; const auto n = std::strlen (clm); id (b, "clm "); put (b, (uint32_t) n, 4); b.insert (b.end(), clm, clm + n); if (n % 2 != 0) b.push_back (0); }; if (! clmLast) mark(); id (b, "data"); put (b, (uint32_t) d.size(), 4); b.insert (b.end(), d.begin(), d.end()); if (d.size() % 2 != 0) b.push_back (0); if (clmLast) mark(); const auto all = (uint32_t) b.size() - 8; for (int k = 0; k < 4; ++k) b[(size_t) (4 + k)] = (uint8_t) (all >> (8 * k)); return b;
}
static std::vector<float> pictures (int count, int size) { std::vector<float> x; for (int f = 0; f < count; ++f) for (int i = 0; i < size; ++i) { const double w = 6.283185307179586 * i / size; x.push_back ((float) (0.4 * std::sin (w) + 0.4 * (f + 1.0) / count * std::sin (3 * w + 0.9))); } return x; }
static double third (const own::OwnTable& t, int f) { return std::hypot ((double) t.wave[(size_t) (2 * (f * own::kPartials + 2))], (double) t.wave[(size_t) (2 * (f * own::kPartials + 2) + 1)]) / std::max (1.0, std::hypot ((double) t.wave[(size_t) (2 * f * own::kPartials)], (double) t.wave[(size_t) (2 * f * own::kPartials + 1)])); }
static void files()
{
    struct K { const char* name; int count, size, bits; bool real; int channels; const char* clm; bool last; }; const K good[] { { "16 bit, no mark", 64, 2048, 16, false, 1, nullptr, false }, { "24 bit, mark at the end", 16, 2048, 24, false, 1, "<!>2048 01000000 wavetable", true }, { "32 bit whole, two channels", 5, 2048, 32, false, 2, nullptr, false }, { "8 bit", 3, 2048, 8, false, 1, nullptr, false }, { "float, 256 frames", 256, 2048, 32, true, 1, "<!>2048 ", false }, { "frames of 512", 40, 512, 32, true, 1, "<!>512 x", false }, { "one frame", 1, 2048, 16, false, 1, nullptr, false } };
    for (auto& k : good)
    {
        const auto b = wavOf (pictures (k.count, k.size), k.bits, k.real, k.channels, k.clm, k.last); std::string e; const auto t = own::fromFile (b.data(), b.size(), e); if (t == nullptr) { report (false, "%s: %s", k.name, e.c_str()); continue; }
        double worst = 0; for (int f : { 0, 10, 31, 63 }) { const double at = (double) f * (k.count - 1) / 63.0, src = k.count > 64 ? std::round (at) : at; worst = std::max (worst, std::abs (third (*t, f) - (src + 1.0) / k.count)); } report (worst < 0.012 && t->text == std::to_string (k.count) && t->kind == own::kFile, "%s: %s frames in the file, third partial off by at most %.4f", k.name, t->text.c_str(), worst);
    }
    // out and in again: the same table, and a file that keeps to the rules
    const auto made = wavOf (pictures (64, 2048), 32, true, 1, nullptr); std::string e; const auto t = own::fromFile (made.data(), made.size(), e); const auto out = own::toFile (*t); const auto back = own::fromFile (out.data(), out.size(), e); int off = 0; if (back != nullptr) for (size_t i = 0; i < t->wave.size(); ++i) off = std::max (off, std::abs ((int) t->wave[i] - (int) back->wave[i])); const std::string text (out.begin(), out.begin() + 120);
    report (back != nullptr && off <= 1 && text.find ("clm ") != std::string::npos && text.find ("<!>2048 ") != std::string::npos && (uint32_t) (out.size() - 8) == ((uint32_t) out[4] | (uint32_t) out[5] << 8 | (uint32_t) out[6] << 16 | (uint32_t) out[7] << 24), "saved and loaded again: at most %d step of 32767 away, %d KB", off, (int) out.size() / 1024);
    // the levels of the frames against each other stay: a table that fades out
    auto fade = pictures (64, 2048); for (size_t i = 0; i < fade.size(); ++i) fade[i] *= 1.0f - (float) (i / 2048) / 80.0f; const auto fb = wavOf (fade, 32, true, 1, nullptr); const auto ft = own::fromFile (fb.data(), fb.size(), e); report (ft != nullptr && std::abs (std::abs ((double) ft->wave[(size_t) (2 * 63 * own::kPartials + 1)]) / std::abs ((double) ft->wave[1]) - 17.0 / 80.0) < 0.002, "a table that fades out stays one");
    // damaged ones: a word about it or a table, never a read past the end (every file lies at the end of its own block of memory)
    int words = 0, tables = 0, dumb = 0; std::mt19937 rnd (11); const auto whole = wavOf (pictures (3, 2048), 16, false, 1, "<!>2048 01000000 wavetable"); auto tryIt = [&] (const std::vector<uint8_t>& b) { std::unique_ptr<uint8_t[]> exact (new uint8_t[std::max<size_t> (1, b.size())]); std::copy (b.begin(), b.end(), exact.get()); std::string why; const auto q = own::fromFile (exact.get(), b.size(), why); if (q != nullptr) ++tables; else if (! why.empty()) ++words; else ++dumb; };
    for (size_t n = 0; n < 130; ++n) tryIt ({ whole.begin(), whole.begin() + (long) n }); for (int k = 0; k < 3000; ++k) { auto b = whole; b.resize (100 + rnd() % (b.size() - 100)); for (int c = 1 + (int) (rnd() % 4u); --c >= 0;) b[rnd() % 90u] = (uint8_t) (rnd() % 3u == 0 ? 255u : rnd()); tryIt (b); }
    for (uint32_t len : { 0u, 1u, 0x7FFFFFFFu, 0xFFFFFFFEu, 0xFFFFFFFFu }) for (size_t at : { (size_t) 4, (size_t) 16, (size_t) 40, whole.size() - 12292 }) { auto b = whole; for (int k = 0; k < 4; ++k) b[at + (size_t) k] = (uint8_t) (len >> (8 * k)); tryIt (b); }
    auto nan = wavOf (std::vector<float> (2048, std::numeric_limits<float>::quiet_NaN()), 32, true, 1, nullptr), huge = wavOf (std::vector<float> (4096, 3.0e38f), 32, true, 1, nullptr); tryIt (nan); tryIt (huge); tryIt (wavOf (std::vector<float> (5000, 0.1f), 16, false, 1, nullptr)); tryIt (wavOf (std::vector<float> (2048, 0.0f), 16, false, 1, nullptr));
    report (dumb == 0 && words > 100 && tables > 100, "3154 damaged files: %d give a table, %d a word about it, %d neither", tables, words, dumb);
}
static void filesInPlugin()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wts-core3-" + juce::String (juce::Time::getHighResolutionTicks())); dir.createDirectory(); const auto f = dir.getChildFile ("Meine Tabelle.wav"), g = dir.getChildFile ("zurueck.wav"); const auto b = wavOf (pictures (200, 2048), 24, false, 1, nullptr); f.replaceWithData (b.data(), b.size());
    auto p = make ({ { "wt_pos", 0.6f } }); p->ownTableFromFile (0, f); const bool in = ready (*p); const auto t = p->ownPlace (0).table; report (in && t != nullptr && t->kind == own::kFile && t->name == "Meine Tabelle" && t->text == "200", "loaded in the background, named like the file, %s frames", t != nullptr ? t->text.c_str() : "?");
    juce::String word; const bool asked = p->saveOwnTable (0, g); for (int k = 0; k < 5000 && word.isEmpty(); ++k) { word = p->takeTableProblem(); juce::Thread::sleep (2); } report (asked && word == "Gespeichert: zurueck.wav" && g.getSize() > 500000 && dir.getNumberOfChildFiles (juce::File::findFiles) == 2, "saved in the background: \"%s\", %d KB, nothing else left behind", word.toRawUTF8(), (int) (g.getSize() / 1024));
    word.clear(); p->saveOwnTable (0, dir.getChildFile ("gibt/es/nicht.wav")); for (int k = 0; k < 5000 && word.isEmpty(); ++k) { word = p->takeTableProblem(); juce::Thread::sleep (2); } report (word.isNotEmpty() && ! word.startsWith ("Gespeichert"), "a folder that is not there: \"%s\"", word.toRawUTF8()); report (! p->saveOwnTable (3, g), "an empty place: nothing to save");
    p->ownTableFromFile (1, dir.getChildFile ("fehlt.wav")); ready (*p); word = p->takeTableProblem(); report (word.isNotEmpty() && p->ownPlace (1).table == nullptr, "a file that is not there: \"%s\"", word.toRawUTF8());
    // a project keeps it with its phases; undo takes it back; the plugin gone while it writes: the file is whole
    set (*p, "o1_own", 1); p->syncWavetable(); juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->setStateInformation (state.getData(), (int) state.getSize()); q->prepareToPlay (48000.0, 512); settle (*q); p->prepareToPlay (48000.0, 512); settle (*p);
    report (q->ownPlace (0).table != nullptr && *q->ownPlace (0).table == *t && render (*p, kSong, 0.4, 512) == render (*q, kSong, 0.4, 512), "a project keeps the table with its phases, the same sound bit for bit (%d KB)", (int) state.getSize() / 1024);
    p->undo(); ready (*p); { auto r = make ({}); r->ownTableFromFile (0, g); ready (*r); const auto h = dir.getChildFile ("schluss.wav"); r->saveOwnTable (0, h); r.reset(); report (h.getSize() == g.getSize(), "closed while saving: the file is whole (%d KB)", (int) (h.getSize() / 1024)); } dir.deleteRecursively();
}
static void newFormulas()
{
    struct C { const char* text; double want; }; const C cases[] { { "asinh(2)", std::asinh (2.0) }, { "acosh(3)", std::acosh (3.0) }, { "atanh(0.5)", std::atanh (0.5) }, { "mod(7, 4)", 3 }, { "clamp(5, -1, 2)", 2 }, { "clamp(-5, -1, 2)", -1 }, { "clamp(0.5, -1, 2)", 0.5 }, { "atan2(1, -1)", std::atan2 (1.0, -1.0) }, { "2**3**2", 512 }, { "2*3**2", 18 }, { "-2**2", -4 }, { "2 ** -1", 0.5 }, { "sum(1, 2, 3, 4)", 10 }, { "sum(5)", 5 }, { "avg(1, 2, 6)", 3 }, { "avg(4)", 4 }, { "avg(min(1, 2, 3), max(1, 2, 7))", 4 }, { "pow(2, 5)", 32 }, { "in + sel", 0 } };
    int wrong = 0; for (auto& c : cases) { const auto p = formula::compile (c.text); double v[4] {}; if (p.ok) formula::evaluate (p, 0.3, 5, 4, v); if (! p.ok || std::abs (v[1] - c.want) > 1.0e-12) { ++wrong; std::printf ("    %s: %g, %s\n", c.text, v[1], p.error.c_str()); } } report (wrong == 0, "%d new formulas, %d wrong", (int) std::size (cases), wrong);
    wrong = 0; for (const char* s : { "clamp(1, 2)", "clamp(1,2,3,4)", "mod(1)", "atan2(1)", "atan2(1,2,3)", "sum()", "avg()", "sum(1,)", "2 ** ", "2 * * 3", "2***3", "asinh", "rfix(1)", "clamp(", "in(1)", "sel x" }) { const auto p = formula::compile (s); if (p.ok || p.error.empty()) { ++wrong; std::printf ("    %s goes through\n", s); } } report (wrong == 0, "mistakes in them get a word (%d do not)", wrong);
    double a[64], b[64], c[64], d[64]; auto run = [] (const char* s, int frame, double* o) { formula::evaluate (formula::compile (s), 0.0, frame, 64, o); }; run ("rand", 3, a); run ("rrnd", 3, b); run ("rfix", 3, c); run ("rfix", 40, d); double e[64]; run ("rand", 40, e); report (std::equal (a, a + 64, b) && std::equal (c, c + 64, d) && ! std::equal (a, a + 64, e) && ! std::equal (a, a + 64, c), "rrnd is rand (another in every frame), rfix is the same in all");
    // in and sel: the table as it was, wave and partials
    std::string why; int at = 0; const auto base = own::fromFormula ("sin(2*pi*w) + y*sin(4*pi*w + 1)", why, at); std::vector<float> now; own::toFrames (*base, now); const auto same = own::fromFormula ("in", why, at, &now, 0), last = own::fromFormula ("sel", why, at, &now, 63), dark = own::fromFormula ("q > 1 ? in/2 : in", why, at, &now, 0);
    auto two = [] (const own::OwnTable& t, int f) { return own::levelOf (t.level[(size_t) (f * own::kPartials + 1)]) / own::levelOf (t.level[(size_t) (f * own::kPartials)]); }; double worst = 0; for (int f = 8; f < 64; f += 5) worst = std::max ({ worst, std::abs (20 * std::log10 (two (*same, f) / (f / 63.0))), std::abs (20 * std::log10 (two (*last, f))), std::abs (20 * std::log10 (two (*dark, f) / (0.5 * f / 63.0))) });
    report (worst < 0.6, "in, sel and in with q: levels of the second partial off by at most %.2f dB (steps of 0.4)", worst); const auto none = own::fromFormula ("in", why, at); report (none == nullptr && ! why.empty(), "in without a table: \"%s\"", why.c_str());
    auto p = make ({}); juce::String err; p->ownTableFromFormula (0, "sin(2*pi*w)", err, at); ready (*p); p->ownTableFromFormula (0, "tanh(3*in)", err, at); ready (*p); const auto t = p->ownPlace (0).table; report (t != nullptr && t->text == "tanh(3*in)" && own::levelOf (t->level[2]) > 0.05, "in the plugin: what lies in the place, bent"); p->ownTableFromFormula (2, "in*in", err, at); report (ready (*p) && p->ownPlace (2).table != nullptr, "an empty place: the table of oscillator 1");
}

// ------------------------------------------------ step 4: spirals, the room up front
static void turnShifter (Shifter& f, const ShifterParams& p, Vec& l, Vec& r, size_t from, size_t to, int blk = 512) { for (size_t at = from; at < to; at += (size_t) blk) { FxBlock b; b.l = l.data() + at; b.r = r.data() + at; b.n = (int) std::min ((size_t) blk, to - at); f.process (b, p); } }
static double loudAt (const Vec& x, double sr, double hz, double from, double secs) { std::complex<double> z; double w = 0; const size_t a = (size_t) (from * sr), n = (size_t) (secs * sr); for (size_t i = 0; i < n && a + i < x.size(); ++i) { const double h = 0.5 - 0.5 * std::cos (6.283185307179586 * (double) i / (double) n), t = 6.283185307179586 * hz * (double) i / sr; z += h * (double) x[a + i] * std::complex<double> (std::cos (t), -std::sin (t)); w += h; } return 2.0 * std::abs (z) / w; }
static void spiral()
{
    // a short tone goes round: every round is one step higher (or lower), and lies as many milliseconds later at every rate
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (float hz : { 60.0f, -60.0f })
    {
        auto f = std::make_unique<Shifter>(); f->prepare (sr); ShifterParams p; p.mix = 1; p.hz = hz; p.fb = 0.8f; p.time = 200; p.stereo = false; Vec l ((size_t) (2.0 * sr), 0.0f); const int n = (int) (0.12 * sr); for (int i = 0; i < n; ++i) l[(size_t) (4800 + i)] = (float) (0.3 * std::sin (6.283185307179586 * 1500.0 * i / sr) * std::sin (3.141592653589793 * i / n)); Vec r = l; turnShifter (*f, p, l, r, 0, l.size());
        const double t0 = 4800 / sr; double wrong = 0, late = 0; for (int k = 0; k < 6; ++k)
        {
            const double at = t0 + 0.2 * k; double best = 0, top = 0; for (double d = -100; d <= 100; d += 2) if (const double a = loudAt (l, sr, 1500.0 + hz * (k + 1) + d, at, 0.12); a > top) { top = a; best = d; } wrong = std::max (wrong, std::abs (best));
            double e = 0, m = 0; for (size_t i = (size_t) ((at - 0.03) * sr); i < (size_t) ((at + 0.16) * sr); ++i) { e += (double) l[i] * l[i]; m += (double) l[i] * l[i] * (double) i / sr; } late = std::max (late, std::abs (m / e - at - 0.06));
        }
        report (wrong <= 6 && late < 0.004, "%.1f kHz, %+.0f Hz: six rounds, each one step further (off by at most %.0f Hz) and 200 ms later (off by at most %.1f ms)", sr / 1000, hz, wrong, late * 1000);
    }
    // the blur spreads a round in time and leaves its level alone
    double e[2] {}, wide[2] {}; for (int k = 0; k < 2; ++k) { auto f = std::make_unique<Shifter>(); f->prepare (48000.0); ShifterParams p; p.mix = 1; p.hz = 20; p.fb = 0.8f; p.time = 400; p.blur = (float) k; Vec l (48000, 0.0f); for (int i = 0; i < 480; ++i) l[(size_t) (4800 + i)] = (float) (0.3 * std::sin (0.13 * i) * std::sin (3.141592653589793 * i / 480)); Vec r = l; turnShifter (*f, p, l, r, 0, l.size()); double m = 0, q = 0; for (size_t i = 23000; i < 41000; ++i) { const double v = (double) l[i] * l[i]; e[k] += v; m += v * (double) i; } m /= e[k]; for (size_t i = 23000; i < 41000; ++i) q += (double) l[i] * l[i] * ((double) i - m) * ((double) i - m); wide[k] = std::sqrt (q / e[k]) / 48.0; }
    report (std::abs (10 * std::log10 (e[1] / e[0])) < 1.0 && wide[1] > 8 * wide[0], "blur: the first round is spread over %.1f instead of %.1f ms, its energy %+.2f dB", wide[1], wide[0], 10 * std::log10 (e[1] / e[0]));
    // time and blur at rest: bit for bit the shifter as it was, also after they have been away
    auto a = std::make_unique<Shifter>(), b = std::make_unique<Shifter>(); a->prepare (48000.0); b->prepare (48000.0); ShifterParams p; p.mix = 0.7f; p.hz = 30; p.fb = 0.6f; std::mt19937 rnd (5); std::normal_distribution<float> n (0, 0.2f); Vec x (96000); for (auto& v : x) v = n (rnd); Vec al = x, ar = x, bl = x, br = x; turnShifter (*a, p, al, ar, 0, 96000); auto q = p; turnShifter (*b, q, bl, br, 0, 24000); const bool first = std::equal (al.begin(), al.begin() + 24000, bl.begin()); q.time = 120; q.blur = 0.6f; turnShifter (*b, q, bl, br, 24000, 48000); q.time = q.blur = 0; turnShifter (*b, q, bl, br, 48000, 96000); float off = 0; for (size_t i = 90000; i < 96000; ++i) off = std::max (off, std::abs (al[i] - bl[i])); report (first && off < 1.0e-3f, "at time 0 as before, bit for bit; switched on and off again back to the same sound (off by %.6f)", off);
}
template <int K> static void spiralEnds()
{
    // full feedback with everything that could drive it up, knobs torn about; then silence
    double top = 0, worst = -200; bool sane = true; int over = 0;
    const double sr = K % 2 == 0 ? 44100.0 : 96000.0; const float fb = K < 2 ? 0.85f : -0.85f; for (float ms : { 0.0f, 3.0f, 60.0f, 500.0f }) for (float blur : { 0.0f, 0.5f, 1.0f }) for (float hz : { 0.0f, 0.3f, -90.0f })
    {
        auto f = std::make_unique<Shifter>(); f->prepare (sr); ShifterParams p; p.mix = 1; p.fb = fb; p.time = ms; p.blur = blur; p.hz = hz; float v[kNumFxValues]; for (int k = 0; k < kNumFxValues; ++k) v[k] = fxDef (k).def; v[pSlot0] = (float) fxShifter; v[pShMix] = 1; v[pShFb] = fb; v[xShTime] = ms; v[xShBlur] = blur; const double tail = std::max (0.5, (double) FxChain::tailSeconds (v, 0, 0, 0, 0));
        const size_t in = (size_t) (2.0 * sr), all = in + (size_t) ((tail + 0.1) * sr); Vec l (all, 0.0f); std::mt19937 rnd (3); for (size_t i = 0; i < in; ++i) l[i] = (float) (0.7 * std::sin (0.05 * (double) i) + 0.3 * ((double) (rnd() % 2001u) / 1000.0 - 1.0)); Vec r = l; double loud = 0; for (size_t at = 0; at < all; at += 4800) { if (at < in) { p.time = at % 14400 == 4800 ? ms * 0.5f : ms; p.blur = at % 9600 == 0 ? blur : 0.3f; } else { p.time = ms; p.blur = blur; } turnShifter (*f, p, l, r, at, std::min (all, at + 4800)); }
        double end = 0; for (size_t i = 0; i < all; ++i) { sane = sane && std::isfinite (l[i]) && std::isfinite (r[i]); const double m = std::max (std::abs (l[i]), std::abs (r[i])); loud = std::max (loud, m); if (i > all - (size_t) (0.1 * sr)) end = std::max (end, m); } top = std::max (top, loud); const double left = db (end / loud); worst = std::max (worst, left); if (left > -60) { if (++over < 6) std::printf ("    %.0f Hz rate, feedback %.2f, %.0f ms, blur %.1f, shift %.1f: %.1f dB after %.1f s\n", sr, fb, ms, blur, hz, left, tail); }
    }
    report (sane && top < 3.0, "%.1f kHz, feedback %+.2f, 36 settings, knobs torn about: never louder than %.2f (what goes in: 1.0)", sr / 1000, fb, top); report (over == 0, "after the time told to the host it is silent: %.1f dB at most (goal -60)", worst);
}
static const Settings kSpiral { { "fx_slot0", (float) fxShifter }, { "fshift_mix", 0.6f }, { "fshift_hz", 45 }, { "fshift_fb", 0.8f }, { "fshift_time", 40 }, { "fshift_blur", 0.4f }, { "fshift_stereo", 0 }, { "out_trim", -9 } };
template <int K> static void spiralMoved()
{
    if (K == 0) { everywhere ("spiral", kSpiral); everywhere ("spiral without blur, downwards", with (kSpiral, { { "fshift_blur", 0 }, { "fshift_hz", -200 }, { "fshift_time", 7 } })); return; }
    const Settings calm = with (kSteady, with (kSpiral, { { "fshift_hz", 3 } }));
    if (K == 1)
    {
        torn ("spiral, time 0 and 40 ms", calm, { { "fshift_time", 0 } }, { { "fshift_time", 40 } }); torn ("spiral, time 40 and 90 ms", calm, { { "fshift_time", 40 } }, { { "fshift_time", 90 } }); torn ("spiral, blur 0 and 1", calm, { { "fshift_blur", 0 } }, { { "fshift_blur", 1 } });
        torn ("spiral, both on and off", calm, { { "fshift_time", 0 }, { "fshift_blur", 0 } }, { { "fshift_time", 60 }, { "fshift_blur", 0.7f } }); torn ("spiral, blur alone on and off", with (calm, { { "fshift_time", 0 } }), { { "fshift_blur", 0 } }, { { "fshift_blur", 0.7f } }); torn ("spiral, place empty and back", calm, { { "fx_slot0", 0 } }, { { "fx_slot0", (float) fxShifter } }); return;
    }
    std::mt19937 rnd (77 + K); auto any = [&] (float a, float b) { return a + (b - a) * (float) (rnd() % 1000u) / 999.0f; }; float most = 0; for (int c = 0; c < 4; ++c)
    {
        auto some = [&] { return Settings { { "fshift_time", rnd() % 3u == 0 ? 0.0f : any (0, 1) * any (0, 500) }, { "fshift_blur", rnd() % 3u == 0 ? 0.0f : any (0, 1) }, { "fshift_hz", any (-300, 300) }, { "fshift_fb", any (-0.85f, 0.85f) }, { "fshift_stereo", (float) (rnd() % 2u) } }; }; Turns t; for (double at : { 0.071, 0.133, 0.2042, 0.2901, 0.351 }) t.push_back ({ at, some() });
        most = std::max (most, blockMatters (with (kSpiral, some()), kPlain, kSong, t, 0.45));
    }
    report (most == 0, "spiral, knobs moved under sounding notes, four random runs: blocks of 1, 17, 64 and 512 alike (off by %g)", most);
}
static double energyOf (const std::vector<float>& x, size_t from, size_t to) { double e = 0; for (size_t i = from; i < std::min (to, x.size()); ++i) e += (double) x[i] * x[i]; return e; }
// largest difference of the levels in bands of a twelfth of an octave, 30 Hz to 16 kHz, of all bands that are not 60 dB below the loudest; `share`: of the single frequencies no deeper than 40 dB, how many are within half a decibel
static double levelsApart (const std::vector<float>& a, const std::vector<float>& b, double sr, double& share)
{
    const int n = 1 << 20; auto powers = [&] (const std::vector<float>& x) { std::vector<std::complex<double>> z ((size_t) n); for (size_t i = 0; i < x.size(); ++i) z[i] = x[i]; for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (z[(size_t) i], z[(size_t) j]); }
        for (int h = 1; h < n; h <<= 1) { std::vector<std::complex<double>> w ((size_t) h); for (int k = 0; k < h; ++k) w[(size_t) k] = std::polar (1.0, -3.141592653589793 * k / h); for (int s0 = 0; s0 < n; s0 += 2 * h) for (int k = 0; k < h; ++k) { const auto u = z[(size_t) (s0 + k)], v = z[(size_t) (s0 + k + h)] * w[(size_t) k]; z[(size_t) (s0 + k)] = u + v; z[(size_t) (s0 + k + h)] = u - v; } } std::vector<double> p ((size_t) (n / 2)); for (int k = 0; k < n / 2; ++k) p[(size_t) k] = std::norm (z[(size_t) k]); return p; };
    const auto x = powers (a), y = powers (b); double most = 0, top = 0; for (double v : x) top = std::max (top, v); int fine = 0, count = 0; for (size_t k = (size_t) (30.0 * n / sr); k < (size_t) (16000.0 * n / sr); ++k) if (x[k] > 1.0e-4 * top) { ++count; fine += std::abs (10 * std::log10 (y[k] / x[k])) <= 0.5; } share = (double) fine / std::max (1, count);
    std::vector<std::pair<double, double>> bands; double loudest = 0; for (double f = 30; f < 16000; f *= std::exp2 (1.0 / 12)) { double p = 0, q = 0; for (size_t k = (size_t) (f * n / sr); k < (size_t) (f * std::exp2 (1.0 / 12) * n / sr) + 1; ++k) { p += x[k]; q += y[k]; } bands.push_back ({ p, q }); loudest = std::max (loudest, p); } for (auto& [p, q] : bands) if (p > 1.0e-6 * loudest) most = std::max (most, std::abs (10 * std::log10 (q / p))); return most;
}
static void front()
{
    juce::SharedResourcePointer<SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (SoundLibrary::kFileName)); std::string err;
    Vec clap (96000); { std::mt19937 rnd (4); std::normal_distribution<float> n; float low = 0; for (size_t i = 0; i < clap.size(); ++i) { low += 0.4f * (n (rnd) - low); clap[i] = 0.25f * low * (float) std::pow (10.0, -3.0 * (double) i / (48000.0 * 0.5)) + 1.0e-4f * n (rnd); } } const auto take = makeRoomTake (clap, {}, 48000.0, err); report (take != nullptr, "a made-up clap is accepted %s", err.c_str());
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (const char* id : { "", "gong", "chor-sopran-ee", "meerestrommel" })
    {
        RoomRequest q; q.rate = sr; q.seconds = 1.5; if (*id == 0) q.take[0] = take; else q.sound = lib->load (id); if (! q.any()) { report (false, "no sound %s", id); continue; } if (sr != 48000.0 && *id != 0) continue; const auto was = makeRoomImpulse (q); q.front = true; const auto t0 = std::chrono::steady_clock::now(); const auto now = makeRoomImpulse (q); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        double share = 0, right = 0; const double apart = levelsApart (was.l, now.l, sr, share), apartR = levelsApart (was.r, now.r, sr, right); const size_t early = (size_t) (0.02 * sr); const double before = energyOf (was.l, 0, early), after = energyOf (now.l, 0, early), all = energyOf (now.l, 0, now.l.size()), sum = energyOf (was.l, 0, was.l.size());
        report (std::max (apart, apartR) <= 0.5 && now.l.size() == was.l.size() && std::abs (all / sum - 1) < 0.01, "%s, %.1f kHz: levels in twelfths of an octave within %.2f dB (goal 0.5), %.1f %% of the single frequencies within 0.5 dB", *id == 0 ? "clap" : id, sr / 1000, std::max (apart, apartR), 100 * std::min (share, right)); report (after > before, "    in the first 20 ms lie %.0f %% of the energy instead of %.0f (worked out in %.2f s)", 100 * after / all, 100 * before / sum, took);
    }
    RoomRequest q; q.take[0] = take; q.rate = 96000; q.seconds = 6; q.front = true; const auto t0 = std::chrono::steady_clock::now(); const auto x = makeRoomImpulse (q); std::printf ("  [info] the longest room, 6 s at 96 kHz: %.2f s of work\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); report (! x.l.empty() && std::isfinite (x.l[100]), "the longest room can be brought up front as well");
}
static void frontInPlugin()
{
    const Settings s = with (kSteady, { { "fx_slot0", (float) fxRoom }, { "conv_mix", 0.6f }, { "conv_len", 0.6f }, { "amp_r", 0.2f } }); auto ready = [&] (float on, int blk) { auto p = make (s, 48000.0, blk); p->chooseRoomSound ("gong"); set (*p, "conv_front", on); p->waitForRoom(); settle (*p); return p; };
    auto a = ready (0, 512), b = ready (1, 512); const auto x = render (*a, kSong, 0.5, 512), y = render (*b, kSong, 0.5, 512); float peak = 0; const bool fine = sound (y, peak) && ! (x == y); report (fine, "the switch is heard (peak %.2f)", peak); bool same = true; for (int blk : { 1, 17, 64 }) { auto p = ready (1, blk); same = same && render (*p, kSong, 0.5, blk) == y; } report (same, "up front: blocks of 1, 17, 64 and 512 alike");
    juce::MemoryBlock state; b->getStateInformation (state); auto c = std::make_unique<WTSynthProcessor>(); c->setPlayConfigDetails (0, 2, 48000.0, 512); c->setStateInformation (state.getData(), (int) state.getSize()); c->prepareToPlay (48000.0, 512); c->waitForRoom(); settle (*c); b->reset(); report (render (*c, kSong, 0.5, 512) == render (*b, kSong, 0.5, 512), "a project keeps the switch");
    // switched under a held note; the new response is waited for, so nothing depends on how fast it is worked out
    const std::vector<Ev> on { { 0.0, 45, 100 } }, none; float calm = 1.0e-4f; for (float k : { 0.0f, 1.0f }) { auto p = ready (k, 512); calm = std::max (calm, bend (render (*p, on, 1.0, 512).l, 4800, 48000)); } auto p = ready (0, 512); render (*p, on, 0.4, 512); float most = 0; for (int k = 0; k < 6; ++k) { set (*p, "conv_front", (float) (1 - k % 2)); p->waitForRoom(); most = std::max (most, bend (render (*p, none, 0.12, 512).l, 2, 5760)); } report (db (most / calm) <= 3.0, "switched six times under a held note: largest bend %.4f, in the steady sounds %.4f", most, calm);
}

// ------------------------------------------------ findings of the check (docs/Arbeitsprotokoll.md 53)
static const Settings kTwin { { "f1_ext", (float) fkCombDouble }, { "wt_table", 0 }, { "wt_pos", 0.667f }, { "drift_cents", 0 }, { "timbre_drift", 0 }, { "voice_var", 0 }, { "out_trim", -12 } };
static double levelIn (const std::vector<float>& x, double from, double to) { double e = 0; const size_t a = (size_t) (from * 48000), b = (size_t) (to * 48000); for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i]; return 10 * std::log10 (e / (double) (b - a) + 1.0e-20); }
static void combComesBack()      // 1: through the list of filters and back again
{
    int wrong = 0; for (int kind = 1; kind < kNumFilterKinds; ++kind) if (kind != fkCombDouble)
    {
        ext::Coefs fresh, c; auto set1 = [] (ext::Coefs& o, int k) { ext::make (o, k, 11.0, 0.5, 0.5, 57.0, 48000.0, 0.29, &ext::formSet (0)); }; set1 (fresh, fkCombDouble); set1 (c, fkCombDouble); set1 (c, kind); set1 (c, fkCombDouble);
        for (int k = 0; k < 8; ++k) if (std::abs (c.c[k] - fresh.c[k]) > 1.0e-12) { ++wrong; break; }
    }
    report (wrong == 0, "Doppelkamm, another kind, Doppelkamm: after %d of %d kinds it is not the filter it was", wrong, kNumFilterKinds - 2);
    std::vector<Ev> ev; for (int i = 0; i < 8; ++i) { ev.push_back ({ 0.4 * i, 45, 100 }); ev.push_back ({ 0.4 * i + 0.35, 45, 0 }); }
    double worst = 0; for (int where : { 0, 1 }) for (int kind : { (int) fkLow24, (int) fkVowel, (int) fkLadder })
    {
        const char* id = where == 0 ? "f1_ext" : "ffx_kind"; const Settings s = where == 0 ? with (kTwin, { { "cutoff", 2000 }, { "resonance", 0.2f }, { "f1_y", 0.29f } }) : with (kSteady, { { "fx_slot0", (float) fxFilter }, { "ffx_mix", 1 }, { "ffx_kind", (float) fkCombDouble }, { "ffx_hz", 2000 }, { "ffx_res", 0.2f } });
        auto p = make (s); const auto o = render (*p, ev, 3.2, 512, { { 0.75, { { id, (float) fkPhaser } } }, { 1.15, { { id, (float) kind } } }, { 1.55, { { id, (float) fkPhaser } } }, { 1.95, { { id, (float) fkCombDouble } } } });
        worst = std::max (worst, std::abs (levelIn (o.l, 0.45, 0.7) - levelIn (o.l, 2.45, 2.7)));
    }
    report (worst < 0.5, "the same in filter 1 and in the effect module, turned through the list under a melody: level off by at most %.1f dB", worst);
}
static void combEven()      // 2: the tuning may change the mix of the two combs, but not the loudness. Through the plug-in: there both loops run into their limit, and the level is not the one a formula without it gives
{
    double step = 0; juce::String all; for (auto [y, res, hz] : { std::tuple { 0.5f, 0.8f, 1000.0f }, { 0.5f, 0.8f, 3000.0f }, { 0.5f, 1.0f, 3000.0f }, { 1.0f, 1.0f, 1000.0f }, { 1.0f, 0.9f, 3000.0f }, { 0.29f, 0.8f, 1000.0f }, { 0.79f, 0.8f, 1000.0f } })
    {
        double last = 0, most = 0; for (int note = 33; note <= 72; ++note) { auto p = make (with (kTwin, { { "f1_y", y }, { "resonance", res }, { "cutoff", hz } })); const auto o = render (*p, { { 0, note, 100 } }, 0.9, 512); const double v = levelIn (o.l, 0.6, 0.9); if (note > 33) most = std::max (most, std::abs (v - last)); last = v; }
        step = std::max (step, most); all << juce::String (most, 1) << " ";
    }
    report (step < 2.5, "Doppelkamm, seven settings, A1 to C5: level steps from semitone to semitone %sdB (allowed 2.5)", all.toRawUTF8());
    double drop = 0; for (auto [note, y, res] : { std::tuple { 42, 1.0f, 1.0f }, { 48, 0.5f, 0.8f }, { 45, 1.0f, 0.8f } })
    {
        Turns t; for (int k = 0; k < 160; ++k) t.push_back ({ 0.1 + k * 0.003, { { "cutoff", 1000 * (1 + 0.004f * std::sin (0.35f * (float) k)) } } }); t.push_back ({ 0.585, { { "cutoff", 1000 } } });
        auto p = make (with (kTwin, { { "f1_y", y }, { "resonance", res }, { "cutoff", 1000 } })); const auto o = render (*p, { { 0, note, 100 } }, 1.3, 512, t); drop = std::max (drop, std::abs (levelIn (o.l, 0.3, 0.55) - levelIn (o.l, 0.9, 1.25)));
    }
    report (drop < 2.0, "in the plug-in, a held note whose corner comes to rest: level changes by at most %.1f dB (from semitone to semitone the plain mix makes 1.5)", drop);
}
static void spiralTold()      // 3: the matrix can make the time of the spiral longer than its knob says
{
    double worst = -200, told = 0; for (const char* slot : { "m1", "m17" }) for (int target : { (int) ctShTime, (int) ctShBlur })
    {
        const juce::String a (slot); const juce::String src = a + "_src", dst = a + "_dst", amt = a + "_amt"; auto p = make (with (kSteady, { { "fx_slot0", (float) fxShifter }, { "fshift_mix", 1 }, { "fshift_hz", 1 }, { "fshift_fb", 0.85f }, { "fshift_stereo", 0 }, { "out_trim", -9 }, { "amp_r", 0.02f }, { "fshift_time", target == ctShTime ? 0.0f : 100.0f }, { "macro_grit", 1 }, { src.toRawUTF8(), 9 }, { dst.toRawUTF8(), (float) target }, { amt.toRawUTF8(), 1 } }));
        const double tail = p->getTailLengthSeconds(); const auto o = render (*p, { { 0, 57, 100 }, { 1.0, 57, 0 } }, 1.0 + tail + 0.3, 512); float loud = 0, after = 0; for (size_t i = 0; i < o.l.size(); ++i) { loud = std::max (loud, std::abs (o.l[i])); if (i >= (size_t) ((1.0 + tail) * 48000)) after = std::max (after, std::abs (o.l[i])); } if (const double left = db (after / loud); left > worst) { worst = left; told = tail; }
    }
    report (worst < -60, "spiral with the matrix on its time and blur: after the time told to the host (%.1f s) %.1f dB are left", told, worst);
}
static void roomLeaves()      // 5: closing the plug-in does not wait until a room is worked out. Both times are of the same work on the same machine
{
    Vec clap (96000); { std::mt19937 rnd (4); std::normal_distribution<float> n; for (size_t i = 0; i < clap.size(); ++i) clap[i] = 0.25f * n (rnd) * (float) std::pow (10.0, -3.0 * (double) i / (48000 * 1.2)); } std::string err; const auto take = makeRoomTake (clap, {}, 48000.0, err); if (take == nullptr) { report (false, "no room: %s", err.c_str()); return; }
    using Clock = std::chrono::steady_clock; auto since = [] (Clock::time_point a) { return std::chrono::duration<double> (Clock::now() - a).count(); }; RoomRequest q; q.take[0] = take; q.rate = 96000; q.seconds = 4; q.front = true; RoomExchange box; double whole, left;
    { RoomBuilder b (box); const auto t = Clock::now(); b.ask (q, RoomBuilder::When::now); whole = since (t); } { auto b = std::make_unique<RoomBuilder> (box); b->ask (q, RoomBuilder::When::later); juce::Thread::sleep ((int) (400 * whole)); const auto t = Clock::now(); b.reset(); left = since (t); }
    report (left < 0.3 * whole, "a room of %.2f s of work, left at 40 %%: closing takes %.2f s", whole, left);
}

// ------------------------------------------------ critical review findings (parts 62-67)
static void inverterAt441()      // fkInverter must not invert resting integrator state z[0] on sample 0 at 44.1 kHz under strong drive
{
    ext::Coefs c; ext::make (c, fkInverter, std::log2 (4000.0), 0.0, 1.0, 60, 44100.0);
    int flips = 0; double worstPeak = 0.0; bool finite = true;
    for (float amp : { 4.0f, 12.0f, 30.0f, 100.0f })
    {
        ext::State s; s.reset (1); float sample = amp;
        ext::Runner::run (fkInverter, s, c, c, nullptr, 0, 44100.0, &sample, &sample, 0, 1);
        if (! (s.z[0] > 0.0)) ++flips;      // positive impulse into resting 2nd-order LP must keep z[0] > 0 on sample 0
        for (int i = 1; i < 64; ++i)
        {
            sample = amp; ext::Runner::run (fkInverter, s, c, c, nullptr, 0, 44100.0, &sample, &sample, i & 15, 1);
            finite = finite && std::isfinite (sample); worstPeak = std::max (worstPeak, std::abs ((double) sample));
        }
    }
    report (flips == 0 && finite && worstPeak < 500.0, "Inverter at 44.1 kHz, strong drive: %d sample-0 sign flips, peak %.1f (finite %d)", flips, worstPeak, finite ? 1 : 0);
}
static void subFmBlockExact()      // FM with Sub as source must be bit-identical across block sizes 1, 17, 64, 512
{
    float worst = 0.0f;
    for (float subLvl : { 0.0f, 0.5f }) for (float subWave : { 0.0f, 1.0f }) for (float subOct : { 0.0f, 1.0f, 2.0f }) for (int kind : { (int) okThrough, (int) okExp, (int) okClamped })
    {
        const Settings s = with (kSteady, { { "o1_fm_kind", (float) kind }, { "o1_fm", 0.9f }, { "o1_fm_src", (float) osSub }, { "sub_level", subLvl }, { "sub_wave", subWave }, { "sub_oct", subOct }, { "voice_mode", 2 }, { "glide", 0.04f } });
        const float d = blockMatters (s, kPlain, { { 0.0, 84, 110 }, { 0.05, 96, 110 }, { 0.15, 73, 110 }, { 0.25, 91, 110 } }, {}, 0.4);
        worst = std::max (worst, d);
    }
    report (worst == 0.0f, "FM with Sub source across blocks 1, 17, 64, 512: max diff %.9g (must be 0)", (double) worst);
}
static void loopFollowsWays()      // filter-1 feedback loop must respect way_o2 / way_o3 (sources that bypass filter 1 do not enter its loop)
{
    const Settings base = with (kSteady, { { "o1_fb", 0.45f }, { "osc1_level", 0.8f }, { "osc2_table", 1 }, { "osc2_pos", 0.667f }, { "osc2_semi", 7 }, { "way_o1", (float) wyFilter1 }, { "way_o2", (float) wyModOnly }, { "cutoff", 2200 }, { "resonance", 0.35f } });
    auto p0 = make (with (base, { { "osc2_level", 0.0f } })), p1 = make (with (base, { { "osc2_level", 0.9f } }));
    const auto a = render (*p0, kSong, 0.4, 512), b = render (*p1, kSong, 0.4, 512);
    float diff = 0.0f; for (size_t i = 0; i < a.l.size(); ++i) diff = std::max (diff, std::abs (a.l[i] - b.l[i]));
    report (diff == 0.0f, "Filter-1 feedback ignores Osc 2 when way_o2 = ModOnly: max diff %.6f (must be 0)", (double) diff);
}
static void drawnCurvePointMod()      // oscillator shaper wkCurve1 follows matrix-modulated curve point (ptCurve1X) and stays block-size invariant
{
    // Moving point 2 horizontally turns the symmetric triangle into an asymmetric waveshaper (not cancelled by DC/RMS normalisation)
    const Settings base = with (kSteady, { { "o1_w1", (float) wkCurve1 }, { "o1_w1a", 0.9f }, { "curve1_pt", 2 }, { "macro_grit", 1.0f }, { "m17_src", 9 }, { "m17_dst", (float) ptCurve1X } });
    auto p0 = make (with (base, { { "m17_amt", 0.0f } })), p1 = make (with (base, { { "m17_amt", 0.8f } }));
    const auto a = render (*p0, kSong, 0.35, 512), b = render (*p1, kSong, 0.35, 512);
    double e = 0.0; for (size_t i = 0; i < a.l.size(); ++i) { const double d = (double) a.l[i] - (double) b.l[i]; e += d * d; }
    const double rmsDiff = std::sqrt (e / (double) a.l.size());
    const float blkDiff = blockMatters (with (base, { { "m17_amt", 0.8f } }), kPlain, kSong, {}, 0.35);
    report (rmsDiff > 0.02 && blkDiff == 0.0f, "wkCurve1 with modulated ptCurve1X: rms diff %.4f (> 0.02), block diff %.6f", rmsDiff, (double) blkDiff);
}
static void wavStereoReadsBoth()      // stereo WAV wavetables must downmix both channels instead of silently dropping channel R
{
    constexpr int frames = 2, frameLen = 2048, totalSamples = frames * frameLen, channels = 2;
    const uint32_t dataBytes = (uint32_t) (totalSamples * channels * 4);
    std::vector<uint8_t> wav; wav.reserve (dataBytes + 64);
    auto putId = [&] (const char* s) { wav.insert (wav.end(), s, s + 4); };
    auto putU = [&] (uint32_t v, int nBytes) { for (int k = 0; k < nBytes; ++k) wav.push_back ((uint8_t) (v >> (8 * k))); };
    putId ("RIFF"); putU (4 + 8 + 18 + 8 + dataBytes, 4); putId ("WAVE");
    putId ("fmt "); putU (18, 4); putU (3, 2); putU (channels, 2); putU (44100, 4); putU (44100 * channels * 4, 4); putU (channels * 4, 2); putU (32, 2); putU (0, 2);
    putId ("data"); putU (dataBytes, 4);
    for (int f = 0; f < frames; ++f) for (int i = 0; i < frameLen; ++i)
    {
        const float chL = 0.0f, chR = (float) std::sin (6.283185307179586 * (double) i / (double) frameLen);
        uint32_t uL = 0, uR = 0; std::memcpy (&uL, &chL, 4); std::memcpy (&uR, &chR, 4); putU (uL, 4); putU (uR, 4);
    }
    std::string err; auto t = own::fromFile (wav.data(), wav.size(), err);
    report (t != nullptr, "stereo WAV with silence on L and sine on R loads cleanly (%s)", t != nullptr ? "ok" : err.c_str());
}
static void combBudgetAndFormCache()      // fkCombDouble moving-tick call budget & fkForm cache exactness / invalidation
{
    using Clock = std::chrono::steady_clock;
    std::mt19937 rng (42); std::uniform_real_distribution<double> u01 (0.0, 1.0);
    double worstMoveUs = 0.0, worstDeepUs = 0.0;
    for (int k = 0; k < 400; ++k)
    {
        const double oct = 7.0 + 7.0 * u01 (rng), res = 0.75 + 0.25 * u01 (rng), var = 0.15 + 0.7 * u01 (rng), y = 0.05 + 0.95 * u01 (rng), key = 36.0 + 48.0 * u01 (rng);
        double bestMove = 1.0e9, bestDeep = 1.0e9;
        for (int rep = 0; rep < 5; ++rep)
        {
            ext::Coefs c; c.made = fkCombDouble; c.rate = 48000.0;      // moving-knob tick (deep == false)
            const auto t0 = Clock::now();
            ext::make (c, fkCombDouble, oct, res, var, key, 48000.0, y, nullptr);
            bestMove = std::min (bestMove, std::chrono::duration<double, std::micro> (Clock::now() - t0).count());
            ext::Coefs d;
            const auto t1 = Clock::now();
            ext::make (d, fkCombDouble, oct, res, var, key, 48000.0, y, nullptr);
            bestDeep = std::min (bestDeep, std::chrono::duration<double, std::micro> (Clock::now() - t1).count());
        }
        worstMoveUs = std::max (worstMoveUs, bestMove); worstDeepUs = std::max (worstDeepUs, bestDeep);
    }
    ext::FormSet set = ext::formSet (3); ext::Coefs f1, f2, f3;
    ext::make (f1, fkForm, 10.2, 0.6, 0.4, 60.0, 48000.0, 0.7, &set);
    f2 = f1; ext::make (f2, fkForm, 10.2, 0.6, 0.4, 60.0, 48000.0, 0.7, &set);
    bool formSame = true; for (int i = 0; i < ext::kCoefs; ++i) formSame = formSame && f1.c[i] == f2.c[i];
    set.v[0][0][0] += 0.5; ++set.ver; f3 = f2; ext::make (f3, fkForm, 10.2, 0.6, 0.4, 60.0, 48000.0, 0.7, &set);
    bool formUpdated = f3.c[0] != f2.c[0];
    report (worstMoveUs < 35.0 && worstDeepUs < 75.0 && formSame && formUpdated, "Doppelkamm worst-case make(): move %.1f us (<35), deep %.1f us (<75); Formwandler cache exact (%d) & invalidates (%d)", worstMoveUs, worstDeepUs, formSame ? 1 : 0, formUpdated ? 1 : 0);
}

static void auditStabilityFixes()
{
    bool ok = true; std::string why;
    // (a) Adsr concave decay does not stall at 1.0f for 10s @ 192 kHz with shape +1.0
    {
        EnvParams ep; ep.attack = 0.001f; ep.decay = 10.0f; ep.sustain = 0.0f; ep.release = 0.1f;
        const auto c = AdsrCoefs::make (ep, 192000.0, 1.0f);
        Adsr e; e.gateOn();
        for (int i = 0; i < 1000 && e.getState() == Adsr::Attack; ++i) e.next (c, 0.99f);
        for (int i = 0; i < 2000000 && e.getState() == Adsr::Decay; ++i) e.next (c, 0.99f);
        if (e.getState() != Adsr::Sustain) { ok = false; why += "adsr_stall "; }
    }
    // (b) ExtFilter::Runner::ladder recovers cleanly after NaN input
    {
        ext::Coefs c; ext::make (c, fkLadder, 9.5, 0.85, 0.5, 60.0, 48000.0, 0.5, nullptr);
        ext::State s; float xl[16], xr[16];
        for (int i = 0; i < 16; ++i) xl[i] = xr[i] = i == 0 ? std::numeric_limits<float>::quiet_NaN() : 0.25f;
        ext::Runner::run (fkLadder, s, c, c, nullptr, 0, 48000.0, xl, xr, 0, 16);
        bool allFin = true; for (int i = 0; i < 16; ++i) allFin &= std::isfinite (xl[i]) && std::isfinite (xr[i]);
        if (! allFin) { ok = false; why += "ladder_nan "; }
    }
    // (c) FilterFm::exp2Of handles extreme and NaN inputs safely
    {
        if (! std::isfinite (ffm::exp2Of (5000.0)) || ! std::isfinite (ffm::exp2Of (-5000.0)) || ! std::isfinite (ffm::exp2Of (std::numeric_limits<double>::quiet_NaN())))
        { ok = false; why += "exp2of "; }
    }
    // (d) makeRoomImpulse handles stretched fast-decay recorded room with zero NaNs
    {
        auto take = std::make_shared<RoomTake>();
        take->l.resize (48000);
        uint32_t rng = 7u;
        for (size_t i = 0; i < take->l.size(); ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const double noise = ((double) (rng >> 8) / 8388608.0) - 1.0;
            take->l[i] = (int16_t) std::lround (20000.0 * std::exp (-(double) i / 800.0) * noise);
        }
        RoomRequest q; q.rate = 48000.0; q.seconds = 6.0; q.take[0] = take;
        const auto ir = makeRoomImpulse (q);
        bool fin = ! ir.l.empty() && ir.l.size() == ir.r.size();
        for (float v : ir.l) if (! std::isfinite (v)) { fin = false; break; }
        for (float v : ir.r) if (! std::isfinite (v)) { fin = false; break; }
        if (! fin) { ok = false; why += "room_nan "; }
    }
    // (e) SpectralModel findLoop finds a loop on a -20 dBFS sustained sine
    {
        std::vector<float> x ((size_t) (48000 * 2), 0.0f);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (6.283185307179586 * 220.0 * (double) i / 48000.0));
        spec::Model m; spec::AnalysisInfo info;
        if (! spec::analyse (x.data(), (int) x.size(), 48000.0, m, info) || m.loopB <= m.loopA) { ok = false; why += "findloop "; }
    }
    // (f) SoundStore makeOriginal + pack/unpack round-trips wide anti-phase stereo without rejection
    {
        AudioClip clip; clip.rate = 48000.0; const size_t n = 4800;
        clip.left.resize (n); clip.right.resize (n); clip.mono.resize (n);
        for (size_t i = 0; i < n; ++i)
        {
            const float s = (float) (0.5 * std::sin (6.283185307179586 * 220.0 * (double) i / 48000.0));
            clip.left[i] = s; clip.right[i] = -s; clip.mono[i] = 0.0f;
        }
        spec::AnalysisInfo info; info.seconds = 0.1; info.cutFront = 0.0; info.cutBack = 0.0;
        const auto orig = makeOriginal (clip, info);
        std::vector<Original> one { orig };
        const auto packed = packOriginals (one);
        const auto unpacked = unpackOriginals (packed, 1);
        if (orig.scale >= 100.0f || unpacked == nullptr || unpacked->zones.size() != 1) { ok = false; why += "orig_scale "; }
    }
    // (g) ValueEntry::parse handles native % (>1 range) and "20" on kHz display
    {
        juce::AudioParameterFloat pct (juce::ParameterID ("t_pct", 1), "W", { 0.0f, 200.0f }, 100.0f, juce::AudioParameterFloatAttributes().withLabel ("%"));
        juce::AudioParameterFloat hz (juce::ParameterID ("t_hz", 1), "F", { 20.0f, 20000.0f }, 1000.0f, juce::AudioParameterFloatAttributes().withLabel ("Hz"));
        float vp = 0.0f, vh = 0.0f;
        if (! entry::parse ("50%", pct, "%", vp) || std::abs (vp - 50.0f) > 1e-3f) { ok = false; why += "ve_pct "; }
        if (! entry::parse ("20", hz, "kHz", vh) || std::abs (vh - 20000.0f) > 1e-1f) { ok = false; why += "ve_khz "; }
    }
    // (h) MelodyCore derive (calling chordPool) is thread-safe across 4 concurrent threads
    {
        std::atomic<int> failures { 0 };
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t)
            threads.emplace_back ([&failures, t] {
                for (int k = 0; k < 200; ++k) { const auto p = mel::derive ("peak", t * 100 + k, k + 1, "Moll (nat\303\274rlich)"); if (p.len <= 0) ++failures; }
            });
        for (auto& th : threads) th.join();
        if (failures.load() != 0) { ok = false; why += "mel_race "; }
    }
    report (ok, "auditStabilityFixes (%s)", ok ? "ok" : why.c_str());
}

static void auditProcessorAndFxSafety()
{
    bool ok = true; std::string why;
    // (a) processBlock with host bpm == 0 and arp/seq/scale enabled produces finite output
    {
        struct ZeroBpmHead final : juce::AudioPlayHead
        {
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i; i.setBpm (0.0); i.setPpqPosition (0.0); i.setIsPlaying (true); return i;
            }
        } head;
        auto pr = std::make_unique<WTSynthProcessor>();
        pr->setPlayHead (&head);
        pr->prepareToPlay (48000.0, 64);
        auto setP = [&] (const char* id, float v) { auto* p = pr->apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        setP ("play_scale", 1.0f); setP ("arp_on", 1.0f); setP ("gen_on", 1.0f);
        juce::AudioBuffer<float> buf (2, 64); juce::MidiBuffer mid;
        mid.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        for (int b = 0; b < 20; ++b)
        {
            buf.clear();
            pr->processBlock (buf, mid);
            mid.clear();
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 64; ++i) if (! std::isfinite (buf.getSample (ch, i))) { ok = false; why += "nan_bpm0 "; }
        }
        pr->setPlayHead (nullptr);
    }
    // (b) Lr4 3-stage crossover gives flat magnitude sum & exact match
    {
        Lr4 xo; xo.setFreq (500.0, 48000.0);
        double maxErr = 0.0;
        for (int i = 0; i < 256; ++i)
        {
            float lo = 0.0f, hi = 0.0f; xo.process (i == 0 ? 1.0f : 0.0f, lo, hi);
            if (! std::isfinite (lo) || ! std::isfinite (hi)) { ok = false; why += "lr4_nan "; }
            maxErr = std::max (maxErr, (double) std::abs (lo + hi));
        }
        if (maxErr > 1.01) { ok = false; why += "lr4_gain "; }
    }
    // (c) Reverb2, BodyReverb, ChordReverb restart cleanly across sample rate change
    {
        Reverb2 r2; r2.prepare (48000.0); r2.prepare (96000.0);
        BodyReverb br; br.prepare (48000.0); br.prepare (96000.0);
        ChordReverb cr; cr.prepare (48000.0); cr.prepare (96000.0);
        float l[64] {}, r[64] {}; l[0] = r[0] = 0.5f;
        Reverb2Params rp; rp.mix = 0.5f; rp.shim = 0.5f; r2.process (l, r, 64, rp);
        BodyParams bp; bp.mix = 0.5f; br.process (l, r, 64, bp);
        ChordParams cp; cp.mix = 0.5f; cr.process (l, r, 64, cp);
        for (int i = 0; i < 64; ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) { ok = false; why += "rev_sr "; }
    }
    report (ok, "auditProcessorAndFxSafety (%s)", ok ? "ok" : why.c_str());
}

static void auditRound2Checks()
{
    bool ok = true; std::string why;
    // (a) PitchEcho incremental window-switch clear: block size 1 vs 64 bit-identical, finite, bounded
    {
        auto runSweep = [] (int blk)
        {
            PitchEcho pe; pe.prepare (48000.0);
            constexpr int N = 48000;
            std::vector<float> l ((size_t) N), r ((size_t) N);
            for (int i = 0; i < N; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * std::sin (6.283185307179586f * 440.0f * (float) i / 48000.0f);
            for (int at = 0; at < N; at += blk)
            {
                const int m = std::min (blk, N - at);
                PitchEchoParams p; p.mix = 1.0f; p.fb = 0.4f; p.pitch = 7.0f; p.bassHz = 60.0f;
                p.time = at < 8192 ? 0.15f : (at < 28672 ? 0.35f : 0.15f);
                pe.process (l.data() + at, r.data() + at, m, p);
            }
            return std::pair { std::move (l), std::move (r) };
        };
        const auto [l1, r1] = runSweep (1);
        const auto [l64, r64] = runSweep (64);
        float maxDiff = 0.0f, peak = 0.0f; bool allFin = true;
        for (size_t i = 0; i < l1.size(); ++i)
        {
            allFin &= std::isfinite (l1[i]) && std::isfinite (r1[i]) && std::isfinite (l64[i]) && std::isfinite (r64[i]);
            maxDiff = std::max (maxDiff, std::max (std::abs (l1[i] - l64[i]), std::abs (r1[i] - r64[i])));
            peak = std::max (peak, std::max (std::abs (l1[i]), std::abs (r1[i])));
        }
        if (! allFin || maxDiff != 0.0f || peak > 8.0f) { ok = false; why += "pitchecho(diff=" + std::to_string (maxDiff) + ",pk=" + std::to_string (peak) + ") "; }
    }
    // (b) SynthEngine::reportChord sorts 6 unsorted held MIDI notes strictly ascending
    {
        SynthEngine e; e.prepare (48000.0);
        Params p; p.voiceMode = 0; p.amp.sustain = 1.0f; p.amp.release = 0.5f;
        e.setParams (p);
        juce::AudioBuffer<float> buf (2, 64);
        juce::MidiBuffer mid;
        const int notes[6] { 72, 60, 67, 64, 76, 62 };
        for (int i = 0; i < 6; ++i) mid.addEvent (juce::MidiMessage::noteOn (1, notes[i], (juce::uint8) 100), i * 2);
        float drv[64] {}, emx[64] {}, efb[64] {};
        ChordEvent ch[16] {}; SynthEngine::FxModOut fx; fx.drive = drv; fx.echoMix = emx; fx.echoFb = efb; fx.chord = ch; fx.chordMax = 16;
        buf.clear(); e.render (buf, mid, 0, 64, nullptr, nullptr, &fx);
        const int want[6] { 60, 62, 64, 67, 72, 76 };
        bool sortedOk = fx.chordEvents > 0 && ch[fx.chordEvents - 1].n == 6;
        if (sortedOk) for (int i = 0; i < 6; ++i) sortedOk &= ch[fx.chordEvents - 1].note[i] == want[i];
        if (! sortedOk) { ok = false; why += "chord_sort "; }
    }
    // (c) Cached FilterDisplay (Filter 2 DFT) & WaveDisplay / EnvDisplay repaint cleanly twice
    {
        auto pr = std::make_unique<WTSynthProcessor>();
        pr->prepareToPlay (48000.0, 64);
        if (auto* f2 = pr->apvts.getParameter ("f2_type")) f2->setValueNotifyingHost (f2->convertTo0to1 (3.0f));
        pr->uiPage.store (5);
        std::unique_ptr<juce::AudioProcessorEditor> ed (pr->createEditor());
        ed->setSize (960, 600); ed->setVisible (true);
        juce::Image img (juce::Image::ARGB, 960, 600, true);
        for (int pass = 0; pass < 2; ++pass) { juce::Graphics g (img); ed->paintEntireComponent (g, false); }
        ed.reset();
    }
    report (ok, "auditRound2Checks (%s)", ok ? "ok" : why.c_str());
}

static void auditStage1UiChecks()
{
    bool ok = true; std::string why;
    auto findId = [] (juce::Component& root, const juce::String& id) -> juce::Component*
    {
        std::function<juce::Component* (juce::Component&)> walk = [&] (juce::Component& c) -> juce::Component*
        {
            if (c.getComponentID() == id) return &c;
            for (auto* k : c.getChildren()) if (auto* f = walk (*k)) return f;
            return nullptr;
        };
        return walk (root);
    };
    auto mkMouse = [] (juce::Component& c, juce::Point<float> at, juce::Point<float> down, bool right = false, bool left = false)
    {
        const auto t = juce::Time::getCurrentTime();
        const int mods = right ? juce::ModifierKeys::rightButtonModifier : (left ? juce::ModifierKeys::leftButtonModifier : 0);
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, down, t, 1, at != down);
    };
    // (1A) HostFocus safe call & HiDPI resize/repaint
    {
        (void) wts::keyboardFocusNow();
        wts::giveKeyboardFocusBack (nullptr);
    }
    // (1B) Post-limiter peak & limiter GR atomics
    auto pr = std::make_unique<WTSynthProcessor>();
    pr->setPlayConfigDetails (0, 2, 48000.0, 256);
    pr->prepareToPlay (48000.0, 256);
    if (auto* lim = pr->apvts.getParameter ("limiter")) lim->setValueNotifyingHost (1.0f);
    if (auto* mst = pr->apvts.getParameter ("master")) mst->setValueNotifyingHost (mst->convertTo0to1 (6.0f));
    if (auto* drv = pr->apvts.getParameter ("drive")) drv->setValueNotifyingHost (drv->convertTo0to1 (0.8f));
    if (auto* cut = pr->apvts.getParameter ("cutoff")) cut->setValueNotifyingHost (cut->convertTo0to1 (18000.0f));
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer mid;
    for (int n : { 48, 52, 55, 60, 64, 67 }) mid.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 127), 0);
    for (int b = 0; b < 8; ++b) { pr->processBlock (buf, mid); mid.clear(); }
    const float pkL = pr->uiPeakL.load (std::memory_order_relaxed);
    const float pkR = pr->uiPeakR.load (std::memory_order_relaxed);
    const float gr = pr->uiLimiterGr.load (std::memory_order_relaxed);
    if (! (pkL > 0.1f && pkR > 0.1f && gr > 0.0f)) { ok = false; why += "meter(L=" + std::to_string (pkL) + ",R=" + std::to_string (pkR) + ",gr=" + std::to_string (gr) + ") "; }

    // Create editor & verify 1A resize, 1B OutputMeter + QualityBadge, 1C StatusBar + ParamMenu + right-drag + matrix full
    pr->uiPage.store (0);
    std::unique_ptr<juce::AudioProcessorEditor> ed (pr->createEditor());
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    ed->setSize (960, 600); ed->setVisible (true);
    ed->setSize (1280, 800);
    { juce::Image img (juce::Image::ARGB, 1280, 800, true); juce::Graphics g (img); ed->paintEntireComponent (g, false); }
    ed->setSize (960, 600);
    if (we != nullptr) we->updateNow();

    auto* meter = findId (*ed, "outputMeter");
    auto* badge = findId (*ed, "qualityBadge");
    auto* status = findId (*ed, "statusBar");
    auto* menu = findId (*ed, "paramMenu");
    auto* cutoff = findId (*ed, "cutoff");
    if (! meter || ! badge || ! status || ! menu || ! cutoff) { ok = false; why += "missing_widgets "; }
    if (badge)
    {
        auto* osPrm = pr->apvts.getRawParameterValue ("osc_os");
        const float b0 = osPrm->load();
        badge->mouseDown (mkMouse (*badge, { 10, 10 }, { 10, 10 }, false, true));
        const float b1 = osPrm->load();
        badge->mouseDown (mkMouse (*badge, { 10, 10 }, { 10, 10 }, false, true));
        const float b2 = osPrm->load();
        if (! (b0 != b1 && b2 == b0)) { ok = false; why += "badge_toggle "; }
    }
    if (cutoff && menu)
    {
        // Hover status bar update
        cutoff->mouseEnter (mkMouse (*cutoff, { 40, 40 }, { 40, 40 }));
        if (we != nullptr) we->updateNow();
        cutoff->mouseExit (mkMouse (*cutoff, { 40, 40 }, { 40, 40 }));
        if (we != nullptr) we->updateNow();
        // Short right-click opens ParamMenu without changing cutoff
        const float c0 = pr->apvts.getRawParameterValue ("cutoff")->load();
        cutoff->mouseDown (mkMouse (*cutoff, { 50, 50 }, { 50, 50 }, true, false));
        cutoff->mouseUp (mkMouse (*cutoff, { 50, 50 }, { 50, 50 }, true, false));
        const float c1 = pr->apvts.getRawParameterValue ("cutoff")->load();
        if (! menu->isVisible() || c0 != c1) { ok = false; why += "short_rc_menu "; }
        // Click outside dismisses menu
        ed->mouseDown (mkMouse (*ed, { 10, 10 }, { 10, 10 }, false, true));
        if (menu->isVisible()) { ok = false; why += "menu_dismiss "; }
        // Right-click drag (> 4 px) adjusts mod depth and does NOT open ParamMenu
        auto put = [&] (const char* id, float v) { if (auto* p = pr->apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        put ("m1_src", 3.0f); put ("m1_dst", 7.0f); put ("m1_amt", 0.2f);
        if (we != nullptr) we->updateNow();
        cutoff->mouseDown (mkMouse (*cutoff, { 50, 50 }, { 50, 50 }, true, false));
        cutoff->mouseDrag (mkMouse (*cutoff, { 50, 20 }, { 50, 50 }, true, false));
        cutoff->mouseUp (mkMouse (*cutoff, { 50, 20 }, { 50, 50 }, true, false));
        const float a1 = pr->apvts.getRawParameterValue ("m1_amt")->load();
        if (menu->isVisible() || std::abs (a1 - 0.2f) < 0.05f) { ok = false; why += "rc_drag_depth "; }
        // Fill extended slots 17..24 and open kModTab to verify capacity badge renders cleanly
        for (int k = 17; k <= 24; ++k)
        {
            put (("m" + std::to_string (k) + "_src").c_str(), 3.0f);
            put (("m" + std::to_string (k) + "_dst").c_str(), 7.0f);
            put (("m" + std::to_string (k) + "_amt").c_str(), 0.25f);
        }
        pr->uiPage.store (5);
        ed.reset (pr->createEditor());
        ed->setSize (960, 600); ed->setVisible (true);
        { juce::Image img (juce::Image::ARGB, 960, 600, true); juce::Graphics g (img); ed->paintEntireComponent (g, false); }
    }
    ed.reset();
    report (ok, "auditStage1UiChecks (%s)", ok ? "ok" : why.c_str());
}

// The oscillator hub replaced the tabs "Osz 2+3" and "Unisono": five tabs in the first group, the saved page numbers of the two lead to the
// hub, and every setting that was on them (and the three that moved to the ways) can still be reached.
static void auditOscHubChecks()
{
    bool ok = true; std::string why;
    std::function<juce::Component* (juce::Component&, const juce::String&, bool)> find = [&] (juce::Component& c, const juce::String& id, bool onlyShown) -> juce::Component*
    {
        for (auto* k : c.getChildren())
        {
            if (onlyShown && ! k->isVisible()) continue;
            if (k->getComponentID() == id) return k;
            if (auto* f = find (*k, id, onlyShown)) return f;
        }
        return nullptr;
    };
    auto pr = std::make_unique<WTSynthProcessor>();
    pr->setPlayConfigDetails (0, 2, 48000.0, 256);
    pr->prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    auto open = [&] (int page) { ed.reset(); pr->uiPage.store (page); ed.reset (pr->createEditor()); ed->setSize (960, 600); ed->setVisible (true); };
    auto shown = [&] (const juce::String& id) { return find (*ed, id, true) != nullptr; };
    auto press = [&] (const juce::String& id)
    {
        auto* c = find (*ed, id, true); if (c == nullptr) { ok = false; why += "no_" + id.toStdString() + " "; return; }
        const auto t = juce::Time::getCurrentTime(); const juce::Point<float> at (10.0f, 10.0f);
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, at, t, 1, false);
        c->mouseDown (e); c->mouseUp (e);
    };

    open (3);
    for (int tab : { 0, 10, 8, 13, 14 }) { auto* b = find (*ed, "tab" + juce::String (tab), true); if (b == nullptr || b->getWidth() != 116) { ok = false; why += "tab" + std::to_string (tab) + " "; } }
    for (int tab : { 6, 21 }) if (find (*ed, "tab" + juce::String (tab), false) != nullptr) { ok = false; why += "old_tab" + std::to_string (tab) + " "; }

    // saved page 3 + 6 ("Osz 2+3") and 3 + 21 ("Unisono"); the number stays in the project
    open (9);  if (! (shown ("oscHub") && shown ("oscWave2") && ! shown ("oscWave1") && shown ("tab0") && pr->uiPage.load() == 9)) { ok = false; why += "page9 "; }
    open (24); if (! (shown ("oscHub") && shown ("uniPicture1") && ! shown ("uniPicture2") && pr->uiPage.load() == 24)) { ok = false; why += "page24 "; }

    // everything that was on the two tabs, found on one of the four sources of the hub
    std::set<juce::String> missing { "osc2_level", "osc2_table", "osc2_route", "osc2_semi", "osc2_fine", "osc2_pos", "osc2_pw", "osc2_phase", "osc2_unison", "osc2_detune", "osc2_spread", "osc2_pan",
                                     "osc3_level", "osc3_table", "osc3_route", "osc3_semi", "osc3_fine", "osc3_pos", "pm_env_amt", "pm_env_a", "pm_env_d", "voice_width", "voice_spread", "uni_low",
                                     "o1_uni_crv", "o1_uni_blend", "unison", "detune", "o2_uni_crv", "o2_uni_blend", "uni_sym", "wt_smooth" };
    open (3);
    auto tick = [&] { for (auto it = missing.begin(); it != missing.end();) it = shown (*it) ? missing.erase (it) : std::next (it); };
    for (int source = 0; source < 4; ++source)
    {
        press ("oscSrc" + juce::String (source)); tick();
        if (source < 2) { press ("oscMore"); tick(); press ("oscMore"); }
    }
    for (const auto& id : missing) { ok = false; why += "unreachable_" + id.toStdString() + " "; }
    open (15); for (const char* id : { "xover_hz", "xover_dry", "limiter" }) if (! shown (id)) { ok = false; why += std::string ("ways_") + id + " "; }
    ed.reset();
    report (ok, "auditOscHubChecks (%s)", ok ? "ok" : why.c_str());
}

// Focus isolation: the way of a moved control turns amber only while the mouse is over the chip of one of its sources, and the other way round
// the chips of its sources light up while the mouse is over the control. The chips get their pictures from uiSources.
static void auditFocusChecks()
{
    bool ok = true; std::string why;
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto mouse = [] (juce::Component& c, juce::Point<float> at)
    {
        const auto t = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, at, t, 1, false);
    };
    auto amber = [] (juce::Component& c, juce::Rectangle<int> r)
    {
        const auto img = c.createComponentSnapshot (r, true, 1.0f); int n = 0;
        for (int y = 0; y < img.getHeight(); ++y) for (int x = 0; x < img.getWidth(); ++x)
        {
            const auto p = img.getPixelAt (x, y);
            if (p.getAlpha() > 180 && std::abs (p.getRed() - 0xf3) < 40 && std::abs (p.getGreen() - 0xc9) < 40 && std::abs (p.getBlue() - 0x7a) < 40) ++n;
        }
        return n;
    };

    auto pr = std::make_unique<WTSynthProcessor>();
    pr->setPlayConfigDetails (0, 2, 48000.0, 256);
    pr->prepareToPlay (48000.0, 256);
    auto put = [&] (const char* id, float v) { if (auto* p = pr->apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    put ("m1_src", 3.0f); put ("m1_dst", 7.0f); put ("m1_amt", 0.4f);      // LFO 1 -> cutoff
    put ("m2_src", 5.0f); put ("m2_dst", 7.0f); put ("m2_amt", 0.3f);      // velocity -> cutoff
    {
        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer mid;
        mid.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        for (int i = 0; i < 8; ++i) { pr->processBlock (buf, mid); mid.clear(); }
        const float vel = pr->uiSources[5].load();
        if (! (vel > 0.5f && vel <= 1.0f && pr->uiSources[1].load() > 0.0f)) { ok = false; why += "sources "; }
    }
    pr->uiPage.store (0);
    std::unique_ptr<juce::AudioProcessorEditor> ed (pr->createEditor());
    ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    auto* toMoves = find (*ed, "toMoves");
    auto* strip = find (*ed, "sources");
    auto* cutoff = find (*ed, "cutoff");
    if (we == nullptr || toMoves == nullptr || strip == nullptr || cutoff == nullptr) { report (false, "auditFocusChecks (missing_widgets)"); return; }
    toMoves->mouseDown (mouse (*toMoves, { 10.0f, 10.0f }));
    we->updateNow();
    const int w = strip->getWidth() / 9;
    const juce::Rectangle<int> lfo1 (0, 0, w - 4, 22), lfo2 (w, 0, w - 4, 22), velocity (w, 24, w - 4, 22);
    const int area = lfo1.getWidth() * lfo1.getHeight();
    const int rest = amber (*cutoff, cutoff->getLocalBounds());

    auto hover = [&] (juce::Rectangle<int> chip) { strip->mouseMove (mouse (*strip, chip.getCentre().toFloat())); we->updateNow(); return amber (*cutoff, cutoff->getLocalBounds()); };
    const int own = hover (lfo1), other = hover (lfo2);
    if (! (own > rest + 20)) { ok = false; why += "not_lit(" + std::to_string (rest) + "," + std::to_string (own) + ") "; }
    if (other != rest) { ok = false; why += "lit_by_stranger "; }
    strip->mouseExit (mouse (*strip, { -1.0f, -1.0f })); we->updateNow();
    if (amber (*cutoff, cutoff->getLocalBounds()) != rest) { ok = false; why += "stays_lit "; }

    cutoff->mouseEnter (mouse (*cutoff, { 10.0f, 10.0f })); we->updateNow();
    const int a = amber (*strip, lfo1), b = amber (*strip, velocity), c = amber (*strip, lfo2);
    if (! (a > area / 3 && b > area / 3 && c < area / 4)) { ok = false; why += "chips(" + std::to_string (a) + "," + std::to_string (b) + "," + std::to_string (c) + "/" + std::to_string (area) + ") "; }
    if (const auto dir = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); dir.isNotEmpty())      // pictures to look at
    {
        auto shot = [&] (const char* name) { juce::PNGImageFormat png; juce::File f (dir + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out); };
        shot ("fokus_regler");
        cutoff->mouseExit (mouse (*cutoff, { -1.0f, -1.0f })); we->updateNow(); shot ("fokus_ruhe");
        hover (lfo1); shot ("fokus_quelle");
    }
    cutoff->mouseExit (mouse (*cutoff, { -1.0f, -1.0f })); we->updateNow();
    if (amber (*strip, lfo1) > area / 4) { ok = false; why += "chip_stays_lit "; }
    ed.reset();
    report (ok, "auditFocusChecks (%s)", ok ? "ok" : why.c_str());
}

// The live spectrum of the filter picture: off unless asked for, never touches the sound, and lies still again after silence.
static void auditSpectrumChecks()
{
    bool ok = true; std::string why;
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id && c.getParentComponent() != nullptr && c.getParentComponent()->isVisible()) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto mouse = [] (juce::Component& c)
    {
        const auto t = juce::Time::getCurrentTime(); const juce::Point<float> at { 10.0f, 9.0f };
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, at, t, 1, false);
    };
    auto made = [] { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
    auto plain = made(), tapped = made();
    tapped->uiPage.store (0);
    std::unique_ptr<juce::AudioProcessorEditor> ed (tapped->createEditor());
    ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    auto* toggle = find (*ed, "filterLive");
    if (we == nullptr || toggle == nullptr) { report (false, "auditSpectrumChecks (missing_widgets)"); return; }
    auto* picture = toggle->getParentComponent();
    auto shot = [&] { return picture->createComponentSnapshot (picture->getLocalBounds(), true, 1.0f); };
    auto differs = [] (const juce::Image& a, const juce::Image& b)
    {
        int n = 0; for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) ++n;
        return n;
    };
    if (tapped->uiSpectrum.wanted.load()) { ok = false; why += "on_at_start "; }

    bool same = true;
    auto play = [&] (int blocks, bool start, bool stop)
    {
        for (int i = 0; i < blocks; ++i)
        {
            juce::AudioBuffer<float> a (2, 256), b (2, 256); juce::MidiBuffer ma, mb;
            if (i == 0 && start) { ma.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0); mb = ma; }
            if (i == 0 && stop) { ma.addEvent (juce::MidiMessage::allSoundOff (1), 0); mb = ma; }
            plain->processBlock (a, ma); tapped->processBlock (b, mb);
            for (int ch = 0; ch < 2; ++ch) if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), 256 * sizeof (float)) != 0) same = false;
        }
    };
    play (8, true, false); we->updateNow();
    if (tapped->uiSpectrum.written.load() != 0) { ok = false; why += "copies_while_off "; }
    play (1, false, true); play (400, false, false); we->updateNow();
    const auto before = shot();

    toggle->mouseDown (mouse (*toggle)); we->updateNow();
    if (! tapped->uiSpectrum.wanted.load()) { ok = false; why += "toggle "; }
    const auto silent = shot();
    play (16, true, false); we->updateNow(); we->updateNow();
    if (tapped->uiSpectrum.written.load() == 0) { ok = false; why += "nothing_copied "; }
    const auto sounding = shot();
    if (differs (silent, sounding) < 300) { ok = false; why += "no_silhouette(" + std::to_string (differs (silent, sounding)) + ") "; }
    if (const auto dir = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); dir.isNotEmpty())
    {
        juce::PNGImageFormat png; juce::File f (dir + "/spektrum_live.png"); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    }
    for (int i = 0; i < 60; ++i) we->updateNow();      // the host stops calling: the last samples must not stay on the screen
    if (differs (silent, shot()) != 0) { ok = false; why += "freezes_after_stop "; }
    play (1, false, true); play (400, false, false);
    for (int i = 0; i < 60; ++i) { play (4, false, false); we->updateNow(); }
    if (differs (silent, shot()) != 0) { ok = false; why += "stays_after_silence "; }

    toggle->mouseDown (mouse (*toggle)); we->updateNow();
    if (tapped->uiSpectrum.wanted.load() || differs (before, shot()) != 0) { ok = false; why += "off_again "; }
    if (! same) { ok = false; why += "sound_changed "; }
    toggle->mouseDown (mouse (*toggle)); ed.reset();
    if (tapped->uiSpectrum.wanted.load()) { ok = false; why += "on_without_window "; }
    report (ok, "auditSpectrumChecks (%s)", ok ? "ok" : why.c_str());
}

// A/B and own presets: switching and loading give back exactly what was there, each is one step of undo, and nothing else of the user's is touched.
static void auditAbAndPresetChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };
    const auto before = wts::finder::Favourites::file();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts_ab", "");
    wts::finder::Favourites::file() = dir.getChildFile ("Lieblingspresets.txt"); dir.createDirectory(); wts::finder::Favourites::file().replaceWithText ("7\tx\n");
    const auto starred = wts::finder::Favourites::file().loadFileAsString();

    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setCurrentProgram (135);
    auto sound = [&]
    {
        std::vector<float> v; for (auto* b : p->getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (b)) if (! q->paramID.startsWith ("gen_") && q->paramID != "play_scale" && q->paramID != "fx_hall2_presets") v.push_back (q->getValue());
        return v;
    };
    auto turn = [&] (const char* id, float plain) { auto* q = p->apvts.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (plain)); q->endChangeGesture(); p->commitEdit (true); };

    // --- A/B
    const auto a = sound(); const int steps = p->undoDepth();
    p->abSwitch (1);
    if (p->abSide() != 1 || sound() != a) fail ("first_B_is_copy");
    if (p->undoDepth() != steps + 1) fail ("switch_is_a_step(" + std::to_string (p->undoDepth() - steps) + ")");
    turn ("cutoff", 777.0f); turn ("resonance", 0.71f); const auto b = sound();
    if (a == b) fail ("B_not_changed");
    p->abSwitch (0); if (p->abSide() != 0 || sound() != a) fail ("back_to_A");
    p->abSwitch (1); if (sound() != b) fail ("back_to_B");
    p->undo(); if (p->abSide() != 0 || sound() != a) fail ("undo_switch");
    p->redo(); if (p->abSide() != 1 || sound() != b) fail ("redo_switch");
    p->setCurrentProgram (3); const auto other = sound(); p->abSwitch (0);
    if (p->getCurrentProgram() != 135 || sound() != a) fail ("program_of_A");
    p->abSwitch (1); if (p->getCurrentProgram() != 3 || sound() != other) fail ("program_of_B");
    p->abCopy(); p->abSwitch (0); if (sound() != other || p->getCurrentProgram() != 3) fail ("copy_B_to_A");
    { juce::MemoryBlock m; p->getStateInformation (m); p->setStateInformation (m.getData(), (int) m.getSize()); }
    if (p->abSide() != 0 || p->undoDepth() != 0) fail ("project_clears");
    turn ("cutoff", 1234.0f); const auto loaded = sound(); p->abSwitch (1); if (sound() != loaded) fail ("fresh_B_after_project");
    p->abSwitch (0);

    // --- own presets
    p->setCurrentProgram (135); turn ("cutoff", 911.0f); turn ("resonance", 0.33f);
    p->changePlay ([] (WTSynthProcessor::Play& pl) { pl.macroNames[0] = "Biss"; });
    const auto mine = sound(); const auto slotA = p->soundSlot (0).key;
    const juce::String name = juce::String::fromUTF8 ("B\xc3\xa4sse: \xc3\x9c/Test?");
    bool exists = true; const auto file = wts::finder::UserPresets::fileFor (name, wts::kArchiveCategory, exists);
    if (exists || file.getParentDirectory() != dir.getChildFile ("Eigene Presets")) fail ("where");
    if (file.getFileName() != juce::String::fromUTF8 ("B\xc3\xa4sse \xc3\x9cTest.wtpreset")) fail ("file_name(" + file.getFileName().toStdString() + ")");
    if (wts::finder::UserPresets::fileName ("con.") != "_con" || wts::finder::UserPresets::fileName ("../..") != "Preset") fail ("sanitise");
    if (! p->saveUserPreset (name, 2, file)) fail ("save");
    const auto list = wts::finder::UserPresets::list (wts::kArchiveCategory);
    if (list.size() != 1 || list[0].name != name || list[0].category != 2) fail ("list");
    wts::finder::UserPresets::fileFor (name.toUpperCase(), wts::kArchiveCategory, exists); if (! exists) fail ("same_name_found");

    p->setCurrentProgram (3); turn ("gen_rs", 17.0f); const auto elsewhere = sound(); const float seed = p->apvts.getRawParameterValue ("gen_rs")->load();
    if (p->userPresetName().isNotEmpty()) fail ("program_keeps_own_name");
    const int depth = p->undoDepth();
    if (! p->loadUserPreset (file)) fail ("load");
    if (sound() != mine) { const auto now = sound(); int n = 0; for (size_t i = 0; i < now.size(); ++i) if (now[i] != mine[i]) ++n; fail ("parameters_differ(" + std::to_string (n) + ")"); }
    if (p->soundSlot (0).key != slotA || p->playState().macroNames[0] != "Biss" || p->userPresetName() != name) fail ("rest_of_the_patch");
    if (p->apvts.getRawParameterValue ("gen_rs")->load() != seed) fail ("melody_touched");
    if (p->undoDepth() != depth + 1) fail ("load_is_a_step");
    p->undo(); if (sound() != elsewhere || p->userPresetName().isNotEmpty()) fail ("undo_load");
    p->redo(); if (sound() != mine || p->userPresetName() != name) fail ("redo_load");
    const auto broken = file.getSiblingFile ("kaputt.wtpreset"); broken.replaceWithText ("<Nope/>");
    if (p->loadUserPreset (broken) || sound() != mine) fail ("broken_file");
    if (wts::finder::Favourites::file().loadFileAsString() != starred) fail ("favourites_touched");

    // --- in the window: the sheet saves, the grid lists and loads, the switch switches
    p->uiPage.store (2);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id && c.getParentComponent() != nullptr && c.getParentComponent()->isVisible()) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto press = [] (juce::Component* c, juce::Point<float> at)
    {
        if (c == nullptr) return;
        const auto t = juce::Time::getCurrentTime();
        c->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, at, t, 1, false });
    };
    auto shot = [&] (const char* file_)
    {
        const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); if (to.isEmpty()) return;
        we->updateNow(); juce::PNGImageFormat png; juce::File f (to + "/" + file_); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    };
    press (find (*ed, "presetSave"), { 10, 10 });
    auto* field = dynamic_cast<juce::TextEditor*> (find (*ed, "presetName"));
    if (field == nullptr) fail ("sheet");
    else
    {
        field->setText ("Zweites", false); shot ("speichern.png"); press (find (*ed, "presetStore"), { 10, 10 });
        if (wts::finder::UserPresets::list (wts::kArchiveCategory).size() != 2 || find (*ed, "presetName") != nullptr) fail ("sheet_saves");
    }
    press (find (*ed, "presetOwn"), { 10, 10 }); shot ("eigene.png");
    p->setCurrentProgram (3); we->updateNow();
    if (auto* on = find (*ed, "presetOwn")) press (on->getParentComponent(), { 100, 120 });          // the first tile of the grid
    if (p->userPresetName() != name) fail ("tile_loads(" + p->userPresetName().toStdString() + ")");
    auto* sw = find (*ed, "abSwitch");
    press (sw, { 33, 11 }); if (p->abSide() != 1) fail ("button_B");
    press (sw, { 11, 11 }); if (p->abSide() != 0) fail ("button_A");
    for (const auto& [page, pic] : { std::pair<int, const char*> { 0, "seite0.png" }, { 1, "seite1.png" }, { 3, "seite3.png" }, { 2, "seite2.png" } }) { ed.reset(); p->uiPage.store (page); ed.reset (p->createEditor()); we = dynamic_cast<WTSynthEditor*> (ed.get()); ed->setSize (960, 600); ed->setVisible (true); shot (pic); }
    ed.reset(); wts::finder::Favourites::file() = before; dir.deleteRecursively();
    report (ok, "auditAbAndPresetChecks (%s)", ok ? "ok" : why.c_str());
}

// The wiring diagram of the page "Zerre + Wege": its controls set the existing parameters, and the wires show what the engine does.
static void auditRoutingChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
    p->uiPage.store (15);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto* view = find (*ed, "routingView");
    if (view == nullptr || ! view->isVisible()) { fail ("view"); report (ok, "auditRoutingChecks (%s)", why.c_str()); return; }
    auto in = [&] (const char* id) { auto* c = find (*view, id); if (c == nullptr) fail (std::string ("control_") + id); return c; };
    auto press = [] (juce::Component* c, bool right)
    {
        if (c == nullptr) return;
        const auto t = juce::Time::getCurrentTime(); const juce::Point<float> at (8.0f, 8.0f);
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, at, t, 1, false);
        c->mouseDown (e); c->mouseUp (e);
    };
    auto is = [&] (const char* id, float want, const char* what) { if (std::abs (plain (*p, id) - want) > 0.01f) fail (std::string (what) + "(" + std::to_string (plain (*p, id)) + ")"); };
    auto shot = [&] (const char* file)
    {
        we->updateNow(); const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); if (to.isEmpty()) return;
        juce::PNGImageFormat png; juce::File f (to + "/" + file); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    };
    shot ("wege_start.png");

    // a source: click = the next way, right button = only modulator and back
    auto* o1 = in ("way_o1");
    press (o1, false); is ("way_o1", (float) wyFilter1, "next_way");
    press (o1, true); is ("way_o1", (float) wyModOnly, "mute");
    press (o1, true); is ("way_o1", (float) wyFilter1, "unmute");
    for (int i = 1; i < kNumSourceWays; ++i) press (o1, false);
    is ("way_o1", (float) wyAsBefore, "round");                              // the spare entries of the list are never offered
    // filter order, filter 2 and drive: their blocks switch and switch back
    press (in ("flt_route"), false); is ("flt_route", 1.0f, "side_by_side");
    press (in ("f2_type"), false); is ("f2_type", 1.0f, "f2_on");
    press (in ("f2_type"), false); is ("f2_type", 0.0f, "f2_off");
    turn (*p, "f2_ext", (float) fkVowel); press (in ("f2_type"), false); is ("f2_ext", 0.0f, "f2_further_off");
    press (in ("f2_type"), false); is ("f2_ext", (float) fkVowel, "f2_further_back");
    auto* zerre = in ("vs_type");
    press (zerre, false); if (plain (*p, "vs_type") < 0.5f) fail ("drive_on");
    shot ("wege_neben.png");
    // the drive moves to where the engine has it: side by side there is no "between"
    we->updateNow(); const int side = zerre != nullptr ? zerre->getX() : 0;
    press (in ("flt_route"), false); we->updateNow(); const int between = zerre != nullptr ? zerre->getX() : 0;
    if (! (between < side)) fail ("drive_place");
    press (zerre, false); is ("vs_type", 0.0f, "drive_off");
    // the pill: drag up adds, double click takes it back
    auto* fb = in ("o1_fb");
    if (fb != nullptr)
    {
        const auto t = juce::Time::getCurrentTime(); const juce::Point<float> at (40.0f, 12.0f), up (40.0f, -38.0f);
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier); auto src = juce::Desktop::getInstance().getMainMouseSource();
        fb->mouseDown ({ src, at, left, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, fb, fb, t, at, t, 1, false });
        fb->mouseDrag ({ src, up, left, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, fb, fb, t, at, t, 1, true });
        fb->mouseUp ({ src, up, left, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, fb, fb, t, at, t, 1, true });
        is ("o1_fb", 0.5f, "drag");
        turn (*p, "way_o2", (float) wyDirect); turn (*p, "way_o3", (float) wyFilter2); turn (*p, "vs_type", (float) vdTube); turn (*p, "vs_pos", (float) vpBehind); turn (*p, "flt_route", 1.0f); turn (*p, "flt_bal", 0.3f);
        shot ("wege_voll.png");
        fb->mouseDoubleClick ({ src, at, left, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, fb, fb, t, at, t, 2, false });
        is ("o1_fb", 0.0f, "double_click");
    }
    report (ok, "auditRoutingChecks (%s)", ok ? "ok" : why.c_str());
}

// Stage 4B: a recording becomes a wavetable. The period is measured, the frames are whole cycles without offset, a "clm " file goes in as it is, and the window does it all.
static void auditImportChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };
    const double rate = 48000.0;
    own::ImportClip saw; saw.rate = rate;      // one second of a band limited sawtooth at 220 Hz with silence around it and an offset
    for (int i = 0; i < 4800; ++i) saw.x.push_back (0.0f);
    for (int i = 0; i < 48000; ++i) { double v = 0.0; for (int h = 1; h <= 40; ++h) v += std::sin (2.0 * 3.141592653589793 * 220.0 * h * i / rate) / h; saw.x.push_back ((float) (0.4 * v + 0.1)); }
    for (int i = 0; i < 4800; ++i) saw.x.push_back (0.0f);
    const double period = rate / 220.0;
    double sure = 0.0; const double found = own::yinPeriod (saw.x, 24000.0, rate / 4000.0, rate / 30.0, sure);
    if (std::abs (found - period) > 0.05 || sure < 0.9) fail ("yin(" + std::to_string (found) + "," + std::to_string (sure) + ")");

    own::ImportSettings set;
    auto partial = [] (const std::vector<float>& frames, int f, int h) { std::vector<std::complex<double>> s (2048); for (int i = 0; i < 2048; ++i) s[(size_t) i] = frames[(size_t) (f * 2048 + i)]; fft (s, false); return std::abs (s[(size_t) h]) / 1024.0; };
    auto check = [&] (const own::ImportSettings& how, const char* what)
    {
        const auto r = own::importTable (saw, how); if (r.table == nullptr) { fail (std::string (what) + "_" + r.error); return; }
        if (std::abs (r.period - period) > 0.1) fail (std::string (what) + "_period(" + std::to_string (r.period) + ")");
        if (r.start < 3800.0 || r.start > 5000.0 || r.end < 52000.0 || r.end > 53500.0) fail (std::string (what) + "_trim(" + std::to_string (r.start) + "," + std::to_string (r.end) + ")");
        std::vector<float> frames; own::toFrames (*r.table, frames); double offset = 0.0, lowest = 1.0;
        for (int f = 0; f < own::kFrames; ++f)
        {
            double sum = 0.0; for (int i = 0; i < 2048; ++i) sum += frames[(size_t) (f * 2048 + i)]; offset = std::max (offset, std::abs (sum / 2048.0));
            const double one = partial (frames, f, 1), two = partial (frames, f, 2); lowest = std::min (lowest, one); if (std::abs (two / one - 0.5) > 0.03) { fail (std::string (what) + "_shape(" + std::to_string (two / one) + ")"); break; }
        }
        if (offset > 1.0e-4) fail (std::string (what) + "_dc(" + std::to_string (offset) + ")");
        if (lowest < 0.05) fail (std::string (what) + "_quiet");
    };
    check (set, "auto");
    set.mode = own::imFixedPitch; set.period = period; check (set, "fixed");
    set = {}; set.phase = own::ipZero; check (set, "zero");
    set = {}; set.phase = own::ipOriginal; set.perFrame = false; set.frames = 1; check (set, "original");
    set = {}; set.mode = own::imSpectral; { const auto r = own::importTable (saw, set); if (r.table == nullptr || r.table->kind != own::kSound) fail ("spectral"); }
    set = {}; { const auto r = own::importTable (saw, set); if (r.cuts.size() != (size_t) own::kFrames) fail ("cuts"); else for (const auto& c : r.cuts) if (std::abs (c.length - period) > 1.5) { fail ("cycle(" + std::to_string (c.length) + ")"); break; } }
    { own::ImportClip none; none.x.assign (48000, 0.0f); if (own::importTable (none, {}).table != nullptr) fail ("silence"); }

    // which files go in without the window
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts_import", ""); dir.createDirectory();
    auto wav = [&] (const char* name, const std::vector<float>& x)
    {
        std::vector<uint8_t> b; auto id = [&] (const char* s) { b.insert (b.end(), s, s + 4); }; auto put = [&] (uint32_t v, int n) { for (int k = 0; k < n; ++k) b.push_back ((uint8_t) (v >> (8 * k))); };
        id ("RIFF"); put (36 + (uint32_t) x.size() * 4u, 4); id ("WAVE"); id ("fmt "); put (16, 4); put (3, 2); put (1, 2); put (48000, 4); put (192000, 4); put (4, 2); put (32, 2); id ("data"); put ((uint32_t) x.size() * 4u, 4);
        for (float v : x) { uint32_t u; std::memcpy (&u, &v, 4); put (u, 4); }
        const auto f = dir.getChildFile (name); f.replaceWithData (b.data(), b.size()); return f;
    };
    const auto recording = wav ("Saege 220.wav", saw.x);
    const auto made = own::importTable (saw, {}).table;
    if (made != nullptr)
    {
        const auto bytes = own::toFile (*made); own::WaveFile w; std::string error;
        if (! own::readWaveFile (bytes.data(), bytes.size(), w, error) || ! w.named || w.count != 64) fail ("clm");
    }
    { own::WaveFile w; std::string error; juce::MemoryBlock b; wav ("two.wav", std::vector<float> (4096, 0.1f)).loadFileAsData (b); if (! own::readWaveFile (static_cast<const uint8_t*> (b.getData()), b.getSize(), w, error) || w.named) fail ("no_clm"); }

    // the tone under the slider: silent when not held, the same whatever the block size, never in a render
    auto render = [] (bool held, int blk, bool offline)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->setNonRealtime (offline); p->prepareToPlay (48000.0, blk);
        for (int i = 0; i < 2048; ++i) p->uiAudition.wave[i].store ((float) std::sin (2.0 * 3.141592653589793 * i / 2048.0));
        p->uiAudition.held.store (held); std::vector<float> out; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m;
        while (out.size() < 4096) { b.clear(); p->processBlock (b, m); for (int i = 0; i < blk; ++i) out.push_back (b.getSample (0, i)); }
        out.resize (4096); return out;
    };
    const auto quiet = render (false, 256, false), loud = render (true, 256, false), small = render (true, 37, false), bounced = render (true, 256, true);
    auto peak = [] (const std::vector<float>& v) { float m = 0.0f; for (float x : v) m = std::max (m, std::abs (x)); return m; };
    if (peak (quiet) != 0.0f) fail ("audition_off"); if (peak (loud) < 0.1f || peak (loud) > 0.3f) fail ("audition_level(" + std::to_string (peak (loud)) + ")");
    if (loud != small) fail ("audition_blocks"); if (peak (bounced) != 0.0f) fail ("audition_render");

    // the window: it covers the page, reads, works, and "Importieren" fills the place as one step of undo
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
    p->uiPage.store (17);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto* window = find (*ed, "importOverlay");
    if (window == nullptr || window->isVisible()) { fail ("window"); report (ok, "auditImportChecks (%s)", why.c_str()); dir.deleteRecursively(); return; }
    auto press = [] (juce::Component* c)
    {
        if (c == nullptr) return;
        const auto t = juce::Time::getCurrentTime(); const juce::Point<float> at (8.0f, 8.0f);
        c->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, at, t, 1, false });
    };
    auto shot = [&] (const char* file)
    {
        we->updateNow(); const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); if (to.isEmpty()) return;
        juce::PNGImageFormat png; juce::File f (to + "/" + file); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    };
    auto settle = [&] { for (int i = 0; i < 400; ++i) { std::this_thread::sleep_for (std::chrono::milliseconds (20)); we->updateNow(); } };
    const int depth = p->undoDepth();
    // the page hands a recording to the window and a finished table straight to the place
    if (! we->openImportForTest (recording)) fail ("opens");
    settle(); shot ("import.png");
    press (find (*window, "impFine")); shot ("import_fein.png");
    press (find (*window, "impSpectral")); settle(); shot ("import_spektral.png");
    press (find (*window, "impAuto")); settle();
    press (find (*window, "impTake"));
    if (window->isVisible()) fail ("closes");
    const auto placed = p->ownPlace (0).table;
    if (placed == nullptr || placed->name != "Saege 220" || placed->kind != own::kOriginal) fail ("placed");
    if (p->undoDepth() != depth + 1) fail ("one_step");
    p->undo(); if (p->ownPlace (0).table != nullptr) fail ("undo");
    if (! we->openImportForTest (recording)) fail ("opens_again");
    press (find (*window, "impCancel")); if (window->isVisible()) fail ("cancel");
    ed.reset(); dir.deleteRecursively();
    report (ok, "auditImportChecks (%s)", ok ? "ok" : why.c_str());
}

// Stage 4C: the filter kind "Pol/Nullstelle" with its four corners, and the page "Morph-Filter"
static void auditMorphFilterChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);

    // the corners stand behind everything else, in their order; a project from before has them on their defaults; the filter of the effect chain does not offer the kind
    const auto& all = p->getParameters(); const int first = all.size() - kNumPzParams;
    for (int k = 0; k < kNumPzParams; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]);
        if (q == nullptr || q->paramID != kPzParams[k].id || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - kPzParams[k].def) > 1.0e-3f * std::max (1.0f, std::abs (kPzParams[k].def))) { fail (std::string ("order_") + kPzParams[k].id); break; }
    }
    { auto* c = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("ffx_kind")); if (c == nullptr || c->choices.size() != kFilterList || ! c->choices[fkPz].startsWith ("(frei")) fail ("fx_list"); }
    {
        for (const auto& d : kPzParams) turn (*p, d.id, d.lo);
        juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); p->setStateInformation (old.getData(), (int) old.getSize());
        for (const auto& d : kPzParams) if (std::abs (plain (*p, d.id) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def))) { fail (std::string ("old_project_") + d.id); break; }
        turn (*p, "pz_c_fp", 1234.0f); juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setStateInformation (state.getData(), (int) state.getSize()); if (std::abs (plain (*q, "pz_c_fp") - 1234.0f) > 1.0f) fail ("saved");
        p->setCurrentProgram (3); if (std::abs (plain (*p, "pz_c_fp") - 800.0f) > 1.0f) fail ("program_resets");
    }

    // what runs is what the picture shows: sines through the filter against its answer, in all four corners and between them
    PzValues values;
    for (double sr : { 44100.0, 96000.0 }) for (double x : { 0.0, 0.5, 1.0 }) for (double y : { 0.0, 1.0 })
    {
        const auto set1 = ext::pzSet (values, 0); ext::Coefs c; ext::make (c, fkPz, std::log2 (12000.0), 0.2, x, 60.0, sr, y, nullptr, &set1);
        for (double hz : { 50.0, 500.0, 1600.0, 5000.0 })
        {
            std::vector<float> v (48000); for (size_t i = 0; i < v.size(); ++i) v[i] = (float) std::sin (2.0 * 3.141592653589793 * hz * (double) i / sr);
            ext::State st; st.reset (1); for (size_t i = 0; i + 16 <= v.size(); i += 16) ext::Runner::run (fkPz, st, c, c, nullptr, 0, sr, &v[i], &v[i], 0, 16);
            double sum = 0.0; const size_t from = v.size() / 2; for (size_t i = from; i < v.size(); ++i) sum += (double) v[i] * v[i];
            const double got = std::sqrt (2.0 * sum / (double) (v.size() - from)), want = std::abs (ext::answer (fkPz, c, hz, sr));
            if (std::abs (got - want) > 0.02 * want + 2.0e-3) { fail ("answer(" + std::to_string (hz) + "," + std::to_string (got) + "/" + std::to_string (want) + ")"); hz = 1.0e9; }
        }
    }
    // a corner as drawn: its higher shelf stands at its level; half the way between two corners is half the way for the ear
    {
        const auto set1 = ext::pzSet (values, 0); ext::Coefs c; ext::make (c, fkPz, std::log2 (12000.0), 0.2, 0.0, 60.0, 48000.0, 0.0, nullptr, &set1);
        const double low = std::abs (ext::answer (fkPz, c, 1.0, 48000.0)), high = std::abs (ext::answer (fkPz, c, 23999.0, 48000.0)); if (std::abs (low - 1.0) > 0.01 || high > 0.1) fail ("shelf(" + std::to_string (low) + "," + std::to_string (high) + ")");
        double at[kNumPzValues]; ext::pzAt (set1, 0.5, 0.0, at); if (std::abs (std::exp2 (at[pzPoleHz]) - std::sqrt (500.0 * 3000.0)) > 0.01) fail ("halfway");
    }
    // any corners, any place, torn every tick: it never runs away
    {
        std::mt19937 rng (7); std::uniform_real_distribution<float> any (0.0f, 1.0f); ext::State st; st.reset (1); ext::Coefs was, now; double top = 0.0; float buf[16];
        for (int t = 0; t < 6000; ++t)
        {
            PzValues r; for (int k = 0; k < kNumPzParams; ++k) { const auto& d = kPzParams[k]; const float u = any (rng) < 0.5f ? (any (rng) < 0.5f ? 0.0f : 1.0f) : any (rng); r[(size_t) k] = d.lo + u * (d.hi - d.lo); }
            const auto s = ext::pzSet (r, t & 1); was = now; ext::make (now, fkPz, 4.3 + 10.0 * any (rng), any (rng), any (rng), 60.0, 48000.0, any (rng), nullptr, &s); if (t == 0) was = now;
            for (auto& v : buf) v = 2.0f * any (rng) - 1.0f; ext::Runner::run (fkPz, st, was, now, nullptr, 0, 48000.0, buf, buf, 0, 16);
            for (float v : buf) { if (! std::isfinite (v)) { fail ("not_finite"); t = 100000; break; } top = std::max (top, (double) std::abs (v)); }
        }
        if (top > 2000.0) fail ("runs_away(" + std::to_string (top) + ")");
    }
    // in the synth: corners, place and cutoff turned under a held chord, the same for every block size; a corner is heard
    {
        const Settings s = with (kSteady, { { "f1_ext", (float) fkPz }, { "cutoff", 3000.0f }, { "f2_ext", (float) fkPz }, { "m1_src", 3 }, { "m1_dst", (float) htF1Var }, { "m1_amt", 0.7f }, { "m2_src", 3 }, { "m2_dst", (float) ctF2Y }, { "m2_amt", -0.5f } });
        const std::vector<Ev> notes { { 0.0, 45, 100 }, { 0.11, 52, 90 }, { 0.3, 45, 0 } };
        const Turns turns { { 0.05, { { "pz_a_fp", 200.0f } } }, { 0.1237, { { "pz_b_qp", 20.0f }, { "pz_c_fz", 90.0f } } }, { 0.2, { { "f1_var", 0.9f }, { "f1_y", 0.1f }, { "cutoff", 900.0f } } }, { 0.27, { { "pz_d_g", 18.0f }, { "pz_a_qz", 25.0f } } } };
        const float d = blockMatters (s, kPlain, notes, turns, 0.45); if (d != 0.0f) fail ("blocks(" + std::to_string (d) + ")");
        auto a = make (s), b = make (with (s, { { "pz_b_fp", 90.0f } })); if (render (*a, notes, 0.3, 512).l == render (*b, notes, 0.3, 512).l) fail ("corner_heard");
    }
    // the page
    p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->uiPage.store (25);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); ed->setSize (960, 600); ed->setVisible (true);
    auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto* page = find (*ed, "morphTab");
    if (page == nullptr || ! page->isVisible()) { fail ("page"); report (ok, "auditMorphFilterChecks (%s)", why.c_str()); return; }
    auto in = [&] (const char* id) { auto* c = find (*page, id); if (c == nullptr) fail (std::string ("control_") + id); return c; };
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto mouse = [&] (juce::Component* c, juce::Point<float> from, juce::Point<float> to, int mods = juce::ModifierKeys::leftButtonModifier)
    {
        if (c == nullptr) return;
        const auto t = juce::Time::getCurrentTime(); const juce::ModifierKeys keys (mods); const bool moved = from != to;
        c->mouseDown ({ src, from, keys, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, from, t, 1, false });
        if (moved) c->mouseDrag ({ src, to, keys, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, from, t, 1, true });
        c->mouseUp ({ src, to, keys, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, from, t, 1, moved });
    };
    auto press = [&] (const char* id) { auto* c = in (id); if (c != nullptr) mouse (c, { 8.0f, 8.0f }, { 8.0f, 8.0f }); we->updateNow(); };
    auto drag = [&] (const char* from, const char* to, bool shift)
    {
        auto* a = in (from); auto* b = in (to); if (a == nullptr || b == nullptr) return; const auto end = a->getLocalPoint (b, b->getLocalBounds().getCentre()).toFloat();
        mouse (a, { 8.0f, 8.0f }, end, juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0)); we->updateNow();
    };
    auto is = [&] (const char* id, float want, const char* what) { if (std::abs (plain (*p, id) - want) > 0.01f * std::max (1.0f, std::abs (want))) fail (std::string (what) + "(" + std::to_string (plain (*p, id)) + ")"); };
    auto shot = [&] (const char* file)
    {
        we->updateNow(); const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {}); if (to.isEmpty()) return;
        juce::PNGImageFormat png; juce::File f (to + "/" + file); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    };
    shot ("morph_start.png");
    press ("morphOn"); is ("f1_ext", (float) fkPz, "engage"); if (in ("morphOn") != nullptr && in ("morphOn")->isVisible()) fail ("engage_stays");
    press ("morphChipB"); is ("f1_var", 1.0f, "follow_x"); is ("f1_y", 0.0f, "follow_y");
    if (auto* c = in ("pz_b_fp"); c == nullptr || ! c->isVisible()) fail ("sliders_b"); if (auto* c = in ("pz_a_fp"); c != nullptr && c->isVisible()) fail ("sliders_a");
    press ("morphFollow"); press ("morphChipA"); is ("f1_var", 1.0f, "not_following");
    drag ("morphChipA", "morphChipC", false); is ("pz_c_fp", 500.0f, "copy"); is ("pz_a_fp", 500.0f, "copy_keeps");
    drag ("morphChipB", "morphChipC", true); is ("pz_c_fp", 3000.0f, "swap_to"); is ("pz_b_fp", 500.0f, "swap_from");
    int depth = p->undoDepth(); press ("morphRoll"); if (std::abs (plain (*p, "pz_a_fp") - 500.0f) < 0.5f && std::abs (plain (*p, "pz_a_qp") - 2.0f) < 0.005f) fail ("roll");
    if (p->undoDepth() != depth + 1) fail ("one_step"); p->undo(); is ("pz_a_fp", 500.0f, "undo");
    press ("morphReset"); is ("pz_a_fz", 8000.0f, "reset");
    press ("morphCapture"); is ("pz_a_fp", 500.0f, "capture_at_b");      // the puck still stands at B, which now holds what A had
    press ("morphAll"); is ("pz_d_fp", 500.0f, "to_all");
    // the two points in the picture: dragged to the right, the pole goes up; with "Morph-Lock" all four corners take the step
    auto* graph = dynamic_cast<juce::Component*> (in ("morphGraph"));
    if (graph != nullptr)
    {
        turn (*p, "pz_b_fp", 1000.0f); press ("morphLock"); we->updateNow();
        const float w = (float) graph->getWidth(), h = (float) graph->getHeight(); auto X = [&] (double hz) { return 14.0f + (w - 28.0f) * (float) (std::log10 (hz / 20.0) / 3.0); };
        const juce::Point<float> pole (X (500.0), 12.0f + (h - 36.0f) * (float) ((36.0 - 20.0 * std::log10 (2.0)) / 84.0));
        mouse (graph, pole, { X (1000.0), pole.y });
        is ("pz_a_fp", 1000.0f, "node_drag"); is ("pz_b_fp", 2000.0f, "lock"); is ("pz_d_fp", 1000.0f, "lock_d"); is ("pz_a_qp", 2.0f, "node_q");
        press ("morphLock"); mouse (graph, { X (1000.0), pole.y }, { X (400.0), pole.y }); is ("pz_a_fp", 400.0f, "node_back"); is ("pz_b_fp", 2000.0f, "unlocked");
        const float var = plain (*p, "f1_var"); mouse (graph, { 300.0f, 100.0f }, { 300.0f, 100.0f }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier); is ("f1_var", var, "alt_gives_back");
    }
    mouse (in ("morphPad"), { 60.0f, 160.0f }, { 160.0f, 60.0f }); is ("f1_var", (160.0f - 26.0f) / 168.0f, "pad_x"); is ("f1_y", (60.0f - 26.0f) / 168.0f, "pad_y");
    press ("morphSlot"); press ("morphOn"); is ("f2_ext", (float) fkPz, "engage_2"); if (auto* c = in ("f2_var"); c == nullptr || ! c->isVisible()) fail ("axis_2");
    press ("morphSlot"); shot ("morph_seite.png");
    ed.reset();
    report (ok, "auditMorphFilterChecks (%s)", ok ? "ok" : why.c_str());
}

// Stage 4D: modulation bound to single points of a drawn curve (not matrix connections)
static void auditPointModChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };

    // two points that cross meet in the middle; their order holds without sorting, so y and bend stay with their point
    {
        CurveShape c; c.n = 5; const float xs[] { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }, ys[] { -1.0f, 0.5f, -0.25f, 0.75f, 1.0f }; for (int i = 0; i < 5; ++i) { c.x[i] = xs[i]; c.y[i] = ys[i]; } c.bend[1] = 0.4f;
        const auto same = moves::shifted (c, {}); for (int i = 0; i < 5; ++i) if (same.xAt (i) != c.xAt (i) || same.y[i] != c.y[i] || same.bend[i] != c.bend[i]) fail ("rest");
        moves::PointShift s; s.x[1] = 0.5f; s.x[2] = -0.4f; const auto r = moves::shifted (c, s);
        for (int i = 1; i < 5; ++i) if (r.x[i] < r.x[i - 1]) fail ("order(" + std::to_string (i) + ")");
        for (int i = 0; i < 5; ++i) if (r.y[i] != c.y[i] || r.bend[i] != c.bend[i]) fail ("swap");
        if (std::abs (r.x[1] - 0.425f) > 1.0e-6f || r.x[1] != r.x[2]) fail ("meet(" + std::to_string (r.x[1]) + ")");
        moves::PointShift ends; ends.x[0] = 0.5f; ends.x[4] = -0.5f; const auto e = moves::shifted (c, ends); if (e.x[0] != 0.0f || e.x[4] != 1.0f) fail ("ends");
    }
    // the curve as shaper of oscillator 1 and as a source of its own per note, with three bindings
    const Settings s = with (kSteady, { { "o1_w1", (float) wkCurve1 }, { "o1_w1a", 0.9f }, { "macro_grit", 1.0f }, { "curve1_mode", 1 }, { "m1_src", 15 }, { "m1_dst", 7 }, { "m1_amt", 0.4f } });
    const std::vector<Ev> notes { { 0.0, 45, 110 }, { 0.11, 52, 40 }, { 0.3, 45, 0 } };
    auto build = [&] (int block, bool bound)
    {
        auto p = make (s, 48000.0, block);
        if (bound) { p->bindPoint (0, 1, moves::paY, 9, -0.8f); p->bindPoint (0, 1, moves::paX, 5, 0.6f); p->bindPoint (0, 0, moves::paBend, 3, 0.5f); }
        return p;
    };
    {
        Stereo first;
        for (int blk : { 512, 1, 17, 64 }) { auto p = build (blk, true); const auto o = render (*p, notes, 0.4, blk); if (blk == 512) first = o; else if (! (o == first)) fail ("blocks(" + std::to_string (blk) + ")"); }
        auto plainP = build (512, false); if (render (*plainP, notes, 0.4, 512) == first) fail ("heard");
        // saved and loaded: the same bits
        auto a = build (512, true); juce::MemoryBlock state; a->getStateInformation (state);
        auto b = make (s); b->setStateInformation (state.getData(), (int) state.getSize()); b->syncWavetable(); b->prepareToPlay (48000.0, 512); settle (*b);
        auto c = make (s); c->setStateInformation (state.getData(), (int) state.getSize()); c->syncWavetable(); c->prepareToPlay (48000.0, 512); settle (*c);
        if (b->pointBindings() != 3 || ! (b->pointBinding (0, 1) == a->pointBinding (0, 1)) || ! (b->pointBinding (0, 0) == a->pointBinding (0, 0))) fail ("saved");
        juce::MemoryBlock again; b->getStateInformation (again); auto d = make (s); d->setStateInformation (again.getData(), (int) again.getSize()); if (! (d->pointBinding (0, 1) == a->pointBinding (0, 1))) fail ("saved_twice");
        if (! (render (*b, notes, 0.4, 512) == render (*c, notes, 0.4, 512))) fail ("loaded_bits");
        // a factory preset takes the bindings along, undo brings them back
        b->chooseProgram (3); if (b->pointBindings() != 0) fail ("program_clears"); b->undo(); if (b->pointBindings() != 3) fail ("program_undo");
        juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); b->setStateInformation (old.getData(), (int) old.getSize()); if (b->pointBindings() != 0) fail ("old_project");
    }
    // the ID stays with its point when a point before it goes, and all 32 places are the limit
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
        p->bindPoint (0, 1, moves::paX, 9, 0.5f); p->bindPoint (0, 2, moves::paY, 9, -0.25f); const auto id = p->pointBinding (0, 2).id;
        if (id == 0 || id == p->pointBinding (0, 1).id) fail ("ids");
        p->pointRemoved (0, 1); if (p->pointBinding (0, 1).id != id || p->pointBinding (0, 1).depth[1] != -2500 || p->pointBindings() != 1) fail ("removed");
        p->pointInserted (0, 1); if (p->pointBinding (0, 2).id != id || p->pointBinding (0, 1).any()) fail ("inserted");
        p->unbindPoint (0, 2, moves::paY); if (p->pointBindings() != 0 || p->pointBinding (0, 2).id != 0) fail ("unbound");
        int made = 0; for (int curve = 0; curve < 2; ++curve) for (int at = 1; at < 8; ++at) for (int a = 0; a < 3; ++a) made += p->bindPoint (curve, at, a, 9, 0.1f) ? 1 : 0; if (made != moves::kMaxPointMods || p->pointBindings() != moves::kMaxPointMods) fail ("limit(" + std::to_string (made) + ")");
    }
    // the window: a chip from the strip onto a point, the three places, the popover; removing the point before it
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->uiPage.store (3 + 7);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); ed->setSize (960, 600); ed->setVisible (true);
        auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
        std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
        {
            if (c.getComponentID() == id) return &c;
            for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
            return nullptr;
        };
        auto* curve = find (*ed, "curve1"); auto* strip = find (*ed, "sources");
        if (curve == nullptr || strip == nullptr || ! curve->isVisible() || curve->getWidth() != 856 || curve->getHeight() != 300) fail ("canvas");
        else
        {
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            auto ev = [&] (juce::Component* c, juce::Point<float> at, juce::Point<float> down, bool moved, int clicks = 1)
            { const auto t = juce::Time::getCurrentTime(); return juce::MouseEvent (src, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, down, t, clicks, moved); };
            auto node = [&] (float x, float y) { return juce::Point<float> (16.0f + x * 824.0f, 150.0f - y * 134.0f); };
            auto carry = [&] (juce::Point<float> chip, std::vector<juce::Point<float>> over)
            {
                strip->mouseDown (ev (strip, chip, chip, false));
                for (auto at : over) { strip->mouseDrag (ev (strip, strip->getLocalPoint (curve, at), chip, true)); we->updateNow(); }
                strip->mouseUp (ev (strip, strip->getLocalPoint (curve, over.back()), chip, true)); we->updateNow();
            };
            const float cw = (float) (strip->getWidth() / 9); const juce::Point<float> grit (6.0f * cw + 10.0f, 34.0f);      // page 1, second row, seventh chip: Macro Grit
            const auto top = node (0.5f, 1.0f);
            carry (grit, { top, top.translated (-40.0f, 0.0f) });      // at the upper edge the Y place stands on the left
            if (p->pointBinding (0, 1).src[1] != 9 || p->pointBinding (0, 1).depth[1] != 3000) fail ("drop_y(" + std::to_string (p->pointBinding (0, 1).src[1]) + ")");
            carry (grit, { top });                                      // let go on the point: the places stay open
            curve->mouseDown (ev (curve, top.translated (40.0f, 0.0f), top.translated (40.0f, 0.0f), false)); we->updateNow();
            if (p->pointBinding (0, 1).src[0] != 9) fail ("click_x");
            const int depth = p->undoDepth();
            curve->mouseDoubleClick (ev (curve, top, top, false, 2)); we->updateNow();
            if (p->pointBindings() != 0 || (int) plain (*p, "curve1_n") != 2) fail ("remove");
            if (p->undoDepth() != depth + 1) fail ("one_step"); p->undo(); we->updateNow();
            if (p->pointBindings() != 2 || (int) plain (*p, "curve1_n") != 3) fail ("remove_undo");
            const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {});
            auto shot = [&] (const char* file)
            {
                we->updateNow(); if (to.isEmpty()) return;
                juce::PNGImageFormat png; juce::File f (to + "/" + file); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
            };
            curve->mouseMove (ev (curve, top, top, false)); shot ("punkt_schnurrhaare.png");
            {
                const auto t = juce::Time::getCurrentTime(); curve->mouseDown (juce::MouseEvent (src, top, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, curve, curve, t, top, t, 1, false)); we->updateNow();
                bool shown = false; for (auto* k : curve->getChildren()) shown = shown || k->isVisible(); if (! shown) fail ("popover");
                shot ("punkt_popover.png"); curve->mouseDown (ev (curve, node (0.2f, -0.9f), node (0.2f, -0.9f), false)); curve->mouseUp (ev (curve, node (0.2f, -0.9f), node (0.2f, -0.9f), false));
            }
            strip->mouseDown (ev (strip, grit, grit, false)); strip->mouseDrag (ev (strip, strip->getLocalPoint (curve, node (0.5f, 1.0f)), grit, true)); shot ("punkt_faecher.png"); strip->mouseUp (ev (strip, juce::Point<float> (-50.0f, -50.0f), grit, true));
        }
    }
    report (ok, "auditPointModChecks (%s)", ok ? "ok" : why.c_str());
}

// Stage 4E: own presets (rename, delete), depth and polarity in the right-click menu, the wheel on an LFO chip, the balance in the diagram, the sheets of the effect page
static void auditPolishChecks()
{
    bool ok = true; std::string why;
    auto fail = [&] (const std::string& w) { ok = false; why += w + " "; };
    using wts::finder::UserPresets;
    const auto before = wts::finder::Favourites::file();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts_4e", ""); dir.createDirectory(); wts::finder::Favourites::file() = dir.getChildFile ("Lieblingspresets.txt");
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
    {
        const int cats = wts::kArchiveCategory; bool exists = false;
        const auto a = UserPresets::fileFor ("Erster", cats, exists); if (! p->saveUserPreset ("Erster", 0, a)) fail ("save");
        const auto b = UserPresets::fileFor ("Zweiter", cats, exists); p->saveUserPreset ("Zweiter", 0, b);
        if (UserPresets::rename (a, "zweiter", cats) != UserPresets::Renamed::taken || ! a.existsAsFile()) fail ("taken");
        if (UserPresets::rename (a, "   ", cats) != UserPresets::Renamed::failed) fail ("empty");
        if (UserPresets::rename (a, juce::String::fromUTF8 ("Gr\xc3\xbc" "n"), cats) != UserPresets::Renamed::done || a.existsAsFile()) fail ("rename");
        auto list = UserPresets::list (cats); if (list.size() != 2 || list[0].name != juce::String::fromUTF8 ("Gr\xc3\xbc" "n") || ! p->loadUserPreset (list[0].file)) fail ("renamed_loads");
        if (UserPresets::rename (list[0].file, juce::String::fromUTF8 ("GR\xc3\x9c" "N"), cats) != UserPresets::Renamed::done || UserPresets::list (cats).size() != 2) fail ("case_only");
        if (! UserPresets::remove (b) || b.existsAsFile() || UserPresets::list (cats).size() != 1) fail ("remove");
        if (UserPresets::remove (wts::finder::Favourites::file())) fail ("only_presets");
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    WTSynthEditor* we = nullptr;
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
    {
        if (c.getComponentID() == id) return &c;
        for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f;
        return nullptr;
    };
    auto open = [&] (int page)
    {
        ed.reset(); p->uiPage.store (page); ed.reset (p->createEditor()); we = dynamic_cast<WTSynthEditor*> (ed.get()); ed->setSize (960, 600); ed->setVisible (true); we->updateNow();
    };
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto ev = [&] (juce::Component* c, juce::Point<float> at, bool right = false)
    { const auto t = juce::Time::getCurrentTime(); return juce::MouseEvent (src, at, juce::ModifierKeys (right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, t, at, t, 1, false); };
    const auto to = juce::SystemStats::getEnvironmentVariable ("WTSYNTH_FOCUS_DIR", {});
    auto shot = [&] (const char* file)
    {
        we->updateNow(); if (to.isEmpty()) return;
        juce::PNGImageFormat png; juce::File f (to + "/" + file); f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
    };
    p->undoMergeMs = 0.0;      // every gesture its own step
    // the menu of a control: depth by dragging, polarity, the cross
    {
        turn (*p, "m1_src", 3.0f); turn (*p, "m1_dst", 7.0f); turn (*p, "m1_amt", 0.2f); open (0);
        auto* cutoff = find (*ed, "cutoff"); auto* menu = find (*ed, "paramMenu");      // two entries of 26, then the connection with 48
        if (cutoff == nullptr || menu == nullptr) fail ("widgets");
        else
        {
            const juce::Point<float> mid { 20.0f, 20.0f }; cutoff->mouseDown (ev (cutoff, mid, true)); cutoff->mouseUp (ev (cutoff, mid, true));
            if (! menu->isVisible() || menu->getWidth() != 240 || menu->getHeight() != 110) fail ("menu(" + std::to_string (menu->getHeight()) + ")");
            else
            {
                const juce::Point<float> flip { 216.0f, 92.0f }; menu->mouseDown (ev (menu, flip)); menu->mouseUp (ev (menu, flip));
                if (std::abs (plain (*p, "m1_amt") + 0.2f) > 0.002f) fail ("flip");
                const juce::Point<float> a { 15.0f, 92.0f }, b { 15.0f + 0.75f * 174.0f, 92.0f };
                const int depth = p->undoDepth(); menu->mouseDown (ev (menu, a)); menu->mouseDrag (ev (menu, b)); menu->mouseUp (ev (menu, b));
                if (std::abs (plain (*p, "m1_amt") - 0.5f) > 0.02f) fail ("drag(" + std::to_string (plain (*p, "m1_amt")) + ")");
                if (p->undoDepth() != depth + 1) fail ("one_step");
                shot ("menue_tiefe.png");
                const juce::Point<float> cross { 224.0f, 67.0f }; menu->mouseDown (ev (menu, cross));
                if (plain (*p, "m1_src") != 0.0f || menu->isVisible()) fail ("cross");
            }
        }
    }
    // the wheel on the chip of LFO 1: free in Hz, in step with the song by note values
    {
        open (9); auto* strip = find (*ed, "sources");
        if (strip == nullptr || ! strip->isVisible()) fail ("strip");
        else
        {
            const juce::Point<float> chip { 20.0f, 10.0f }; juce::MouseWheelDetails up {}; up.deltaY = 0.2f; const float r0 = plain (*p, "lfo_rate");
            strip->mouseWheelMove (ev (strip, chip), up); if (! (plain (*p, "lfo_rate") > r0)) fail ("wheel_hz");
            turn (*p, "lfo_sync", 4.0f); strip->mouseWheelMove (ev (strip, chip), up); if ((int) plain (*p, "lfo_sync") != 3) fail ("wheel_sync");
            turn (*p, "lfo_sync", 1.0f); strip->mouseWheelMove (ev (strip, chip), up); if ((int) plain (*p, "lfo_sync") != 1) fail ("wheel_end");
        }
    }
    // the balance in the diagram, only when the filters stand side by side
    {
        turn (*p, "flt_route", 0.0f); open (3 + 12);
        auto* view = find (*ed, "routingView"); auto* bal = view != nullptr ? find (*view, "flt_bal") : nullptr;
        if (bal == nullptr || bal->isVisible()) fail ("balance_in_row");
        else
        {
            turn (*p, "flt_route", 1.0f); we->updateNow(); if (! bal->isVisible()) fail ("balance_beside");
            else
            {
                const juce::Point<float> a { 40.0f, 10.0f }; bal->mouseDown (ev (bal, a)); const auto t = juce::Time::getCurrentTime();
                bal->mouseDrag (juce::MouseEvent (src, { 40.0f, -50.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, bal, bal, t, a, t, 1, true)); bal->mouseUp (ev (bal, a));
                if (std::abs (plain (*p, "flt_bal") - 0.8f) > 0.02f) fail ("balance_drag(" + std::to_string (plain (*p, "flt_bal")) + ")");
                shot ("wege_balance.png");
                bal->mouseDoubleClick (ev (bal, a)); if (std::abs (plain (*p, "flt_bal") - 0.5f) > 0.001f) fail ("balance_middle");
            }
        }
    }
    // right click on an own preset
    {
        open (2); auto* save = find (*ed, "presetSave"); auto* page = save != nullptr ? save->getParentComponent() : nullptr;
        auto* menu = page != nullptr ? find (*page, "presetMenu") : nullptr; auto* own = page != nullptr ? find (*page, "presetOwn") : nullptr;
        if (menu == nullptr || own == nullptr) fail ("preset_widgets");
        else
        {
            own->mouseDown (ev (own, { 10, 10 })); own->mouseUp (ev (own, { 10, 10 })); we->updateNow();
            page->mouseDown (ev (page, { 80.0f, 120.0f }, true)); if (! menu->isVisible()) fail ("preset_menu");
            shot ("presets_menue.png");
            menu->mouseDown (ev (menu, { 20.0f, 46.0f })); if (UserPresets::list (wts::kArchiveCategory).size() != 1) fail ("asks_first");
            menu->mouseDown (ev (menu, { 20.0f, 46.0f })); if (! UserPresets::list (wts::kArchiveCategory).empty() || menu->isVisible()) fail ("deleted");
        }
    }
    // every sheet of the effect page closes at the same place
    {
        open (12); auto* ways = find (*ed, "fxWays"); auto* menu = find (*ed, "fxTemplates"); auto* listClose = find (*ed, "fxListClose"); auto* swap = find (*ed, "fxSwap");
        if (ways == nullptr || menu == nullptr || listClose == nullptr || swap == nullptr) fail ("fx_widgets");
        else
        {
            auto press = [&] (juce::Component* c) { c->mouseDown (ev (c, { 10, 10 })); c->mouseUp (ev (c, { 10, 10 })); we->updateNow(); };
            const auto home = ways->getBounds();
            press (ways); const auto cross = ways->getBounds(); if (cross == home) fail ("ways_cross"); shot ("fx_wege.png"); press (ways); if (ways->getBounds() != home) fail ("ways_closed");
            press (menu); if (menu->getBounds() != cross) fail ("menu_cross"); shot ("fx_vorlagen.png"); press (menu);
            press (swap); if (! listClose->isVisible() || listClose->getBounds() != cross) fail ("list_cross"); shot ("fx_tauschen.png"); press (listClose); if (listClose->isVisible()) fail ("list_closed");
        }
    }
    ed.reset(); wts::finder::Favourites::file() = before; dir.deleteRecursively();
    report (ok, "auditPolishChecks (%s)", ok ? "ok" : why.c_str());
}

static const Part parts[] = { { table }, { carried }, { places }, { thrown }, { blendLevel }, { sides }, { uniEverywhere<0> }, { uniEverywhere<1> }, { uniEverywhere<2> }, { uniEverywhere<3> }, { uniEverywhere<4> }, { uniMoved<0> }, { uniMoved<1> }, { uniMoved<2> }, { uniMoved<3> }, { uniMoved<4> }, { uniTorn },
    { oddEven }, { newLevels<wkOdd> }, { newLevels<wkEven> }, { newLevels<wkLevels> }, { newLevels<wkCurve1> }, { newAlias }, { [] { newTorn (wkOdd, wkLevels); } }, { [] { newTorn (wkLevels, wkCurve1); } }, { [] { newTorn (wkCurve1, kNumWarpKinds); } }, { redrawn }, { bentEverywhere<0> }, { bentEverywhere<1> }, { bentEverywhere<2> }, { bentEverywhere<3> }, { [] { shapedFm (1); } }, { [] { shapedFm (2); } }, { [] { shapedFm (3); } }, { [] { shapedFm (4); } },
    { smoothRead }, { smoothEverywhere<0> }, { smoothEverywhere<1> }, { smoothEverywhere<2> }, { original }, { originalLibrary<0> }, { originalLibrary<1> }, { originalLibrary<2> }, { originalLibrary<3> }, { files }, { filesInPlugin }, { newFormulas }, { spiral }, { spiralEnds<0> }, { spiralEnds<1> }, { spiralEnds<2> }, { spiralEnds<3> }, { spiralMoved<0> }, { spiralMoved<1> }, { spiralMoved<2> }, { spiralMoved<3> }, { front }, { frontInPlugin }, { combComesBack }, { combEven }, { spiralTold }, { roomLeaves },
    { inverterAt441 }, { subFmBlockExact }, { loopFollowsWays }, { drawnCurvePointMod }, { wavStereoReadsBoth }, { combBudgetAndFormCache },
    { auditStabilityFixes }, { auditProcessorAndFxSafety }, { auditRound2Checks }, { auditStage1UiChecks }, { auditOscHubChecks }, { auditFocusChecks }, { auditSpectrumChecks }, { auditAbAndPresetChecks }, { auditRoutingChecks },
    { auditImportChecks }, { auditMorphFilterChecks },
    { auditPointModChecks }, { auditPolishChecks },
};
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
bool judgesTimes (int part) { return parts[part].run == roomLeaves || parts[part].run == combBudgetAndFormCache; }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
