// Tests of the effects section through the real processor (see FxTest.h).
#include "FxTest.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "FxChain.h"
#include "Loudness.h"
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fxtest
{
static Check check;
template <typename... A> static void report (bool ok, const char* f, A... a) { char b[500]; std::snprintf (b, sizeof b, f, a...); check (ok, b); }
static double db (double v) { return 20.0 * std::log10 (v + 1.0e-12); }
static void setParam (WTSynthProcessor& p, const char* id, float plain) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); }
struct Stereo { std::vector<float> l, r; };
static std::unique_ptr<WTSynthProcessor> make (double sr = 48000.0, int blk = 512) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr, blk); p->prepareToPlay (sr, blk); return p; }
static void run (WTSynthProcessor& p, Stereo* out, int samples, juce::MidiBuffer first = {}, int blk = 512)
{
    juce::AudioBuffer<float> b (2, blk);
    for (int at = 0; at < samples; at += blk)
    {
        const int n = std::min (blk, samples - at); b.setSize (2, n, false, false, true); b.clear(); p.processBlock (b, first); first.clear();
        if (out != nullptr) { out->l.insert (out->l.end(), b.getReadPointer (0), b.getReadPointer (0) + n); out->r.insert (out->r.end(), b.getReadPointer (1), b.getReadPointer (1) + n); }
    }
}
static juce::MidiBuffer notes (std::initializer_list<int> keys, int vel = 100) { juce::MidiBuffer m; for (int k : keys) m.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) vel), 0); return m; }

// ------------------------------------------------ stage 0: the attack of the 24 library presets has no seams (one every 512 samples = 10.7 ms)
static constexpr double kClick = 3.0;
static void libraryKeyboard()
{
    std::puts ("library presets over the keyboard: no click on the 10.7 ms grid of the attack");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    int presets = 0, bad = 0, played = 0; double worst = -200; std::string at;
    for (int k = 0; k < wts::kNumFactoryPresets; ++k)
    {
        const auto& fp = wts::kFactoryPresets[k]; if (fp.soundA == nullptr || std::string (wts::kPresetCategories[fp.category]) != "Werkklang") continue;
        ++presets; auto p = make(); p->setCurrentProgram (WTSynthProcessor::kLegacyPrograms + k); p->syncWavetable();
        for (const char* id : { "reverb_mix", "echo_mix", "chorus_mode", "amp_a" }) setParam (*p, id, 0.0f);          // a slow attack would hide the seams, an echo would repeat them
        setParam (*p, "limiter", 0.0f); run (*p, nullptr, 4096); double most = -200; int key = 0;
        for (int note = 36; note <= 84; ++note)
        {
            // Where in the 512 the seam lies depends on the sound, so every place is tried. The pulses of a note with a period near 512 samples run along with the grid:
            // three tunings, a seam stays where it is, a pulse does not. What counts is how far one place stands out from the others.
            double left = 200, right = 200; ++played; constexpr int kPlaces = 32; double least[2][kPlaces]; for (auto& c : least) std::fill (c, c + kPlaces, 200.0);
            for (float cent : { -100.0f, 0.0f, 100.0f })
            {
                setParam (*p, "spc_fine", cent); p->reset(); run (*p, nullptr, 512); Stereo o; run (*p, &o, 5120, notes ({ note }));
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto& x = ch == 0 ? o.l : o.r; std::vector<double> edge (x.size() / 16);              // sharpest bend (third difference) in steps of 16 samples
                    for (size_t i = 16; i < x.size(); ++i) edge[i / 16] = std::max (edge[i / 16], std::abs ((double) x[i] - 3.0 * x[i - 1] + 3.0 * x[i - 2] - x[i - 3]));
                    for (int at0 = 0; at0 < kPlaces; ++at0)
                    {
                        double v = 0; int n = 0;
                        for (int e = at0 + 18; e + 18 < (int) edge.size(); e += kPlaces) { double around = 1.0e-7; for (int d = 3; d <= 15; ++d) around = std::max ({ around, edge[(size_t) (e - d)], edge[(size_t) (e + d)] }); v += std::max (-12.0, db (std::max (edge[(size_t) e], edge[(size_t) e + 1]) / around)); ++n; }
                        least[ch][at0] = std::min (least[ch][at0], v / n);
                    }
                }
            }
            for (int ch = 0; ch < 2; ++ch) { const int top = (int) (std::max_element (least[ch], least[ch] + kPlaces) - least[ch]); (ch == 0 ? left : right) = least[ch][top]; if (std::getenv ("FX_SEAMS") != nullptr && least[ch][top] > 0.0) std::printf ("      key %d place %d %+.1f\n", note, top * 16, least[ch][top]); }
            if (std::max (left, right) > most) { most = std::max (left, right); key = note; }
        }
        std::printf ("    %-20s %+5.1f dB (key %d)\n", fp.name, most, key); bad += most >= kClick; if (most > worst) { worst = most; at = fp.name; }
    }
    report (presets == 24 && bad == 0, "%d presets, %d notes: largest jump at a seam %+.1f dB over its surroundings (%s; click = %.0f dB), %d presets click", presets, played, worst, at.c_str(), kClick, bad);
}

// ------------------------------------------------ stage 0: a recording from an older project still carries the seams, only its model is stored: the page "Aufnahme" says so
static void oldRecording()
{
    std::puts ("own recordings of older projects are recognised (hint: load it again)");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    int k = 0; while (wts::kFactoryPresets[k].soundA == nullptr) ++k;
    auto a = make(); a->setCurrentProgram (WTSynthProcessor::kLegacyPrograms + k); const auto sound = a->soundSlot (0).sound; if (sound == nullptr) { check (false, "no library"); return; }
    a->addRecording (0, "Probe", sound); juce::MemoryBlock now; a->getStateInformation (now);
    auto load = [] (const juce::MemoryBlock& m) { auto p = make(); p->setStateInformation (m.getData(), (int) m.getSize()); return p; };
    auto fresh = load (now); report (! a->soundSlot (0).oldAttack && fresh->soundSlot (0).sound != nullptr && ! fresh->soundSlot (0).oldAttack, "loaded now, saved and opened again: no hint");
    auto xml = juce::AudioProcessor::getXmlFromBinary (now.getData(), (int) now.getSize()); int cut = 0;
    std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e) { if (e.hasTagName ("Recording")) { cut += e.hasAttribute ("an"); e.removeAttribute ("an"); } for (auto* c : e.getChildIterator()) walk (*c); }; walk (*xml);
    juce::MemoryBlock old, again; juce::AudioProcessor::copyXmlToBinary (*xml, old); auto o = load (old); o->getStateInformation (again); auto twice = load (again);
    report (cut == 1 && o->soundSlot (0).sound != nullptr && o->soundSlot (0).oldAttack && twice->soundSlot (0).oldAttack, "from an older project: hint, also after saving it again");
    o->addRecording (0, "Probe", sound); report (! o->soundSlot (0).oldAttack, "loaded again: the hint is gone");
}

// ------------------------------------------------ stage 1: the chain
static juce::File fixture (const char* name) { return juce::File (WTSYNTH_TESTS_DIR).getChildFile (name); }
static juce::RangedAudioParameter* ranged (juce::AudioProcessorParameter* q) { return dynamic_cast<juce::RangedAudioParameter*> (q); }

// The project and its list of parameters were written by the state 3762076 (all 16 connections in use).
static void oldProject()
{
    std::puts ("parameters and projects of the state before the effect section");
    auto p = make(); const auto& all = p->getParameters(); juce::StringArray lines; lines.addLines (fixture ("projekt_3762076.txt").loadFileAsString()); lines.removeEmptyStrings();
    int order = 0, range = 0, grown = 0;
    for (int k = 0; k < lines.size(); ++k)
    {
        const auto f = juce::StringArray::fromTokens (lines[k], ";", ""); auto* q = k < all.size() ? ranged (all[k]) : nullptr;
        if (q == nullptr || q->paramID != f[0]) { ++order; continue; }
        const bool target = q->paramID.startsWith ("m") && q->paramID.endsWith ("_dst"); const auto& r = q->getNormalisableRange(); const int steps = q->getNumSteps(), was = f[3].getIntValue();
        if (target) { grown += steps == 128 && was == 47; continue; }
        range += steps != was || std::abs (q->getDefaultValue() - f[4].getFloatValue()) > 2.0e-6f || std::abs (r.start - f[5].getFloatValue()) > 1.0e-4f || std::abs (r.end - f[6].getFloatValue()) > std::abs (f[6].getFloatValue()) * 2.0e-6f;
    }
    report (lines.size() == 405 && order == 0, "the %d older parameters stand at their old places (%d moved)", lines.size(), order);
    report (range == 0 && grown == 16, "ranges, defaults and lengths of lists unchanged (%d differ), the 16 target lists are 128 long (%d)", range, grown);
    int bad = 0; for (int k = 0; k < wts::kNumFxParams; ++k) { auto* q = ranged (all[lines.size() + k]); const auto& d = wts::kFxParams[k]; bad += q == nullptr || q->paramID != d.id || (d.kind == wts::FxKind::choice && q->getNumSteps() != d.listLength) || std::abs (q->convertFrom0to1 (q->getDefaultValue()) - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); }
    report (all.size() == lines.size() + wts::kNumFxParams + wts::kNumHyParams + wts::kNumKoParams + wts::kNumWaParams + wts::kNumPlParams + wts::kNumC5Params + wts::kNumC6Params + wts::kNumPzParams && bad == 0, "%d new parameters behind them, in the order of the table (%d wrong)", (int) wts::kNumFxParams, bad);
    int length = 0; for (auto [id, n] : std::map<std::string, int> { { "fx_slot0", 32 }, { "fx_slot5", 32 }, { "fx_send_slot", 16 }, { "rev2_char", 16 }, { "echo_engine", 16 }, { "drive_ext", 16 }, { "chorus_ext", 16 }, { "mecho_mode", 16 } }) { auto* c = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter (id)); std::set<juce::String> names (c->choices.begin(), c->choices.end()); length += c->choices.size() != n || (int) names.size() != n; }
    report (length == 0, "the new lists have their reserve, every entry its own name");
    juce::MemoryBlock m; fixture ("projekt_3762076.bin").loadFileAsData (m); p->setStateInformation (m.getData(), (int) m.getSize());
    int value = 0, route = 0, routes = 0; for (int k = 0; k < lines.size(); ++k)
    {
        const auto f = juce::StringArray::fromTokens (lines[k], ";", ""); auto* q = ranged (all[k]); const float v = q->convertFrom0to1 (q->getValue());
        value += std::abs (v - f[1].getFloatValue()) > 1.0e-3f * std::max (1.0f, std::abs (v)); if (f[0].startsWith ("m") && f[0].endsWith ("_dst")) { ++routes; route += q->getCurrentValueAsText() != f[2]; }
    }
    report (m.getSize() > 1000 && value == 0 && routes == 16 && route == 0, "a project of 3762076 loads with every value (%d differ) and the same 16 targets (%d differ)", value, route);
    int fresh = 0; for (const auto& d : wts::kFxParams) fresh += std::abs (p->apvts.getRawParameterValue (d.id)->load() - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); report (fresh == 0, "and with the old chain in its old order");
}

