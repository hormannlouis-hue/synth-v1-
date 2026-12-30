// Own wavetables in the processor (docs/Hybrid-Plan.md, section 5.3): five places, the ways into them, freezing the sound of the oscillators, and what a project keeps.
// A place names what it waits for (`next`) and goes on holding what it had until that is ready. Nothing here is touched by the audio thread.
#include "PluginProcessor.h"
#include "Formula.h"
#include "TableFile.h"

#if ! WTSYNTH_FX
static juce::String utf (const char* t) { return juce::String (juce::CharPointer_UTF8 (t)); }
static juce::String utf (const std::string& t) { return utf (t.c_str()); }

WTSynthProcessor::OwnPlace WTSynthProcessor::ownPlace (int k) const { const std::lock_guard<std::recursive_mutex> only (buildMutex); return places[(size_t) juce::jlimit (0, kOwnPlaces - 1, k)]; }
wts::own::OwnTablePtr WTSynthProcessor::ownTableOf (int osc) const      // under buildMutex
{
    const int k = (int) (pKorn[wts::koOwn1 + osc]->load() + 0.5f) - 1; return k >= 0 && k < kOwnPlaces ? places[(size_t) k].table : nullptr;
}
void WTSynthProcessor::setPlaces (const std::array<OwnPlace, kOwnPlaces>& next) { const std::lock_guard<std::recursive_mutex> only (buildMutex); places = next; }

// The mono sound a table is made from: the zone in the middle, the original where the project keeps one
static std::vector<float> soundOf (const WTSynthProcessor::SoundSlot& s, double& root)
{
    const size_t k = s.sound->zones.size() / 2; const auto& z = s.sound->zones[k]; root = z.rootHz;
    if (s.takes != nullptr && s.takes->zones.size() == s.sound->zones.size()) { const auto& o = s.takes->zones[k]; std::vector<float> x; x.reserve (o.l.size()); for (size_t i = 0; i < o.l.size(); ++i) x.push_back (o.scale / 32767.0f * (i < o.r.size() ? 0.5f * ((float) o.l[i] + (float) o.r[i]) : (float) o.l[i])); return x; }
    return wts::spec::renderNatural (z, 0);
}
static wts::own::TableWork workFromSound (WTSynthProcessor::SoundSlot s, bool original)
{
    return [s, original] (std::string& error) -> wts::own::OwnTablePtr
    {
        double root = 0; const auto x = soundOf (s, root); auto t = original ? wts::own::fromSoundOriginal (x, root, error) : wts::own::fromSound (x, root, error); if (t == nullptr) return {};
        auto named = std::make_shared<wts::own::OwnTable> (*t); named->name = s.name.toStdString(); return named;
    };
}
static wts::own::TableWork workFromFormula (std::string text, wts::own::OwnTablePtr now = nullptr, std::vector<float> frames = {}, int chosen = 0)      // now, frames: what `in` and `sel` stand for
{
    return [text, now, frames, chosen] (std::string& error) -> wts::own::OwnTablePtr
    {
        int at = 0; std::vector<float> is = frames; if (now != nullptr) wts::own::toFrames (*now, is); auto t = wts::own::fromFormula (text, error, at, is.empty() ? nullptr : &is, chosen); if (t == nullptr) return {}; auto named = std::make_shared<wts::own::OwnTable> (*t); named->name = "Formel"; return named;
    };
}

// A preset brings its table along as the way it is made: "klang:<sound of the library>", "original:<the same>" or "formel:<text>". It has a place of its own, those of the user stay.
void WTSynthProcessor::setPresetTable (const char* source)
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); auto& p = places[kPresetPlace]; const juce::String want = source != nullptr ? utf (source) : juce::String();
    if (want.isEmpty() || p.next == want || (p.next.isEmpty() && p.source == want)) return;      // a preset without a table leaves the place as it is: nobody plays it
    p = {}; p.next = want;
}

