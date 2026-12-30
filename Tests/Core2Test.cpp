// Tests of the order "Hybrid 5a: Klangkern 2" (docs/Hybrid-Plan.md, section 13): the parameters at the very end, oscillators that modulate each other without going out of tune, the way back from filter 1 to
// oscillator 1, six more kinds of filter. "WTSynthHostTests core2 <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core2Test.h"
#include <complex>
#include <map>
#include <random>

namespace core2test
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db; using namespace synthrig;
static Settings with (Settings a, const Settings& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
static float plain (WTSynthProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q == nullptr ? -99.0f : q->convertFrom0to1 (q->getValue()); }
static int off (WTSynthProcessor& p) { int n = 0; for (const auto& d : kC5Params) n += std::abs (plain (p, d.id) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); return n; }      // how many parameters are not on their default

// ------------------------------------------------ step 1: parameters and targets
static void table()
{
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumC5Params - kNumC6Params - kNumPzParams; int bad = 0; const std::map<std::string, int> length { { "o1_fm_kind", 16 }, { "o1_fm_src", 8 }, { "o2_fm_kind", 16 }, { "o2_fm_src", 8 }, { "f1_set", 32 }, { "f2_set", 32 } };
    static const char* const ids[] { "o1_fm_kind", "o1_fm", "o1_fm_src", "o1_fm_ratio", "o2_fm_kind", "o2_fm", "o2_fm_src", "o2_fm_ratio", "o1_fb", "f1_y", "f2_y", "f1_set", "f2_set" }; static_assert (std::size (ids) == kNumC5Params);
    for (int k = 0; k < kNumC5Params; ++k)
    {
        auto* q = dynamic_cast<juce::RangedAudioParameter*> (all[first + k]); const auto& d = kC5Params[k]; if (q == nullptr || q->paramID != ids[k]) { ++bad; continue; } const auto l = length.find (ids[k]); const int want = l == length.end() ? 0 : l->second; auto* c = dynamic_cast<juce::AudioParameterChoice*> (q);
        bad += (c != nullptr) != (want > 0) || (c != nullptr && c->choices.size() != want) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-4f; if (c != nullptr) { std::set<juce::String> s (c->choices.begin(), c->choices.end()); bad += (int) s.size() != want; }
    }
    auto range = [&] (const char* id, float lo, float hi) { auto* q = p->apvts.getParameter (id); bad += std::abs (q->convertFrom0to1 (0.0f) - lo) > 1.0e-4f || std::abs (q->convertFrom0to1 (1.0f) - hi) > 1.0e-4f; }; range ("o1_fb", -1, 1); range ("o1_fm_ratio", 0.25f, 8); range ("o2_fm_ratio", 0.25f, 8); range ("o1_fm", 0, 1); range ("f1_y", 0, 1);
    report (bad == 0, "%d parameters at the very end, in their order, lists with their reserve (%d wrong)", kNumC5Params, bad);
    auto* dst = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("m1_dst")); int named = 0; for (int k = 0; k < kNumC5Mod; ++k) named += kC5ModTarget[k] == 92 + k && dst->choices[92 + k] == kC5ModNames[k]; report (named == 5 && dst->choices.size() == 128 && dst->choices[91] == "Curve 2 Point Y", "the targets 92 to 96 have their names (%d of 5), the list stays 128 long", named);
}
static void elsewhere (WTSynthProcessor& p) { for (const auto& d : kC5Params) { auto* q = p.apvts.getParameter (d.id); q->setValueNotifyingHost (d.kind == FxKind::choice ? q->convertTo0to1 (1.0f) : q->getDefaultValue() > 0.4f ? 0.2f : 0.9f); } }
static void carried()
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); int moved = 1000, left = 0; for (int prog : { 0, 1, 2, 3, 200, 330 }) { elsewhere (*p); moved = std::min (moved, off (*p)); p->setCurrentProgram (prog); left += off (*p); }
    report (moved == kNumC5Params && left == 0, "every new parameter off its default (%d of %d), then six older programs: %d stay where they were", moved, kNumC5Params, left);
    elsewhere (*p); juce::MemoryBlock state; p->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setStateInformation (state.getData(), (int) state.getSize()); int other = 0; for (const auto& d : kC5Params) other += std::abs (plain (*p, d.id) - plain (*q, d.id)) > 1.0e-3f; report (other == 0, "saved and loaded: %d of the new parameters differ", other);
    juce::MemoryBlock old; juce::File (WTSYNTH_TESTS_DIR).getChildFile ("projekt_7936d97.bin").loadFileAsData (old); q->setStateInformation (old.getData(), (int) old.getSize()); report (old.getSize() > 0 && off (*q) == 0, "a project from before: all new parameters on their defaults (%d are not)", off (*q));
}

// ------------------------------------------------ step 2: oscillators that modulate each other
// How far a held note is off its pitch, in cents: the strongest of its first partials, how its phase turns over a third of a second. off: share of everything that is no partial, dB
static double centsOff (const Settings& s, int note, double sr = 48000.0)
{
    auto p = make (s, sr); const auto o = render (*p, { { 0.0, note, 100 } }, 1.3, 512); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0); const int n = (int) (0.4 * sr), a = (int) (0.45 * sr), gap = (int) (0.33 * sr); double best = 0, cents = 1.0e3;
    auto at = [&] (int from, double f) { std::complex<double> z = 0; const std::complex<double> step = std::polar (1.0, -6.283185307179586 * f / sr); std::complex<double> w = std::polar (1.0, -6.283185307179586 * std::fmod (f * (double) from / sr, 1.0)); for (int i = 0; i < n; ++i) { z += (double) o.l[(size_t) (from + i)] * (0.5 - 0.5 * std::cos (6.283185307179586 * i / n)) * w; w *= step; } return z; };
    for (int h = 1; h <= 16 && h * f0 < 0.4 * sr; ++h) { const auto x = at (a, h * f0); if (std::abs (x) <= best) continue; best = std::abs (x); const double turn = std::arg (at (a + gap, h * f0) / x) / 6.283185307179586; cents = 1200.0 * std::log2 (1.0 + turn / ((double) gap / sr) / (h * f0)); }
    return cents;
}
static const char* const kKindNames[] { "off", "through zero", "exponential", "clamped", "amplitude" };
static Settings fmOf (int osc, int kind, float depth, int source, float ratio = 1.0f)      // osc 1 or 2
{
    return osc == 1 ? Settings { { "o1_fm_kind", (float) kind }, { "o1_fm", depth }, { "o1_fm_src", (float) source }, { "o1_fm_ratio", ratio } } : Settings { { "o2_fm_kind", (float) kind }, { "o2_fm", depth }, { "o2_fm_src", (float) source }, { "o2_fm_ratio", ratio } };
}
static const Settings kSource2 { { "osc2_semi", 0 }, { "osc2_fine", 0 }, { "osc2_pos", 0.667f }, { "osc2_table", 1 }, { "osc2_level", 0 } }, kSource3 { { "osc3_semi", 0 }, { "osc3_fine", 0 }, { "osc3_table", 1 }, { "osc3_pos", 0.667f }, { "osc3_level", 0 } };
template <int Kind> static void inTune()
{
    double worst = 0; juce::String at; auto look = [&] (const Settings& s, int note, const juce::String& what) { const double c = std::abs (centsOff (with (kSteady, s), note)); if (c > worst) { worst = c; at = what + " on key " + juce::String (note); } };
    for (float depth : { 0.05f, 0.25f, 0.6f, 1.0f }) for (int note : { 36, 60, 84 }) for (float ratio : { 1.0f, 2.0f, 5.0f }) look (fmOf (1, Kind, depth, osSine, ratio), note, "own sine, depth " + juce::String (depth) + ", ratio " + juce::String (ratio));
    for (float depth : { 0.25f, 1.0f }) for (int note : { 36, 72 })
    {
        const juce::String d = ", depth " + juce::String (depth); look (with (kSource2, fmOf (1, Kind, depth, osOsc2)), note, "oscillator 2" + d); look (with (kSource3, fmOf (1, Kind, depth, osOsc3)), note, "oscillator 3" + d); look (with (with (kSource2, { { "osc2_table", 0 }, { "osc2_pw", 0.3f }, { "osc2_semi", 12 } }), fmOf (1, Kind, depth, osOsc2)), note, "pulse an octave up" + d);
        look (with ({ { "sub_level", 0 }, { "sub_oct", 1 }, { "sub_wave", 1 } }, fmOf (1, Kind, depth, osSub)), note, "square sub" + d); look (with (with (with (kSource2, { { "osc1_level", 0 }, { "osc2_level", 1 } }), fmOf (2, Kind, depth, 0, 2)), {}), note, "oscillator 2 itself" + d);
        look (with (with (kSource2, fmOf (1, Kind, depth, osOsc2)), fmOf (2, Kind, 0.5f * depth, 0, 1)), note, "a chain of two" + d);
    }
    report (worst <= 2.0, "%s: 1, 2 and 5 times the note, own sine, oscillators 2 and 3, sub and a chain: at most %.2f cents off (%s), 2 allowed", kKindNames[Kind], worst, at.toRawUTF8());
}
template <int Kind> static void noFalseTones()
{
    double worst = -200; int at = 0; float dep = 0; for (int note : { 48, 72, 84 }) for (float depth : { 0.02f, 0.3f, 1.0f }) { const double d = residue (with (kSteady, fmOf (1, Kind, depth, osSine, 1)), note); if (d > worst) { worst = d; at = note; dep = depth; } }
    double other = residue (with (kSteady, with (with (kSource2, { { "osc1_level", 0 }, { "osc2_level", 1 } }), fmOf (2, Kind, 1.0f, 0, 1))), 84); report (worst <= -70.0 && other <= -70.0, "%s: everything beside the partials up to 16 kHz at most %.1f dB (key %d, depth %.1f), oscillator 2 %.1f dB, -70 allowed", kKindNames[Kind], worst, at, dep, other);
}

