#include "SoundStore.h"

namespace wts
{
using namespace juce;
static String u8s (const char* s) { return String (CharPointer_UTF8 (s)); }

// ------------------------------------------------ packed form
static void deflate (const void* data, size_t size, MemoryBlock& out)
{
    MemoryOutputStream mem (out, false); GZIPCompressorOutputStream z (mem, 9); z.write (data, size); z.flush();
}
static bool inflate (const void* data, size_t size, std::vector<uint8_t>& out, size_t most = 24u << 20)      // a damaged or hostile block cannot ask for more than `most`
{
    MemoryInputStream mem (data, size, false); GZIPDecompressorInputStream z (mem); out.clear(); char part[8192];
    for (;;)
    {
        const int n = z.read (part, sizeof (part)); if (n <= 0) break;
        if (out.size() + (size_t) n > most) return false;
        out.insert (out.end(), part, part + n);
    }
    return ! out.empty();
}
String packSound (const spec::Sound& s)
{
    std::vector<uint8_t> raw; spec::write (s, raw); MemoryBlock z; deflate (raw.data(), raw.size(), z); return Base64::toBase64 (z.getData(), z.getSize());
}
SoundPtr unpackSound (const String& text)
{
    MemoryOutputStream mem; if (text.isEmpty() || ! Base64::convertFromBase64 (mem, text)) return {};
    std::vector<uint8_t> raw; if (! inflate (mem.getData(), mem.getDataSize(), raw)) return {};
    auto s = std::make_shared<spec::Sound>(); if (! spec::read (raw.data(), raw.size(), *s) || ! s->valid()) return {};
    return s;
}

// ------------------------------------------------ audio files
// per side: second difference (small for a decaying room), then all low bytes and all high bytes
String packRoomTake (const RoomTake& t)
{
    const auto n = t.l.size(); const bool two = t.r.size() == n && n > 0; std::vector<uint8_t> raw; raw.reserve (8 + (two ? 4 : 2) * n);
    for (int k = 0; k < 4; ++k) raw.push_back ((uint8_t) (n >> (8 * k)));
    raw.push_back (two ? 2 : 1);
    for (int c = 0; c < (two ? 2 : 1); ++c)
    {
        const auto& x = c == 0 ? t.l : t.r; std::vector<uint16_t> d (n); uint16_t a = 0, b = 0;
        for (size_t i = 0; i < n; ++i) { const uint16_t v = (uint16_t) x[i], step = (uint16_t) (v - a); d[i] = (uint16_t) (step - b); a = v; b = step; }
        for (size_t i = 0; i < n; ++i) raw.push_back ((uint8_t) d[i]);
        for (size_t i = 0; i < n; ++i) raw.push_back ((uint8_t) (d[i] >> 8));
    }
    const auto us = (uint32_t) std::lround (1.0e6 * t.seconds); for (int k = 0; k < 4; ++k) raw.push_back ((uint8_t) (us >> (8 * k)));      // the time that was found: looking for it again would hold up every project for half a second
    MemoryBlock z; deflate (raw.data(), raw.size(), z); return Base64::toBase64 (z.getData(), z.getSize());
}
RoomTakePtr unpackRoomTake (const String& text)
{
    MemoryOutputStream mem; if (text.isEmpty() || text.length() > (4 << 20) || ! Base64::convertFromBase64 (mem, text)) return {};
    std::vector<uint8_t> raw; if (! inflate (mem.getData(), mem.getDataSize(), raw, 2u << 20) || raw.size() < 5) return {};
    size_t n = 0; for (int k = 0; k < 4; ++k) n |= (size_t) raw[(size_t) k] << (8 * k);
    const int sides = raw[4]; if (n < 1000 || n > (size_t) (RoomTake::kMostSeconds * spec::kRate) || sides < 1 || sides > 2 || (raw.size() != 5 + 2 * n * (size_t) sides && raw.size() != 9 + 2 * n * (size_t) sides)) return {};
    auto t = std::make_shared<RoomTake>();
    for (int c = 0; c < sides; ++c)
    {
        auto& x = c == 0 ? t->l : t->r; x.resize (n); uint16_t a = 0, b = 0; const uint8_t* lo = raw.data() + 5 + (size_t) c * 2 * n; const uint8_t* hi = lo + n;
        for (size_t i = 0; i < n; ++i) { b = (uint16_t) (b + (uint16_t) (lo[i] | (hi[i] << 8))); a = (uint16_t) (a + b); x[i] = (int16_t) a; }
    }
    if (raw.size() == 9 + 2 * n * (size_t) sides) { uint32_t us = 0; for (int k = 0; k < 4; ++k) us |= (uint32_t) raw[raw.size() - 4 + (size_t) k] << (8 * k); if (us >= 10000 && us <= 60000000) { t->seconds = 1.0e-6 * us; return t; } }
    std::vector<float> l (n); for (size_t i = 0; i < n; ++i) l[i] = (float) t->l[i] / 32768.0f;
    RoomDecay d[kRoomBands]; roomDecays (l, spec::kRate, d); t->seconds = roomSeconds (d); return t;
}

void RoomLoader::start (const File& f, int side)
{
    if (running) { waiting.erase (std::remove_if (waiting.begin(), waiting.end(), [side] (const std::pair<File, int>& w) { return w.second == side; }), waiting.end()); waiting.emplace_back (f, side); return; }      // one after the other; for the same side the newer file counts
    if (worker.joinable()) worker.join();
    result = {}; result.side = side; result.name = f.getFileNameWithoutExtension().substring (0, 60); done = false; running = true;
    worker = std::thread ([this, f]
    {
        try
        {
            AudioClip c; String why;
            if (! readAudioFile (f, c, why)) result.error = why;
            else { std::string error; result.take = makeRoomTake (c.left, c.right, c.rate, error); if (result.take == nullptr) result.error = u8s (error.c_str()); }
        }
        catch (const std::bad_alloc&) { result.error = u8s ("Der Speicher reicht nicht f\xc3\xbcr diese Datei."); }
        done = true;
    });
}
bool RoomLoader::poll (Result& out) { if (! running || ! done) return false; return wait (out); }
bool RoomLoader::wait (Result& out) 
{
    if (! running) return false; worker.join(); running = false; out = result;
    if (! waiting.empty()) { const auto next = waiting.front(); waiting.erase (waiting.begin()); start (next.first, next.second); }
    return true;
}

bool readAudioFile (const File& f, AudioClip& clip, String& error, double maxSeconds)
{
    clip = {};
    if (! f.existsAsFile()) { error = u8s ("Die Datei ist nicht da."); return false; }
    AudioFormatManager formats; formats.registerBasicFormats();
    if (std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f)); r != nullptr && r->sampleRate >= 8000.0 && r->sampleRate <= 384000.0 && r->numChannels >= 1 && r->numChannels <= 64 && r->lengthInSamples > 0)
    {
        const int n = (int) jmin (r->lengthInSamples, (int64) (maxSeconds * r->sampleRate)), chans = jmin (2, (int) r->numChannels);
        AudioBuffer<float> b (chans, n); b.clear();
        if (! r->read (&b, 0, n, 0, true, chans > 1)) { error = u8s ("Die Datei l\xc3\xa4sst sich nicht lesen."); return false; }
        clip.rate = r->sampleRate; clip.mono.assign ((size_t) n, 0.0f);
        for (int c = 0; c < chans; ++c) { auto& side = c == 0 ? clip.left : clip.right; side.assign ((size_t) n, 0.0f); for (int i = 0; i < n; ++i) { const float v = b.getSample (c, i); side[(size_t) i] = std::isfinite (v) ? v : 0.0f; } }
        for (int c = 0; c < chans; ++c) for (int i = 0; i < n; ++i) { const float v = b.getSample (c, i); clip.mono[(size_t) i] += std::isfinite (v) ? v / (float) chans : 0.0f; }
        return true;
    }
   #if JUCE_WINDOWS
    if (readWithMediaFoundation (f, clip, maxSeconds)) return true;
    const bool packed = f.hasFileExtension ("m4a;mp3;aac;mp4;wma");
    error = packed ? u8s ("Dieses Windows kann die Datei nicht lesen. Bitte als WAV speichern und noch einmal laden.") : u8s ("Das ist keine Audiodatei, die ich lesen kann. Am sichersten ist WAV.");
   #else
    error = f.hasFileExtension ("m4a;mp3;aac;mp4;wma") ? u8s ("Dieses Format geht nur unter Windows. Bitte als WAV speichern und noch einmal laden.") : u8s ("Das ist keine Audiodatei, die ich lesen kann. Am sichersten ist WAV.");
   #endif
    return false;
}

