// Host-contract tests: drive the real WTSynthProcessor the way FL Studio does.
#include "PluginProcessor.h"
#include "Presets.h"
#include "PluginEditor.h"
#include <set>
#include <cstdlib>
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (! ok) ++failures;
}

static void setParam (WTSynthProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

static void process (WTSynthProcessor& p, juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { p.processBlock (b, m); }

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 128.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i;
    }
};

// Renders `total` samples with the melody generator in blocks of `blk`; returns the audio of channel 0.
static std::vector<float> renderGen (int blk, int total, bool genOn)
{
    const double sr2 = 48000.0;
    WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 4096); p.prepareToPlay (sr2, 4096);
    setParam (p, "gen_on", genOn ? 1.0f : 0.0f); setParam (p, "gen_build", 1.0f);
    FakeHead head; p.setPlayHead (&head);
    std::vector<float> out; juce::AudioBuffer<float> b (2, 4096); juce::MidiBuffer m;
    for (int pos = 0; pos < total; pos += blk)
    {
        const int n = std::min (blk, total - pos);
        head.ppq = (double) pos / (sr2 * 60.0 / head.bpm);
        juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, n); m.clear();
        p.processBlock (view, m);
        out.insert (out.end(), view.getReadPointer (0), view.getReadPointer (0) + n);
    }
    p.setPlayHead (nullptr);
    return out;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 44100.0;

    std::puts ("host contract");
    {
        WTSynthProcessor p;
        check (p.getTailLengthSeconds() > 0.0, "getTailLengthSeconds() > 0 (FL Smart Disable / export tail)");
        char m[96]; std::snprintf (m, sizeof m, "tail covers amp release (tail %.2f s, release default 0.2 s)", p.getTailLengthSeconds());
        check (p.getTailLengthSeconds() >= 0.2 * 1.6, m);
    }
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 120 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        float pk = 0; for (int i = 0; i < 512; ++i) pk = juce::jmax (pk, std::abs (b.getSample (0, i)));
        m.clear(); process (p, b, m);
        p.reset();                                    // FL: "reset plugins on transport"
        m.clear(); process (p, b, m);
        float after = 0; for (int i = 0; i < 512; ++i) after = juce::jmax (after, std::abs (b.getSample (0, i)));
        char s[96]; std::snprintf (s, sizeof s, "reset() silences sounding voices (peak before %.3f, after %.6f)", pk, after);
        check (pk > 0.001f && after == 0.0f, s);
    }
    {
        WTSynthProcessor p; setParam (p, "master", -48.0f);
        p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 127 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        float pk = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) pk = juce::jmax (pk, std::abs (b.getSample (c, i)));
        char s[96]; std::snprintf (s, sizeof s, "master -48 dB is exactly 0.0f from sample 0 (peak %.6g)", pk);
        check (pk == 0.0f, s);
    }
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 100 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        juce::AudioBuffer<float> zero (2, 0); juce::MidiBuffer off;
        const juce::uint8 no[3] = { 0x80, 69, 0 }; off.addEvent (no, 3, 0);
        process (p, zero, off);                        // 0-sample block carrying the note-off
        float last = 0;
        for (int blk = 0; blk < 200; ++blk) { juce::MidiBuffer e; process (p, b, e); }
        for (int i = 0; i < 512; ++i) last = juce::jmax (last, std::abs (b.getSample (0, i)));
        char s[96]; std::snprintf (s, sizeof s, "processBlock(0 samples) still handles note-off (level after 2.3 s: %.4f)", last);
        check (last < 1.0e-4f, s);
    }
    {
        // choice parameter: is the raw value ever non-integral (truncation hazard)?
        WTSynthProcessor p; bool integral = true;
        auto* raw = p.apvts.getRawParameterValue ("filter_mode");
        auto* prm = p.apvts.getParameter ("filter_mode");
        for (int i = 0; i <= 1000; ++i)
        {
            prm->setValueNotifyingHost ((float) i / 1000.0f);
            const float v = raw->load(); integral &= (v == std::floor (v));
        }
        check (integral, "filter_mode raw value is always integral over 1001 automation values (cast is safe)");
    }
    {
        // Own GUI (pencil style): a single editor, logical size 960x600, renders non-trivially at several scales.
        WTSynthProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        const bool own = dynamic_cast<WTSynthEditor*> (ed.get()) != nullptr;
        int nested = 0;
        for (auto* c : ed->getChildren()) if (dynamic_cast<juce::AudioProcessorEditor*> (c) != nullptr) ++nested;
        char s[128]; std::snprintf (s, sizeof s, "editor is a single WTSynthEditor %dx%d (own=%d, nested editors=%d)", ed->getWidth(), ed->getHeight(), own ? 1 : 0, nested);
        check (own && nested == 0 && ed->getWidth() == 960 && ed->getHeight() == 600, s);

        const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
        bool allOk = true;
        for (int w : { 960, 640, 1920 })
        {
            ed->setSize (w, w * 5 / 8);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            int colours = 0; std::set<juce::uint32> seen;
            for (int y = 0; y < img.getHeight(); y += 7) for (int x = 0; x < img.getWidth(); x += 7) seen.insert (img.getPixelAt (x, y).getARGB() >> 3);
            colours = (int) seen.size();
            allOk &= img.getWidth() == w && colours > 200;
            if (dir != nullptr)
            {
                juce::File f (juce::String (dir) + "/editor_" + juce::String (w) + ".png");
                f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
        check (allOk, "editor renders at 640/960/1920 px width (not blank: > 200 distinct colours)");
    }

    std::puts ("start presets as host programs");
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        check (p.getNumPrograms() == 3 && p.getProgramName (0).isNotEmpty() && p.getProgramName (2).isNotEmpty(), "3 programs with names");
        bool ok = true;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            ok &= p.getCurrentProgram() == i;
            ok &= std::abs (p.apvts.getRawParameterValue ("cutoff")->load() - wts::kPresets[i].cutoff) < 0.5f;
            ok &= std::abs (p.apvts.getRawParameterValue ("drive")->load() - wts::kPresets[i].drive) < 1e-3f;
            ok &= std::abs (p.apvts.getRawParameterValue ("amp_d")->load() - wts::kPresets[i].amp[1]) < 1e-2f;
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            const juce::uint8 on[3] = { 0x90, 36, 110 }; m.addEvent (on, 3, 0);
            float pk = 0;
            for (int k = 0; k < 40; ++k) { p.processBlock (b, m); m.clear(); for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) { const float v = b.getSample (c, n); ok &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v)); } }
            ok &= pk > 0.001f && pk <= 1.0f;
            const juce::uint8 off[3] = { 0x80, 36, 0 }; m.addEvent (off, 3, 0); p.processBlock (b, m); p.reset();
        }
        check (ok, "each program applies its values and renders finite audio in [-1,1]");
    }

    std::puts ("melody generator in the processor");
    {
        const int total = 48000 * 6;
        auto off = renderGen (512, total, false), a = renderGen (512, total, true), b = renderGen (64, total, true), c = renderGen (1000, total, true);
        float pk = 0.0f; for (float v : off) pk = std::max (pk, std::abs (v));
        check (pk == 0.0f, "generator off: silence without MIDI (as before)");
        pk = 0.0f; for (float v : a) pk = std::max (pk, std::abs (v));
        check (pk > 0.01f && pk <= 1.0f, "generator on + transport running: sound, peak <= 1");
        check (a == b && a == c, "generator output bit-identical for block sizes 512 / 64 / 1000");
    }
    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
