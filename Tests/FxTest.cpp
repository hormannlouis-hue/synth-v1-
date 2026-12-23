// Tests of the effects section through the real processor (see FxTest.h).
#include "FxTest.h"
#include "PluginProcessor.h"
#include "FactoryPresets.h"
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

using Part = void (*)();
static const Part parts[] = { libraryKeyboard, oldRecording };
int count() { return (int) (sizeof (parts) / sizeof (parts[0])); }
void run (int part, Check c) { check = c; parts[part](); }
}