// ------------------------------------------------ library
static const char kLibMagic[8] = { 'W', 'T', 'L', 'I', 'B', '0', '0', '1' };
File SoundLibrary::userFolder() { return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("WT Synth"); }
File SoundLibrary::pluginFolder()
{
    auto f = File::getSpecialLocation (File::currentExecutableFile); File best = f.getParentDirectory();
    for (auto d = f; d != d.getParentDirectory(); d = d.getParentDirectory()) if (d.hasFileExtension ("vst3")) best = d.getParentDirectory();       // the outermost bundle folder
    return best;
}
File SoundLibrary::file() const { const std::lock_guard<std::mutex> l (lock); return at; }
void SoundLibrary::useFile (const File& f) { const std::lock_guard<std::mutex> l (lock); forced = f; looked = false; loaded.clear(); }
void SoundLibrary::rescan() { const std::lock_guard<std::mutex> l (lock); looked = false; }

void SoundLibrary::openLocked()
{
    if (looked) return;
    looked = true; list.clear(); at = File(); dataStart = 0;
    Array<File> places; if (forced != File()) places.add (forced); else { places.add (pluginFolder().getChildFile (kFileName)); places.add (userFolder().getChildFile (kFileName)); }
    for (auto& f : places)
    {
        FileInputStream in (f); char magic[8]; if (! in.openedOk() || in.read (magic, 8) != 8 || std::memcmp (magic, kLibMagic, 8) != 0) continue;
        const int n = in.readInt(); if (n <= 2 || n > (4 << 20) || (int64) n + 12 > in.getTotalLength()) continue;
        MemoryBlock mb; if (in.readIntoMemoryBlock (mb, n) != (size_t) n) continue;
        const auto toc = JSON::parse (mb.toString()); const auto* a = toc["sounds"].getArray(); if (a == nullptr) continue;
        const int64 start = 12 + (int64) n, room = in.getTotalLength() - start;
        for (auto& v : *a)
        {
            LibraryEntry e; e.id = v["id"].toString(); e.name = v["name"].toString(); e.category = v["category"].toString(); e.note = v["note"].toString(); e.zones = (int) v["zones"];
            e.at = (int64) v["at"]; e.size = (int64) v["size"];
            if (e.id.isNotEmpty() && e.at >= 0 && e.size > 0 && e.size <= (16 << 20) && e.at + e.size <= room) list.push_back (e);
        }
        at = f; dataStart = start; return;
    }
}
std::vector<LibraryEntry> SoundLibrary::entries() { const std::lock_guard<std::mutex> l (lock); openLocked(); return list; }
bool SoundLibrary::find (const String& id, LibraryEntry& out) { const std::lock_guard<std::mutex> l (lock); openLocked(); for (auto& e : list) if (e.id == id) { out = e; return true; } return false; }
SoundPtr SoundLibrary::load (const String& id)
{
    const std::lock_guard<std::mutex> l (lock); openLocked();
    if (auto it = loaded.find (id); it != loaded.end()) if (auto s = it->second.lock()) return s;
    for (auto& e : list)
    {
        if (e.id != id) continue;
        FileInputStream in (at); MemoryBlock mb; if (! in.openedOk() || ! in.setPosition (dataStart + e.at) || in.readIntoMemoryBlock (mb, (ssize_t) e.size) != (size_t) e.size) return {};
        std::vector<uint8_t> raw; if (! inflate (mb.getData(), mb.getSize(), raw)) return {};
        auto s = std::make_shared<spec::Sound>(); if (! spec::read (raw.data(), raw.size(), *s) || ! s->valid()) return {};
        s->name = e.name.toStdString(); loaded[id] = s; return s;
    }
    return {};
}
bool SoundLibrary::write (const File& f, std::vector<std::pair<LibraryEntry, spec::Sound>>& sounds, String& error)
{
    Array<var> toc; MemoryOutputStream data;
    for (auto& [e, s] : sounds)
    {
        if (! s.valid()) { error = e.id + ": invalid"; return false; }
        std::vector<uint8_t> raw; spec::write (s, raw); MemoryBlock z; deflate (raw.data(), raw.size(), z);
        e.at = (int64) data.getDataSize(); e.size = (int64) z.getSize(); e.zones = (int) s.zones.size(); data.write (z.getData(), z.getSize());
        auto* o = new DynamicObject(); o->setProperty ("id", e.id); o->setProperty ("name", e.name); o->setProperty ("category", e.category); o->setProperty ("note", e.note);
        o->setProperty ("zones", e.zones); o->setProperty ("at", e.at); o->setProperty ("size", e.size); toc.add (var (o));
    }
    auto* root = new DynamicObject(); root->setProperty ("sounds", toc); const auto text = JSON::toString (var (root), true); const auto* utf = text.toRawUTF8(); const int n = (int) text.getNumBytesAsUTF8();
    TemporaryFile tmp (f); { FileOutputStream out (tmp.getFile()); if (! out.openedOk()) { error = "cannot write " + f.getFullPathName(); return false; } out.write (kLibMagic, 8); out.writeInt (n); out.write (utf, (size_t) n); out.write (data.getData(), data.getDataSize()); out.flush(); if (out.getStatus().failed()) { error = out.getStatus().getErrorMessage(); return false; } }
    return tmp.overwriteTargetFileWithTemporary();
}