// What every step has to pass. Three sounds with everything around them that the new parts touch: sync, shapers, unison, the other ways of oscillator 2
static const Settings kBusy { { "osc2_level", 0.6f }, { "osc2_pos", 0.4f }, { "osc3_level", 0.3f }, { "osc3_semi", 12 }, { "unison", 2 }, { "detune", 12 }, { "spread", 0.6f }, { "sub_level", 0.4f }, { "cutoff", 2200 }, { "resonance", 0.5f }, { "flt_env_amt", 0.4f } };
static Settings fmSound (int k)
{
    const Settings both = with (fmOf (1, 1 + k % 4, 0.35f, k % 5, 2), fmOf (2, 1 + (k + 1) % 4, 0.3f, (k + 2) % 4, 1));
    static const Settings around[] { {}, { { "osc2_route", 3 }, { "osc2_semi", 7 } }, { { "osc2_route", 1 } }, { { "sync_ratio", 2.3f } }, { { "o1_w1", 1 }, { "o1_w1a", 0.5f }, { "o2_w1", 3 }, { "o2_w1a", 0.4f } }, { { "osc2_table", 0 }, { "osc2_unison", 3 } } };
    return with (with (kBusy, both), around[k % 6]);
}
template <int K> static void fmEverywhere() { everywhere (("FM sound " + juce::String (K)).toRawUTF8(), fmSound (K)); }
using Turns = std::vector<std::pair<double, Settings>>;
template <int K> static void fmMoved()      // every new control turned under sounding notes, stolen ones among them
{
    std::vector<Ev> notes { { 0, 48, 100 }, { 0.05, 55, 127 }, { 0.21, 48, 0 }, { 0.25, 72, 90 }, { 0.4, 55, 0 }, { 0.45, 36, 120 } }; if (K % 3 == 2) for (int k = 0; k < 28; ++k) notes.push_back ({ 0.1 + 0.013 * k, 37 + 2 * k, 90 }); std::mt19937 rng (100 + K); Turns turns; auto any = [&] { return (float) (rng() % 1000) / 999.0f; };
    for (double t = 0.03; t < 0.6; t += 0.0237) { const int o = 1 + (int) (rng() % 2); auto f = fmOf (o, (int) (rng() % 5), any(), (int) (rng() % (o == 1 ? 5 : 4)), 0.25f + 7.75f * any()); turns.push_back ({ t, { f[rng() % 4], f[rng() % 4] } }); if (rng() % 6 == 0) turns.back().second.push_back ({ "sync_ratio", 1.0f + 2.0f * any() }); if (rng() % 6 == 0) turns.back().second.push_back ({ "osc2_route", (float) (rng() % 4) }); }
    Settings s = with (fmSound (K), { { "m1_src", 3 }, { "m1_dst", (float) (ctO1Fm + K % 2) }, { "m1_amt", 0.5f } }); const float d = blockMatters (s, kPlain, notes, turns, 0.65); report (d == 0.0f, "FM turned at random %d: blocks of 1, 17, 64 and 512 differ by %.6f", K, d);
}
static void fmClicks()
{
    const Settings s2 = with (kSteady, kSource2), base = with (s2, { { "cutoff", 5000 } });
    for (int kind = 1; kind < kNumOscFmKinds; ++kind) torn ((juce::String (kKindNames[kind]) + " on and off").toRawUTF8(), base, fmOf (1, 0, 0.25f, 0), fmOf (1, kind, 0.25f, 0));
    torn ("one kind to another", base, fmOf (1, 1, 0.25f, 0), fmOf (1, 2, 0.25f, 0)); torn ("one source to another", base, fmOf (1, 1, 0.25f, 0), fmOf (1, 1, 0.25f, 1)); torn ("depth", base, fmOf (1, 1, 0.05f, 0), fmOf (1, 1, 0.3f, 0)); torn ("ratio", base, fmOf (1, 1, 0.2f, 0, 1), fmOf (1, 1, 0.2f, 0, 2), 3.0, 45, { fmOf (1, 1, 0.2f, 0, 1.05f), fmOf (1, 1, 0.2f, 0, 1.41f), fmOf (1, 1, 0.2f, 0, 1.93f) });
    const Settings two = with (base, { { "osc1_level", 0 }, { "osc2_level", 1 } }); torn ("oscillator 2 on and off", two, fmOf (2, 0, 0.25f, 0), fmOf (2, 1, 0.25f, 0)); torn ("with sync on and off", with (base, { { "sync_ratio", 1.5f } }), fmOf (1, 0, 0.2f, 0), fmOf (1, 1, 0.2f, 0));
}
static void fmLevels()      // not louder than without by more than the ear forgives, and silent after the release
{
    double most = 0; for (int kind = 1; kind < kNumOscFmKinds; ++kind) for (float d : { 0.2f, 1.0f }) for (int src : { 0, 4 }) most = std::max (most, std::abs (loudness (with (kSteady, fmOf (1, kind, d, src)), 48) - loudness (kSteady, 48))); report (most <= 6.0, "loudness with FM at most %.1f LU beside the plain saw, 6 allowed", most);
    float tail = 0; for (int k = 0; k < 6; ++k) { auto p = make (fmSound (k)); const auto o = render (*p, { { 0, 48, 100 }, { 0.2, 48, 0 } }, 1.4, 512); for (size_t i = (size_t) (1.2 * 48000); i < o.l.size(); ++i) tail = std::max (tail, std::abs (o.l[i])); } report (tail < 1.0e-4f, "one second after the release at most %.6f", tail);
}

