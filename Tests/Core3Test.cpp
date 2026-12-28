// Tests of the order "Hybrid 5b: Klangkern 2, zweiter Teil" (docs/Hybrid-Plan.md, section 14): the parameters at the very end, how the copies of a unison lie, five more shapers, smooth reading of tables,
// tables from the waves of a sound and from files, formulas, spirals, the room up front. "WTSynthHostTests core3 <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core3Test.h"
#include "UniShape.h"
#include "Formula.h"
#include "TableFile.h"
#include "SpectralModel.h"
#include "Fft.h"
#include <chrono>
#include <cstring>
#include <complex>
#include <map>
#include <random>

namespace core3test
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using namespace synthrig;
using Turns = std::vector<std::pair<double, Settings>>;
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static float plain (WTSynthProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q == nullptr ? -99.0f : q->convertFrom0to1 (q->getValue()); }

// ------------------------------------------------ step 1: parameters and targets
static int off (WTSynthProcessor& p) { int n = 0; for (const auto& d : kC6Params) n += std::abs (plain (p, d.id) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); return n; }      // how many parameters are not on their default
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumC6Params; int bad = 0;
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

static const Part parts[] = { { table }, { carried }, { places }, { thrown }, { blendLevel }, { sides }, { uniEverywhere<0> }, { uniEverywhere<1> }, { uniEverywhere<2> }, { uniEverywhere<3> }, { uniEverywhere<4> }, { uniMoved<0> }, { uniMoved<1> }, { uniMoved<2> }, { uniMoved<3> }, { uniMoved<4> }, { uniTorn },
    { oddEven }, { newLevels<wkOdd> }, { newLevels<wkEven> }, { newLevels<wkLevels> }, { newLevels<wkCurve1> }, { newAlias }, { [] { newTorn (wkOdd, wkLevels); } }, { [] { newTorn (wkLevels, wkCurve1); } }, { [] { newTorn (wkCurve1, kNumWarpKinds); } }, { redrawn }, { bentEverywhere<0> }, { bentEverywhere<1> }, { bentEverywhere<2> }, { bentEverywhere<3> }, { [] { shapedFm (1); } }, { [] { shapedFm (2); } }, { [] { shapedFm (3); } }, { [] { shapedFm (4); } },
    { smoothRead }, { smoothEverywhere<0> }, { smoothEverywhere<1> }, { smoothEverywhere<2> }, { original }, { originalLibrary<0> }, { originalLibrary<1> }, { originalLibrary<2> }, { originalLibrary<3> }, { files }, { filesInPlugin }, { newFormulas },
};
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