// The first round of the effects (7936d97): its 494 parameters stand where they stood; a project and a template with every knob off its default come back the same
static void firstRound()
{
    std::puts ("parameters, projects and templates of the first round of effects");
    auto p = make(); const auto& all = p->getParameters(); juce::StringArray lines; lines.addLines (fixture ("projekt_7936d97.txt").loadFileAsString()); lines.removeEmptyStrings();
    int order = 0, range = 0; for (int k = 0; k < lines.size(); ++k)
    {
        const auto f = juce::StringArray::fromTokens (lines[k], ";", ""); auto* q = k < all.size() ? ranged (all[k]) : nullptr; if (q == nullptr || q->paramID != f[0]) { ++order; continue; }
        const auto& r = q->getNormalisableRange(); range += q->getNumSteps() != f[3].getIntValue() || std::abs (q->getDefaultValue() - f[4].getFloatValue()) > 2.0e-6f || std::abs (r.start - f[5].getFloatValue()) > 1.0e-4f || std::abs (r.end - f[6].getFloatValue()) > std::abs (f[6].getFloatValue()) * 2.0e-6f;
    }
    report (lines.size() == 405 + wts::pSpMix && order == 0 && range == 0, "the %d parameters of the first round: %d moved, %d with another range, default or length of list", lines.size(), order, range);
    auto off = [&] (WTSynthProcessor& x, bool effects) { int bad = 0; for (int k = 0; k < lines.size(); ++k) { const auto f = juce::StringArray::fromTokens (lines[k], ";", ""); if (effects && ! wts::isEffectParam (f[0])) continue; auto* q = ranged (x.getParameters()[k]); const float v = q->convertFrom0to1 (q->getValue()); const bool d = std::abs (v - f[1].getFloatValue()) > 1.0e-3f * std::max (1.0f, std::abs (v)) || q->getCurrentValueAsText() != f[2]; if (d) std::printf ("    %s: %s, was %s (%s)\n", q->paramID.toRawUTF8(), q->getCurrentValueAsText().toRawUTF8(), f[2].toRawUTF8(), f[1].toRawUTF8()); bad += d; } return bad; };
    juce::MemoryBlock m; fixture ("projekt_7936d97.bin").loadFileAsData (m); p->setStateInformation (m.getData(), (int) m.getSize()); const int project = off (*p, false);
    int fresh = 0; for (int k = wts::pSpMix; k < wts::kNumFxParams; ++k) { const auto& d = wts::kFxParams[k]; fresh += std::abs (p->apvts.getRawParameterValue (d.id)->load() - d.def) > 1.0e-3f * std::max (1.0f, std::abs (d.def)); }
    report (m.getSize() > 1000 && project == 0 && fresh == 0, "a project of 7936d97 loads with every value and text (%d differ), the new parameters stand on their defaults (%d differ)", project, fresh);
    auto t = make(); const auto folder = wts::FxStore::folder(); wts::FxStore::folder() = fixture (""); const auto list = wts::FxStore::list(); wts::FxSet set; int found = 0; for (auto& f : list) if (f.file.getFileName().contains ("7936d97")) { ++found; wts::FxStore::load (f.file, set); } wts::FxStore::folder() = folder; t->loadEffects (set);
    const int temp = off (*t, true); report (found == 1 && set.values.size() > 50 && temp == 0, "a template saved by 7936d97 loads with every value (%d differ)", temp);
}

// All six modules sound; returns the order as text
static const int kSix[6] = { wts::fxDrive, wts::fxEcho, wts::fxSpace, wts::fxHall, wts::fxPhaser, wts::fxCrush };
static void soundingEffects (WTSynthProcessor& p)
{
    for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "drive", 0.4f }, { "echo_mix", 0.4f }, { "echo_time", 0.05f }, { "echo_sync", 0.0f }, { "echo_fb", 0.4f }, { "chorus_mode", 2.0f }, { "chorus_mix", 0.5f }, { "disp_amt", 0.4f }, { "reverb_mix", 0.4f }, { "reverb_time", 1.0f },
         { "phaser_mix", 0.5f }, { "crush_mix", 0.4f }, { "crush_bits", 8.0f } }) setParam (p, id, v);
}
static void orders()
{
    std::puts ("all 720 orders of six modules");
    auto p = make(); p->setCurrentProgram (0); soundingEffects (*p); run (*p, nullptr, 512); int order[6] { 0, 1, 2, 3, 4, 5 }, n = 0, bad = 0, late = 0, loud = 0; std::set<std::vector<float>> heard;
    do
    {
        for (int k = 0; k < 6; ++k) setParam (*p, wts::kFxParams[wts::pSlot0 + k].id, (float) kSix[order[k]]);
        p->reset(); Stereo o; run (*p, &o, 6144, notes ({ 48, 55 })); double e = 0; bool ok = true; for (auto* c : { &o.l, &o.r }) for (float x : *c) { ok &= std::isfinite (x) && std::abs (x) <= 1.0f; e += x * x; }
        bad += ! ok; loud += e > 0.5; late += p->getLatencySamples() != 38; heard.insert (std::vector<float> (o.l.end() - 64, o.l.end())); ++n;
    }
    while (std::next_permutation (order, order + 6));
    report (n == 720 && bad == 0 && late == 0 && loud == n, "%d orders through the plugin: %d with NaN or over full scale, %d with another reported latency, %d sound", n, bad, late, loud);
    std::printf ("  [info] %d different results\n", (int) heard.size());
    // the reported latency is the real one: a click through the chain comes out 38 samples later, whatever stands where, also without the distortion
    wts::FxChain chain; chain.prepare (48000.0, 150.0f); float v[wts::kNumFxValues]; for (int k = 0; k < wts::kNumFxValues; ++k) v[k] = wts::fxDef (k).def; wts::FxClassic c; int wrong = 0, tried = 0;
    for (int skip = 0; skip < 2; ++skip)
    {
        for (int k = 0; k < 6; ++k) order[k] = k;
        do
        {
            for (int k = 0; k < 6; ++k) { const int m = kSix[order[k]]; v[wts::pSlot0 + k] = (float) (skip == 1 && m == wts::fxDrive ? wts::fxOff : m); }
            chain.reset(); std::vector<float> l (256, 0.0f), r (256, 0.0f); l[10] = r[10] = 0.5f; wts::FxBlock b; b.l = l.data(); b.r = r.data(); b.n = 256; b.v = v; chain.process (b, c); ++tried;
            wrong += (int) (std::max_element (l.begin(), l.end()) - l.begin()) != 48 || (int) (std::max_element (r.begin(), r.end()) - r.begin()) != 48;
        }
        while (std::next_permutation (order, order + 6));
    }
    report (wrong == 0, "a click comes out 38 samples later in %d of %d orders, with and without the distortion in the chain", tried - wrong, tried);
}

// Sharpest bend (third difference) in steps of 64 samples: a jump anywhere stands out against the held chord
static double sharpest (const Stereo& o, int from, int to) { double m = 0; for (auto* c : { &o.l, &o.r }) for (int i = std::max (3, from); i < to; ++i) { const auto& x = *c; const size_t j = (size_t) i; m = std::max (m, std::abs ((double) x[j] - 3.0 * x[j - 1] + 3.0 * x[j - 2] - x[j - 3])); } return m; }
static std::unique_ptr<WTSynthProcessor> heldChord (double sr = 48000.0)                 // dark, steady, all effects sounding: a click cannot hide
{
    auto p = make (sr); p->setCurrentProgram (0); soundingEffects (*p);
    for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "wt_pos", 0.0f }, { "wt_table", 0.0f }, { "amp_s", 1.0f }, { "amp_a", 0.05f }, { "cutoff", 2000.0f }, { "resonance", 0.0f }, { "flt_env_amt", 0.0f }, { "click_level", 0.0f }, { "sub_level", 0.0f }, { "crush_mix", 0.0f }, { "drive", 0.2f }, { "unison", 0.0f }, { "voice_mode", 0.0f }, { "master", -18.0f }, { "fund_remove", 0.0f } }) setParam (*p, id, v);
    return p;
}
static void replug()
{
    std::puts ("re-plugging, switching on and off while a chord sounds: no click");
    using Act = std::function<void (WTSynthProcessor&)>; std::vector<std::pair<std::string, Act>> acts;
    for (int a = 0; a < 6; ++a) for (int b = a + 1; b < 6; ++b) acts.push_back ({ "swap " + std::to_string (a + 1) + "/" + std::to_string (b + 1), [a, b] (WTSynthProcessor& p) { p.swapEffects (a, b); } });
    for (int k = 0; k < 6; ++k) { acts.push_back ({ "off " + std::to_string (k + 1), [k] (WTSynthProcessor& p) { setParam (p, wts::kFxParams[wts::pOn0 + k].id, p.apvts.getRawParameterValue (wts::kFxParams[wts::pOn0 + k].id)->load() > 0.5f ? 0.0f : 1.0f); } });
                                  acts.push_back ({ "empty " + std::to_string (k + 1), [k] (WTSynthProcessor& p) { const int m = (int) p.apvts.getRawParameterValue (wts::kFxParams[wts::pSlot0 + k].id)->load(); p.plugEffect (k, m == wts::fxOff ? kSix[k] : wts::fxOff); } }); }
    for (int s = 1; s < 5; ++s) acts.push_back ({ "send " + std::to_string (s), [s] (WTSynthProcessor& p) { const bool on = p.apvts.getRawParameterValue ("fx_send_src")->load() > 0.5f; setParam (p, "fx_send_slot", (float) s); setParam (p, "fx_send_lvl", 0.6f); setParam (p, "fx_send_src", on ? 0.0f : 1.0f + (float) (s & 1)); } });
    double worst = 0; std::string at; int clicks = 0, moves = 0;
    auto p = heldChord(); for (int k = 0; k < 6; ++k) setParam (*p, wts::kFxParams[wts::pSlot0 + k].id, (float) kSix[k]);
    for (auto& [name, act] : acts)
        for (int blk : { 64, 512 })
        {
            p->reset(); run (*p, nullptr, 48000, notes ({ 50, 57, 62 }), 512); Stereo o; run (*p, &o, 24000, {}, blk); act (*p); run (*p, &o, 12000 + 37 * blk, {}, blk); act (*p); run (*p, &o, 24000, {}, blk); moves += 2;
            const double calm = sharpest (o, 0, 24000), then = sharpest (o, 24000, (int) o.l.size()), k = db (then / calm); if (k > worst) { worst = k; at = name; } if (k > 6.0) { ++clicks; std::printf ("    %s (blocks of %d): %+.1f dB\n", name.c_str(), blk, k); }
        }
    report (clicks == 0, "%d changes: the sharpest bend is at most %+.1f dB over the held chord (%s; a click = more than +6)", moves, worst, at.c_str());
}
static void chainBlocks()
{
    std::puts ("the chain does not depend on the block size, also while it is changed");
    const int at[] = { 9600, 9600 + 1920, 24000, 25920, 38400 }; std::vector<Stereo> all;
    for (int blk : { 480, 1, 17, 64, 1000, 0 })
    {
        auto p = make (48000.0, 1024); p->setCurrentProgram (0); soundingEffects (*p); for (int k = 0; k < 6; ++k) setParam (*p, wts::kFxParams[wts::pSlot0 + k].id, (float) kSix[k]); setParam (*p, "fx_send_slot", 2.0f); setParam (*p, "fx_send_lvl", 0.5f);
        run (*p, nullptr, 480); p->reset(); Stereo o; juce::MidiBuffer m = notes ({ 40, 52, 59 }); juce::Random rnd (7); int pos = 0;
        for (int step = 0; step < 6; ++step)
        {
            const int to = step < 5 ? at[step] : 48000;
            while (pos < to) { const int n = std::min (to - pos, blk > 0 ? blk : 1 + rnd.nextInt (700)); run (*p, &o, n, m, n); m.clear(); pos += n; }
            if (step == 0) p->swapEffects (0, 3); else if (step == 1) p->swapEffects (1, 4); else if (step == 2) setParam (*p, "fx_send_src", 2.0f); else if (step == 3) setParam (*p, "fx_on2", 0.0f); else if (step == 4) { setParam (*p, "fx_on2", 1.0f); setParam (*p, "fx_send_src", 0.0f); }
        }
        all.push_back (std::move (o));
    }
    double worst = 0; for (size_t k = 1; k < all.size(); ++k) for (size_t i = 0; i < all[0].l.size(); ++i) worst = std::max ({ worst, (double) std::abs (all[k].l[i] - all[0].l[i]), (double) std::abs (all[k].r[i] - all[0].r[i]) });
    report (worst == 0.0, "blocks of 1, 17, 64, 480, 1000 and random: largest difference %g", worst);
}
// Rules for double places and the send way; the switch for the factory presets is no part of a sound
static void rules()
{
    std::puts ("rules of the chain"); using namespace wts; auto from = [] (std::initializer_list<int> w, int src, int entry) { int s[kFxSlots] {}; std::copy (w.begin(), w.end(), s); return FxRouting::from (s, src, entry); };
    auto a = from ({ fxHall, fxEcho, fxHall, 27, kNumFxModules, fxDrive }, 0, 0); report (a.slot[0] == fxHall && a.slot[2] == fxOff && a.slot[3] == fxOff && a.slot[4] == fxOff && a.slot[5] == fxDrive, "the first of two equal places counts, reserved entries are empty");
    auto b = from ({ fxDrive, fxEcho, fxSpace, fxHall }, 1, 1); report (b.send == fxHall && b.slot[3] == fxOff && from ({ fxHall }, 0, 1).slot[0] == fxHall && from ({ fxHall }, 1, 9).send == fxOff, "a module in the send way is silent in the row; without a source or with a reserved entry the send is off");
    auto p = make(); p->plugEffect (0, fxHall); auto slot = [&] (int k) { return (int) p->apvts.getRawParameterValue (kFxParams[pSlot0 + k].id)->load(); }; report (slot (0) == fxHall && slot (3) == fxDrive, "choosing a module that is plugged in elsewhere swaps the two places");
    p->plugEffect (0, fxPhaser); report (slot (0) == fxPhaser && slot (3) == fxDrive, "a new module simply takes the place");
    setParam (*p, "fx_hall2_presets", 1.0f); setParam (*p, "phaser_mix", 0.7f); p->setCurrentProgram (1); const bool kept1 = p->apvts.getRawParameterValue ("fx_hall2_presets")->load() > 0.5f, back1 = slot (0) == fxDrive && p->apvts.getRawParameterValue ("phaser_mix")->load() < 0.001f;
    p->plugEffect (0, fxPhaser); p->setCurrentProgram (40); report (kept1 && back1 && slot (0) == fxDrive && p->apvts.getRawParameterValue ("fx_hall2_presets")->load() > 0.5f, "a preset brings the old chain back and leaves the switch \"Werk-Presets mit Hall 2\" alone");
}