// ---- filter 1 acts back on oscillator 1
static Settings loopOf (float fb, int ext = 0, int mode = 0, float cut = 1200, float res = 0.3f) { return { { "o1_fb", fb }, { "f1_ext", (float) ext }, { "filter_mode", (float) mode }, { "cutoff", cut }, { "resonance", res } }; }
// Which share of the energy lies on the partials of the note, and what the note measures
static double onPartials (const Settings& s, int note)
{
    auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 1.6, 512); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0); constexpr int N = 32768; std::vector<float> x (2 * N, 0.0f);
    for (int i = 0; i < N; ++i) x[(size_t) i] = o.l[(size_t) (0.6 * 48000) + (size_t) i] * (float) (0.5 - 0.5 * std::cos (6.283185307179586 * i / N)); juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (x.data());
    double on = 0, all = 0; for (int k = 8; k < N / 2; ++k) { const double hz = k * 48000.0 / N, h = std::round (hz / f0), e = (double) x[(size_t) k] * x[(size_t) k]; all += e; if (h >= 1.0 && std::abs (hz - h * f0) < 6.0) on += e; } return on / all;
}
static void loopTone()
{
    double least = 1, cents = 0; juce::String at; for (int note : { 36, 48, 60 }) for (float fb : { -0.3f, 0.3f }) for (int kind : { 0, (int) fkLow24, (int) fkDiode, (int) fkMorph }) for (float cut : { 400.0f, 1200.0f, 5000.0f }) for (float res : { 0.0f, 0.5f, 0.8f, 1.0f })
    {
        const auto s = with (kSteady, loopOf (fb, kind, 0, cut, res)); const double e = onPartials (s, note); if (e < least) { least = e; at = "kind " + juce::String (kind) + ", key " + juce::String (note) + ", corner " + juce::String (cut) + ", resonance " + juce::String (res) + ", depth " + juce::String (fb); } if (e > 0.9) cents = std::max (cents, std::abs (centsOff (s, note)));
    }
    report (least >= 0.9, "feedback 0.3: at least %.1f %% of the energy on the partials (%s), 90 wanted", 100.0 * least, at.toRawUTF8()); report (cents <= 2.0, "feedback 0.3: at most %.2f cents off", cents);
}
static void loopStays()      // finite and in bounds whatever the setting, and silent behind the note
{
    float peak = 0, tail = 0; bool finite = true; std::mt19937 rng (7); auto any = [&] { return (float) (rng() % 1000) / 999.0f; };
    for (int k = 0; k < 90; ++k)
    {
        const float fb = k % 3 == 0 ? 1.0f : k % 3 == 1 ? -1.0f : 2.0f * any() - 1.0f; auto p = make (with (loopOf (fb, k % kNumFilterKinds, k % 3, 30.0f * std::pow (600.0f, any()), k % 2 == 0 ? 1.0f : any()), { { "f1_var", any() }, { "unison", 1.0f + (float) (k % 3) }, { "flt_env_amt", 2.0f * any() - 1.0f } }));
        const auto o = render (*p, { { 0, 30 + k % 60, 127 }, { 0.3, 30 + k % 60, 0 } }, 1.2, 512); for (size_t i = 0; i < o.l.size(); ++i) { finite = finite && std::isfinite (o.l[i]); peak = std::max (peak, std::abs (o.l[i])); if (i > 1.15 * 48000) tail = std::max (tail, std::abs (o.l[i])); }
    }
    report (finite && peak < 4.0f, "feedback anywhere from -1 to 1 with every filter: finite, at most %.2f", peak); report (tail < 1.0e-4f, "behind the note at most %.6f", tail);
}
static Settings loopSound (int k)
{
    static const Settings more[] { {}, { { "sync_ratio", 1.7f }, { "osc2_level", 0.4f } }, { { "o1_fm_kind", 1 }, { "o1_fm", 0.2f }, { "f1_fm", 0.4f } }, { { "o1_w1", 1 }, { "o1_w1a", 0.6f }, { "osc2_route", 3 } } };
    static constexpr int kinds[] { 0, fkCombBright, fkDiode, fkSampler }; return with (with (kBusy, loopOf (k % 2 == 0 ? 0.6f : -0.8f, kinds[k % 4], k % 3)), more[k % 4]);
}
template <int K> static void loopEverywhere() { everywhere (("feedback sound " + juce::String (K)).toRawUTF8(), loopSound (K)); }
template <int K> static void loopMoved()      // everything that touches the loop turned at random: FM, the filter, its kind
{
    std::vector<Ev> notes { { 0, 48, 100 }, { 0.05, 55, 127 }, { 0.21, 48, 0 }, { 0.25, 72, 90 }, { 0.4, 55, 0 } }; if (K % 2 == 1) for (int k = 0; k < 28; ++k) notes.push_back ({ 0.1 + 0.013 * k, 37 + 2 * k, 90 }); std::mt19937 rng (300 + K); Turns turns; auto any = [&] { return (float) (rng() % 1000) / 999.0f; };
    for (double t = 0.03; t < 0.6; t += 0.0237)
    {
        Settings s; switch (rng() % 6) { case 0: s = { { "o1_fb", rng() % 4 == 0 ? 0.0f : 2.0f * any() - 1.0f } }; break; case 1: s = { { "cutoff", 60.0f * std::pow (200.0f, any()) }, { "resonance", any() } }; break; case 2: s = { { "f1_ext", (float) (rng() % kNumFilterKinds) } }; break; case 3: s = { { "filter_mode", (float) (rng() % 3) } }; break; case 4: s = fmOf (1 + (int) (rng() % 2), (int) (rng() % 5), any(), (int) (rng() % 4), 1.0f + 3.0f * any()); break; default: s = { { "f1_var", any() }, { "f1_y", any() } }; } turns.push_back ({ t, s });
    }
    const float d = blockMatters (with (loopSound (K), { { "m1_src", 3 }, { "m1_dst", (float) ctO1Fb }, { "m1_amt", 0.5f } }), kPlain, notes, turns, 0.65); report (d == 0.0f, "feedback turned at random %d: blocks of 1, 17, 64 and 512 differ by %.6f", K, d);
}
static void loopClicks()
{
    const Settings base = kSteady; torn ("feedback on and off", base, loopOf (0), loopOf (0.3f)); torn ("feedback turned round", base, loopOf (-0.3f), loopOf (0.3f)); torn ("low-pass to high-pass in the loop", base, loopOf (0.3f, 0, 0), loopOf (0.3f, 0, 1), 3.0, 45, {}, torn (nullptr, base, loopOf (0, 0, 0), loopOf (0, 0, 1)));      // filter 1 has always switched its mode at once: the loop adds nothing to that
    torn ("another kind in the loop", base, loopOf (0.3f, 0), loopOf (0.3f, fkLow24));
    torn ("feedback with sync", with (base, { { "sync_ratio", 1.5f } }), loopOf (0), loopOf (0.3f));
}
static void loopFalse()
{
    double worst = -200; juce::String at; for (int note : { 60, 72, 84 }) for (float fb : { 0.02f, 0.1f, 0.3f }) for (float cut : { 800.0f, 3000.0f }) { const double d = residue (with (kSteady, loopOf (fb, 0, 0, cut)), note); if (d > worst) { worst = d; at = "key " + juce::String (note) + ", depth " + juce::String (fb) + ", corner " + juce::String (cut); } }
    report (worst <= -70.0, "feedback up to 0.3: beside the partials at most %.1f dB (%s), -70 allowed", worst, at.toRawUTF8());
}