void WTSynthProcessor::serveTables (bool now)      // under buildMutex
{
    for (int k = 0; k < kOwnPlaces; ++k)
    {
        auto& p = places[(size_t) k]; if (p.next.isEmpty()) continue; const auto key = p.next.toStdString(); auto t = tableStore->find (key); std::string error;
        if (t == nullptr)
        {
            if (const bool original = p.next.startsWith ("original:"); original || p.next.startsWith ("klang:")) { const auto s = slotFor (p.next.fromFirstOccurrenceOf (":", false, false)); if (s.sound == nullptr) { p.source = p.next; p.next.clear(); continue; } tableMaker.ask (k, key, workFromSound (s, original)); }      // no library: the table of the list plays
            else if (p.next.startsWith ("formel:")) tableMaker.ask (k, key, workFromFormula (key.substr (7)));
            else if (p.work) tableMaker.ask (k, key, p.work);
            const auto d = tableMaker.fetch (k, key, now); if (! d.here) continue; t = d.table; error = d.error; if (t != nullptr) tableStore->keep (key, t);
        }
        p.source = p.next; p.next.clear(); p.work = nullptr; if (t != nullptr) p.table = t; else { tableProblem = utf (error); }
    }
}
bool WTSynthProcessor::tablesBusy() const { const std::lock_guard<std::recursive_mutex> only (buildMutex); for (auto& p : places) if (p.next.isNotEmpty()) return true; return setAwaited[0] || setAwaited[1] || setAwaited[2]; }
juce::String WTSynthProcessor::takeTableProblem()
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); if (const auto d = tableSaver.fetch (0, savingTable, false); d.here) { tableProblem = d.table != nullptr ? utf (*d.table) : utf (d.error); savingTable.clear(); }
    auto s = tableProblem; tableProblem.clear(); return s;
}

