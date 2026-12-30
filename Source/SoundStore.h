#pragma once
// Sounds of the second engine on the host side (docs/Motor-2-Plan.md): reading audio files, analysis in the background, the library file next to the plugin,
// favourites, and the packed form for project files. Nothing in here is called by the audio thread.
#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SpectralModel.h"
#include "RoomResponse.h"
#include "RawSound.h"

namespace wts
{
using SoundPtr = std::shared_ptr<const spec::Sound>;

// zlib + Base64, for the project file. unpack() refuses everything that is not a complete, consistent sound.
juce::String packSound (const spec::Sound&);
SoundPtr unpackSound (const juce::String&);

// Recordings of a room as they go into projects and templates: 16 bit, packed without loss.
juce::String packRoomTake (const RoomTake&);
RoomTakePtr unpackRoomTake (const juce::String&);

struct AudioClip;
// The recording itself behind an own sound, one per zone of the model and cut like it: grains, tape and slices read it. 16 bit at 48 kHz, at most spec::kMaxSeconds, both sides if the file had them.
struct Original { std::vector<int16_t> l, r; float scale = 1.0f; };      // sample * scale / 32767 stands at the level the model was analysed at; Model::gain comes on top
struct Originals { std::vector<Original> zones; juce::String packed; };  // packed: what goes into the project
using OriginalsPtr = std::shared_ptr<const Originals>;
juce::String packOriginals (const std::vector<Original>&);
OriginalsPtr unpackOriginals (const juce::String&, size_t zones);        // nullptr unless it is whole and has that many zones
Original makeOriginal (const AudioClip&, const spec::AnalysisInfo&);
int noteInName (const juce::String& fileName);                           // 0..11, -1 = none. "Cello_C#3", "808 Bb", "Bass-F": only the name of the note, every program counts the octaves differently

// Reads up to maxSeconds of a file as mono (and, for a room, both sides as well). WAV, AIFF, FLAC, OGG everywhere; MP3/M4A only on Windows through the decoders that Windows brings along. `error`: German, for the user.
struct AudioClip { std::vector<float> mono; double rate = 0.0; std::vector<float> left, right; };      // left, right: the first two channels; right empty for a mono file
bool readAudioFile (const juce::File&, AudioClip&, juce::String& error, double maxSeconds = 60.0);
#if JUCE_WINDOWS
bool readWithMediaFoundation (const juce::File&, AudioClip&, double maxSeconds);      // false: not available (Windows N) or not readable
#endif

// ------------------------------------------------ library file: magic, version, table of contents (JSON), then one zlib block per sound
struct LibraryEntry { juce::String id, name, category, note; juce::int64 at = 0, size = 0; int zones = 0; };      // note: licence remark shown to the user
class SoundLibrary      // one per process (SharedResourcePointer): several plugin instances share the loaded sounds
{
public:
    static constexpr const char* kFileName = "WT-Synth-Klaenge.wtlib";
    static juce::File userFolder();                  // Documents/WT Synth, the second place that is searched
    static juce::File pluginFolder();                // the folder that holds the .vst3 (or the program)
    juce::File file() const;
    void useFile (const juce::File&);                // look nowhere else (tests, tools)
    void rescan();                                   // forgets what is not in use and looks for the file again
    std::vector<LibraryEntry> entries();             // empty: no library found. Reads only the table of contents
    bool find (const juce::String& id, LibraryEntry&);
    SoundPtr load (const juce::String& id);          // nullptr: not there or damaged. Read on first use, shared while somebody holds it
    static bool write (const juce::File&, std::vector<std::pair<LibraryEntry, spec::Sound>>&, juce::String& error);      // tool

    juce::StringArray favourites();
    void setFavourite (const juce::String& id, bool);
    void useFavouritesFile (const juce::File&);
private:
    void openLocked();
    mutable std::mutex lock; juce::File at, forced, favFile; bool looked = false, favRead = false; juce::int64 dataStart = 0;
    std::vector<LibraryEntry> list; std::map<juce::String, std::weak_ptr<const spec::Sound>> loaded; juce::StringArray favs;
};

// ------------------------------------------------ the sound itself, ready for the engine (RawSound.h): from the original, or worked out of the model where there is none
class RawStore      // one per process: instances that play the same sound share it
{
public:
    using Raw = std::shared_ptr<const korn::RawSound>;
    struct Job { SoundPtr sound; OriginalsPtr takes; bool operator== (const Job& o) const noexcept { return sound == o.sound && takes == o.takes; } };
    Raw find (const Job&); Raw build (const Job&);      // build: takes a while, two builds at once wait for each other
private:
    struct Entry { std::weak_ptr<const spec::Sound> sound; std::weak_ptr<const Originals> takes; bool own = false; std::weak_ptr<const korn::RawSound> raw; };
    std::mutex lock, building; std::vector<Entry> list;
};
class RawMaker      // one per processor, for its two slots. Never the audio thread
{
public:
    ~RawMaker() { { const std::lock_guard<std::mutex> l (lock); quit = true; } wake.notify_all(); if (worker.joinable()) worker.join(); }
    bool serve (int slot, const RawStore::Job&, bool now, RawStore::Raw& out);      // true: `out` belongs to this sound. Otherwise it is being worked out, ask again later. now: wait for it
    bool busy() const { const std::lock_guard<std::mutex> l (lock); return waiting[0] || waiting[1]; }
private:
    void run();
    juce::SharedResourcePointer<RawStore> store; mutable std::mutex lock; std::condition_variable wake; std::thread worker; RawStore::Job asked[2], done[2]; RawStore::Raw made[2]; bool waiting[2] {}, quit = false;
};

// ------------------------------------------------ a clap for "Eigener Raum": read and checked in a thread of its own
class RoomLoader
{
public:
    struct Result { RoomTakePtr take; juce::String name, error; int side = 0; };
    ~RoomLoader() { if (worker.joinable()) worker.join(); }
    void start (const juce::File&, int side);        // while another file is still being read it waits in a queue
    bool busy() const noexcept { return running; }
    bool poll (Result&);                             // message thread: true once per finished file
    bool wait (Result&);                             // tests
private:
    std::thread worker; std::atomic<bool> done { false }; bool running = false; Result result; std::vector<std::pair<juce::File, int>> waiting;
};

// ------------------------------------------------ analysis of own recordings in a thread of its own
class SoundLoader
{
public:
    struct Result { bool ok = false, cancelled = false; juce::String name, error, note; SoundPtr sound; OriginalsPtr takes; double seconds = 0.0, cutFront = 0.0, cutBack = 0.0; float distance = 0.0f, conf = 0.0f; bool poorFit = false, chord = false; int slot = 0; };
    ~SoundLoader() { cancel(); if (worker.joinable()) worker.join(); }
    void start (const juce::Array<juce::File>& files, int slot);      // 1..4 files = one sound at several pitches; a running analysis is cancelled first
    void cancel() { if (job != nullptr) job->progress.cancel.store (true); }
    bool busy() const noexcept { return job != nullptr; }
    float progress() const noexcept { return job == nullptr ? 0.0f : (job->fileIndex.load() + job->progress.done.load()) / (float) job->files.size(); }
    bool poll (Result&);                             // message thread: true once per finished job
private:
    struct Job { juce::Array<juce::File> files; int slot = 0; spec::Progress progress; std::atomic<int> fileIndex { 0 }; std::atomic<bool> done { false }; Result result; };
    static void run (Job&);
    std::unique_ptr<Job> job; std::thread worker;
};
}