// "Werk-Presets mit Hall 2": the same preset with the other reverb, as long and as loud; projects are left alone
static void hall2Switch()
{
    // The two halls build up at different speeds, so one level cannot fit every way of playing exactly: the table takes the middle between a chord held 2 s and 4 s.
    std::puts ("switch \"Werk-Presets mit Hall 2\""); double worst = 0, way3[3] {}; int count = 0; bool kept = true;
    for (int prog : { 90, 99, 108, 117, 163, 171, 191, 195 })
    {
        double gapLu[3] {};
        for (int h : { 0, 1, 2 })
        {
            double lu[2] {}, time[2] {}; const int held = (int) (48000 * (h == 0 ? 0.5 : h == 1 ? 2.0 : 4.0));
            for (int way : { 0, 1 })
            {
                Stereo o[2]; for (int dry : { 0, 1 }) { auto p = make(); setParam (*p, "fx_hall2_presets", (float) way); p->setCurrentProgram (prog); p->syncWavetable(); time[way] = p->apvts.getRawParameterValue ("reverb_time")->load(); kept = kept && (int) p->apvts.getRawParameterValue ("rev_engine")->load() == way;
                    for (const char* id : { "arp_on", "limiter", "noise_level" }) setParam (*p, id, 0.0f); if (dry) setParam (*p, "reverb_mix", 0.0f); for (int k = 0; k < 4; ++k) run (*p, nullptr, 512); run (*p, &o[dry], held, notes ({ 60, 64, 67 })); juce::MidiBuffer off; for (int k : { 60, 64, 67 }) off.addEvent (juce::MidiMessage::noteOff (1, k), 0); run (*p, &o[dry], 48000, off); }
                for (size_t i = 0; i < o[0].l.size(); ++i) { o[0].l[i] -= o[1].l[i]; o[0].r[i] -= o[1].r[i]; } lu[way] = wts::loud::momentaryMaxLu (o[0].l.data(), o[0].r.data(), (int) o[0].l.size());
            }
            gapLu[h] = lu[1] - lu[0]; way3[h] = std::max (way3[h], std::abs (gapLu[h])); kept = kept && std::abs (time[0] - time[1]) < 1.0e-4;
        }
        worst = std::max (worst, std::abs (0.5 * (gapLu[1] + gapLu[2]))); ++count;
        std::printf ("    program %d: Hall 2 against the older reverb, chord held 0.5 / 2 / 4 s: %+.2f / %+.2f / %+.2f LU\n", prog, gapLu[0], gapLu[1], gapLu[2]);
    }
    report (worst <= 0.5 && kept, "%d presets: reverb time unchanged, wet level %.2f LU apart at most (middle between a chord held 2 s and 4 s, goal 0.5); each way alone, 0.5 / 2 / 4 s: up to %.2f / %.2f / %.2f LU", count, worst, way3[0], way3[1], way3[2]);
    auto a = make(); a->setCurrentProgram (90); juce::MemoryBlock m; a->getStateInformation (m); auto b = make(); setParam (*b, "fx_hall2_presets", 1.0f); b->setStateInformation (m.getData(), (int) m.getSize());
    report (b->apvts.getRawParameterValue ("rev_engine")->load() < 0.5f && std::abs (b->apvts.getRawParameterValue ("reverb_mix")->load() - a->apvts.getRawParameterValue ("reverb_mix")->load()) < 1.0e-4f, "a saved project keeps its reverb");
}

// Phaser and tremolo in step with the song: the processor hands on the place of the host, for every block size and after a jump
static void songSync()
{
    std::puts ("slow oscillators in step with the song");
    struct Head : juce::AudioPlayHead { double ppq = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (125.0); i.setPpqPosition (ppq); i.setIsPlaying (true); return i; } };
    const double perSample = 125.0 / (60.0 * 48000.0); std::vector<Stereo> all;
    for (int blk : { 512, 1, 64, 0 })
    {
        auto p = make (48000.0, 1024); p->setCurrentProgram (0); for (const char* id : { "drive", "echo_mix", "chorus_mode", "reverb_mix", "lfo_depth", "drift_cents", "var_amt", "limiter" }) setParam (*p, id, 0.0f); setParam (*p, "amp_s", 1.0f); setParam (*p, "voice_mode", 0.0f);
        p->plugEffect (0, wts::fxTremolo); setParam (*p, "trem_depth", 1.0f); setParam (*p, "trem_sync", 4.0f); setParam (*p, "fx_bass_hz", 60.0f); Head head; head.ppq = 5.37; p->setPlayHead (&head);
        run (*p, nullptr, 480); p->reset(); Stereo o; juce::MidiBuffer m = notes ({ 72, 79 }); juce::Random rnd (3); int pos = 0;
        for (int part = 0; part < 2; ++part) { const int to = (part + 1) * 192000; while (pos < to) { const int n = std::min (to - pos, blk > 0 ? blk : 1 + rnd.nextInt (700)); run (*p, &o, n, m, n); m.clear(); head.ppq += n * perSample; pos += n; } head.ppq = 40.81; }
        p->setPlayHead (nullptr); all.push_back (std::move (o));
    }
    double worst = 0; for (size_t k = 1; k < all.size(); ++k) for (size_t i = 0; i < all[0].l.size(); ++i) worst = std::max ({ worst, (double) std::abs (all[k].l[i] - all[0].l[i]), (double) std::abs (all[k].r[i] - all[0].r[i]) });
    report (worst == 0.0, "blocks of 1, 64, 512 and random with a running host and a jump: largest difference %g", worst);
    // where in the beat is it loudest? (first harmonic of the power, the last two seconds before the jump and at the end)
    double at[2]; for (int part = 0; part < 2; ++part)
    {
        const double from = part == 0 ? 5.37 : 40.81; double c = 0, s = 0; const auto& x = all[0].l; const int beats = 4, len = (int) std::lround (beats / perSample), end = (part + 1) * 192000;
        for (int i = end - len; i < end; ++i) { const double beat = from + (i - part * 192000 - 38) * perSample, w = 2 * 3.14159265358979 * beat, e = (double) x[(size_t) i] * x[(size_t) i]; c += e * std::cos (w); s += e * std::sin (w); }
        at[part] = std::atan2 (s, c) / (2 * 3.14159265358979);
    }
    double apart = std::abs (at[0] - at[1]); apart = std::min (apart, 1.0 - apart); report (apart < 0.02, "loudest at %.3f of the beat before and %.3f after a jump in the song (difference %.3f, at most 0.02)", at[0], at[1], apart);
}