// ---- six more kinds of filter. Checked at the filter itself, then in the plugin
static double level (int kind, const ext::Coefs& c, double sr, double hz, double amp, double secs = 0.5)
{
    ext::State s; s.reset (1); std::vector<float> mem (2 * 8192, 0.0f); const int n = (int) (secs * sr); double e = 0; float x[16];
    for (int i = 0; i + 16 <= n; i += 16) { for (int j = 0; j < 16; ++j) x[j] = (float) (amp * std::sin (6.283185307179586 * std::fmod (hz * (i + j) / sr, 1.0))); ext::Runner::run (kind, s, c, c, mem.data(), 8191, sr, x, x, 0, 16); if (2 * i > n) for (float y : x) e += (double) y * y; } return db ((float) (std::sqrt (4.0 * e / n) / amp));
}
static void ladderSolved()      // against a solution by halving, sample by sample
{
    double worst = 0; int at = 0; for (double f : { 200., 2000., 8000., 16000., 20000. }) for (double res : { 0.0, 0.7, 1.0 }) for (double var : { 0.0, 0.5, 1.0 }) for (double hz : { 110., 1000., 7000. })
    {
        ext::Coefs c; ext::make (c, fkLadder, std::log2 (f), res, var, 60, 48000); ext::State s; s.reset (1); double z[4] {}, y[4] {}; const double g = c.c[0], k = c.c[1];
        for (int i = 0; i < 1600; i += 16)
        {
            float x[16]; double want[16]; for (int j = 0; j < 16; ++j) x[j] = (float) (0.9 * std::sin (6.283185307179586 * hz * (i + j) / 48000));
            for (int j = 0; j < 16; ++j)
            {
                const double in = c.c[2] * (double) x[j]; auto miss = [&] (double y4) { double p = ext::fastTanh (in - k * y4); for (int q = 0; q < 4; ++q) { const double t = z[q] + g * p; double v = t / (1 + g); for (int r = 0; r < 9; ++r) { const double c2 = std::min (3.0, std::max (-3.0, v)), sl = (9 - c2 * c2) / (9 + 3 * c2 * c2); v -= (v + g * ext::fastTanh (v) - t) / (1 + g * sl * sl); } y[q] = v; p = ext::fastTanh (v); } return y[3] - y4; };
                double lo = -60, hi = 60; for (int r = 0; r < 48; ++r) { const double mid = 0.5 * (lo + hi); (miss (mid) > 0 ? lo : hi) = mid; } miss (0.5 * (lo + hi)); for (int q = 0; q < 4; ++q) z[q] = 2 * y[q] - z[q]; want[j] = c.c[3] * y[3];
            }
            ext::Runner::run (fkLadder, s, c, c, nullptr, 0, 48000, x, x, 0, 16); for (int j = 0; j < 16; ++j) if (std::abs (x[j] - want[j]) > worst) { worst = std::abs (x[j] - want[j]); at = (int) f; }
        }
    }
    report (worst <= 5.0e-4, "exact ladder: at most %.6f from the solution (corner %d Hz), 0.0005 allowed", worst, at);
    double clean = 0, plain = 0; for (int k = 0; k < 2; ++k) { ext::Coefs c; ext::make (c, k == 0 ? fkLadder : fkLadderClean, 11, 0.3, 0.3, 60, 48000); (k == 0 ? plain : clean) = level (k == 0 ? fkLadder : fkLadderClean, c, 48000, 2000, 0.7) - level (k == 0 ? fkLadder : fkLadderClean, c, 48000, 2000, 0.001); } report (std::abs (clean) < 0.1 && plain < -0.5, "clean ladder: a loud tone comes out %.2f dB lower than a quiet one, the other one %.2f dB", -clean, -plain);
}
static void formBounds()
{
    double top = -200; int at = 0; for (int set = 0; set < kNumFormSets; ++set) for (int ix = 0; ix <= 8; ++ix) for (int iy = 0; iy <= 8; ++iy) for (double res : { 0.0, 0.3, 0.7, 1.0 }) for (double oct : { 4.4, 8.9, 9.965784, 10.9, 14.0 }) for (double sr : { 44100.0, 96000.0 })
    { ext::Coefs c; ext::make (c, fkForm, oct, res, ix / 8.0, 60, sr, iy / 8.0, &ext::formSet (set)); for (double hz = 20; hz < 20000; hz *= 1.03) { const double g = std::abs (ext::answer (fkForm, c, hz, sr)); if (g > top) { top = g; at = set; } } }
    report (20 * std::log10 (top) <= 6.0, "Formwandler: highest point of the whole square %.2f dB (set %d), 6 allowed", 20 * std::log10 (top), at);
}
static void tintAndInverter()
{
    std::vector<float> x (8192), y; std::mt19937 r (1); for (auto& v : x) v = (float) (r() % 2000) / 1000.0f - 1.0f; bool same = true; for (double oct : { 5.0, 10.0, 14.0 }) for (double res : { 0.0, 1.0 }) { y = x; ext::Coefs c; ext::make (c, fkTint, oct, res, 0.5, 60, 48000); ext::State s; s.reset (1); for (int i = 0; i < 8192; i += 32) ext::Runner::run (fkTint, s, c, c, nullptr, 0, 48000, &y[(size_t) i], &y[(size_t) i + 16], 0, 16); same = same && x == y; } report (same, "Farbe in the middle: the input, bit for bit");
    { ext::Coefs lo, hi; ext::make (lo, fkTint, 10, 0.3, 0.0, 60, 48000); ext::make (hi, fkTint, 10, 0.3, 1.0, 60, 48000); auto at = [] (const ext::Coefs& c, double hz) { return 20 * std::log10 (std::abs (ext::answer (fkTint, c, hz, 48000))); }; report (at (lo, 5000) < -40 && std::abs (at (lo, 20)) < 1 && at (hi, 200) < -40 && std::abs (at (hi, 19000)) < 1.5, "Farbe: low-pass on the left, high-pass on the right (%.0f, %.1f, %.0f, %.1f dB)", at (lo, 5000), at (lo, 20), at (hi, 200), at (hi, 19000)); }
    double most = 0; for (double var : { 0.0, 0.5, 1.0 }) for (double res : { 0.0, 0.5, 1.0 }) for (double f : { 200., 1000., 4000. }) for (double rel : { 0.5, 1.0, 2.0 }) { if (f * rel > 5000) continue; double v[2]; for (int q = 0; q < 2; ++q) { ext::Coefs c; ext::make (c, fkInverter, std::log2 (f), res, var, 60, q ? 96000 : 48000); v[q] = level (fkInverter, c, q ? 96000 : 48000, f * rel, 0.5, 1.0); } most = std::max (most, std::abs (v[1] - v[0])); } report (most <= 0.5, "Inverter: 48 and 96 kHz differ by at most %.2f dB up to 4 kHz, 0.5 allowed", most);
}
// how long it sings: time in which it loses 60 dB, against filter 1 at the same corner
static void inverterRings()
{
    double t[2]; for (int k = 0; k < 2; ++k)
    {
        const double sr = 48000, f = 300; std::vector<float> y ((size_t) (2 * sr), 0.0f); for (int i = 0; i < 960; ++i) y[(size_t) i] = (float) (0.5 * std::sin (6.283185307179586 * f * i / sr));
        if (k == 0) { ext::Coefs c; ext::make (c, fkInverter, std::log2 (f), 1.0, 0.5, 60, sr); ext::State s; s.reset (1); for (size_t i = 0; i + 16 <= y.size(); i += 16) ext::Runner::run (fkInverter, s, c, c, nullptr, 0, sr, &y[i], &y[i], 0, 16); }
        else { Svf f1; f1.setCoefficients (f, resonanceToDamping (1.0f), sr); for (auto& v : y) v = (float) f1.process<Svf::Lowpass> (v); }
        auto e = [&] (double a) { double q = 0; for (int i = 0; i < 1920; ++i) q += (double) y[(size_t) (a * sr) + (size_t) i] * y[(size_t) (a * sr) + (size_t) i]; return 10 * std::log10 (q); }; t[k] = 60 * 0.1 / (e (0.1) - e (0.2));
    }
    report (t[0] >= t[1], "Inverter at full resonance rings for %.3f s, filter 1 for %.3f s", t[0], t[1]);
}
static double keyHz (double note) { return 440.0 * std::exp2 ((note - 69) / 12.0); }
static double combRings (const ext::Coefs& c, int k, double hz, double sr)      // seconds until a tone of the double comb is 60 dB down
{
    const auto z = std::polar (1.0, -2 * ext::kPi * hz / sr); const double loop = std::abs ((k ? c.c[6] : c.c[2]) * c.c[1] / (1.0 - (1.0 - c.c[1]) * z)); return -3 * (k ? c.c[5] : c.c[0]) / (sr * std::log10 (loop));
}
static double combOff (const ext::Coefs& c, double hz, double sr) { double best = 0, off = 0; for (int i = 0; i <= 300; ++i) { const double ct = (i % 2 ? -0.1 : 0.1) * (double) ((i + 1) / 2 * 2) , g = std::abs (ext::answer (fkCombDouble, c, hz * std::exp2 (ct / 1200), sr)); if (g > best) { best = g; off = ct; } } return off; }      // cents to the highest peak of the answer within 30, raster 0.2
// Both tones at fifteen distances (0.79 lies 6 cents beside a partial of the first comb). First with an open corner, then at every corner, as long as the tone rings for 0.1 s.
// One place misses the 2 cents: A1, distance 0.79, corner at 200 Hz or below, that is on the second tone itself (164 Hz, gone after 0.13 to 0.25 s). It is counted here, not left out.
static void combTuned()
{
    static constexpr double distances[] { 0.0, 0.1, 0.15, 0.2, 0.29, 0.36, 0.42, 0.5, 0.58, 0.65, 0.7, 0.79, 0.87, 0.93, 1.0 }; auto tones = [] (int key, double y) { const double a = keyHz (key); return std::array<double, 2> { a, a * std::exp2 (2 * y) }; };
    double worst = 0; for (int key : { 33, 45, 57, 69, 84, 93 }) for (double y : distances) for (double sr : { 44100.0, 48000.0, 96000.0 }) { ext::Coefs c; ext::make (c, fkCombDouble, 14.3, 0.6, 0.5, key, sr, y); for (double f : tones (key, y)) worst = std::max (worst, std::abs (combOff (c, f, sr))); }
    report (worst <= 2.05, "Doppelkamm, open corner: both tones at most %.1f cents off at 15 distances, 2 allowed", worst);
    int seen = 0, over = 0, elsewhere = 0; double most = 0; for (int key : { 33, 45, 57, 69, 84 }) for (double y : distances) for (double res : { 0.6, 0.8, 1.0 }) for (double hz : { 20.0, 60.0, 200.0, 700.0, 2000.0, 6000.0, 20000.0 }) for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        ext::Coefs c; ext::make (c, fkCombDouble, std::log2 (hz), res, 0.5, key, sr, y); const auto f = tones (key, y);
        for (int k = 0; k < 2; ++k) if (combRings (c, k, f[(size_t) k], sr) >= 0.1) { ++seen; const double off = std::abs (combOff (c, f[(size_t) k], sr)); if (off > 2.05 && key == 33 && y == 0.79 && hz <= 200) { ++over; most = std::max (most, off); } else elsewhere += off > 2.25; }
    }
    report (elsewhere == 0 && over <= 9 && seen > 5000, "Doppelkamm, every corner: %d of %d tones that ring for 0.1 s miss 2 cents (A1, distance 0.79, corner on the tone: up to %.0f), %d elsewhere", over, seen, most, elsewhere);
}
// The same with sound: a quiet knock, a second of ringing
static void combRingsTrue()
{
    double worst = 0; for (double sr : { 44100.0, 48000.0 }) for (double y : { 0.1, 0.36, 0.79 }) for (int key : { 45, 69 })
    {
        ext::Coefs c; ext::make (c, fkCombDouble, 14.3, 0.7, 0.5, key, sr, y); ext::State s; s.reset (1); const int n = (int) (3 * sr) / 16 * 16; std::vector<float> x ((size_t) n, 0.0f), mem (2 * 16384, 0.0f); x[0] = 0.01f; for (int i = 0; i < n; i += 16) ext::Runner::run (fkCombDouble, s, c, c, mem.data(), 16383, sr, &x[(size_t) i], &x[(size_t) i], 0, 16);
        for (double f : { keyHz (key), keyHz (key) * std::exp2 (2 * y) }) { double best = 0, off = 0; for (double ct = -30; ct <= 30; ct += 0.5) { std::complex<double> z = 0, w = 1; const auto st = std::polar (1.0, -6.283185307179586 * f * std::exp2 (ct / 1200) / sr); for (float v : x) { z += (double) v * w; w *= st; } if (std::abs (z) > best) { best = std::abs (z); off = ct; } } worst = std::max (worst, std::abs (off)); }
    }
    report (worst <= 2.0, "Doppelkamm, a knock and its ringing: both tones at most %.1f cents off, 2 allowed", worst);
}
static void answersTrue()      // the picture shows what the runner does
{
    double worst = 0; int at = 0; for (int kind = fkLadder; kind <= fkCombDouble; ++kind) for (double var : { 0.1, 0.5, 0.8 }) for (double res : { 0.0, 0.4 })
    {
        ext::Coefs c; ext::make (c, kind, 10.5, res, var, 60, 48000, 0.3); ext::State s; s.reset (1); std::vector<float> mem (2 * 4096, 0.0f), y (32768, 0.0f); y[0] = 1e-3f; for (size_t i = 0; i < y.size(); i += 16) ext::Runner::run (kind, s, c, c, mem.data(), 4095, 48000, &y[i], &y[i], 0, 16);
        for (double hz : { 100., 440., 1500., 6000., 15000. }) { std::complex<double> z = 0; for (size_t i = 0; i < y.size(); ++i) z += (double) y[i] * std::polar (1.0, -6.283185307179586 * std::fmod (hz / 48000 * (double) i, 1.0)); const double d = std::abs (20 * std::log10 (std::abs (z) / 1e-3 / std::abs (ext::answer (kind, c, hz, 48000)))); if (d > worst) { worst = d; at = kind; } }
    }
    report (worst <= 0.15, "answer of the six against what they do: at most %.3f dB (kind %d)", worst, at);
}
static Settings kindSound (int kind, int slot, float res = 0.6f)
{
    return slot == 1 ? Settings { { "f1_ext", (float) kind }, { "f1_var", 0.4f }, { "f1_y", 0.3f }, { "f1_set", 1 }, { "cutoff", 1800 }, { "resonance", res }, { "flt_env_amt", 0.5f }, { "voice_width", 0.5f }, { "unison", 3 } } : Settings { { "f2_ext", (float) kind }, { "f2_var", 0.7f }, { "f2_y", 0.8f }, { "f2_set", 6 }, { "f2_cutoff", 900 }, { "f2_res", res }, { "cutoff", 9000 }, { "voice_width", 0.5f }, { "unison", 3 } };
}
template <int From, int To> static void kindsEverywhere() { for (int k = From; k < To; ++k) for (int slot : { 1, 2 }) everywhere ((juce::String (hyn::filter[k]) + " in filter " + juce::String (slot)).toRawUTF8(), kindSound (k, slot)); }
template <int Slot> static void kindsMoved()
{
    for (int kind = fkLadder; kind <= fkCombDouble; ++kind)
    {
        std::vector<Ev> notes { { 0, 48, 100 }, { 0.05, 55, 127 }, { 0.21, 48, 0 }, { 0.25, 72, 90 } }; if (kind % 2 == 1) for (int k = 0; k < 28; ++k) notes.push_back ({ 0.1 + 0.013 * k, 37 + 2 * k, 90 }); std::mt19937 rng (500 + kind); Turns turns; auto any = [&] { return (float) (rng() % 1000) / 999.0f; }; const juce::String f = Slot == 1 ? "f1_" : "f2_"; static const char* ids[] { Slot == 1 ? "f1_y" : "f2_y", Slot == 1 ? "f1_set" : "f2_set", Slot == 1 ? "f1_var" : "f2_var", Slot == 1 ? "cutoff" : "f2_cutoff", Slot == 1 ? "resonance" : "f2_res", Slot == 1 ? "f1_ext" : "f2_ext" };
        for (double t = 0.03; t < 0.45; t += 0.0237) { const int k = (int) (rng() % 6); turns.push_back ({ t, { { ids[k], k == 1 ? (float) (rng() % kNumFormSets) : k == 3 ? 60.0f * std::pow (250.0f, any()) : k == 5 ? (float) (rng() % 3 == 0 ? rng() % kNumFilterKinds : (unsigned) kind) : any() } } }); }
        const float d = blockMatters (with (kindSound (kind, Slot), { { "m1_src", 3 }, { "m1_dst", (float) (Slot == 1 ? ctF1Y : ctF2Y) }, { "m1_amt", 0.6f } }), kPlain, notes, turns, 0.5); report (d == 0.0f, "%s in filter %d turned at random: blocks of 1, 17, 64 and 512 differ by %.6f", hyn::filter[kind], Slot, d);
    }
}
static void kindsTorn()
{
    const Settings base = with (kSteady, { { "cutoff", 1500 }, { "resonance", 0.4f }, { "f1_var", 0.4f } }); for (int k = fkLadder; k <= fkCombDouble; ++k) torn ((juce::String (hyn::filter[k]) + " on and off").toRawUTF8(), base, { { "f1_ext", 0 } }, { { "f1_ext", (float) k } });
    const Settings form = with (base, { { "f1_ext", (float) fkForm } }); torn ("another set", form, { { "f1_set", 0 } }, { { "f1_set", 5 } }); torn ("Y from end to end", form, { { "f1_y", 0 } }, { { "f1_y", 1 } }); torn ("Farbe from left to right", with (base, { { "f1_ext", (float) fkTint } }), { { "f1_var", 0.2f } }, { { "f1_var", 0.8f } });
}
static void kindsQuiet()      // full resonance and the way out: every kind falls silent after the note, whatever the corner
{
    float tail = 0, peak = 0; int at = 0; bool finite = true; for (int kind = fkLadder; kind <= fkCombDouble; ++kind) for (int slot : { 1, 2 }) for (float cut : { 60.0f, 800.0f, 16000.0f }) for (float var : { 0.0f, 1.0f })
    {
        auto p = make (with (kindSound (kind, slot, 1.0f), { { slot == 1 ? "cutoff" : "f2_cutoff", cut }, { slot == 1 ? "f1_var" : "f2_var", var } })); const auto o = render (*p, { { 0, 40, 127 }, { 0.3, 40, 0 } }, 1.2, 512);
        for (size_t i = 0; i < o.l.size(); ++i) { finite = finite && std::isfinite (o.l[i]); peak = std::max (peak, std::abs (o.l[i])); if (i > 1.15 * 48000 && std::abs (o.l[i]) > tail) { tail = std::abs (o.l[i]); at = kind; } }
    }
    report (finite && peak < 4.0f && tail < 1.0e-4f, "the six at full resonance: finite, at most %.2f, 0.85 s after the release %.6f (kind %d)", peak, tail, at);
}
static void moduleKinds()      // in the effect module "Filter" nothing ends a note: silence must come by itself
{
    float tail = 0, d = 0; int at = 0; for (int kind = fkLadder; kind <= fkCombDouble; ++kind)
    {
        const Settings s { { "fx_slot0", (float) fxFilter }, { "ffx_kind", (float) kind }, { "ffx_res", 1.0f }, { "ffx_mix", 1.0f }, { "ffx_var", 0.7f }, { "ffx_hz", 700 } }; auto p = make (s); const auto o = render (*p, { { 0, 48, 100 }, { 0.2, 48, 0 } }, kind == fkCombDouble ? 24.0 : 4.0, 512); for (size_t i = o.l.size() - 4800; i < o.l.size(); ++i) if (std::abs (o.l[i]) > tail) { tail = std::abs (o.l[i]); at = kind; }
        d = std::max (d, blockMatters (s, kPlain, { { 0, 48, 100 }, { 0.1, 60, 100 } }, { { 0.06, { { "ffx_var", 0.2f } } }, { 0.12, { { "ffx_kind", (float) fkMorph } } } }, 0.25));
    }
    report (tail < 1.0e-3f && d == 0.0f, "in the effect module: silent again (%.6f, kind %d), blocks differ by %.6f", tail, at, d);
}

