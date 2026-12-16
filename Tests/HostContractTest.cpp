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
            float pk = 0; double ss = 0; int cnt = 0;
            for (int k = 0; k < 40; ++k) { p.processBlock (b, m); m.clear(); for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) { const float v = b.getSample (c, n); ok &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v)); if (k >= 4) { ss += (double) v * v; ++cnt; } } }
            ok &= pk > 0.001f && pk <= 1.0f;
            std::printf ("  level preset %d (note 36, 0.05-0.46 s): rms %.4f (%.1f dBFS), peak %.3f\n", i, std::sqrt (ss / cnt), 20.0 * std::log10 (std::sqrt (ss / cnt) + 1e-12), pk);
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
    std::puts ("effects in the processor (stage 2) and state versioning");
    {
        const double sr2 = 48000.0;
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512);
            char m[120]; std::snprintf (m, sizeof m, "latency reported to the host: %d samples (oversampling filter of the distortion)", p.getLatencySamples());
            check (p.getLatencySamples() > 0 && p.getLatencySamples() < 200, m);
            const double tail0 = p.getTailLengthSeconds();
            setParam (p, "echo_mix", 0.5f);
            check (p.getTailLengthSeconds() > tail0 + 0.3, "tail grows with an active echo");
        }
        {   // sub oscillator routing in the processor: "Sauber" bypasses the distortion, delayed by the same latency
            char m[260];
            auto run = [&] (float drive, int driveMode, bool clean, int blk, juce::uint8 note = 36)
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, blk); p.prepareToPlay (sr2, blk);
                setParam (p, "master", 0.0f); setParam (p, "cutoff", 20.0f); setParam (p, "resonance", 0.0f); setParam (p, "flt_env_amt", 0.0f);
                setParam (p, "sub_level", 1.0f); setParam (p, "drive", drive); setParam (p, "drive_mode", (float) driveMode); setParam (p, "sub_bypass", clean ? 1.0f : 0.0f);
                setParam (p, "amp_a", 0.001f); setParam (p, "amp_s", 1.0f);
                std::vector<float> out; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer mb;
                const juce::uint8 on[3] = { 0x90, note, 110 }; mb.addEvent (on, 3, 0);
                for (int k = 0; (int) out.size() < 48000; ++k) { p.processBlock (b, mb); mb.clear(); for (int i = 0; i < blk; ++i) out.push_back (b.getSample (0, i)); }
                out.resize (48000); return out;
            };
            auto gor = [&] (const std::vector<float>& x, double f)   // magnitude of one frequency over the last second-ish
            {
                double re = 0, im = 0; const int from = 8000, to = (int) x.size();
                for (int i = from; i < to; ++i) { const double ph = 6.283185307179586 * f * i / sr2; re += x[(size_t) i] * std::cos (ph); im += x[(size_t) i] * std::sin (ph); }
                return 2.0 * std::sqrt (re * re + im * im) / (to - from);
            };
            const double fs = 440.0 * std::pow (2.0, (36 - 69) / 12.0) * 0.5;
            const auto d0m = run (0.0f, 2, false, 512, 72), d0c = run (0.0f, 2, true, 512, 72);   // 261 Hz sub: the 5 Hz DC blockers hardly shift its phase, a latency error of 38 samples would (74 degrees)
            double md = 0, pkv = 0; for (size_t i = 0; i < d0m.size(); ++i) { md = std::max (md, (double) std::abs (d0m[i] - d0c[i])); pkv = std::max (pkv, (double) std::abs (d0m[i])); }
            std::snprintf (m, sizeof m, "sub routing at drive 0: mixed vs clean differ by at most %.4f (signal peak %.3f): latency alignment", md, pkv);
            check (pkv > 0.05 && md < 0.08 * pkv, m);   // expected residual ~4 % (two 5 Hz DC blockers act on the main path only); a 38-sample misalignment would give ~120 %
            const auto hm = run (1.0f, 0, false, 512), hc = run (1.0f, 0, true, 512);
            const double th = gor (hm, 3 * fs) / gor (hm, fs), tc = gor (hc, 3 * fs) / gor (hc, fs);
            std::snprintf (m, sizeof m, "sub at drive 1 (soft): 3rd harmonic / fundamental %.3f through the distortion vs %.4f clean", th, tc);
            check (th > 0.1 && tc < 0.02, m);
            check (run (1.0f, 0, true, 512) == run (1.0f, 0, true, 64) && run (1.0f, 2, false, 480) == run (1.0f, 2, false, 17), "sub through the processor: bit-identical for different host block sizes (clean and distorted path)");
        }
        {   // tempo-synced echo: 3/16 at 140 BPM = 0.3214 s
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512);
            setParam (p, "echo_mix", 1.0f); setParam (p, "echo_fb", 0.0f); setParam (p, "echo_lp", 16000.0f); setParam (p, "echo_hp", 20.0f);
            setParam (p, "amp_a", 0.001f); setParam (p, "amp_r", 0.01f); setParam (p, "amp_s", 1.0f); setParam (p, "cutoff", 12000.0f); setParam (p, "drive", 0.0f);
            FakeHead head; head.bpm = 140.0; p.setPlayHead (&head);
            std::vector<float> out; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            for (int pos = 0; pos < (int) (sr2 * 1.0); pos += 512)
            {
                m.clear();
                if (pos == 0) { const juce::uint8 on[3] = { 0x90, 57, 110 }; m.addEvent (on, 3, 0); }
                if (pos == 512 * 18) { const juce::uint8 off[3] = { 0x80, 57, 0 }; m.addEvent (off, 3, 0); }       // ~0.19 s
                p.processBlock (b, m);
                out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
            }
            p.setPlayHead (nullptr);
            int onset = -1; for (int i = 0; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > 0.01f) { onset = i; break; }
            int echo2 = -1; for (int i = 512 * 22; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > 0.01f) { echo2 = i; break; }
            const double expect = 0.75 * 60.0 / 140.0 * sr2;
            char msg[160]; std::snprintf (msg, sizeof msg, "3/16 at 140 BPM: echo starts %d samples after the dry note (want %.0f)", echo2 - onset, expect);
            check (onset >= 0 && echo2 > 0 && std::abs ((echo2 - onset) - expect) < 120, msg);
        }
        {   // state: version 1 (no version, no new parameters) loads; round trip keeps values and writes version 2
            WTSynthProcessor p; p.prepareToPlay (48000.0, 512);
            juce::XmlElement old ("STATE"); auto* e = old.createNewChildElement ("PARAM"); e->setAttribute ("id", "cutoff"); e->setAttribute ("value", 777.0);
            juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (old, mb);
            p.setStateInformation (mb.getData(), (int) mb.getSize());
            check (std::abs (p.apvts.getRawParameterValue ("cutoff")->load() - 777.0f) < 0.5f, "v1 state loads (cutoff restored)");
            check (std::abs (p.apvts.getRawParameterValue ("echo_fb")->load() - 0.35f) < 1e-4f && p.apvts.getRawParameterValue ("unison")->load() == 0.0f, "v1 state: parameters added later keep their defaults");
            juce::MemoryBlock out; p.getStateInformation (out);
            auto xml = juce::AudioProcessor::getXmlFromBinary (out.getData(), (int) out.getSize());
            check (xml != nullptr && xml->getIntAttribute ("wtsVersion") == 2 && xml->getChildByName ("Extra") != nullptr, "saved state carries wtsVersion 2 and a reserved Extra tree");
            WTSynthProcessor q; setParam (q, "unison", 3.0f); q.setStateInformation (out.getData(), (int) out.getSize());
            check (q.apvts.getRawParameterValue ("unison")->load() == 0.0f && std::abs (q.apvts.getRawParameterValue ("cutoff")->load() - 777.0f) < 0.5f, "round trip restores the saved values");
            const char junk[] = "not a state"; q.setStateInformation (junk, (int) sizeof junk);
            check (true, "garbage state does not crash");
        }
    }
    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
