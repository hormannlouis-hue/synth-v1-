// Tests of the order "Hybrid 5b: Klangkern 2, zweiter Teil" (docs/Hybrid-Plan.md, section 14): the parameters at the very end, how the copies of a unison lie, five more shapers, smooth reading of tables,
// tables from the waves of a sound and from files, formulas, spirals, the room up front. "WTSynthHostTests core3 <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core3Test.h"
#include "UniShape.h"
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
static const Part parts[] = { { table }, { carried }, { places }, { thrown }, { blendLevel }, { sides }, { uniEverywhere<0> }, { uniEverywhere<1> }, { uniEverywhere<2> }, { uniEverywhere<3> }, { uniEverywhere<4> }, { uniMoved<0> }, { uniMoved<1> }, { uniMoved<2> }, { uniMoved<3> }, { uniMoved<4> }, { uniTorn },
    { oddEven }, { newLevels<wkOdd> }, { newLevels<wkEven> }, { newLevels<wkLevels> }, { newLevels<wkCurve1> }, { newAlias }, { [] { newTorn (wkOdd, wkLevels); } }, { [] { newTorn (wkLevels, wkCurve1); } }, { [] { newTorn (wkCurve1, kNumWarpKinds); } }, { redrawn }, { bentEverywhere<0> }, { bentEverywhere<1> }, { bentEverywhere<2> }, { bentEverywhere<3> }, { [] { shapedFm (1); } }, { [] { shapedFm (2); } }, { [] { shapedFm (3); } }, { [] { shapedFm (4); } },
};
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