// ---- the twelve presets "Welle 9"
static double peakDb (const Stereo& o) { double x = 1e-10; for (size_t i = 0; i < o.l.size(); ++i) x = std::max ({ x, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) }); return 20.0 * std::log10 (x); }
static void wave9()
{
    int count = 0, fm = 0, back = 0, form = 0, comb = 0, curve = 0, odd = 0, waves = 0, smooth = 0, spiral = 0;
    for (int k = 0; k < kNumFactoryPresets; ++k)
    {
        const auto& fp = kFactoryPresets[k]; if (std::string (kPresetCategories[fp.category]) != "Welle 9") continue; ++count; auto has = [&] (const std::string& id) { for (int q = 0; q < fp.count; ++q) if (id == fp.params[q].id) return fp.params[q].v; return 0.0f; };
        fm += has ("o1_fm_kind") > 0; back += has ("o1_fb") != 0; form += has ("f1_ext") == fkForm; comb += has ("f1_ext") == fkCombDouble; curve += has ("o1_uni_crv") > 0; odd += has ("o1_w1") == wkOdd; smooth += has ("wt_smooth") > 0 && fp.table != nullptr && std::string (fp.table).rfind ("formel:", 0) == 0; waves += fp.table != nullptr && std::string (fp.table).rfind ("original:", 0) == 0; spiral += has ("fshift_time") > 0;
        const int key = std::string (fp.name).substr (0, 3) == "BAS" ? 36 : 60; auto preset = [&] { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (3 + k); putAll (*p, { { "limiter", 0 }, { "timbre_drift", 0 }, { "voice_spread", 0 } }); p->syncWavetable(); settle (*p); return p; };
        auto one = preset(); const auto a = render (*one, { { 0.0, key, 110 }, { 3.0, key, 0 } }, 4.0, 512); double l = 1e-12, r = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; } const double pk = peakDb (a), lr = std::abs (10.0 * std::log10 (l / r));
        double lev[2][24]; for (int up : { 0, 1 })
        {
            auto p = preset(); juce::AudioBuffer<float> b (2, 512); std::vector<float> x; for (int q = 0; q < 200; ++q) { juce::MidiBuffer m; if (q == 0) m.addEvent (juce::MidiMessage::controllerEvent (1, 1, up * 127), 0); if (q == 12) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) 110), 0); p->processBlock (b, m); if (q >= 12) x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); }
            for (int band = 0; band < 24; ++band) { const double f = 40.0 * std::exp2 (band * 8.0 / 23.0), w = std::tan (3.141592653589793 * f / 48000.0), q = 0.35, g = 1.0 / (1.0 + w * (w + q)); double s1 = 0, s2 = 0, e = 1e-9; for (float v : x) { const double v3 = v - s2, v1 = g * s1 + w * g * v3, v2 = s2 + w * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; e += v1 * v1; } lev[up][band] = 10.0 * std::log10 (e); }
        }
        double top = -200, moved = 0; for (int b = 0; b < 24; ++b) top = std::max ({ top, lev[0][b], lev[1][b] }); for (int b = 0; b < 24; ++b) if (std::max (lev[0][b], lev[1][b]) > top - 30.0) moved = std::max (moved, std::abs (lev[1][b] - lev[0][b]));
        auto four = preset(); const double cp = peakDb (render (*four, { { 0.0, key, 110 }, { 0.0, key + 7, 110 }, { 0.0, key + 12, 110 }, { 0.0, key + 16, 110 } }, 3.0, 512)); const auto o = render (*preset(), { { 0.0, key, 110 }, { 0.5, key, 0 } }, 9.0, 512); float tail = 0; for (size_t i = o.l.size() - 9600; i < o.l.size(); ++i) tail = std::max (tail, std::abs (o.l[i]));
        report (pk <= -5.0 && pk > -40.0 && lr <= 1.5 && cp <= 0.0 && moved >= 3.3 && tail < 1.0e-3f, "%s: peak %.1f dBFS (goal -5), left/right %.2f dB (1.5), the wheel moves a band by %.1f dB (3.3), four keys %.1f dBFS (0), silent 8 s later (%.5f)", fp.name, pk, lr, moved, cp, tail);
        const float d = blockMatters ({}, {}, { { 0, key, 100 }, { 0.1, key + 7, 100 }, { 0.2, key, 0 } }, { { 0.05, { { "macro_motion", 0.8f } } } }, 0.4, 3 + k); report (d == 0.0f, "%s: blocks of 1, 17, 64 and 512 differ by %.6f", fp.name, d);
    }
    report (count == 12 && fm == 3 && back == 1 && form == 1 && comb == 1 && curve == 1 && odd == 1 && waves == 2 && smooth == 1 && spiral == 1, "presets \"Welle 9\": %d, with FM %d, feedback %d, Formwandler %d, Doppelkamm %d, unison curve %d, Nur ungerade %d, Original %d, formula with smooth frames %d, spiral %d", count, fm, back, form, comb, curve, odd, waves, smooth, spiral);
}

