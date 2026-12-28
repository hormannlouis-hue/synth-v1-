// Tests of the order "Hybrid 5b: Klangkern 2, zweiter Teil" (docs/Hybrid-Plan.md, section 14): the parameters at the very end, how the copies of a unison lie, five more shapers, smooth reading of tables,
// tables from the waves of a sound and from files, formulas, spirals, the room up front. "WTSynthHostTests core3 <n>" runs one part.
#include "HybridRig.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core3Test.h"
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

struct Part { void (*run)(); };
static const Part parts[] = { { table }, { carried } };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, fxtest::Check c) { fxtest::check2 = c; parts[part].run(); }
}