void SoundLibrary::useFavouritesFile (const File& f) { const std::lock_guard<std::mutex> l (lock); favFile = f; favRead = false; }
StringArray SoundLibrary::favourites()
{
    const std::lock_guard<std::mutex> l (lock);
    if (favFile == File()) favFile = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("WT Synth").getChildFile ("Lieblingsklaenge.txt");
    if (! favRead) { favRead = true; favs.clear(); if (favFile.existsAsFile() && favFile.getSize() < 200000) { favs.addLines (favFile.loadFileAsString()); favs.trim(); favs.removeEmptyStrings(); favs.removeDuplicates (false); } }
    return favs;
}
void SoundLibrary::setFavourite (const String& id, bool on)
{
    favourites(); InterProcessLock others ("WTSynthFavourites"); const InterProcessLock::ScopedLockType between (others);
    { const std::lock_guard<std::mutex> l (lock); favRead = false; }      // another instance may have written since: read the file again before writing
    favourites(); const std::lock_guard<std::mutex> l (lock);
    if (on) favs.addIfNotAlreadyThere (id); else favs.removeString (id);
    favFile.getParentDirectory().createDirectory(); favFile.replaceWithText (favs.joinIntoString ("\n") + "\n");
}

// ------------------------------------------------ analysis
void SoundLoader::start (const Array<File>& files, int slot)
{
    cancel(); if (worker.joinable()) worker.join();
    job = std::make_unique<Job>(); job->files = files; if (job->files.size() > spec::kMaxZones) job->files.resize (spec::kMaxZones); job->slot = slot; job->result.slot = slot;
    if (job->files.isEmpty()) { job.reset(); return; }
    worker = std::thread ([j = job.get()] { run (*j); j->done.store (true, std::memory_order_release); });
}
bool SoundLoader::poll (Result& r)
{
    if (job == nullptr || ! job->done.load (std::memory_order_acquire)) return false;
    worker.join(); r = std::move (job->result); job.reset(); return true;
}
void SoundLoader::run (Job& j)
{
    auto s = std::make_shared<spec::Sound>(); auto& r = j.result; r.name = j.files[0].getFileNameWithoutExtension().substring (0, 60);
    try
    {
        for (int k = 0; k < j.files.size(); ++k)
        {
            j.fileIndex.store (k); j.progress.done.store (0.0f);
            const String which = j.files.size() > 1 ? j.files[k].getFileName() + ": " : String();
            AudioClip c; String why; if (! readAudioFile (j.files[k], c, why)) { r.error = which + why; return; }
            if (j.progress.cancel.load()) { r.cancelled = true; return; }
            spec::Model m; spec::AnalysisInfo info;
            if (! spec::analyse (c.mono.data(), (int) c.mono.size(), c.rate, m, info, {}, &j.progress)) { r.cancelled = info.cancelled; r.error = which + String (CharPointer_UTF8 (info.error.c_str())); return; }
            r.seconds = jmax (r.seconds, info.seconds); r.cutFront += info.cutFront; r.cutBack += info.cutBack; r.poorFit |= info.poorFit; r.chord |= info.chord; r.distance = jmax (r.distance, info.distance); r.conf = k == 0 ? info.conf : jmin (r.conf, info.conf);
            s->zones.push_back (std::move (m));
        }
    }
    catch (const std::bad_alloc&) { r.error = u8s ("Der Speicher reicht nicht f\xc3\xbcr diese Datei."); return; }
    std::sort (s->zones.begin(), s->zones.end(), [] (const spec::Model& a, const spec::Model& b) { return a.rootHz < b.rootHz; });
    for (size_t k = 1; k < s->zones.size();) if (s->zones[k].rootHz < s->zones[k - 1].rootHz * 1.03f) { s->zones.erase (s->zones.begin() + (long) k); r.note = u8s ("Zwei Aufnahmen haben denselben Ton, eine davon ist genug."); } else ++k;
    s->name = r.name.toStdString();
    if (! s->valid()) { r.error = u8s ("Aus dieser Aufnahme l\xc3\xa4sst sich nichts bauen."); return; }
    if (r.chord) r.note = u8s ("Das klingt nach mehreren T\xc3\xb6nen gleichzeitig. Es l\xc3\xa4uft, aber am besten geht ein einzelner Ton.");
    else if (r.poorFit) r.note = u8s ("Passt nicht gut: Der Nachbau klingt anders als die Aufnahme. Am besten geht ein einzelner Ton ohne Begleitung.");
    r.ok = true; r.sound = s;
}
}