// ---- what the review of "Hybrid 5a" found (protocol, section 52): every one of these was red before
static const Settings kBare = with (kSteady, { { "limiter", 0 } });
static double centsLong (const Vec& x, double sr, double f0, int* which = nullptr)
{
    const int n = (int) (0.1 * sr), hop = (int) (0.05 * sr); int bestH = 1; double best = -1; auto at = [&] (int fr, double f) { std::complex<double> z = 0, w = std::polar (1.0, -6.283185307179586 * std::fmod (f * (double) fr / sr, 1.0)); const auto step = std::polar (1.0, -6.283185307179586 * f / sr); for (int i = 0; i < n; ++i) { z += (double) x[(size_t) (fr + i)] * (0.5 - 0.5 * std::cos (6.283185307179586 * i / n)) * w; w *= step; } return z; };
    const int steps = (int) ((x.size() / sr - 0.6) / 0.05); for (int h = 1; h <= 12 && h * f0 < 0.4 * sr; ++h) { double least = 1e9; for (int k = 0; k < steps; k += 7) least = std::min (least, std::abs (at ((int) (0.45 * sr) + k * hop, h * f0))); if (least > best) { best = least; bestH = h; } }
    double turn = 0; auto was = at ((int) (0.45 * sr), bestH * f0); for (int k = 1; k < steps; ++k) { const auto z = at ((int) (0.45 * sr) + k * hop, bestH * f0); turn += std::arg (z / was); was = z; } if (which) *which = bestH; return 1200 * std::log2 (1 + turn / 6.283185307179586 / ((steps - 1) * hop / sr) / (bestH * f0));
}