// ------------------------------------------------ stage 7: templates
static std::vector<float> allValues (WTSynthProcessor& p) { std::vector<float> v; for (auto* q : p.getParameters()) v.push_back (q->getValue()); return v; }
static void templates()
{
    std::puts ("effect templates: they load the effects and nothing else");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    auto p = make(); int perGroup[wts::kNumFxGroups] {}; bool known = true, range = true, once = true; std::set<std::string> names;
    for (auto& t : wts::kFxTemplates)
    {
        ++perGroup[t.group]; names.insert (t.name); std::set<int> mod; std::set<std::string> ids;
        for (int s : t.slot) if (s != 0) once = once && mod.insert (s).second && wts::fxModuleExists (s);
        for (auto& q : t.p) if (q.id != nullptr)
        {
            once = once && ids.insert (q.id).second; auto* prm = p->apvts.getParameter (q.id); if (prm == nullptr || ! wts::isEffectParam (q.id)) { known = false; std::printf ("    %s: %s is no effect parameter\n", t.name, q.id); continue; }
            const auto r = prm->getNormalisableRange(); bool in = q.v >= r.start - 1e-4f && q.v <= r.end + 1e-4f; if (dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr || dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr) in = in && q.v == std::round (q.v);
            if (! in) { range = false; std::printf ("    %s: %s = %g is out of range\n", t.name, q.id, (double) q.v); }
        }
        for (auto* s : { t.soundA, t.soundB }) { wts::LibraryEntry e; if (s != nullptr && ! lib->find (s, e)) { known = false; std::printf ("    %s: no sound %s\n", t.name, s); } }
    }
    report (wts::kNumFxTemplates == 56 && names.size() == 56 && known && range && once, "%d templates (bass %d, lead %d, pad %d, plucked %d, arp %d), all parameters known, in range, set once", wts::kNumFxTemplates, perGroup[0], perGroup[1], perGroup[2], perGroup[3], perGroup[4]);
    int touched = 0, wrong = 0, undone = 0, loaded = 0, sounds = 0;
    for (int prog : { 40, 91, 180, 215 }) for (auto& t : wts::kFxTemplates)
    {
        p->setCurrentProgram (prog); setParam (*p, "xover_hz", 177.0f); setParam (*p, "gen_on", 1.0f); const auto before = allValues (*p); const auto s0 = p->soundSlot (0).key, s1 = p->soundSlot (1).key; const auto want = wts::fxSetOf (t); p->loadEffects (want); ++loaded;
        int k = 0; for (auto* base : p->getParameters())
        {
            auto* q = dynamic_cast<juce::RangedAudioParameter*> (base); const float now = q->getValue(); if (! wts::isEffectParam (q->paramID)) { touched += now != before[(size_t) k++]; continue; } ++k;
            float target = q->convertFrom0to1 (q->getDefaultValue()); for (auto& [id, v] : want.values) if (id == q->paramID) target = v;
            const float is = q->convertFrom0to1 (now); if (std::abs (is - target) > 1.0e-3f * std::max (1.0f, std::abs (target))) { ++wrong; std::printf ("    %s: %s is %g, should be %g\n", t.name, q->paramID.toRawUTF8(), (double) is, (double) target); }
        }
        const bool had = s0.isNotEmpty() || s1.isNotEmpty(); sounds += had ? (p->soundSlot (0).key != s0 || p->soundSlot (1).key != s1) : (p->soundSlot (0).key != want.soundA || p->soundSlot (1).key != want.soundB);
        // exact for every value a host can set at all. "trem_rate" is the one parameter whose start value (4 Hz) no normalised value hits: 3.99999976 is what setting it again gives, in a loaded project too
        p->diceUndo(); const auto after = allValues (*p); bool all = true;
        for (size_t i = 0; i < after.size(); ++i)
        {
            auto* q = dynamic_cast<juce::RangedAudioParameter*> (p->getParameters()[(int) i]); const bool asSetAgain = q->paramID == "trem_rate" && after[i] == q->convertTo0to1 (q->convertFrom0to1 (before[i]));
            if (after[i] != before[i] && ! asSetAgain) { all = false; std::printf ("    %s, program %d: %s is %.9g after undo, was %.9g\n", t.name, prog, q->paramID.toRawUTF8(), (double) after[i], (double) before[i]); }
        }
        undone += all && p->soundSlot (0).key == s0 && p->soundSlot (1).key == s1;
    }
    report (touched == 0 && wrong == 0 && sounds == 0 && undone == loaded, "%d times loaded: %d parameters outside the effects changed, %d effect values wrong, %d times the wrong sounds, %d undone completely", loaded, touched, wrong, sounds, undone);

    // level against the bare sound, four sounds of the kind the template is made for
    static const int refs[wts::kNumFxGroups][3] = { { 0, 136, 137 }, { 90, 178, 196 }, { 108, 190, 219 }, { 170, 226, 227 }, { 172, 207, 208 } }; double loud = -200, soft = 200, peak = -200, side = 0; bool fine = true; std::string loudest, softest;
    for (auto& t : wts::kFxTemplates)
    {
        double sum = 0; const int n = 3;
        for (int k = 0; k < n; ++k)
        {
            double lu[2] {}, here = 0; for (int wet : { 0, 1 })
            {
                auto q = make(); q->setCurrentProgram (refs[t.group][k]); setParam (*q, "limiter", 0.0f); setParam (*q, "arp_on", 0.0f); if (wet) q->loadEffects (wts::fxSetOf (t)); else q->loadEffects ({}); q->syncWavetable(); run (*q, nullptr, 2048); Stereo o;
                run (*q, &o, 144000, t.group == 0 ? notes ({ 36 }) : t.group == 2 ? notes ({ 60, 64, 67 }) : notes ({ 60 })); lu[wet] = wts::loud::momentaryMaxLu (o.l.data(), o.r.data(), (int) o.l.size());
                if (wet) { double l = 1e-12, r = 1e-12; for (size_t i = 0; i < o.l.size(); ++i) { fine = fine && std::isfinite (o.l[i]) && std::isfinite (o.r[i]); peak = std::max (peak, db (std::max (std::abs (o.l[i]), std::abs (o.r[i])))); l += (double) o.l[i] * o.l[i]; r += (double) o.r[i] * o.r[i]; } here = std::abs (10 * std::log10 (l / r)); side = std::max (side, here); }
            }
            sum += lu[1] - lu[0]; std::printf ("    %-22s program %3d: %+5.1f LU against the sound without effects, left/right %.1f dB\n", t.name, refs[t.group][k], lu[1] - lu[0], here);
        }
        sum /= n; if (sum > loud) { loud = sum; loudest = t.name; } if (sum < soft) { soft = sum; softest = t.name; }
    }
    report (fine && loud <= 4.0 && soft >= -4.0, "level against the bare sound, mean of three sounds: %+.1f LU (%s) to %+.1f LU (%s), wanted within 4; highest peak %.1f dBFS without the limiter, left against right up to %.1f dB", soft, softest.c_str(), loud, loudest.c_str(), peak, side);

    // the user's own
    auto& home = wts::FxStore::folder(); const auto real = home; home = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts-templates", ""); auto a = make(), b = make(); a->setCurrentProgram (180); a->loadEffects (wts::fxSetOf (wts::kFxTemplates[14])); setParam (*a, "rev2_size", 1.11f); setParam (*a, "drive", 0.37f);
    const bool saved = wts::FxStore::save (juce::String::fromUTF8 ("  Mein: Hall/\xc3\x84ther?  "), a->currentEffects()), none = wts::FxStore::save ("   ", a->currentEffects()); const auto list = wts::FxStore::list(); wts::FxSet s; const bool read = list.size() == 1 && wts::FxStore::load (list[0].file, s); b->setCurrentProgram (91); const auto keep = allValues (*b); b->loadEffects (s);
    double off = 0; int moved = 0; { const auto now = allValues (*b); int k = 0; for (auto* base : b->getParameters()) { const auto id = dynamic_cast<juce::RangedAudioParameter*> (base)->paramID; if (wts::isEffectParam (id)) off = std::max (off, (double) std::abs (now[(size_t) k] - a->apvts.getParameter (id)->getValue())); else moved += now[(size_t) k] != keep[(size_t) k]; ++k; } }
    report (saved && ! none && read && list[0].name == juce::String::fromUTF8 ("Mein: Hall/\xc3\x84ther?") && off < 1.0e-5 && moved == 0, "own template: saved, listed as \"%s\", loaded over another sound: effects differ by %.1e at most, %d other parameters moved", list.empty() ? "-" : list[0].name.toRawUTF8(), off, moved);
    home.getChildFile ("kaputt.xml").replaceWithText ("<WTS_EFFEKTE name='x'><P id='cutoff' v='99'/><P id='reverb_mix' v='nan'/><P id='drive' v='1e9'/></WTS_EFFEKTE>"); home.getChildFile ("leer.xml").replaceWithText ("nichts"); wts::FxSet bad; wts::FxStore::load (home.getChildFile ("kaputt.xml"), bad); b->loadEffects (bad);
    const bool ok = wts::FxStore::list().size() == 2 && ! wts::FxStore::load (home.getChildFile ("leer.xml"), s) && b->apvts.getRawParameterValue ("drive")->load() <= 1.0f && b->apvts.getRawParameterValue ("reverb_mix")->load() == 0.0f; home.deleteRecursively(); home = real; report (ok, "a damaged file changes nothing it should not, foreign parameters are ignored");
}

static void effectPage()
{
    std::puts ("page \"Effekte\": templates and modules with the mouse"); const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
    auto& home = wts::FxStore::folder(); const auto real = home; home = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts-page", "");
    auto p = make(); p->setCurrentProgram (91); p->uiPage.store (12); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
    std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component* { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f; return nullptr; };
    auto shot = [&] (const juce::String& name) { we->updateNow(); if (dir == nullptr) return; for (int w : { 960, 1440 }) { ed->setSize (w, w * 5 / 8); auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/" + name + "_" + juce::String (w) + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); } ed->setSize (960, 600); };
    auto press = [&] (juce::Component* c, juce::Point<int> at, bool right = false) { const auto now = juce::Time::getCurrentTime(); const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, c, c, now, at.toFloat(), now, 1, false); c->mouseDown (e); c->mouseUp (e); };
    auto val = [&] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
    auto *open = find (*ed, "fxTemplates"), *menu = find (*ed, "fxMenu"), *save = find (*ed, "fxSave"), *undo = find (*ed, "fxUndo"); auto* name = dynamic_cast<juce::TextEditor*> (find (*ed, "fxName")); auto* sheet = find (*ed, "fxSheet"); const bool there = open != nullptr && menu != nullptr && save != nullptr && undo != nullptr && name != nullptr && sheet != nullptr && ! menu->isVisible(); report (there, "the button and the menu are there, the menu is closed");
    if (there)
    {
        const auto before = allValues (*p); press (open, { 5, 5 }); const bool shown = menu->isVisible(); press (menu, { 10 + 2 * 148, 34 }); const bool loaded = (int) val ("rev2_char") == 5 && (int) val ("fx_slot0") == wts::fxSpace; shot ("fx_vorlagen");
        press (undo, { 5, 5 }); report (shown && loaded && allValues (*p) == before, "a click on the first template of the pads loads the shimmer hall, \"Zurueck\" brings everything back");
        press (sheet, { 5, 5 }); press (menu, { 10 + 148, 34 }); shot ("fx_vorlagen_wege"); const bool ghost = (int) val ("fx_slot0") == wts::fxShifter && (int) val ("fx_way0") == wts::wayA && val ("sa_sum") == 1.0f; press (undo, { 5, 5 }); press (sheet, { 5, 5 }); report (ghost && allValues (*p) == before, "the second sheet: the first template of the leads loads the ghost way, \"Zurueck\" brings everything back");
        press (menu, { 10 + 148, 34 }); name->setText ("Louis 1"); press (save, { 5, 5 }); const bool one = wts::FxStore::list().size() == 1; press (menu, { 10 + 5 * 148, 34 }, true); shot ("fx_vorlagen_eigene"); const bool asks = wts::FxStore::list().size() == 1; press (menu, { 10, 270 }); press (menu, { 10 + 5 * 148, 34 }); const bool still = wts::FxStore::list().size() == 1;
        press (menu, { 10 + 5 * 148, 34 }, true); press (menu, { 10 + 5 * 148, 34 }); report (one && asks && still && wts::FxStore::list().empty(), "own template: saved with a name, asks before deleting, a click elsewhere keeps it"); press (open, { 5, 5 });
    }
    int pictures = 0; auto *tile = find (*ed, "fxTile0"), *more = find (*ed, "fxMore");
    for (int m = 1; m < wts::kNumFxModules && tile != nullptr && more != nullptr; ++m) if (wts::fxModuleExists (m))
        for (int engine = 0; engine < (m <= wts::fxHall ? 2 : 1); ++engine)
        {
            for (const char* id : { "drive_ext", "echo_engine", "chorus_ext", "rev_engine" }) setParam (*p, id, (float) engine); p->plugEffect (0, m); const juce::String n = "fx_" + juce::String (m) + "_" + juce::String (engine); shot (n); if (more->isVisible()) { press (more, { 5, 5 }); shot (n + "_mehr"); press (more, { 5, 5 }); } ++pictures;
        }
    report (pictures == 29, "%d pages of the modules open", pictures);
    {
        // picked by hand, an effect is heard at once (the flat EQs aside), and one that is set already stays as it is
        auto sound = [] (int m, bool pluck, bool wide = false) { auto q = make(); q->setCurrentProgram (pluck ? 170 : 136); if (wide) { setParam (*q, "unison", 4.0f); setParam (*q, "detune", 15.0f); setParam (*q, "spread", 0.8f); } setParam (*q, "phase_mode", 1.0f); setParam (*q, "uni_rand_phase", 0.0f); setParam (*q, "timbre_drift", 0.0f); for (const char* id : { "drive", "echo_mix", "reverb_mix", "chorus_mix", "disp_amt" }) setParam (*q, id, 0.0f); for (int k = 0; k < wts::kFxSlots; ++k) setParam (*q, ("fx_slot" + std::to_string (k)).c_str(), 0.0f); if (m > 0) q->pickEffect (0, m);
            std::vector<float> o; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb; mb.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 110), 0); for (int k = 0; k < 140; ++k) { b.clear(); q->processBlock (b, mb); mb.clear(); o.insert (o.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); } return o; };
        const std::vector<float> bares[3] = { sound (0, false), sound (0, true), sound (0, false, true) }; double least = 99; int at = 0; for (int m = 1; m < wts::kNumFxModules; ++m) if (wts::fxModuleExists (m) && m != wts::fxEq && m != wts::fxEq2) { const bool pluck = m == wts::fxTransient; const bool wide = m == wts::fxTool; const auto o = sound (m, pluck, wide); const auto& bare = bares[pluck ? 1 : wide ? 2 : 0]; double d = 1e-12, e = 1e-12; const size_t until = pluck ? 2400 : o.size();                // the transient shaper works on the attack: its first 50 ms. The tool starts with more width, which needs a sound with sides
            for (size_t i = 0; i < until; ++i) { d += std::pow ((double) o[i] - bare[i], 2); e += (double) bare[i] * bare[i]; } if (10 * std::log10 (d / e) < least) { least = 10 * std::log10 (d / e); at = m; } }
        report (least > -20.0, "every effect picked from the list is heard at once: at least %.1f dB against the sound without it (%s)", least, wts::kFxModuleNames[at]);
        auto q = make(); setParam (*q, "reverb_mix", 0.77f); setParam (*q, "fx_slot3", 0.0f); q->pickEffect (2, wts::fxHall); report (std::abs (q->apvts.getRawParameterValue ("reverb_mix")->load() - 0.77f) < 1.0e-3f, "an effect that is set already keeps its value");
    }
    ed.reset(); home.deleteRecursively(); home = real;
}