// The user fills a place: one step of undo. An oscillator that nobody told otherwise plays it: the first one, if none uses this place yet.
void WTSynthProcessor::fillPlace (int k, wts::own::OwnTablePtr ready, wts::own::TableWork work)
{
    if (k < 0 || k >= kPresetPlace) return; const Edit step (*this);
    {
        const std::lock_guard<std::recursive_mutex> only (buildMutex); auto& p = places[(size_t) k]; tableProblem.clear(); tableMaker.drop (k);
        if (ready != nullptr || ! work) { p = {}; p.table = std::move (ready); } else { static std::atomic<int> counter { 0 }; p.next = "neu:" + juce::String (++counter); p.work = std::move (work); }
        if (p.table == nullptr && p.next.isEmpty()) { serveTables (false); return; }                  // emptied
    }
    bool used = false; for (int o = 0; o < 3; ++o) used = used || (int) (pKorn[wts::koOwn1 + o]->load() + 0.5f) == k + 1; if (! used) setPlain ("o1_own", (float) (k + 1));
    syncWavetable (false);
}
void WTSynthProcessor::clearOwnTable (int k) { fillPlace (k, nullptr, nullptr); syncWavetable (false); }
bool WTSynthProcessor::ownTableFromSound (int k, int slot, bool original) { const auto s = soundSlot (slot); if (s.sound == nullptr) return false; fillPlace (k, nullptr, workFromSound (s, original)); return true; }
void WTSynthProcessor::ownTableFromFile (int k, const juce::File& f)      // read and worked out in the background
{
    fillPlace (k, nullptr, [f] (std::string& error) -> wts::own::OwnTablePtr
    {
        juce::MemoryBlock b; juce::FileInputStream in (f); if (! in.openedOk()) { error = "Die Datei l\xc3\xa4sst sich nicht \xc3\xb6" "ffnen."; return {}; } in.readIntoMemoryBlock (b, (int) (wts::own::kMostFileBytes + 1));
        auto t = wts::own::fromFile (static_cast<const uint8_t*> (b.getData()), b.getSize(), error); if (t == nullptr) return {}; auto named = std::make_shared<wts::own::OwnTable> (*t); named->name = f.getFileNameWithoutExtension().substring (0, 80).toStdString(); return named;
    });
}
bool WTSynthProcessor::saveOwnTable (int k, const juce::File& f)      // written in the background, beside the old file first; takeTableProblem() says how it went
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); const auto t = places[(size_t) juce::jlimit (0, kOwnPlaces - 1, k)].table; if (t == nullptr) return false; if (! savingTable.empty() && ! tableSaver.fetch (0, savingTable, false).here) { tableProblem = utf ("Die vorige Datei wird noch geschrieben, gleich noch einmal."); return true; }      // never two at once, and nobody waits
    static std::atomic<int> counter { 0 }; savingTable = "datei:" + std::to_string (++counter);
    tableSaver.ask (0, savingTable, [t, f] (std::string& error) -> std::shared_ptr<const std::string>
    {
        const auto b = wts::own::toFile (*t); juce::TemporaryFile half (f); { juce::FileOutputStream out (half.getFile()); if (! out.openedOk() || ! out.write (b.data(), b.size())) { error = "Die Datei l\xc3\xa4sst sich nicht schreiben."; return {}; } out.flush(); if (out.getStatus().failed()) { error = "Die Datei l\xc3\xa4sst sich nicht schreiben."; return {}; } }
        if (! half.overwriteTargetFileWithTemporary()) { error = "Die Datei l\xc3\xa4sst sich nicht schreiben."; return {}; } return std::make_shared<const std::string> ("Gespeichert: " + f.getFileName().toStdString());
    });
    return true;
}
void WTSynthProcessor::finishSaving() { const std::lock_guard<std::recursive_mutex> only (buildMutex); if (! savingTable.empty()) tableSaver.fetch (0, savingTable, true); savingTable.clear(); }
bool WTSynthProcessor::ownTableFromFormula (int k, const juce::String& text, juce::String& error, int& at, int chosen)
{
    const auto t = text.toStdString(); const auto p = wts::formula::compile (t); if (! p.ok) { error = utf (p.error); at = p.at; return false; }
    wts::own::OwnTablePtr now; std::vector<float> frames;
    if (p.reads)      // the table of this place, else the one oscillator 1 plays
    {
        const std::lock_guard<std::recursive_mutex> only (buildMutex); if (k >= 0 && k < kOwnPlaces) now = places[(size_t) k].table; if (now == nullptr) now = ownTableOf (0);
        if (now == nullptr) { constexpr int n = wts::WavetableSet::kFrameSize, all = wts::own::kFrames; const auto& set = engine.activeWavetables(); frames.resize ((size_t) (all * n)); for (int f = 0; f < all && set.numFrames > 1; ++f) for (int i = 0; i < n; ++i) frames[(size_t) (f * n + i)] = set.readMorph ((double) i / n, (float) f / (float) (all - 1), 0); }
    }
    fillPlace (k, nullptr, workFromFormula (t, now, std::move (frames), chosen)); return true;
}
void WTSynthProcessor::ownTableFromBars (int k, std::vector<wts::own::Bars> keys, const juce::String& name)
{
    auto t = std::make_shared<wts::own::OwnTable> (*wts::own::fromBars (std::move (keys))); t->name = name.isNotEmpty() ? name.toStdString() : "Von Hand"; fillPlace (k, t, nullptr);
}
std::vector<wts::own::Bars> WTSynthProcessor::barsOfOscillator (int osc, int keys) const
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); if (const auto t = ownTableOf (osc)) return wts::own::barsFrom (*t, keys);
    return wts::own::barsFrom (osc == 0 ? engine.activeWavetables() : engine.activeWavetables2(), keys);
}

