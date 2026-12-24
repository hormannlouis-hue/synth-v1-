#pragma once
// Sounds of the second engine on the host side (docs/Motor-2-Plan.md): reading audio files, analysis in the background, the library file next to the plugin,
// favourites, and the packed form for project files. Nothing in here is called by the audio thread.
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SpectralModel.h"
#include "RoomResponse.h"

namespace wts
{
using SoundPtr = std::shared_ptr<const spec::Sound>;

// zlib + Base64, for the project file. unpack() refuses everything that is not a complete, consistent sound.
juce::String packSound (const spec::Sound&);
SoundPtr unpackSound (const juce::String&);

// Recordings of a room as they go into projects and templates: 16 bit, packed without loss.
juce::String packRoomTake (const RoomTake&);
RoomTakePtr unpackRoomTake (const juce::String&);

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
    struct Result { bool ok = false, cancelled = false; juce::String name, error, note; SoundPtr sound; double seconds = 0.0, cutFront = 0.0, cutBack = 0.0; float distance = 0.0f, conf = 0.0f; bool poorFit = false, chord = false; int slot = 0; };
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