// Every template loaded while a chord sounds, and every effect picked into a sounding chain. The sound itself changes, so the change is measured against the sharper of the two sounds before and after.
static void templatesLive()
{
    std::puts ("templates and effects chosen while a chord sounds: no click"); double worst = -99; std::string at; int clicks = 0, moves = 0;
    auto p = heldChord();
    auto change = [&] (const std::string& name, const std::function<void()>& before, const std::function<void()>& act)
    {
        before(); p->reset(); run (*p, nullptr, 96000, notes ({ 50, 57, 62 }), 512); Stereo o; run (*p, &o, 24000, {}, 64); act(); run (*p, &o, 144000, {}, 64); ++moves;
        const double calm = std::max (sharpest (o, 0, 24000), sharpest (o, 72000, 168000)), then = sharpest (o, 24000, 72000), k = db (then / calm); const bool heard = then > 1.0e-3;       // the fade itself bends a very soft tone more than the tone does: below -60 dBFS that is no click
        if (heard && k > worst) { worst = k; at = name; } if (k > 6.0 && heard) { ++clicks; int when = 0; for (int i = 24000; i < 72000; i += 48) if (sharpest (o, i, i + 48) >= then * 0.999) { when = i - 24000; break; } std::printf ("    %s: %+.1f dB, a bend of %.1f dBFS after %.1f ms\n", name.c_str(), k, db (then), when / 48.0); }
    };
    const wts::FxTemplate* was = nullptr;
    for (const auto& t : wts::kFxTemplates) { change (t.name, [&] { if (was != nullptr) p->loadEffects (wts::fxSetOf (*was)); }, [&] { p->loadEffects (wts::fxSetOf (t)); }); was = &t; }
    for (int m = 1; m < wts::kNumFxModules; ++m) if (wts::fxModuleExists (m)) { change (std::string ("pick ") + wts::kFxModuleNames[m], [&] { p->loadEffects (wts::fxSetOf (wts::kFxTemplates[12])); }, [&] { p->pickEffect (1, m); }); }
    for (int m = 1; m < wts::kNumFxModules; ++m) if (wts::fxModuleExists (m)) change (std::string ("plug ") + wts::kFxModuleNames[m], [&] { p->loadEffects ({}); p->pickEffect (1, m); p->plugEffect (1, wts::fxOff); }, [&] { p->plugEffect (1, m); });
    for (int k : { 1, 5, 9, 13, 17 }) { change (std::string ("undo ") + wts::kFxTemplates[(k + 7) % 20].name, [&] { p = heldChord(); p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k % 20])); p->loadEffects (wts::fxSetOf (wts::kFxTemplates[(k + 7) % 20])); }, [&] { p->diceUndo(); }); }
    for (int k : { 0, 4, 11, 18, 22 })      // a saved state of the same sound with other effects
    {
        juce::MemoryBlock state; change (std::string ("state with ") + wts::kFxTemplates[k].name, [&] { p = heldChord(); p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k])); p->getStateInformation (state); p->loadEffects (wts::fxSetOf (wts::kFxTemplates[k + 3])); }, [&] { p->setStateInformation (state.getData(), (int) state.getSize()); });
    }
    report (clicks == 0, "%d changes: the sharpest bend is at most %+.1f dB over the sounds before and after (%s; a click = more than +6)", moves, worst, at.c_str());
}

// ------------------------------------------------ the 32 presets "Welle 3" and the 16 presets "Welle 4", the same rules for both
static void presetsOf (const char* wave, int each)
{
    const bool fourth = each == 4; std::printf ("presets \"%s\"\n", wave);
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    int kinds[4] {}, own[4] {}, wetBass = 0, strong = 0, count = 0, plain = 0; double worstPeak = -200, worstSide = 0, least = 200, worstChord = -200; std::string peakAt, sideAt, leastAt, chordAt;
    for (int k = 0; k < wts::kNumFactoryPresets; ++k)
    {
        const auto& fp = wts::kFactoryPresets[k]; if (std::string (wts::kPresetCategories[fp.category]) != wave) continue; ++count; const std::string n = fp.name, kind = n.substr (0, 3); ++kinds[kind == "BAS" ? 0 : kind == "LED" ? 1 : kind == "PAD" ? 2 : 3]; const bool bass = kind == "BAS";
        auto has = [&] (const char* id) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return 0.0f; };
        if (fourth) { own[0] += has ("specfx_mix") > 0; own[1] += has ("gran_mix") > 0; own[2] += has ("echo_mix") > 0 && has ("echo_engine") == 7.0f; own[3] += has ("conv_mix") > 0 && fp.room != nullptr; wetBass += bass && (has ("conv_mix") > 0 || has ("reverb_mix") > 0 || has ("chord_mix") > 0); }
        else { own[0] += has ("body_mix") > 0; own[1] += has ("chord_mix") > 0; own[2] += has ("mecho_mix") > 0; }
        strong += has ("wt_table") >= 31.0f || (fp.soundA != nullptr && has ("spc_level") > 0);
        bool wheel = false, motion = false, moves = false; for (int q = 1; q <= 16; ++q) { const auto id = "m" + std::to_string (q); const int src = (int) has ((id + "_src").c_str()); wheel |= src == 8; motion |= src == 10; moves |= src >= 2 && src != 8 && src != 9 && src != 10; } plain += ! (wheel && motion && moves);
        auto play = [&] (bool fx, juce::MidiBuffer m, std::initializer_list<int> keys, bool arp) { auto p = make(); p->setCurrentProgram (3 + k); setParam (*p, "limiter", 0.0f); setParam (*p, "timbre_drift", 0.0f); setParam (*p, "phase_mode", 1.0f); setParam (*p, "uni_rand_phase", 0.0f); if (! arp) setParam (*p, "arp_on", 0.0f); if (! fx) { for (int s = 0; s < 6; ++s) setParam (*p, ("fx_on" + std::to_string (s)).c_str(), 0.0f); setParam (*p, "fx_send_slot", 0.0f); } p->syncWavetable(); run (*p, nullptr, 2048); Stereo o; run (*p, &o, 192000, m); juce::MidiBuffer off; for (int key : keys) off.addEvent (juce::MidiMessage::noteOff (1, key), 0); run (*p, &o, 96000, off); return o; };
        const auto a = bass ? play (true, notes ({ 36 }, 110), { 36 }, false) : play (true, notes ({ 60 }, 110), { 60 }, false), dry = bass ? play (false, notes ({ 36 }, 110), { 36 }, false) : play (false, notes ({ 60 }, 110), { 60 }, false);
        double l = 1e-12, r = 1e-12, pk = 0, d = 1e-12, w = 1e-12; for (size_t i = 0; i < a.l.size(); ++i) { l += (double) a.l[i] * a.l[i]; r += (double) a.r[i] * a.r[i]; pk = std::max ({ pk, (double) std::abs (a.l[i]), (double) std::abs (a.r[i]) }); d += std::pow ((double) a.l[i] - dry.l[i], 2) + std::pow ((double) a.r[i] - dry.r[i], 2); w += std::pow ((double) dry.l[i], 2) + std::pow ((double) dry.r[i], 2); }
        const double side = std::abs (10 * std::log10 (l / r)), heard = 10 * std::log10 (d / w); if (side > worstSide) { worstSide = side; sideAt = n; } if (db (pk) > worstPeak) { worstPeak = db (pk); peakAt = n; } if (heard < least) { least = heard; leastAt = n; }
        double cp = -200; if (! bass) { const auto c = play (true, notes ({ 48, 55, 60, 64 }, 110), { 48, 55, 60, 64 }, true); for (size_t i = 0; i < c.l.size(); ++i) cp = std::max (cp, db (std::max (std::abs (c.l[i]), std::abs (c.r[i])))); if (cp > worstChord) { worstChord = cp; chordAt = n; } }
        std::printf ("    %-20s peak %.1f dBFS, left/right %.2f dB, effects %+.1f dB against the sound without them, chord or arp peak %.1f dBFS\n", n.c_str(), db (pk), side, heard, cp);
    }
    report (count == 4 * each && kinds[0] == each && kinds[1] == each && kinds[2] == each && kinds[3] == each, "%d presets: %d basses, %d leads, %d pads, %d plucked and arps", count, kinds[0], kinds[1], kinds[2], kinds[3]);
    if (fourth) report (own[0] >= 3 && own[1] >= 3 && own[2] >= 3 && own[3] >= 3 && wetBass == 0, "spectral %d, grains %d, echo with pitch %d, own room %d (at least 3 each); %d basses with a hall or a room", own[0], own[1], own[2], own[3], wetBass);
    else
    report (own[0] >= 4 && own[1] >= 4 && own[2] >= 4 && strong == count, "body %d, chord reverb %d, melody echo %d (at least 4 each); %d on Motor 3 or a library sound", own[0], own[1], own[2], strong);
    report (plain == 0, "%d without wheel, Motion or a movement of its own", plain);
    report (worstPeak <= -5.0 && worstSide <= 1.5, "peak at most %.1f dBFS (%s, goal -5), left against right at most %.2f dB (%s, goal 1.5)", worstPeak, peakAt.c_str(), worstSide, sideAt.c_str());
    report (least >= -12.0, "the effects change the sound by at least %.1f dB against the sound itself (%s, at least -12)", least, leastAt.c_str()); report (worstChord <= 0.0, "four keys or the running arp stay below full scale without the limiter (%.1f dBFS, %s)", worstChord, chordAt.c_str());
}

static void newPresets() { presetsOf ("Welle 3", 8); }
static void wave4Presets() { presetsOf ("Welle 4", 4); }