// "Einfrieren": the oscillators with their shapers, as the controls stand now, without filters, envelopes, movement and effects. The 64 frames are the positions 0 to 1 of oscillator 1.
void WTSynthProcessor::freezeSound (int k)
{
    auto p = readParams(); int list[3] { (int) (pWtTable->load() + 0.5f), (int) (pCore[cOsc2Table]->load() + 0.5f) - 1, (int) (pCore[cOsc3Table]->load() + 0.5f) - 1 }; const int pair = (int) (pHybrid[wts::hO1TblB]->load() + 0.5f);
    wts::own::OwnTablePtr mine[3]; { const std::lock_guard<std::recursive_mutex> only (buildMutex); for (int o = 0; o < 3; ++o) mine[o] = ownTableOf (o); }
    using namespace wts;
    p.voiceMode = 0; p.glideSec = 0; p.unison = 1; p.detuneCents = 0; p.stereoSpread = 0; p.uniWtSpread = 0; p.subLevel = 0; p.lfoDest = 0; p.lfoDepth = 0; p.pitchEnvSemis = 0; p.accentAmt = 0; p.modVelCut = p.modKeyCut = p.modEnvPitch = p.modLfo1Cut = 0;
    p.driftCents = 0; p.varAmt = 0; p.voiceVar = 0; p.timbreDrift = 0; p.clickLevel = 0; p.noiseLevel = 0; p.preSat = 0; p.f2Type = 0; p.sideMonoHz = 0; p.macroGrit = p.macroMotion = 0; p.phaseMode = 1; p.phaseAngle = 0; p.uniRandPhase = false;
    p.osc2Unison = 1; p.osc2Detune = p.osc2Spread = p.osc2Pan = 0; p.osc2Fine = 0; p.osc3Fine = 0; p.voiceWidth = p.voiceSpread = 0; if (p.osc3Noise) p.osc3Level = 0; p.pmEnvAmt = 0; p.velAmp = 0; for (auto& s : p.slots) s = {};
    p.spc.v[SpectralParams::level] = 0; p.ko[koLevel] = 0; p.hy[hVsType] = 0; p.hy[hUniStack] = 0; for (int w : { (int) hWayO1, (int) hWayO2, (int) hWayO3 }) if ((int) p.hy[(size_t) w] != wyModOnly) p.hy[(size_t) w] = (float) wyDirect;
    p.amp = { 0.001f, 0.1f, 1.0f, 0.01f };
    fillPlace (k, nullptr, [p, list = std::array<int, 3> { list[0], list[1], list[2] }, pair, mine = std::array<own::OwnTablePtr, 3> { mine[0], mine[1], mine[2] }] (std::string&) mutable -> own::OwnTablePtr
    {
        auto e = std::make_unique<SynthEngine>(); auto into = [&] (int o, WavetableSet& s) { if (mine[(size_t) o] != nullptr) own::build (*mine[(size_t) o], s); else if (list[(size_t) o] <= 0) s.buildClassic(); else buildListTable (list[(size_t) o], s); };
        into (0, e->spareWavetables()); e->publishSpareWavetables();
        if (p.osc2Level > 0) { into (1, e->spareWavetables2()); e->publishSpareWavetables2(); } if (p.osc3Level > 0) { into (2, e->spareWavetables3()); e->publishSpareWavetables3(); }
        if (pair > 0 && pair <= numListTables()) { WavetableSet b (pair == 1); if (pair > 1) buildListTable (pair - 1, b); e->buildPair (e->activeWavetables(), b); }
        // a low note, so that all 512 partials lie below 20 kHz; every frame starts at the same sample of its note
        constexpr int note = 27, before = 4800; const double cycle = 48000.0 / (440.0 * std::exp2 ((note - 69) / 12.0)); const int n = before + (int) std::ceil (6.0 * cycle) + 64; std::vector<std::vector<float>> x; e->setParams (p); e->prepare (48000.0);
        for (int f = 0; f < own::kFrames; ++f)
        {
            p.wtPos = (float) f / (own::kFrames - 1); e->setParams (p); e->reset(); juce::AudioBuffer<float> b (2, n); b.clear(); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0); e->render (b, m, 0, n);
            std::vector<float> y; for (int i = before; i < n; ++i) y.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i))); x.push_back (std::move (y));
        }
        auto t = std::make_shared<own::OwnTable> (*own::fromSteady (x, cycle)); t->name = "Eingefroren"; return t;
    });
}

