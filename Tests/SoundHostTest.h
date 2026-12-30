#pragma once
// Second engine in the processor: loading own recordings, project state, library file, start settings, editor page. Artificial signals only.
#include "ArtSignals.h"
#include "SoundStore.h"

namespace soundtest
{
inline void writeWav (const juce::File& f, const std::vector<float>& x, double before = 0.0, double after = 0.0, double rate = 48000.0)
{
    juce::AudioBuffer<float> b (1, (int) x.size() + (int) ((before + after) * rate)); b.clear(); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.0004f * (float) std::sin (i * 12.9898) * (float) std::cos (i * 0.731));      // room noise, far down
    b.addFrom (0, (int) (before * rate), x.data(), (int) x.size(), 0.5f);
    f.deleteFile(); juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (f));
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
inline bool wait (WTSynthProcessor& p, int ms = 60000) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; while (p.loadingSound() && juce::Time::getMillisecondCounter() < end) { p.soundPoll(); juce::Thread::sleep (3); } return ! p.loadingSound(); }
inline std::vector<float> play (WTSynthProcessor& p, int note, double seconds, int blk = 512, double hold = 100.0)
{
    const double sr = 48000.0; p.setPlayConfigDetails (0, 2, sr, 4096); p.prepareToPlay (sr, 4096); { juce::AudioBuffer<float> z (2, 512); juce::MidiBuffer e; for (int k = 0; k < 4; ++k) p.processBlock (z, e); } p.reset(); std::vector<float> out; const int total = (int) (seconds * sr), off = (int) (hold * sr); juce::AudioBuffer<float> b (2, blk);
    for (int at = 0; at < total;)
    {
        const int n = std::min (blk, total - at); juce::AudioBuffer<float> v (b.getArrayOfWritePointers(), 2, n); juce::MidiBuffer m; if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        if (off >= at && off < at + n) m.addEvent (juce::MidiMessage::noteOff (1, note), off - at);
        p.processBlock (v, m); for (int c = 0; c < 2; ++c) out.insert (out.end(), v.getReadPointer (c), v.getReadPointer (c) + n); at += n;
    }
    std::vector<float> lr ((size_t) (2 * total)); size_t k = 0; for (int at = 0; at < total;) { const int n = std::min (blk, total - at); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) lr[(size_t) (2 * (at + i) + c)] = out[k++]; at += n; }       // interleaved, so that block sizes can be compared
    return lr;
}
inline std::vector<float> left (const std::vector<float>& lr) { std::vector<float> l (lr.size() / 2); for (size_t i = 0; i < l.size(); ++i) l[i] = lr[2 * i]; return l; }
inline double peak (const std::vector<float>& x) { double p = 0; for (float v : x) p = std::isfinite (v) ? std::max (p, (double) std::abs (v)) : 1.0e9; return p; }
inline double diffDb (const std::vector<float>& a, const std::vector<float>& b) { double e = 0, r = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { e += (a[i] - b[i]) * (a[i] - b[i]); r += a[i] * a[i]; } return 10 * std::log10 ((e + 1e-20) / (r + 1e-20)); }
inline wts::SoundPtr modelOf (const std::vector<float>& x, const char* name = "x") { auto s = std::make_shared<wts::spec::Sound>(); wts::spec::Model m; wts::spec::AnalysisInfo i; if (! wts::spec::analyse (x.data(), (int) x.size(), 48000.0, m, i)) return {}; s->zones.push_back (std::move (m)); s->name = name; return s; }
inline juce::Component* byId (juce::Component& c, const juce::String& id) { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* r = byId (*k, id)) return r; return nullptr; }
inline void shot (juce::Component& ed, const char* name) { if (const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR")) { auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); } }

inline void run()
{
    char m[420]; std::puts ("second engine in the processor: loading, project, library, starts, page (artificial signals)");
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wtsynth-sound-test-" + juce::String (juce::Time::getHighResolutionTicks())); dir.createDirectory(); struct Clean { juce::File d; ~Clean() { d.deleteRecursively(); } } clean { dir };
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (dir.getChildFile ("none.wtlib")); lib->useFavouritesFile (dir.getChildFile ("fav.txt"));
    const auto voice = art::artVoice (3.0, 140.0); const auto wav = dir.getChildFile ("Stimme.wav"); writeWav (wav, voice, 3.0, 2.5);
    // ---- loading while the synth plays
    WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.loadStartSound(); p.prepareToPlay (48000.0, 512);
    {
        p.loadRecording ({ wav }, 0); double longest = 0, tone = 0; int blocks = 0; juce::AudioBuffer<float> b (2, 512);
        while (p.loadingSound() && blocks < 200000) { juce::MidiBuffer mm; if (blocks++ == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0); const auto t0 = juce::Time::getMillisecondCounterHiRes(); p.processBlock (b, mm); longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - t0); tone = std::max (tone, (double) b.getMagnitude (0, 512)); if (blocks % 8 == 0) p.soundPoll(); }
        const auto s = p.soundSlot (0); std::snprintf (m, sizeof m, "recording with 3 s silence before and 2.5 s after: %d blocks rendered meanwhile (longest %.1f ms), \"%s\"", blocks, longest, p.soundMessage.toRawUTF8()); check (s.sound != nullptr && s.name == "Stimme" && tone > 0.01 && ! p.soundTrouble, m);
        const double sec = s.sound != nullptr ? s.sound->zones[0].seconds() : 0.0; std::snprintf (m, sizeof m, "silence cut: %.2f s left of 8.5 (the tone has 3.0)", sec); check (sec > 2.8 && sec < 3.2, m);
        check (value (p, "spc_level") == 1.0f && value (p, "osc1_level") == 0.0f, "a silent engine starts as Natuerlich, so that something is heard");
    }
    // ---- the project needs no file
    juce::MemoryBlock state; const auto before = play (p, 49, 1.5); p.getStateInformation (state); wav.deleteFile();
    {
        WTSynthProcessor q; q.setStateInformation (state.getData(), (int) state.getSize()); const auto after = play (q, 49, 1.5); juce::MemoryBlock plain; WTSynthProcessor e; e.getStateInformation (plain);
        std::snprintf (m, sizeof m, "project with a 3 s recording: %d KB (without: %d KB); loaded elsewhere, original file deleted: bit-identical, level %.3f", (int) state.getSize() / 1024, (int) plain.getSize() / 1024, peak (after)); check (before == after && peak (after) > 0.05 && peak (after) <= 1.0, m);
        q.setStateInformation (plain.getData(), (int) plain.getSize()); check (q.soundSlot (0).empty() && q.recordings().empty(), "a project without sounds empties the slots");
        q.setStateInformation (state.getData(), (int) state.getSize()); q.setCurrentProgram (20); check (q.soundSlot (0).empty() && q.recordings().size() == 1 && value (q, "spc_level") == 0.0f, "a preset change silences the engine, the recording stays in the project");
        q.chooseSound (0, q.recordings()[0].key); check (q.soundSlot (0).sound != nullptr, "and can be chosen again");
    }
    // ---- damaged projects
    {
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()); auto tree = juce::ValueTree::fromXml (*xml); auto rec = tree.getChildWithName ("Extra").getChildWithName ("Spectral").getChildWithName ("Recording"); const juce::String good = rec["data"].toString(); juce::Random r (5); int kept = 0; bool fin = true;
        for (int k = 0; k < 60; ++k)
        {
            juce::String bad = good; if (k % 3 == 0) bad = good.substring (0, r.nextInt (good.length())); else for (int j = 0; j < 1 + k % 5; ++j) { const int at = r.nextInt (bad.length()); bad = bad.substring (0, at) + juce::String::charToString ((juce::juce_wchar) (k % 3 == 1 ? 'A' + r.nextInt (26) : 33 + r.nextInt (90))) + bad.substring (at + 1); }
            rec.setProperty ("data", bad, nullptr); juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), mb); WTSynthProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); kept += q.soundSlot (0).sound != nullptr; const auto y = play (q, 60, 0.05); fin &= peak (y) <= 1.0;
        }
        std::snprintf (m, sizeof m, "60 damaged projects: no crash, output finite (%d were still readable)", kept); check (fin && kept < 30, m);
    }
    // ---- cancel, wrong files, several files as one sound
    {
        writeWav (wav, art::artVoice (9.0, 200.0)); WTSynthProcessor q; q.loadRecording ({ wav }, 0); juce::Thread::sleep (60); q.cancelLoading(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); wait (q); const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::snprintf (m, sizeof m, "cancel: stopped after %.0f ms, nothing loaded", ms); check (q.soundSlot (0).empty() && ms < 1500, m);
        const auto text = dir.getChildFile ("Notiz.wav"); text.replaceWithText ("kein Ton"); q.loadRecording ({ text }, 0); wait (q); std::snprintf (m, sizeof m, "a file that is no audio: \"%s\"", q.soundMessage.toRawUTF8()); check (q.soundTrouble && q.soundSlot (0).empty(), m);
        const auto quiet = dir.getChildFile ("Still.wav"); writeWav (quiet, std::vector<float> (48000, 0.0f)); { juce::AudioBuffer<float> z (1, 48000); z.clear(); } q.loadRecording ({ quiet }, 0); wait (q); std::printf ("    [info] nearly silent file: \"%s\"\n", q.soundMessage.toRawUTF8()); check (q.soundTrouble, "and is refused");
        juce::Array<juce::File> three; for (const double hz : { 110.0, 220.0, 440.0 }) { three.add (dir.getChildFile (juce::String ((int) hz) + ".wav")); writeWav (three.getLast(), art::artPluck (hz, 1.5)); }
        q.loadRecording (three, 1); wait (q); const auto s = q.soundSlot (1); std::snprintf (m, sizeof m, "three files at once are one sound with %d pitches", s.sound != nullptr ? (int) s.sound->zones.size() : 0); check (s.sound != nullptr && s.sound->zones.size() == 3, m);
        std::vector<float> chord ((size_t) 96000); { const auto a = art::artVoice (2.0, 131.0), b = art::artVoice (2.0, 165.0), c = art::artVoice (2.0, 196.0); for (size_t i = 0; i < chord.size(); ++i) chord[i] = 0.4f * (a[i] + b[i] + c[i]); } writeWav (wav, chord); q.loadRecording ({ wav }, 0); wait (q);
        std::snprintf (m, sizeof m, "a chord is taken, with a warning: \"%s\"", q.soundMessage.toRawUTF8()); check (q.soundTrouble && q.soundSlot (0).sound != nullptr, m);
        for (int k = 0; k < 6; ++k) q.addRecording (0, "Nr " + juce::String (k), modelOf (art::artPluck (150.0 + 20 * k, 0.6))); std::snprintf (m, sizeof m, "%d recordings kept at most, the one in slot B is still there", (int) q.recordings().size()); check ((int) q.recordings().size() == WTSynthProcessor::kMaxRecordings && q.soundSlot (1).sound != nullptr, m);
        bool inList = false; for (auto& o : q.recordings()) inList |= o.key == q.soundSlot (1).key; check (inList, "and it is saved with the project");
    }
    // ---- files packed by other programs (decoders of the system)
    for (const char* name : { "ton440.m4a", "ton440.mp3" })
    {
        wts::AudioClip c; juce::String why; const auto f = juce::File (WTSYNTH_TESTS_DIR).getChildFile (name); const bool ok = wts::readAudioFile (f, c, why);
        if (ok) { double z = 0; for (size_t i = 4801; i < c.mono.size() - 4800; ++i) z += c.mono[i - 1] < 0 && c.mono[i] >= 0; const double hz = z / ((c.mono.size() - 9601) / c.rate); std::snprintf (m, sizeof m, "%s read by the system: %.2f s, %.1f Hz", name, c.mono.size() / c.rate, hz); check (std::abs (hz - 440.0) < 4.0 && c.mono.size() / c.rate > 0.8, m); }
        else { std::snprintf (m, sizeof m, "%s not readable here, plain message: \"%s\"", name, why.toRawUTF8()); check (why.containsIgnoreCase ("WAV"), m); }
    }
    // ---- library file
    const auto file = dir.getChildFile (wts::SoundLibrary::kFileName);
    {
        std::vector<std::pair<wts::LibraryEntry, wts::spec::Sound>> v; const char* ids[] = { "glas", "saite", "stimme" }; const std::vector<float> sig[] = { art::artGlass (2.0), art::artPluck(), art::artVoice (2.0) };
        for (int k = 0; k < 3; ++k) { wts::LibraryEntry e; e.id = ids[k]; e.name = juce::String ("Klang ") + ids[k]; e.category = k == 0 ? "Glas" : k == 1 ? "Gezupft" : "Stimme"; v.push_back ({ e, *modelOf (sig[k]) }); }
        juce::String err; check (wts::SoundLibrary::write (file, v, err), "library file written"); WTSynthProcessor q; q.pickSound (0, "glas"); check (q.soundSlot (0).missing() && q.soundTrouble, "library missing: the slot says so"); const auto silent = play (q, 60, 0.3); check (peak (silent) < 0.001, "and everything else runs (silence from the empty slot)");
        juce::MemoryBlock mb; q.getStateInformation (mb); lib->useFile (file); check (lib->entries().size() == 3, "library found, three sounds"); WTSynthProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize()); check (r.soundSlot (0).sound != nullptr && r.soundSlot (0).name == "Klang glas", "a project saved without the library plays again once the file is there (only the id is stored)");
        std::snprintf (m, sizeof m, "project with a library sound: %d KB", (int) mb.getSize() / 1024); check (mb.getSize() < 120000, m);
        r.pickSound (1, "saite"); setParam (r, "spc_morph", 0.5f); const auto y = play (r, 72, 0.6); std::snprintf (m, sizeof m, "A and B half way: peak %.3f", peak (y)); check (peak (y) > 0.02 && peak (y) <= 1.0, m); check (r.diceUndo() && r.soundSlot (1).empty(), "undo takes the second sound back");
        r.rollPair(); check (! r.soundSlot (0).empty() && ! r.soundSlot (1).empty() && r.soundSlot (0).key != r.soundSlot (1).key, "rolled pair: two different sounds");
        lib->setFavourite ("saite", true); lib->useFavouritesFile (dir.getChildFile ("fav.txt")); check (lib->favourites().contains ("saite"), "favourites survive");
        juce::MemoryBlock whole; file.loadFileAsData (whole); juce::Random rnd (3); bool fine = true; const auto broken = dir.getChildFile ("kaputt.wtlib");
        for (int k = 0; k < 60; ++k) { juce::MemoryBlock b (whole); if (k % 2) b.setSize ((size_t) rnd.nextInt ((int) whole.getSize())); else for (int j = 0; j < 20; ++j) b[rnd.nextInt (k % 4 == 0 ? 600 : (int) b.getSize())] = (char) rnd.nextInt (256); broken.replaceWithData (b.getData(), b.getSize()); lib->useFile (broken); for (auto& e : lib->entries()) if (auto s = lib->load (e.id)) fine &= s->valid(); }
        check (fine, "60 damaged library files: refused or valid, no crash"); lib->useFile (file);
    }
    // ---- start settings
    WTSynthProcessor q; q.addRecording (0, "Stimme", modelOf (voice)); q.applyStart (0); const auto natural = play (q, 49, 2.0); std::vector<std::vector<float>> all;
    for (int k = 0; k < WTSynthProcessor::kNumStarts; ++k)
    {
        const int note = k == 1 ? 36 : k == 3 ? 55 : 60; q.applyStart (k); const auto y = play (q, note, 3.0), y2 = play (q, note, 3.0, 37); std::vector<float> l = left (y); const auto lu = wts::loud::integratedLufs (l.data(), l.data(), (int) l.size()); q.applyStart (0); const auto n0 = play (q, note, 3.0);
        std::snprintf (m, sizeof m, "start %-12s peak %.3f, %.1f LUFS, differs from Natuerlich by %.1f dB, blocks 512 and 37 %s", WTSynthProcessor::startName (k), peak (y), lu, diffDb (n0, y), y == y2 ? "bit-identical" : "DIFFER"); check (peak (y) > 0.03 && peak (y) <= 0.97 && y == y2 && (k == 0 || diffDb (n0, y) > -14.0), m);
    }
    // ---- every control reaches the sound (0 against 1)
    {
        q.applyStart (0); q.addRecording (1, "Glas", modelOf (art::artGlass (2.0))); const auto base = play (q, 55, 1.0);
        for (int k = 0; k < WTSynthProcessor::kNumSoundParams; ++k)
        {
            const char* id = WTSynthProcessor::soundParamId (k); const int note = std::strcmp (id, "spc_saving") == 0 ? 33 : 55; const bool route = std::strcmp (id, "spc_route") == 0; if (route) setParam (q, "cutoff", 600.0f); /* more than 64 partials; a filter that does something */ auto* prm = q.apvts.getParameter (id); const float was = prm->getValue(); prm->setValueNotifyingHost (0.0f); const auto a = play (q, note, 1.0); prm->setValueNotifyingHost (1.0f); const auto b = play (q, note, 1.0); prm->setValueNotifyingHost (was); if (route) setParam (q, "cutoff", 20000.0f);
            const double d = std::max (diffDb (a, b), diffDb (b, a)); std::snprintf (m, sizeof m, "%-12s 0 against 1: %.1f dB", id, d); check (d > (std::strcmp (id, "spc_saving") == 0 ? -40.0 : -20.0), m);      // the saving mode is meant to change little
        }
        check (play (q, 55, 1.0) == base, "all back: bit-identical");
    }
    // ---- the page
    {
        lib->useFile (dir.getChildFile ("none.wtlib")); WTSynthProcessor e; e.setPlayConfigDetails (0, 2, 48000.0, 512); e.prepareToPlay (48000.0, 512); e.uiPage.store (11); std::unique_ptr<juce::AudioProcessorEditor> ed (e.createEditor()); auto* we = dynamic_cast<WTSynthEditor*> (ed.get()); we->updateNow(); shot (*ed, "aufnahme_leer");
        auto click = [&] (const char* id, juce::Point<float> at = { 10, 10 }) { auto* c = byId (*ed, id); if (c == nullptr) { check (false, id); return; } const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, c, c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false); c->mouseDown (ev); c->mouseUp (ev); we->updateNow(); };
        click ("browse"); shot (*ed, "aufnahme_ohne_bibliothek"); lib->useFile (file); click ("browse"); click ("browse"); shot (*ed, "aufnahme_klaenge"); click ("browser", { 60, 56 }); check (e.soundSlot (0).sound != nullptr, "a click in the list loads the sound"); click ("browse");
        writeWav (wav, voice, 1.0, 1.0); juce::Array<juce::File> f { wav }; e.loadRecording (f, 0); juce::Thread::sleep (120); we->updateNow(); shot (*ed, "aufnahme_laedt"); wait (e); { juce::AudioBuffer<float> b (2, 512); for (int k = 0; k < 90; ++k) { juce::MidiBuffer mm; if (k == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); e.processBlock (b, mm); } }
        we->updateNow(); shot (*ed, "aufnahme_stimme"); check (e.uiSoundSec.load() > 0.5f, "the moving line knows where the note is"); click ("picture", { 460, 60 }); std::snprintf (m, sizeof m, "a click into the picture sets the position (%.2f)", value (e, "spc_pos")); check (std::abs (value (e, "spc_pos") - 0.52f) < 0.03f, m);
        click ("start3"); check (value (e, "amp_a") > 0.4f, "start buttons work"); click ("undo"); check (value (e, "amp_a") < 0.1f, "undo button works"); click ("slotB"); e.chooseSound (1, "glas"); we->updateNow(); shot (*ed, "aufnahme_glas");
    }
    lib->useFile (juce::File()); lib->useFavouritesFile (juce::File());
}
}