using Part = void (*)();
// ------------------------------------------------ found by the independent check of the finished section
// A knob that moves while keys are held may not click: number of bits (also as the age of the digital echo), ducking of the echo down to nothing
static void rides()
{
    std::puts ("knobs that move under held keys: bits, age of the digital echo, ducking");
    auto alone = [] (int module) { auto p = heldChord(); for (int k = 0; k < 6; ++k) p->plugEffect (k, k == 0 ? module : (int) wts::fxOff); for (const char* id : { "limiter", "lfo_depth", "echo_fb" }) setParam (*p, id, 0.0f); return p; };
    auto peakOf = [] (const Stereo& o) { double m = 0; for (auto* c : { &o.l, &o.r }) for (float x : *c) m = std::max (m, (double) std::abs (x)); return db (m); };
    for (int which = 0; which < 2; ++which)
    {
        auto p = alone (which == 0 ? wts::fxCrush : wts::fxEcho); const char* id = which == 0 ? "crush_bits" : "echo2_age"; const float lo = which == 0 ? 2.0f : 0.0f, hi = which == 0 ? 16.0f : 1.0f;
        if (which == 0) { setParam (*p, "crush_mix", 1.0f); setParam (*p, "crush_rate", 48000.0f); setParam (*p, "crush_dither", 0.0f); } else { setParam (*p, "echo_engine", 3.0f); setParam (*p, "echo_mix", 1.0f); setParam (*p, "echo_fb", 0.3f); }
        double still = -200; for (int k = 0; k <= 8; ++k) { setParam (*p, id, lo + (hi - lo) * (float) k / 8.0f); p->reset(); run (*p, nullptr, 24000, notes ({ 50, 57, 62 })); Stereo o; run (*p, &o, 48000); still = std::max (still, peakOf (o)); }
        p->reset(); run (*p, nullptr, 24000, notes ({ 50, 57, 62 })); Stereo o; for (int k = 0; k < 12 * 750; ++k) { const float t = std::abs ((float) (k % 1500) / 750.0f - 1.0f); setParam (*p, id, lo + (hi - lo) * t); run (*p, &o, 64, {}, 64); }
        const double most = peakOf (o); report (most < still + 3.0, "%s up and down for 12 s: peak %.1f dBFS, standing still at most %.1f (at most +3 dB)", id, most, still);
    }
    double worst = -200, most = -200; int at = 0; for (int kind = 0; kind <= 6; ++kind)
    {
        auto p = alone (wts::fxEcho); setParam (*p, "echo_engine", (float) kind); setParam (*p, "echo_mix", 1.0f); setParam (*p, "echo_fb", 0.4f); double calm = 0, moved = 0;
        for (float d : { 0.0f, 12.0f }) { setParam (*p, "echo_duck", d); p->reset(); run (*p, nullptr, 72000, notes ({ 50, 57, 62 })); Stereo o; run (*p, &o, 96000); calm = std::max (calm, sharpest (o, 0, 96000)); }
        Stereo o; for (float d : { 0.0f, 12.0f, 0.0f, 6.0f, 0.0f }) { setParam (*p, "echo_duck", d); run (*p, &o, 28800); } moved = sharpest (o, 0, (int) o.l.size());
        const double k = moved > 1.0e-3 ? db (moved / calm) : -100.0; most = std::max (most, db (moved)); if (k > worst) { worst = k; at = kind; }      // below -60 dBFS a bend is no click (see templatesLive): the ducking itself sets in with a small one
    }
    report (worst < 6.0, "ducking to nothing and back in all 7 echoes: sharpest bend %.1f dBFS (a click = more than 6 dB over the held chord and over -60 dBFS; largest %+.1f dB, echo %d)", most, worst, at);
}
// The two reverbs made of partials follow the loudness of the note. A plucked note is over before its reverb: that may not make the reverb louder than the note
static void plucked()
{
    std::puts ("body and chord reverb under plucked sounds: wet at most 3 LU over dry");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    for (int module : { (int) wts::fxBody, (int) wts::fxChord })
    {
        double worst = -200, least = 200; std::string at; const bool body = module == wts::fxBody;
        for (const char* name : { "PLK Harfenbogen", "PLK Daumenglocke", "PLK Bordunlaute", "PLK Kammerton", "PLK Runenharfe", "BAS Darmsaite" })
        {
            int prog = -1; for (int k = 0; k < wts::kNumFactoryPresets; ++k) if (std::string (wts::kFactoryPresets[k].name) == name) prog = WTSynthProcessor::kLegacyPrograms + k;
            for (float decay : { body ? 1.2f : 2.2f, 6.0f }) for (int key : { 48, 63, 72, 84 })
            {
                Stereo o[2]; for (int wet = 0; wet < 2; ++wet)
                {
                    auto p = make(); p->setCurrentProgram (prog); p->syncWavetable(); for (int k = 0; k < 6; ++k) p->plugEffect (k, k == 0 ? module : (int) wts::fxOff); setParam (*p, "fx_send_slot", 0.0f); setParam (*p, "limiter", 0.0f); setParam (*p, "phase_mode", 1.0f); setParam (*p, "uni_rand_phase", 0.0f);
                    setParam (*p, body ? "body_decay" : "chord_decay", decay); setParam (*p, body ? "body_mix" : "chord_mix", (float) wet); run (*p, nullptr, 4096); run (*p, &o[wet], 144000, notes ({ key }));
                }
                const int n = (int) o[0].l.size(); const double dry = wts::loud::momentaryMaxLu (o[0].l.data(), o[0].r.data(), n); for (size_t i = 0; i < o[0].l.size(); ++i) { o[1].l[i] -= o[0].l[i]; o[1].r[i] -= o[0].r[i]; }
                const double d = wts::loud::momentaryMaxLu (o[1].l.data(), o[1].r.data(), n) - dry; least = std::min (least, d); if (d > worst) { worst = d; at = std::string (name) + ", key " + std::to_string (key) + ", " + std::to_string ((int) std::lround (decay * 10)) + "/10 s"; }
            }
        }
        report (worst <= 3.0 && least > -9.0, "%s, 48 notes: wet against dry %+.1f to %+.1f LU (%s; at most +3)", body ? "body" : "chord reverb", least, worst, at.c_str());
    }
}
// ------------------------------------------------ second round (docs/Effekte-2-Plan.md): the new effects in the whole plug-in, played by the arpeggiator, by the melody sequencer and by hand
struct Way { const char* name; int module; std::vector<std::pair<const char*, float>> set; };
static std::vector<Way> secondWays()
{
    using namespace wts; std::vector<Way> w;
    w.push_back ({ "Spektral, still, every note", fxSpectral, { { "specfx_mix", 1 }, { "specfx_when", 1 }, { "specfx_time", 0.5f } } });
    w.push_back ({ "Spektral, still, every bar", fxSpectral, { { "specfx_mix", 1 }, { "specfx_when", 2 }, { "specfx_time", 0.5f } } });
    w.push_back ({ "Spektral, still by hand", fxSpectral, { { "specfx_mix", 1 }, { "specfx_when", 0 }, { "specfx_time", 0.5f } } });
    w.push_back ({ "Spektral, smear", fxSpectral, { { "specfx_mix", 1 }, { "specfx_mode", 1 }, { "specfx_time", 0.8f } } });
    w.push_back ({ "Spektral, partial echo", fxSpectral, { { "specfx_mix", 1 }, { "specfx_mode", 2 }, { "specfx_sync", 2 }, { "specfx_fb", 0.4f } } });
    w.push_back ({ "Koerner", fxGranular, { { "gran_mix", 1 }, { "gran_size", 90 }, { "gran_pitch", 12 }, { "gran_sync", 3 } } });
    w.push_back ({ "Eigener Raum", fxRoom, { { "conv_mix", 1 }, { "conv_len", 1.2f } } });
    w.push_back ({ "Echo with pitch", fxEcho, { { "echo_engine", 7 }, { "echo_mix", 1 }, { "echo_sync", 3 }, { "echo_fb", 0.4f }, { "echo2_pitch", 7 } } });
    return w;
}
struct SongHead : juce::AudioPlayHead { double ppq = 0; bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (125.0); i.setPpqPosition (ppq); i.setPpqPositionOfLastBarStart (4.0 * std::floor (ppq / 4.0)); i.setIsPlaying (on); return i; } };
static std::unique_ptr<WTSynthProcessor> withEffect (const Way& w, bool wet = true)
{
    auto p = make (48000.0, 1024); p->setCurrentProgram (0); for (const char* id : { "drive", "echo_mix", "chorus_mode", "reverb_mix", "lfo_depth", "drift_cents", "var_amt", "limiter", "uni_rand_phase" }) setParam (*p, id, 0.0f); setParam (*p, "phase_mode", 1.0f);
    for (int k = 1; k < 6; ++k) p->plugEffect (k, wts::fxOff); p->pickEffect (0, w.module); for (auto& [id, x] : w.set) setParam (*p, id, x);      /* picked like on the page: that fetches the memory */ setParam (*p, w.set[0].first, wet ? 1.0f : 0.0f); if (w.module == wts::fxEcho) setParam (*p, "echo_mix", wet ? 1.0f : 0.0f);
    if (w.module == wts::fxRoom) { juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName)); p->chooseRoomSound (WTSynthProcessor::kRoomStartSound); p->waitForRoom(); }
    return p;
}
static void secondPlayed()
{
    std::puts ("the new effects through the whole plug-in: arpeggiator, sequencer, stop, all notes off"); const double step = 125.0 / (60.0 * 48000.0);
    for (auto& w : secondWays())
        for (int who : { 0, 1 })                                           // 0: the arpeggiator with a running host, 1: the melody sequencer on its own clock
        {
            double worst = 0, early = 0, rest = -200; std::vector<Stereo> all;
            for (int blk : { 512, 64, 0 })
            {
                auto p = withEffect (w); SongHead head; head.on = who == 0; head.ppq = 3.31; p->setPlayHead (&head); setParam (*p, who == 0 ? "arp_on" : "gen_on", 1.0f); run (*p, nullptr, 480); p->reset();
                Stereo o; juce::MidiBuffer m = who == 0 ? notes ({ 60, 64, 67 }) : juce::MidiBuffer(); juce::Random rnd (5); int pos = 0; auto play = [&] (int to) { while (pos < to) { const int n = std::min (to - pos, blk > 0 ? blk : 1 + rnd.nextInt (700)); run (*p, &o, n, m, n); m.clear(); if (head.on) head.ppq += n * step; pos += n; } };
                play (24000); if (w.module == wts::fxSpectral) setParam (*p, "specfx_freeze", 1.0f); play (120000); head.on = false; setParam (*p, "gen_on", 0.0f); m = juce::MidiBuffer(); for (int k : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOff (1, k), 0); m.addEvent (juce::MidiMessage::allNotesOff (1), 0); play (132000);
                if (blk == 512) { Stereo end; run (*p, nullptr, 48000 * 11); run (*p, &end, 48000); for (float x : end.l) rest = std::max (rest, db (std::abs (x))); }
                p->setPlayHead (nullptr); all.push_back (std::move (o));
            }
            for (size_t k = 1; k < all.size(); ++k) for (size_t i = 0; i < all[0].l.size(); ++i) worst = std::max ({ worst, (double) std::abs (all[k].l[i] - all[0].l[i]), (double) std::abs (all[k].r[i] - all[0].r[i]) });
            auto d = withEffect (w, false); SongHead head; head.on = who == 0; head.ppq = 3.31; d->setPlayHead (&head); setParam (*d, who == 0 ? "arp_on" : "gen_on", 1.0f); run (*d, nullptr, 480); d->reset(); Stereo dry; juce::MidiBuffer m = who == 0 ? notes ({ 60, 64, 67 }) : juce::MidiBuffer();
            for (int pos = 0; pos < 120000; pos += 480) { run (*d, &dry, 480, m, 480); m.clear(); if (head.on) head.ppq += 480 * step; } d->setPlayHead (nullptr); for (size_t i = 48000; i < 120000; ++i) early += std::pow ((double) all[0].l[i] - dry.l[i], 2); early = 0.5 * db (early / 72000);
            report (worst == 0.0 && early > -50.0 && rest < -80.0, "%s, %s: blocks 64, 512 and random %g apart, wet %.1f dBFS, 11 s after stop and all notes off %.1f dBFS (at most -80)", w.name, who == 0 ? "arpeggiator" : "sequencer", worst, early, rest);
        }
}
// "Every note" really means the notes the arpeggiator makes: after each of them the picture is that note
static void stillFollowsArp()
{
    std::puts ("Spektral \"jeder Anschlag\" with the arpeggiator: every note makes a new picture"); const Way w = secondWays()[0]; Stereo o[2]; const double step = 125.0 / (60.0 * 48000.0); const int keys[] = { 60, 64, 67 }, quarter = 23040; int right = 0, all = 0; double least = 200;
    for (int wet : { 0, 1 })
    {
        auto p = withEffect (w, wet != 0); SongHead head; p->setPlayHead (&head); setParam (*p, "arp_on", 1.0f); setParam (*p, "arp_rate", 6.0f); setParam (*p, "arp_gate", 0.5f); setParam (*p, "specfx_time", 0.05f); run (*p, nullptr, 480); p->reset(); auto m = notes ({ 60, 64, 67 });
        for (int pos = 0; pos < 12 * quarter; pos += 480) { run (*p, &o[wet], 480, m, 480); m.clear(); head.ppq += 480 * step; } p->setPlayHead (nullptr);
    }
    for (int k = 3; k < 12; ++k)                                           // the second half of the beat: the note itself is over, only the picture sounds
    {
        const size_t from = (size_t) (k * quarter + quarter * 6 / 10), len = (size_t) (quarter * 35 / 100); double e[3] {}; for (int j = 0; j < 3; ++j) { const double f = 440.0 * std::exp2 ((keys[j] - 69) / 12.0); for (int h = 1; h <= 4; ++h) { double c = 0, s = 0; for (size_t i = 0; i < len; ++i) { const double x = o[1].l[from + i] - o[0].l[from + i], a = 6.283185307179586 * f * h * (double) i / 48000.0, u = 0.5 - 0.5 * std::cos (6.283185307179586 * (double) i / (double) len); c += x * u * std::cos (a); s += x * u * std::sin (a); } e[j] += c * c + s * s; } }
        const int now = k % 3; ++all; const double gap = 10.0 * std::log10 (e[now] / std::max (e[(now + 1) % 3], e[(now + 2) % 3])); least = std::min (least, gap); right += gap > 10.0;
    }
    report (right == all, "%d of %d pictures show the note just played, at least %.1f dB over the other two notes of the chord (at least 10)", right, all, least);
}
// ------------------------------------------------ Eigener Raum through the whole plug-in: recordings, messages, projects, a missing library, backwards in time with the beat
static juce::File clapFile (const char* name, int kind)      // 0 a good clap, 1 silence, 2 too short, 3 clipped, 4 nothing but noise, 5 clipped, then smoothed, 6 a room of 4 s, 7 s long
{
    const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String ("wtsynth_test_") + name + ".wav"); f.deleteFile();
    const int n = kind == 2 ? 6000 : kind == 6 ? 336000 : 72000; float low = 0; juce::AudioBuffer<float> b (1, n); b.clear(); juce::Random rnd (7);
    if (kind != 1) for (int i = 480; i < n; ++i) { const double t = (i - 480) / 48000.0; float x = (float) ((rnd.nextDouble() * 2 - 1) * 0.6 * (kind == 4 ? 0.3 : std::pow (10.0, -3.0 * t / (kind == 6 ? 4.0 : 0.6)))); if (kind == 3) x = juce::jlimit (-0.3f, 0.3f, x * 4.0f); if (kind == 5) x = low += 0.8f * (juce::jlimit (-0.7f, 0.7f, x * 10.0f) - low); b.setSample (0, i, x); }
    juce::WavAudioFormat fmt; if (auto os = f.createOutputStream()) if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); w) { os.release(); w->writeFromAudioSampleBuffer (b, 0, n); }
    return f;
}
static std::unique_ptr<WTSynthProcessor> roomProcessor (double sr = 48000.0, bool plugged = true)
{
    auto p = make (sr, 512); p->setCurrentProgram (0); for (const char* id : { "drive", "echo_mix", "chorus_mode", "reverb_mix", "lfo_depth", "drift_cents", "var_amt", "limiter", "uni_rand_phase" }) setParam (*p, id, 0.0f); setParam (*p, "phase_mode", 1.0f);
    for (int k = 0; k < 6; ++k) p->plugEffect (k, k == 0 && plugged ? (int) wts::fxRoom : (int) wts::fxOff); setParam (*p, "conv_mix", 1.0f); return p;
}
// (the very first note after preparing differs from all later ones, with or without a room: a short silent run first)
static Stereo roomNote (WTSynthProcessor& p, int samples) { p.waitForRoom(); run (p, nullptr, 8192); p.reset(); Stereo o; run (p, &o, samples, notes ({ 60 })); return o; }
static bool same (const Stereo& a, const Stereo& b) { return a.l == b.l && a.r == b.r; }
static void roomPlugin()
{
    std::puts ("Eigener Raum through the whole plug-in: recordings, messages, projects, missing library, backwards on the beat");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; const auto libFile = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName); lib->useFile (libFile);
    {   // messages
        auto p = roomProcessor(); const char* want[] = { "leer", "kurz", "bersteuert" };
        for (int k = 1; k <= 3; ++k) { p->loadRoomFile (clapFile ("bad", k), 0); p->waitForRoom(); report (p->roomTrouble && p->roomMessage.contains (want[k - 1]) && p->room().take[0] == nullptr, "a %s recording is refused: \"%s\"", k == 1 ? "silent" : k == 2 ? "too short" : "clipped", p->roomMessage.toRawUTF8()); }
        p->loadRoomFile (clapFile ("good", 0), 0); p->waitForRoom(); const auto r = p->room();
        report (! p->roomTrouble && r.key == "own" && r.take[0] != nullptr && std::abs (r.take[0]->seconds / 0.6 - 1.0) < 0.08 && std::abs (p->apvts.getRawParameterValue ("conv_len")->load() / (float) r.take[0]->seconds - 1.0f) < 0.02f, "a clap is loaded: reverberation time %.2f s (made with 0.60), the knob \"Laenge\" starts there", r.take[0] != nullptr ? r.take[0]->seconds : 0.0);
        const auto one = roomNote (*p, 48000); p->loadRoomFile (clapFile ("right", 0), 1); const auto two = roomNote (*p, 48000); report (p->room().take[1] != nullptr && ! same (one, two), "a second file for the right side changes the room");
        p->diceUndo(); report (p->room().take[1] == nullptr && same (roomNote (*p, 48000), one), "\"Zurueck\" takes it away again, the same samples as before");
    }
    for (int source : { 0, 1 })
    {   // save and load: identical, also when the project is opened before the audio starts
        auto p = roomProcessor(); if (source == 0) p->chooseRoomSound ("chor-sopran-ee"); else { p->loadRoomFile (clapFile ("good", 0), 0); p->waitForRoom(); } setParam (*p, "conv_tone", 0.3f); setParam (*p, "conv_rev", source == 0 ? 1.0f : 0.0f);
        const auto a = roomNote (*p, 96000); juce::MemoryBlock state; p->getStateInformation (state);
        auto q = make(); q->setStateInformation (state.getData(), (int) state.getSize()); const auto b = roomNote (*q, 96000);
        auto early = std::make_unique<WTSynthProcessor>(); early->setStateInformation (state.getData(), (int) state.getSize()); early->setPlayConfigDetails (0, 2, 48000.0, 512); early->prepareToPlay (48000.0, 512); const auto c = roomNote (*early, 96000);
        double loud = 0; for (float x : a.l) loud = std::max (loud, (double) std::abs (x));
        report (loud > 0.01 && same (a, b) && same (a, c), "%s: saved and opened again sounds identical, also opened before the audio starts (project %d KB)", source == 0 ? "library sound, backwards" : "own recording", (int) (state.getSize() / 1024));
    }
    {   // the library is missing: everything else runs, the tile says so
        juce::MemoryBlock state; { auto p = roomProcessor(); p->chooseRoomSound ("meerestrommel"); p->getStateInformation (state); }
        lib->useFile (libFile.getSiblingFile ("fehlt.wtlib")); auto q = make(); q->setStateInformation (state.getData(), (int) state.getSize()); const auto a = roomNote (*q, 48000);
        auto plain = roomProcessor (48000.0, false); const auto b = roomNote (*plain, 48000); const bool missing = q->room().missing() && q->room().key == "meerestrommel"; q->chooseRoomSound ("meerestrommel"); const bool said = q->roomTrouble && q->roomMessage.isNotEmpty();
        juce::MemoryBlock again; q->getStateInformation (again); lib->useFile (libFile); auto back = make(); back->setStateInformation (again.getData(), (int) again.getSize());
        report (missing && said && same (a, b) && back->room().sound != nullptr, "library missing: the room is silent and says so, the rest sounds as without it; saved like that and opened with the file, the room is back");
    }
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {   // backwards, one beat: the room ends on the beat
        auto make1 = [&] (bool plugged, SongHead& head) { auto p = roomProcessor (sr, plugged); for (const char* id : { "amp_a", "amp_d", "amp_s", "amp_r" }) setParam (*p, id, 0.0f); if (plugged) { p->loadRoomFile (clapFile ("good", 0), 0); p->waitForRoom(); setParam (*p, "conv_rev", 1.0f); setParam (*p, "conv_sync", 1.0f); setParam (*p, "conv_pre", 20.0f); } head.on = false; p->setPlayHead (&head); run (*p, nullptr, 4800); return p; };
        SongHead h1, h2; auto with = make1 (true, h1), without = make1 (false, h2); const auto a = roomNote (*with, (int) (1.2 * sr)), b = roomNote (*without, (int) (1.2 * sr)); with->setPlayHead (nullptr); without->setPlayHead (nullptr);
        std::vector<float> wet (a.l.size()); for (size_t i = 0; i < wet.size(); ++i) wet[i] = a.l[i] - b.l[i];
        auto last = [&] (const std::vector<float>& x) { float pk = 0; for (float y : x) pk = std::max (pk, std::abs (y)); size_t i = x.size(); while (i > 0 && std::abs (x[i - 1]) < 0.1f * pk) --i; return (double) i / sr; };
        const double got = last (wet) - last (b.l), want = 60.0 / 125.0;
        report (std::abs (got - want) <= 0.003, "%.1f kHz, backwards, length one beat at 125 bpm: the room ends %.1f ms after the note's own end (%.1f ms is one beat; at most 3 ms off)", sr / 1000, got * 1000, want * 1000);
    }
}
// ------------------------------------------------ what the independent check of "Effekte 2" found: each of these failed before
static constexpr const char* kPure[] = { "osc1_level", "amp_a", "resonance", "flt_env_amt", "xover_dry" };
static std::unique_ptr<WTSynthProcessor> pureTone (const Way& w, bool wet = true)      // a sine and one effect
{
    auto p = withEffect (w, wet); for (const char* id : kPure) setParam (*p, id, 0.0f); setParam (*p, "sub_level", 1.0f); setParam (*p, "sub_wave", 0.0f); setParam (*p, "sub_oct", 2.0f); setParam (*p, "amp_a", 0.003f); setParam (*p, "amp_s", 1.0f); setParam (*p, "amp_r", 0.03f); setParam (*p, "cutoff", 20000.0f); return p;
}
// loudest sample above 6 kHz (8th order) against the level of x: dB. A click shows here, the sines and their picture do not
static double overSix (const Stereo& o, int from, int to, int levelFrom, int levelTo)
{
    double worst = 0, level = 0; for (auto* x : { &o.l, &o.r })
    {
        std::vector<double> y (x->begin(), x->end()); for (double q : { 0.5098, 0.6013, 0.9, 2.5629 }) { const double w = 6.283185307179586 * 6000.0 / 48000.0, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al, b0 = (1 + c) / 2 / a0; double z1 = 0, z2 = 0; for (auto& v : y) { const double u = b0 * v + z1; z1 = -2 * b0 * v + 2 * c / a0 * u + z2; z2 = b0 * v - (1 - al) / a0 * u; v = u; } }
        for (int i = from; i < std::min (to, (int) y.size()); ++i) worst = std::max (worst, std::abs (y[(size_t) i])); double e = 0; for (int i = levelFrom; i < levelTo; ++i) e += (double) (*x)[(size_t) i] * (*x)[(size_t) i]; level = std::max (level, std::sqrt (e / (levelTo - levelFrom)));
    }
    return db (worst / level);
}
static void pictureEveryBar()
{
    std::puts ("Spektral \"jeder Takt\": the picture is the bar that sounds, also where a bar begins exactly with a block and where the song loops"); const Way w { "Standbild", wts::fxSpectral, { { "specfx_mix", 1.0f }, { "specfx_when", 2.0f }, { "specfx_time", 0.5f }, { "specfx_amt", 0.0f } } }; const double step = 125.0 / (60.0 * 48000.0); const int bar = 92160;
    for (int loop : { 0, 1, 2 }) for (int blk : { 480, 512, 700 })
    {
        Stereo o[2]; for (int wet : { 0, 1 })
        {
            auto p = pureTone (w, wet != 0); SongHead head; p->setPlayHead (&head); run (*p, nullptr, 480); p->reset(); double at = 0; int pos = 0;
            for (int k = 0; k < 6; ++k) for (int half = 0; half < 2; ++half) { auto m = half == 0 ? notes ({ 60 + k }) : juce::MidiBuffer(); if (half == 1 && k > 0) m.addEvent (juce::MidiMessage::noteOff (1, 59 + k), 0); const int end = half == 0 ? k * bar + 3840 : (k + 1) * bar;      /* the notes overlap: a picture that finds nothing sounding waits for the next note, that would hide a missed bar */ while (pos < end) { const int n = std::min (blk, end - pos); head.ppq = loop > 0 ? std::fmod (at, 4.0 * loop) : at; run (*p, &o[wet], n, m, n); m.clear(); at += n * step; if (std::abs (at - std::round (at)) < 1.0e-9) at = std::round (at); pos += n; } }
            p->setPlayHead (nullptr);
        }
        int right = 0; for (int k = 0; k < 6; ++k) { double most = 0; int got = 0; for (int key = 58; key < 68; ++key) { const double a = 6.283185307179586 * 440.0 * std::exp2 ((key - 69) / 12.0) / 48000.0; double c = 0, s = 0; const int from = k * bar + bar * 6 / 10, len = bar * 35 / 100; for (int i = 0; i < len; ++i) { const double x = (o[1].l[(size_t) (from + i)] - o[0].l[(size_t) (from + i)]) * (0.5 - 0.5 * std::cos (6.283185307179586 * i / len)); c += x * std::cos (a * i); s += x * std::sin (a * i); } if (c * c + s * s > most) { most = c * c + s * s; got = key; } } right += got == 60 + k; }
        report (right == 6, "blocks of %d, %s: %d of 6 bars show their own note", blk, loop == 0 ? "no loop" : loop == 1 ? "loop of one bar" : "loop of two bars", right);
    }
}
static void changesStaySilent()
{
    std::puts ("putting in, changing places, changing the kind, modulating the wet part: nothing above 6 kHz where only sines sound");
    struct Case { const char* n; Way w; int what; };      // what: 0 taken out, later put in; 1 place 1 to 3; 2 the kind changes
    const Case cases[] = { { "Echo Classic, change of place", { "", wts::fxEcho, { { "echo_mix", 1.0f }, { "echo_fb", 0.5f } } }, 1 }, { "Verwischen, change of place", { "", wts::fxSpectral, { { "specfx_mix", 1.0f }, { "specfx_mode", 1.0f }, { "specfx_time", 3.0f } } }, 1 },
        { "Echo Tonhoehe, put in", { "", wts::fxEcho, { { "echo_mix", 1.0f }, { "echo_engine", 7.0f }, { "echo_fb", 0.5f }, { "echo2_pitch", -12.0f } } }, 0 }, { "Eigener Raum, put in", { "", wts::fxRoom, { { "conv_mix", 1.0f } } }, 0 }, { "Teilton-Echo, change of place", { "", wts::fxSpectral, { { "specfx_mix", 1.0f }, { "specfx_mode", 2.0f } } }, 1 },
        { "Spektral, other kind", { "", wts::fxSpectral, { { "specfx_mix", 1.0f }, { "specfx_mode", 1.0f }, { "specfx_time", 2.0f } } }, 2 } };
    for (auto& c : cases)
    {
        double worst = -200; for (int k = 0; k < 6; ++k)
        {
            auto p = pureTone (c.w); setParam (*p, "amp_a", 0.1f); SongHead head; p->setPlayHead (&head); const double step = 125.0 / (60.0 * 48000.0); Stereo o; auto m = notes ({ 50, 57, 62 }); auto go = [&] (int n) { for (int i = 0; i < n; i += 64) { run (*p, &o, 64, m, 64); m.clear(); head.ppq += 64 * step; } };
            go (96000); if (c.what == 0) p->plugEffect (0, wts::fxOff); go (28800 + k * 832); const int at = (int) o.l.size();
            if (c.what == 0) p->plugEffect (0, c.w.module); else if (c.what == 1) p->swapEffects (0, 2); else setParam (*p, "specfx_mode", k % 2 == 0 ? 2.0f : 0.0f);
            go (72000); p->setPlayHead (nullptr); worst = std::max (worst, overSix (o, at + (c.what == 2 ? 0 : 1440), at + 67200, 48000, 91200));
        }
        report (worst < -60.0, "%s at 6 moments: at most %.1f dB against the level (limit -60)", c.n, worst);
    }
    for (int target : { 61, 63 })
    {
        const Way w = target == 61 ? Way { "", wts::fxSpectral, { { "specfx_mix", 0.5f }, { "specfx_when", 1.0f } } } : Way { "", wts::fxRoom, { { "conv_mix", 0.5f } } };
        auto p = pureTone (w); setParam (*p, "amp_a", 0.1f); setParam (*p, w.set[0].first, 0.5f); setParam (*p, "m1_src", 3.0f); setParam (*p, "m1_dst", (float) target); setParam (*p, "m1_amt", 1.0f); setParam (*p, "lfo_rate", 9.0f); Stereo o; run (*p, &o, 240000, notes ({ 50, 57, 62 }), 64);
        const double k = overSix (o, 48000, 240000, 48000, 240000); report (k < -60.0, "target %d driven hard by an LFO of 9 Hz: at most %.1f dB against the level (limit -60)", target, k);
    }
}
static void roomCare()
{
    std::puts ("Eigener Raum and Standbild: recordings, waiting times, the end of the song"); juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    { auto p = roomProcessor(); for (int k : { 4, 5 }) { p->loadRoomFile (clapFile ("bad", k), 0); p->waitForRoom(); report (p->roomTrouble && p->roomMessage.contains (k == 4 ? "Rauschen" : "bersteuert") && p->room().take[0] == nullptr, "%s is refused: \"%s\"", k == 4 ? "nothing but noise" : "a clipped, then smoothed clap", p->roomMessage.toRawUTF8()); } }
    { auto p = roomProcessor(); p->loadRoomFile (clapFile ("good", 0), 0); p->loadRoomFile (clapFile ("right", 0), 1); p->waitForRoom(); const auto r = p->room(); report (r.take[0] != nullptr && r.take[1] != nullptr, "left and right loaded one right after the other: both arrive"); }
    {   // the recording is gone from the project
        auto p = roomProcessor(); p->loadRoomFile (clapFile ("good", 0), 0); p->waitForRoom(); juce::MemoryBlock state, cut; p->getStateInformation (state); auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        bool found = false; if (auto* extra = xml != nullptr ? xml->getChildByName ("Extra") : nullptr; extra != nullptr) if (auto* room = extra->getChildByName ("Room"); room != nullptr) { room->deleteAllChildElementsWithTagName ("Take"); found = true; } if (found) juce::AudioProcessor::copyXmlToBinary (*xml, cut);
        auto q = make(); if (found) q->setStateInformation (cut.getData(), (int) cut.getSize()); report (found && q->room().key == "own" && q->room().missing(), "a project whose recording is gone: the room says that it is missing");
    }
    {   // a long recording of one's own: opening the project holds nothing up, a mixdown waits for the room
        auto p = roomProcessor(); p->loadRoomFile (clapFile ("long", 6), 0); p->waitForRoom(); setParam (*p, "conv_len", 6.0f); const auto a = roomNote (*p, 48000); juce::MemoryBlock state; p->getStateInformation (state);
        auto q = make(); const double t0 = juce::Time::getMillisecondCounterHiRes(); q->setStateInformation (state.getData(), (int) state.getSize()); const double ms = juce::Time::getMillisecondCounterHiRes() - t0; q->setNonRealtime (true); run (*q, nullptr, 8192); q->reset(); Stereo b; run (*q, &b, 48000, notes ({ 60 }));
        report (ms < 600.0 && same (a, b), "a project with a recording of 6 s opens in %.0f ms (limit 600), a mixdown right after it has the same room", ms);
    }
    {   // the host says "stop" in a block without samples
        const Way w { "Standbild", wts::fxSpectral, { { "specfx_mix", 1.0f }, { "specfx_when", 0.0f }, { "specfx_time", 1.0f } } }; auto p = pureTone (w); SongHead head; p->setPlayHead (&head); auto m = notes ({ 57 }); const double step = 125.0 * 480 / (60.0 * 48000.0); for (int k = 0; k < 200; ++k) { run (*p, nullptr, 480, m, 480); m.clear(); head.ppq += step; if (k == 100) setParam (*p, "specfx_freeze", 1.0f); if (k == 150) m.addEvent (juce::MidiMessage::noteOff (1, 57), 0); }
        Stereo held; for (int k = 0; k < 10; ++k) { run (*p, &held, 480, {}, 480); head.ppq += step; } head.on = false; juce::AudioBuffer<float> none (2, 0); p->processBlock (none, m); run (*p, nullptr, 48000 * 12); Stereo after; run (*p, &after, 4800); p->setPlayHead (nullptr); double before = 0, rest = 0; for (float x : held.l) before = std::max (before, (double) std::abs (x)); for (float x : after.l) rest = std::max (rest, (double) std::abs (x));
        report (db (before) > -40.0 && db (rest) < -80.0, "stop in an empty block: the picture fades (%.1f dBFS before, %.1f dBFS 12 s later, at most -80)", db (before), db (rest));
    }
}
static void roomDice()
{
    std::puts ("Smart Dice: a preset with a room as the model brings its room along"); juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    auto p = make(); int rooms = 0, empty = 0; for (int k = 0; k < 48; ++k) { p->setDiceTarget (1 + (k % 3 == 2 ? wts::dice::kClsArp : k % 3 == 1 ? wts::dice::kClsPad : wts::dice::kClsLead)); p->diceSmart(); bool in = false; for (int j = 0; j < 6; ++j) in |= (int) p->apvts.getRawParameterValue (wts::kFxParams[wts::pSlot0 + j].id)->load() == wts::fxRoom; if (in) { ++rooms; empty += p->room().key.isEmpty() || p->room().missing(); } }
    report (empty == 0, "%d rolls: %d with Eigener Raum, %d of them without a sound for it", 48, rooms, empty);
}
static const Part parts[] = { libraryKeyboard, oldRecording, oldProject, firstRound, orders, replug, chainBlocks, rules, hall2Switch, songSync, templates, effectPage, newPresets, templatesLive, rides, plucked, secondPlayed, stillFollowsArp, roomPlugin, wave4Presets, pictureEveryBar, changesStaySilent, roomCare, roomDice };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])) + moduleCount() + melodyCount() + secondCount(); }
bool judgesTimes (int part) { const int own = (int) (sizeof (parts) / sizeof (parts[0])), second = own + moduleCount() + melodyCount(); return part < own ? parts[part] == roomCare : part >= second ? secondJudgesTimes (part - second) : part < own + moduleCount() && moduleJudgesTimes (part - own); }
void run (int part, Check c) { const int own = (int) (sizeof (parts) / sizeof (parts[0])); check = c; if (part < own) parts[part](); else if (part < own + moduleCount()) runModule (part - own, c); else if (part < own + moduleCount() + melodyCount()) runMelody (part - own - moduleCount(), c); else runSecond (part - own - moduleCount() - melodyCount(), c); }
}