// ------------------------------------------------ the project: levels and phases, packed; name, formula and bars beside them
void WTSynthProcessor::writeTables (juce::ValueTree& extra) const      // under buildMutex
{
    if (auto old = extra.getChildWithName ("Tables"); old.isValid()) extra.removeChild (old, nullptr); juce::ValueTree all ("Tables"); all.setProperty ("v", 1, nullptr);
    for (int k = 0; k < kOwnPlaces; ++k)
    {
        const auto& p = places[(size_t) k]; if (p.table == nullptr) continue; const auto bytes = wts::own::toBytes (*p.table); juce::MemoryOutputStream packed; { juce::GZIPCompressorOutputStream z (packed, 9); z.write (bytes.data(), bytes.size()); }
        juce::ValueTree t ("Table"); t.setProperty ("place", k, nullptr); t.setProperty ("kind", p.table->kind, nullptr); t.setProperty ("name", utf (p.table->name), nullptr); t.setProperty ("text", utf (p.table->text), nullptr); t.setProperty ("sure", p.table->sure, nullptr);
        if (k == kPresetPlace) t.setProperty ("source", p.source, nullptr); t.setProperty ("data", packed.getMemoryBlock().toBase64Encoding(), nullptr); all.appendChild (t, nullptr);
    }
    if (all.getNumChildren() > 0) extra.appendChild (all, nullptr);
}
void WTSynthProcessor::readTables (const juce::ValueTree& extra, bool keepOthers)
{
    std::array<OwnPlace, kOwnPlaces> next; constexpr int kMost = 400000;      // a whole table is 33 KB before packing, with the phases of every frame 131 KB
    for (const auto& c : extra.getChildWithName ("Tables"))
    {
        const int k = c.getProperty ("place", -1); const auto data = c["data"].toString(); juce::MemoryBlock packed; if (! c.hasType ("Table") || k < 0 || k >= kOwnPlaces || data.length() > kMost || ! packed.fromBase64Encoding (data)) continue;
        juce::MemoryInputStream in (packed, false); juce::GZIPDecompressorInputStream z (in); std::vector<uint8_t> bytes ((size_t) 140000); int got = 0; while (got < (int) bytes.size()) { const int n = z.read (bytes.data() + got, (int) bytes.size() - got); if (n <= 0) break; got += n; } bytes.resize ((size_t) got);
        auto t = std::make_shared<wts::own::OwnTable>(); if (! wts::own::fromBytes (bytes, *t)) continue;
        t->kind = juce::jlimit (1, (int) wts::own::kNumKinds - 1, (int) c.getProperty ("kind", 1)); t->name = c["name"].toString().substring (0, 80).toStdString(); t->text = c["text"].toString().substring (0, wts::formula::kMaxText).toStdString(); t->sure = juce::jlimit (0.0f, 1.0f, (float) c.getProperty ("sure", 1.0));
        next[(size_t) k].table = t; if (k == kPresetPlace) next[(size_t) k].source = c["source"].toString().substring (0, wts::formula::kMaxText + 10);
    }
    if (keepOthers) { const std::lock_guard<std::recursive_mutex> only (buildMutex); for (int k = 0; k < kPresetPlace; ++k) if (next[(size_t) k].table == nullptr) next[(size_t) k] = places[(size_t) k]; }
    setPlaces (next);
}
#else
WTSynthProcessor::OwnPlace WTSynthProcessor::ownPlace (int) const { return {}; }
wts::own::OwnTablePtr WTSynthProcessor::ownTableOf (int) const { return {}; }
void WTSynthProcessor::setPlaces (const std::array<OwnPlace, kOwnPlaces>&) {}
void WTSynthProcessor::setPresetTable (const char*) {}
void WTSynthProcessor::serveTables (bool) {}
bool WTSynthProcessor::tablesBusy() const { return false; }
juce::String WTSynthProcessor::takeTableProblem() { return {}; }
void WTSynthProcessor::fillPlace (int, wts::own::OwnTablePtr, wts::own::TableWork) {}
void WTSynthProcessor::clearOwnTable (int) {}
bool WTSynthProcessor::ownTableFromSound (int, int, bool) { return false; }
void WTSynthProcessor::ownTableFromFile (int, const juce::File&) {}
bool WTSynthProcessor::saveOwnTable (int, const juce::File&) { return false; }
void WTSynthProcessor::finishSaving() {}
bool WTSynthProcessor::ownTableFromFormula (int, const juce::String&, juce::String&, int&, int) { return false; }
void WTSynthProcessor::ownTableFromBars (int, std::vector<wts::own::Bars>, const juce::String&) {}
std::vector<wts::own::Bars> WTSynthProcessor::barsOfOscillator (int, int) const { return {}; }
void WTSynthProcessor::freezeSound (int) {}
void WTSynthProcessor::writeTables (juce::ValueTree&) const {}
void WTSynthProcessor::readTables (const juce::ValueTree&, bool) {}
#endif