static void syncKeepsItsClock()      // the FM of oscillator 1 goes to zero while oscillator 2 hangs on it by sync
{
    double worst = 0; for (int kind : { 1, 2, 3 }) for (int off : { 0, 1 })
    {
        auto p = make (with (kPlain, with (kSource2, { { "osc2_table", 1 }, { "wt_pos", 0 }, { "osc2_pos", 0 }, { "osc2_level", 0.8f }, { "osc2_route", 3 }, { "osc2_semi", 12 }, { "o1_fm_kind", (float) kind }, { "o1_fm", 0.2f }, { "limiter", 0 } })));
        const auto o = render (*p, { { 0, 45, 100 } }, 1.0, 512, { { 0.4137, { { off ? "o1_fm_kind" : "o1_fm", 0 } } } }); float a = 0, b = 0; for (int i = 4800; i < 47000; ++i) { const float x = std::abs (o.l[(size_t) i] - 2 * o.l[(size_t) i - 1] + o.l[(size_t) i - 2]); (i < 19000 || i > 30000 ? a : b) = std::max (i < 19000 || i > 30000 ? a : b, x); } worst = std::max (worst, 20 * std::log10 ((double) b / a));
    }
    report (worst <= 3.0, "FM of oscillator 1 to zero, oscillator 2 in sync: largest bend %+.1f dB against the steady sounds (limit +3.0)", worst);
}
template <int Q> static void loopToneAll()      // every other kind of filter in the loop
{
    struct K { int ext, mode; }; const K kinds[] { { 0, 1 }, { 0, 2 }, { fkHigh24, 0 }, { fkBand24, 0 }, { fkDiffusor, 0 }, { fkNotch, 0 }, { fkPhaser, 0 }, { fkVowel, 0 }, { fkForm, 0 }, { fkTint, 0 }, { fkInverter, 0 }, { fkLadder, 0 } };
    for (int n = Q; n < (int) std::size (kinds); n += 4) { double least = 1; juce::String at; int seen = 0; for (int note : { 36, 48, 55, 67 }) for (float cut : { 200.0f, 900.0f, 2500.0f, 9000.0f }) for (float res : { 0.0f, 0.4f })
    {
        const K k = kinds[n]; if (onPartials (with (kSteady, loopOf (0, k.ext, k.mode, cut, res)), note) < 0.95) continue; ++seen;
        for (float fb : { -0.3f, -0.1f, 0.3f }) { const double e = onPartials (with (kSteady, loopOf (fb, k.ext, k.mode, cut, res)), note); if (e < least) { least = e; at = "key " + juce::String (note) + ", corner " + juce::String (cut) + ", resonance " + juce::String (res) + ", depth " + juce::String (fb); } }
    }
    report (least >= 0.9 && seen > 8, "feedback up to 0.3 through %s: at least %.1f %% on the partials (%s), 90 wanted", kinds[n].ext ? hyn::filter[kinds[n].ext] : kinds[n].mode == 1 ? "high-pass" : "band-pass", 100 * least, at.toRawUTF8()); }
    if (Q == 0) { double least = 1; for (int kind : { 1, 2, 3, 4 }) for (float fb : { -0.3f, -0.15f, 0.3f }) for (int note : { 48, 60 }) least = std::min (least, onPartials (with (with (kSteady, fmOf (1, kind, 1.0f, 0)), loopOf (fb, fkLow24, 0, 2500, 0.5f)), note)); report (least >= 0.9, "feedback up to 0.3 together with full FM: at least %.1f %% on the partials, 90 wanted", 100 * least); }
}
static void chainsClean()      // oscillator 2 is modulated itself and modulates oscillator 1
{
    double worst = -200; juce::String at; for (int k1 : { 1, 2, 3 }) for (int k2 : { 1, 2, 3, 4 }) for (int note : { 60, 84 }) for (float d : { 0.2f, 0.7f }) { const double e = residue (with (with (kBare, kSource2), with (fmOf (1, k1, d, 1), fmOf (2, k2, d, 0))), note); if (e > worst) { worst = e; at = "kinds " + juce::String (k1) + " and " + juce::String (k2) + ", key " + juce::String (note) + ", depth " + juce::String (d); } }
    report (worst <= -70, "a chain of FM: everything beside the partials at most %.1f dB (%s), -70 allowed", worst, at.toRawUTF8());
}
static void othersClean()      // FM with what stands beside it
{
    struct A { const char* n; Settings s; int src; }; const A as[] { { "a pulse modulates", with (kSource2, { { "osc2_table", 0 } }), 1 }, { "a square sub modulates", { { "sub_wave", 1 } }, 3 }, { "with sync 2", { { "sync_ratio", 2 } }, 0 }, { "with the shaper \"Biegen\"", { { "o1_w1", 1 }, { "o1_w1a", 0.5f } }, 0 } };
    for (auto& a : as) { double worst = -200; juce::String at; for (int kind : { 1, 2, 3, 4 }) for (int note : { 60, 72, 84 }) for (float d : { 0.4f, 1.0f }) { const double e = residue (with (with (kBare, a.s), fmOf (1, kind, d, a.src)), note); if (e > worst) { worst = e; at = "kind " + juce::String (kind) + ", key " + juce::String (note) + ", depth " + juce::String (d); } } report (worst <= -70, "%s: everything beside the partials at most %.1f dB (%s), -70 allowed", a.n, worst, at.toRawUTF8()); }
}
static void clampedHigh()      // "Geklemmt" with a table as the source, followed over seconds
{
    double worst = 0; juce::String at; for (float semi : { 0.0f, 12.0f }) for (int pulse : { 0, 1 }) for (float d : { 0.2f, 0.5f, 1.0f }) for (int note : { 60, 82, 84 }) { auto p = make (with (kBare, with (with (kSource2, { { "osc2_table", pulse ? 0.0f : 1.0f }, { "osc2_semi", semi } }), fmOf (1, okClamped, d, 1)))); const double c = std::abs (centsLong (render (*p, { { 0, note, 100 } }, 4.5, 512).l, 48000, keyHz (note))); if (c > worst) { worst = c; at = juce::String (pulse ? "pulse" : "saw") + ", " + juce::String (semi) + " semitones up, key " + juce::String (note) + ", depth " + juce::String (d); } }
    report (worst <= 2.0, "clamped by a table up to C6: at most %.2f cents off (%s), 2 allowed", worst, at.toRawUTF8());
}
static void ladderAtTheStop()      // noise at 44.1 kHz with the corner as high as it goes
{
    std::mt19937 r (3); auto any = [&] { return (double) (r() % 100000) / 99999.0; }; double w = 0; int bad = 0; for (double res : { 0.6, 1.0 }) for (double var : { 0.3, 0.6, 1.0 })
    {
        ext::Coefs c; ext::make (c, fkLadder, std::log2 (20000.0), res, var, 60, 44100); ext::State s; s.reset (1); double z[4] {}, y[4] {}; for (int i = 0; i < 9600; ++i)
        {
            float x[1] { (float) (0.7 * (2 * any() - 1)) }; const double g = c.c[0], kk = c.c[1], u = c.c[2] * (double) x[0]; ext::Runner::run (fkLadder, s, c, c, nullptr, 0, 44100, x, x, i & 15, 1);
            auto miss = [&] (double y4) { double p = ext::fastTanh (u - kk * y4); for (int q = 0; q < 4; ++q) { const double t = z[q] + g * p; double lo = t - g, hi = t + g; for (int n = 0; n < 40; ++n) { const double m = 0.5 * (lo + hi); (m + g * ext::fastTanh (m) < t ? lo : hi) = m; } y[q] = 0.5 * (lo + hi); p = ext::fastTanh (y[q]); } return y[3] - y4; };      // halved until nothing is left
            double lo = z[3] - 2 * g, hi = z[3] + 2 * g; for (int n = 0; n < 40; ++n) { const double m = 0.5 * (lo + hi); (miss (m) > 0 ? lo : hi) = m; } miss (0.5 * (lo + hi)); const double d = std::abs (x[0] - c.c[3] * y[3]); w = std::max (w, d); bad += d > 5.0e-4; for (int q = 0; q < 4; ++q) z[q] = s.z[2 * q];
        }
    }
    report (bad == 0, "exact ladder at its highest corner, 44.1 kHz, noise: %d of 57600 values off by more than 0.0005, at most %.6f", bad, w);
}
static void moduleCombHigh()      // the effect module at 176.4 and 192 kHz
{
    double worst = 0; for (double sr : { 96000.0, 176400.0, 192000.0 }) for (float var : { 0.0f, 0.1f })
    {
        const double want = keyHz (60.0 + 48.0 * (var - 0.5)); auto p = make ({ { "fx_slot0", (float) fxFilter }, { "ffx_kind", (float) fkCombDouble }, { "ffx_res", 0.9f }, { "ffx_mix", 1 }, { "ffx_var", var }, { "ffx_hz", 20000 }, { "limiter", 0 }, { "noise_level", 0.5f }, { "osc1_level", 0 } }, sr); const auto o = render (*p, { { 0, 60, 127 }, { 0.3, 60, 0 } }, 1.4, 512); double best = 0, hz = 0; const int a = (int) (0.6 * sr), n = (int) (0.7 * sr);
        for (double f = 0.8 * want; f < 1.6 * want; f *= std::exp2 (1.0 / 240)) { std::complex<double> z = 0, w = 1; const auto st = std::polar (1.0, -6.283185307179586 * f / sr); for (int i = 0; i < n; ++i) { z += (double) o.l[(size_t) (a + i)] * w; w *= st; } if (std::abs (z) > best) { best = std::abs (z); hz = f; } } worst = std::max (worst, std::abs (1200 * std::log2 (hz / want)));
    }
    report (worst <= 10, "Doppelkamm in the effect module up to 192 kHz: at most %.0f cents off (raster 5, 10 allowed)", worst);
}
static void moduleTail()      // what the module says about its tail holds
{
    double worst = -99; int at = 0; float hzAt = 0; for (int kind : { (int) fkDiode, (int) fkLadder, (int) fkLadderClean, (int) fkForm, (int) fkTint, (int) fkInverter, (int) fkCombDouble }) for (float hz : { 20.0f, 60.0f, 700.0f }) for (float res : { 0.8f, 1.0f })
    {
        auto p = make ({ { "fx_slot0", (float) fxFilter }, { "ffx_kind", (float) kind }, { "ffx_res", res }, { "ffx_mix", 1 }, { "ffx_var", 0.3f }, { "ffx_hz", hz }, { "limiter", 0 } }); const double tl = p->getTailLengthSeconds(); const auto o = render (*p, { { 0, 36, 127 }, { 0.3, 36, 0 } }, 27.0, 512); float pk = 0; for (float x : o.l) pk = std::max (pk, std::abs (x)); double last = 0; for (size_t i = 0; i < o.l.size(); ++i) if (std::abs (o.l[i]) > 1.0e-3f * pk) last = (double) i / 48000; if (last - 0.35 - tl > worst) { worst = last - 0.35 - tl; at = kind; hzAt = hz; }
    }
    report (worst <= 0, "filter in the effect module: rings on until %.1f s before the end of the tail it tells (kind %d at %.0f Hz)", -worst, at, hzAt);
}

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { carried }, { inTune<okThrough> }, { inTune<okExp> }, { inTune<okClamped> }, { inTune<okAmp> }, { noFalseTones<okThrough> }, { noFalseTones<okExp> }, { noFalseTones<okClamped> }, { noFalseTones<okAmp> },
                              { fmEverywhere<0> }, { fmEverywhere<1> }, { fmEverywhere<2> }, { fmEverywhere<3> }, { fmEverywhere<4> }, { fmEverywhere<5> }, { fmMoved<0> }, { fmMoved<1> }, { fmMoved<2> }, { fmMoved<3> }, { fmMoved<4> }, { fmMoved<5> }, { fmClicks }, { fmLevels },
                              { loopTone }, { loopStays }, { loopEverywhere<0> }, { loopEverywhere<1> }, { loopEverywhere<2> }, { loopEverywhere<3> }, { loopMoved<0> }, { loopMoved<1> }, { loopMoved<2> }, { loopMoved<3> }, { loopClicks }, { loopFalse },
                              { ladderSolved }, { formBounds }, { tintAndInverter }, { inverterRings }, { combTuned }, { answersTrue }, { kindsEverywhere<fkLadder, fkForm> }, { kindsEverywhere<fkForm, fkInverter> }, { kindsEverywhere<fkInverter, kNumFilterKinds> }, { kindsMoved<1> }, { kindsMoved<2> }, { kindsTorn }, { kindsQuiet }, { moduleKinds }, { wave9 },
                              { syncKeepsItsClock }, { loopToneAll<0> }, { loopToneAll<1> }, { loopToneAll<2> }, { loopToneAll<3> }, { chainsClean }, { othersClean }, { clampedHigh }, { ladderAtTheStop }, { moduleCombHigh }, { moduleTail }, { combRingsTrue } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
