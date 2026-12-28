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
    auto p = std::make_unique<WTSynthProcessor>(); const auto& all = p->getParameters(); const int first = all.size() - kNumC5Params; int bad = 0; const std::map<std::string, int> length { { "o1_fm_kind", 16 }, { "o1_fm_src", 8 }, { "o2_fm_kind", 16 }, { "o2_fm_src", 8 }, { "f1_set", 32 }, { "f2_set", 32 } };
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

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { carried } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
