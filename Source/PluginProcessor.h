#pragma once
#include "Edition.h"
#include "FxInput.h"
#include <deque>
#include "Crossover.h"
#include <mutex>
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthEngine.h"
#include "Space.h"
#include "FxChain.h"
#include "MonoListen.h"
#include "RoomBuilder.h"
#include "FxTemplates.h"
#include "Arpeggiator.h"
#include "Sequencer.h"
#include "PlayScale.h"
#include "Tunings.h"
#include <functional>
#include <optional>
#include "Effects.h"
#include "Dice.h"
#include "Loudness.h"
#include "SoundStore.h"
#include "TableMaker.h"
#include <thread>

class WTSynthProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    void selectWavetable (int index, bool now = true);   // message thread (builds into the spare set, then publishes); 0 = classic, 1..30 generated
    void selectWavetable2 (int index, bool inUse, bool now = true);   // the same for oscillator 2; index as in osc2_table (0 pulse, 1 classic, 2.. tables)
    void selectWavetable3 (int index, bool inUse, bool now = true);   // oscillator 3; index as in osc3_table (0 noise, 1 classic, 2.. tables)
    void syncWavetable (bool wait = true, bool setsNow = false);       // tables and sounds; message thread: allocates, hands the pattern over lock-free. wait: until everything lies ready that is worked out in the background (the timer does not, an export does)
    WTSynthProcessor();
    ~WTSynthProcessor() override
    {
        stopTimer();
#if ! WTSYNTH_FX
        stopLevelThread(); finishSaving();
#endif
        for (auto* p : getParameters()) p->removeListener (&gestures);
    }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    void reset() override;
    void setNonRealtime (bool) noexcept override;

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    static constexpr const char* kStartProgram = "INIT Kern";
    void loadStartSound();                           // for a fresh instance (createPluginFilter)
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // A/B and own presets (Source/ProcessorHistory.cpp), message thread. Neither is a parameter and neither goes into the project.
    int abSide() const noexcept { return historyEpoch.load() != historySeen ? 0 : abNow; }      // 0 = A, 1 = B
    void abSwitch (int side);                        // one step for undo; the first time the other side starts as a copy of this one
    void abCopy();                                   // the present sound onto the other side
    bool saveUserPreset (const juce::String& name, int category, const juce::File&);
    bool loadUserPreset (const juce::File&);         // like choosing a preset: one step for undo, melody and generator stay
    void userPresetRenamed (const juce::String& from, const juce::String& to) { if (userName == from) userName = to; }      // the header keeps naming the sound it plays
    juce::String userPresetName() const { return userShown.load() && historyEpoch.load() == historySeen ? userName : juce::String(); }      // empty: a program is shown

    // Generator page, shared with the editor (message thread writes ui*, audio thread writes the live values)
    void plugEffect (int place, int module); void pickEffect (int place, int module); void swapEffects (int a, int b);      // effect chain, message thread
    std::atomic<int> uiPage { 0 };                 // 0 synth, 1 melody, 2 sound, 3-24 detail tabs (saved in the Extra tree)
    static constexpr int kLastPage = 25;
    std::atomic<int> uiView { 0 };                 // 0 band, 1 ring
    std::atomic<bool> uiRunning { false };         // generator is producing notes (own clock or host transport)
    std::atomic<float> uiMoves[wts::kAllModTargets] {};       // how far the matrix moves each target (shown as a dot at the controls)
    std::atomic<bool> uiSounding { false };                    // a voice is playing: only then the pictures follow the movement
    std::atomic<float> uiSources[wts::kNumModSources] {};     // the present value of each source (the small pictures on the source chips)
    std::atomic<float> uiPointMods[wts::moves::kMaxPointMods] {};      // source times depth of each bound curve point, in the order of the bindings
    std::atomic<float> uiPeakL { 0.0f }, uiPeakR { 0.0f }, uiLimiterGr { 0.0f }; // post-limiter peak L/R and max gain reduction in dB (>= 0), audio -> UI (relaxed)
    // Tap of the output for the live spectrum in the filter picture: the last kSize samples (mono), written by the audio thread only while the picture asks for it.
    // The window only ever wants the newest samples, so there is no read position: the oldest are overwritten.
    struct SpectrumTap
    {
        static constexpr std::uint32_t kSize = 2048;                  // twice what the picture reads
        std::atomic<bool> wanted { false };
        std::atomic<std::uint32_t> written { 0 };                     // grows with every sample
        std::atomic<float> ring[kSize] {};
        void push (const float* l, const float* r, int n) noexcept    // audio thread: no lock, no allocation, the signal is only read
        {
            if (! wanted.load (std::memory_order_relaxed)) return;
            std::uint32_t w = written.load (std::memory_order_relaxed);
            for (int i = n > (int) kSize ? n - (int) kSize : 0; i < n; ++i, ++w) ring[w & (kSize - 1)].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
            written.store (w, std::memory_order_release);
        }
    } uiSpectrum;
    // The tone under the scrub slider of the import overlay: one cycle at kHz, only while the slider is held, on top of the finished output. Gain and phase run per sample, so block sizes do not matter.
    struct Audition
    {
        static constexpr int kSize = 2048;
        static constexpr double kHz = 110.0;
        std::atomic<bool> held { false };
        std::atomic<float> wave[kSize] {};                            // the window writes it band limited; a change while it sounds is heard at once
        float gain = 0.0f; double phase = 0.0;                        // audio thread
        void reset() noexcept { gain = 0.0f; phase = 0.0; }
        void add (float* l, float* r, int n, double sr) noexcept      // audio thread: no lock, no allocation
        {
            const bool on = held.load (std::memory_order_relaxed);
            if (! on && gain <= 0.0f) { phase = 0.0; return; }
            const float step = (float) (1.0 / (0.005 * sr));
            for (int i = 0; i < n; ++i)
            {
                gain = on ? (gain + step < 1.0f ? gain + step : 1.0f) : (gain - step > 0.0f ? gain - step : 0.0f);
                const int a = (int) phase & (kSize - 1); const float m = (float) (phase - std::floor (phase));
                const float u = wave[a].load (std::memory_order_relaxed), v = wave[(a + 1) & (kSize - 1)].load (std::memory_order_relaxed);
                const float y = 0.25f * gain * (u + (v - u) * m);
                l[i] += y; if (r != l) r[i] += y;
                phase += kHz * kSize / sr; if (phase >= kSize) phase -= kSize;
            }
        }
    } uiAudition;
    static void pushAtomicMax (std::atomic<float>& dst, float v) noexcept
    {
        if (v > dst.load (std::memory_order_relaxed)) dst.store (v, std::memory_order_relaxed);
    }
    // The wave of oscillator 1 for the window: a copy of its own, so that the window never reads a table that is being rebuilt.
    static constexpr int kDisplayPoints = 161;
    wts::CurveShape drawnCurve (int c) const noexcept { wts::CurveShape s; readCurve (c, s); return s; }      // curve 1 or 2 of the page "Bewegung"
    std::uint32_t displayTableVersion() const noexcept { return uiTableVersion.load (std::memory_order_acquire); }      // grows when a new table is ready
    void copyDisplayTable (std::vector<float>& points, int& frames, int osc = 0, float morph = 0.0f) const;                                        // frames x kDisplayPoints, message thread
    std::atomic<double> uiPpq { 0.0 };             // position (quarter notes) at the end of the last block
    std::atomic<float> uiBuild { 0.0f };           // effective build-up (follows the automatic ramp)
    wts::GenSettings currentGenSettings() const;   // from the parameters
    // Writes the melody that is playing now as a .mid file (same notes as the sequencer: swing, slides, accents, bass, chords; current build-up, or the whole automatic ramp) and returns it. Message thread only.
    juce::File writeMidiExport() const;
    const wts::GenPattern& displayPatternRef() const noexcept {
#if WTSYNTH_FX
        static const wts::GenPattern empty; return empty;
#else
        return displayPattern;
#endif
    }   // message thread only
    wts::GenSettings displaySettings() const noexcept {
#if WTSYNTH_FX
        return {};
#else
        return genSettings;
#endif
    }
    // Section "Spiel": what belongs to it and is no parameter (Source/ProcessorPlay.cpp). Message thread
    // What modulates one point of a drawn curve: a source and a depth for x, y and bend. It stands at the index of its point and moves with it (insert, remove); `id` stays with the point for good.
    struct PointBinding
    {
        static constexpr int kFull = 10000;      // depth 1: whole numbers, so that a saved project gives the same bits back
        uint32_t id = 0; std::array<int, 3> src {}, depth {};
        bool bound (int axis) const noexcept { return src[(size_t) axis] > 0; }
        bool any() const noexcept { return bound (0) || bound (1) || bound (2); }
        float depthOf (int axis) const noexcept { return (float) depth[(size_t) axis] / (float) kFull; }
        bool operator== (const PointBinding&) const = default;
    };
    using CurveBindings = std::array<std::array<PointBinding, wts::kCurvePoints>, 2>;
    struct Play
    {
        CurveBindings points;
        std::array<wts::ArpPattern, wts::kNumArpOwn> arp; std::array<std::optional<wts::GenSettings>, wts::MelodyPlaces::kPlaces> melodies; std::array<juce::String, wts::kNumNewMacros> macroNames; wts::tuning::Scale scale;
        bool operator== (const Play&) const = default;
    };
    const Play& playState() const noexcept { return play; } wts::GenSettings shownMelody() const;      // the melody that plays: of the chosen place, or of the knobs
    void changePlay (const std::function<void (Play&)>&);      // one step for undo
    int arpToDraw();                                           // the own pattern to draw in, -1 = all four are taken
    // Point modulation (curve 0 or 1, point from 0, axis wts::moves::PointAxis). Each is one step for undo, none of them touches the matrix.
    const PointBinding& pointBinding (int curve, int point) const noexcept { return play.points[(size_t) curve][(size_t) point]; }
    bool bindPoint (int curve, int point, int axis, int source, float depth);      // false: all kMaxPointMods places are taken
    void unbindPoint (int curve, int point, int axis);
    void pointInserted (int curve, int at);                    // the point at `at` is new: what stood there and behind moves up
    void pointRemoved (int curve, int at);                     // what was bound to the point goes with it
    int pointBindings() const noexcept;
    void dropPointBindings();      // a sound that resets the curves takes their bindings along
    std::shared_ptr<void> beginEdit() { return std::make_shared<Edit> (*this); }      // as long as it is held, everything is one step for undo: a drawing with the mouse
    void takeScale (const wts::tuning::Scale&);                // an own tuning, which plays from now on
    void melodyToKnobs();                                      // the melody of the chosen place goes back into the knobs, the place stays as it is
    std::atomic<int> uiArpStep { -1 }, uiMelodyPlace { 0 };    // what is playing right now
    std::array<std::atomic<float>, wts::SynthEngine::kNumMore> uiMore {};      // where chaos, LFO 4 to 6 and the path are

    // Second engine: two sound slots (0 = A, 1 = B). A slot holds a sound of the library file (only its id is saved) or an own recording (saved completely with the project).
    // All of it on the message thread or, for a state restore, a host thread; never the audio thread.
    struct SoundSlot { juce::String key, name; wts::SoundPtr sound; bool oldAttack = false; wts::OriginalsPtr takes; std::vector<float> cuts; bool empty() const { return key.isEmpty(); } bool missing() const { return key.isNotEmpty() && sound == nullptr; } };
    struct Recording { juce::String key, name, packed; wts::SoundPtr sound; bool oldAttack = false; wts::OriginalsPtr takes; };        // packed: exactly what goes into the project. oldAttack: analysed before kAnalysisVersion 2, its attack can click
    static constexpr int kAnalysisVersion = 2;                                          // saved with every recording; 2 = attack residual without seams
    static constexpr int kMaxRecordings = 4, kMaxPacked = 12 << 20;                    // as many recordings as a project keeps; the oldest one that no slot uses makes room
    SoundSlot soundSlot (int s) const { const std::lock_guard<std::recursive_mutex> only (buildMutex); return slots[(size_t) s]; }
    std::vector<Recording> recordings() const {
#if WTSYNTH_FX
        return {};
#else
        const std::lock_guard<std::recursive_mutex> only (buildMutex); return own;
#endif
    }
    void chooseSound (int slot, const juce::String& key);                               // key of a library sound or a recording, empty = none
    void pickSound (int slot, const juce::String& key);                                 // the same as one step of undo, and makes sure that something of it is heard
    void rollPair();                                                                    // two sounds of the library, half way between them
    void addRecording (int slot, const juce::String& name, wts::SoundPtr, wts::OriginalsPtr = {});
    // Source "Körner" (Hybrid 2): the sounds themselves, worked out in the background. Own recordings keep their original (16 bit, kMaxPacked for all of them together); without one the model is read.
    // cuts of a slot: beginnings of its slices as parts of the length, moved by hand; empty = where the sound strikes.
    bool keepsOriginals() const noexcept {
#if WTSYNTH_FX
        return false;
#else
        return keepOriginals.load();
#endif
    }
    void setKeepOriginals (bool);      // off: recordings that are loaded from now on, and the project, go without
    juce::File writeSliceExport() const;                                                 // the slices in their order as a MIDI file, message thread
    std::atomic<bool> uiWantsRaw { false };                                              // the page "Körner" is open: its picture needs the sounds even at level zero
    bool rawBusy() const {
#if WTSYNTH_FX
        return false;
#else
        return rawMaker.busy();
#endif
    }
    std::shared_ptr<const wts::korn::RawSound> rawSound (int slot) const;                // message thread: what the engine plays now, nullptr = none or not ready yet
    std::vector<float> sliceCuts (int slot) const;                                       // the beginnings that count now (by hand or found)
    void setSliceCuts (int slot, std::vector<float>);                                    // sorted, between 0 and 1, at most korn::kMaxStrikes; empty = found ones. One step of undo
    int kornPlaces (int slot, float* at, float* loud, int most) const noexcept
    {
#if WTSYNTH_FX
        juce::ignoreUnused (slot, at, loud, most); return 0;
#else
        if (slot < 0 || slot >= 2 || most <= 0) return 0;
        const int n = std::min (most, kornSnap.count[slot].load (std::memory_order_acquire));
        for (int i = 0; i < n; ++i) { at[i] = kornSnap.pos[slot][i].load (std::memory_order_relaxed); loud[i] = kornSnap.lvl[slot][i].load (std::memory_order_relaxed); }
        return n;
#endif
    }      // for the picture only
    int activeGrains() const noexcept {
#if WTSYNTH_FX
        return 0;
#else
        return engine.activeGrains();
#endif
    }                  // for tests, between two blocks
    // Own wavetables (Hybrid 2, Source/ProcessorTables.cpp). Places 0 to 3 belong to the user, the last one to the preset. Worked out in the background: until then the place keeps what it had.
    static constexpr int kOwnPlaces = wts::kNumOwnTables, kPresetPlace = kOwnPlaces - 1;
    struct OwnPlace { wts::own::OwnTablePtr table; juce::String source, next; wts::own::TableWork work; };      // next: what it waits for, empty = nothing
    bool ownTablePlays (int osc) const noexcept { return (ownMask.load() & (1 << osc)) != 0; } OwnPlace ownPlace (int) const; bool tablesBusy() const; juce::String takeTableProblem();       // message thread
    bool ownTableFromSound (int place, int slot, bool original = false); bool ownTableFromFormula (int place, const juce::String& text, juce::String& error, int& at, int chosen = 0); void ownTableFromFile (int place, const juce::File&); bool saveOwnTable (int place, const juce::File&); void freezeSound (int place); void clearOwnTable (int place);      // each one step of undo
    void ownTableImported (int place, wts::own::OwnTablePtr ready) { if (ready != nullptr) fillPlace (place, std::move (ready), nullptr); }      // from the import overlay: one step of undo
    void ownTableFromBars (int place, std::vector<wts::own::Bars> keys, const juce::String& name = {}); std::vector<wts::own::Bars> barsOfOscillator (int osc, int keys) const;
    void loadRecording (const juce::Array<juce::File>&, int slot);                      // analysis in the background; the result arrives through soundPoll()
    void cancelLoading() {
#if ! WTSYNTH_FX
        loader.cancel();
#endif
    }
    bool loadingSound() const noexcept {
#if WTSYNTH_FX
        return false;
#else
        return loader.busy();
#endif
    }
    float loadingProgress() const noexcept {
#if WTSYNTH_FX
        return 0.0f;
#else
        return loader.progress();
#endif
    }
    void soundPoll();                                                                   // message thread (timer): takes a finished analysis
    juce::String soundMessage; bool soundTrouble = false;                               // message thread: what the last load or choice has to tell
    wts::SoundLibrary& library() { return *lib; }
    static constexpr int kNumSoundParams = 17; static const char* soundParamId (int k) { return kCoreIds[cSpcLevel + k]; }
    static constexpr int kNumStarts = 6; static const char* startName (int);
    void applyStart (int);                                                              // Natuerlich, Bass, Lead, Flaeche, Glas, Hauch: the whole sound around the loaded recording (one step of undo)
    wts::MonoListen mono;                                                                // "Mono" in the header: only for listening, never saved
    std::atomic<float> uiSoundSec { -1.0f };                                            // where the newest note is in the recording (seconds), -1 = none

    void loadEffects (const wts::FxSet&); wts::FxSet currentEffects() const;           // effect templates (Source/FxTemplates.h), message thread

    // "Eigener Raum" (docs/Effekte-2-Plan.md section 6): a sound of the library, or one or two recorded claps. Message thread (a project: the host's thread), never the audio thread.
    struct Room { juce::String key; wts::SoundPtr sound; bool noise = false; wts::RoomTakePtr take[2]; juce::String takeName[2]; bool missing() const { return key == "own" ? take[0] == nullptr && take[1] == nullptr : key.isNotEmpty() && sound == nullptr; } };      // key: empty = none, "own" = the recordings
    static constexpr const char* kRoomStartSound = "meerestrommel";
    Room room() const { const std::lock_guard<std::mutex> only (roomLock); return rm; }
    void chooseRoomSound (const juce::String& key);                                     // one step of undo
    void setRoomTake (int side, const juce::String& name, wts::RoomTakePtr);            // one step of undo, nullptr removes; the length becomes the reverberation time found
    void loadRoomFile (const juce::File&, int side);                                    // read and checked in the background, arrives through roomPoll()
    bool loadingRoom() const noexcept { return roomLoader.busy(); }
    void roomPoll();                                                                    // message thread (timer): takes a finished file
    void waitForRoom();                                                                 // tests: the file is read and the response of the current settings lies ready
    bool roomBusy() const { return roomBuilder.busy(); }                                // the response is still being worked out
    double roomSeconds() const { return roomBuilder.seconds(); }                        // how long the response really rings
    juce::String roomMessage; bool roomTrouble = false;                                 // message thread: what the last load has to tell

    // Paket 4: factory programs (after the three legacy ones), sound dice with locks and a 5-step undo (message thread only)
    // drawn data of the two curves and the step modulator: one parameter per point value
    static constexpr int kCurveData = 3 * wts::kCurvePoints - 3, kNumMoveData = 2 * kCurveData + wts::kMaxSteps;
    static juce::String moveDataId (int k);
    int stepsLength() const noexcept { const int f = followN.load(); return f > 0 ? f : (int) pCore[cStepN]->load(); }        // what the step modulator plays now (editor)
    float stepsValue (int i) const noexcept { return followN.load() > 0 ? followV[i].load() : pMove[2 * kCurveData + i]->load(); }
    int followMelodyLength() const noexcept {
#if WTSYNTH_FX
        return 0;
#else
        return followN.load() > 0 ? followPattern.len : 0;
#endif
    }                              // message thread; 0 = own steps
    static constexpr int kLegacyPrograms = 3, kUndoDepth = 100;
    int programCategory (int program) const;                 // index into wts::kPresetCategories, -1 = none
    void diceMutate();                                       // small random steps (docs/Sound-Plan.md: weight 0.10 .. 0.25 of each range)
    void diceSmart();                                        // archetype first, then weighted distributions around it
    // Undo and redo (Source/ProcessorHistory.cpp): everything changed by hand in the window, dice, sounds, effects, room, preset choice. Message thread.
    bool undo(); bool redo();                                // false when there is nothing to take back / bring again
    int  undoDepth() const noexcept; int redoDepth() const noexcept;
    void commitEdit (bool dragged = false);                                       // closes the step in the making (mouse released, timer)
    void clickedWithoutMoving (juce::RangedAudioParameter&);      // what the value did meanwhile was not the hand
    void endEdits();                                         // the window closes: whatever gesture was open ends here
    void chooseProgram (int);                                // a preset chosen in the window: one step
    double undoMergeMs = 450.0;                              // the same single control again within this time stays one step (tests: 0)
    bool diceUndo() { return undo(); } int diceUndoDepth() const noexcept { return undoDepth(); }
    int  diceLocks() const noexcept { return diceLockMask.load(); }
    void setDiceLocks (int mask) noexcept { diceLockMask.store (mask & 31); }
    int  diceArchetype = -1;                                 // index into kFactoryPresets of the last Smart-Dice archetype (diagnostics, measurement)
    int  diceTarget() const noexcept { return diceTargetCls.load(); }                 // 0 = auto (class of the current preset), 1.. = Bass, Lead, Pad, Spacey, Arp, Keys, FX
    void setDiceTarget (int t) noexcept { diceTargetCls.store (std::max (0, std::min ((int) wts::dice::kNumCls, t))); }
    // Level after the dice: renders the rolled sound offline (own processor at 48 kHz, ~0.2-0.6 s, up to ~3 s with a slow attack) and sets `out_trim` only, so that it
    // sits at the reference of the factory presets (wts::loud::kRefLu at master -6 dB) inside the same peak caps. Locked groups are respected by
    // measuring the final parameter set; no sound parameter is touched. `diceLevel` = false: the dice keeps the trim of its archetype (old behaviour).
    bool diceLevel = true;
    // false: the roll measures on the calling thread and returns levelled (tests, measuring bench). true (set by the editor): the roll returns at once,
    // a worker thread measures, and the message thread applies `out_trim` later (timer). A result is dropped when the sound was replaced meanwhile
    // (new roll, undo, program change, state load) or when something else moved `out_trim`.
    bool diceLevelInBackground = false;
    bool diceLevelPending() const noexcept {
#if WTSYNTH_FX
        return false;
#else
        return levelJob && levelGeneration.load() == levelJobGeneration;
#endif
    }
    void diceLevelPoll();                                    // message thread: applies a finished background result (the processor's timer calls it)
    struct DiceLevelInfo { bool ran = false, peakCapped = false, clamped = false, silent = false; double lu0 = -200, peak0 = -200, chordPeak0 = -200, trim = 0, ms = 0, createMs = 0; int note = 0; bool chord = false; };
    DiceLevelInfo diceLevelInfo;                             // result of the last re-level (diagnostics, measurement)
    void diceSeed (uint32_t seed) noexcept { diceRngCounter = seed; }   // tests: reproducible rolls (the editor seeds from the clock)

private:
    void serveKorn (bool now); bool kornWanted() const noexcept;      // under buildMutex. now: the sounds lie ready when this returns
    void setSlots (const std::array<SoundSlot, 2>&); void syncSounds (bool wait);     // syncSounds: hands changed sounds to the engine, under buildMutex
    SoundSlot slotFor (const juce::String& key, const juce::String& name = {});
    juce::SharedResourcePointer<wts::SoundLibrary> lib;
    std::array<SoundSlot, 2> slots; std::array<wts::SoundPtr, 2> slotsBuilt;
#if ! WTSYNTH_FX
    wts::SoundLoader loader;
    std::vector<Recording> own;
    std::array<OwnPlace, kOwnPlaces> places; juce::SharedResourcePointer<wts::own::TableStore> tableStore; wts::own::TableMaker tableMaker; wts::own::Maker<const std::string> tableSaver; std::string savingTable; wts::own::SetMaker setMaker; std::array<bool, 3> setAwaited {}; juce::String tableProblem;      // under buildMutex
    wts::RawMaker rawMaker; std::array<wts::RawStore::Job, 2> rawGiven; std::array<std::vector<float>, 2> cutsGiven; std::atomic<bool> keepOriginals { true };
#endif
    void fillPlace (int, wts::own::OwnTablePtr ready, wts::own::TableWork); void serveTables (bool now); void setPresetTable (const char* source); void finishSaving(); void setPlaces (const std::array<OwnPlace, kOwnPlaces>&); wts::own::OwnTablePtr ownTableOf (int osc) const;
    void writeTables (juce::ValueTree& extra) const; void readTables (const juce::ValueTree& extra, bool keepOthers = false); static void buildListTable (int index, wts::WavetableSet&); static int numListTables();      // index as in the choice "Wavetable", from 1 on
    void applyFactory (int index);
    void diceRelevel (int category, int cls);
    DiceLevelInfo measureLevel (bool high, bool chord, double aSlow);     // renders the probe (worker or message thread); ran = false when cancelled
    void applyLevel (const DiceLevelInfo&);                                  // message thread
    void invalidateRelevel() noexcept {
#if ! WTSYNTH_FX
        ++levelGeneration; levelCancel.store (true);
#endif
    }     // any thread
#if ! WTSYNTH_FX
    void stopLevelThread() { levelCancel.store (true); if (levelThread.joinable()) levelThread.join(); levelJob = false; }   // message thread
    std::unique_ptr<WTSynthProcessor> levelProbe;            // created on first use (message thread); rendered by one thread at a time
    std::thread levelThread;
    std::atomic<bool> levelCancel { false }, levelDone { false };
    std::atomic<uint32_t> levelGeneration { 0 };
    uint32_t levelJobGeneration = 0;
    float levelJobTrim = 0.0f;                               // out_trim (normalised) when the job started
    bool levelJob = false;                                   // a background job was started and not yet collected
    int levelJobCategory = -1, levelJobClass = -1;
    DiceLevelInfo levelResult;                               // written by the worker before levelDone
#endif
    struct UndoLevel { bool pending = false; int category = -1, cls = -1; };      // a roll taken back or brought again while its level was still being measured is measured again
    struct Change { int index; float before, after, plainBefore, plainAfter; };      // a parameter: normalised, and what a float parameter holds itself
    struct Side { std::array<SoundSlot, 2> slots;
#if ! WTSYNTH_FX
        std::array<OwnPlace, kOwnPlaces> places;
#endif
        Play play; Room room; int program = 0, category = -1, cls = -1; UndoLevel level; int ab = 0; juce::String ownName; };      // what is not a parameter
    struct Snapshot { Side side; std::vector<std::pair<float, float>> values; };          // one side of A/B: every parameter, normalised and plain
    std::unique_ptr<Snapshot> capture() const;
    std::array<std::unique_ptr<Snapshot>, 2> abSlots; int abNow = 0;
    juce::String userName; std::atomic<bool> userShown { false };          // userName: message thread only; a host may change the program from another one
    juce::ValueTree makeState(); void readSlots (const juce::ValueTree& extra, std::array<SoundSlot, 2>&, const std::vector<Recording>&); void readRoom (const juce::ValueTree& extra);
    std::vector<Recording> readRecordings (const juce::ValueTree& extra) const;
    struct Step { std::vector<Change> changes; Side before, after; bool replaced = false, dragged = false; double time = 0.0; };      // replaced: dice, sound, effects, room, preset: a level still being measured is dropped
    struct Gestures final : juce::AudioProcessorParameter::Listener
    {
        explicit Gestures (WTSynthProcessor& a) : p (a) {}
        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int index, bool starting) override;
        WTSynthProcessor& p;
    };
    struct Mute { WTSynthProcessor& p; explicit Mute (WTSynthProcessor& a) : p (a) { ++p.muted; } ~Mute() { --p.muted; } JUCE_DECLARE_NON_COPYABLE (Mute) };          // nothing in here is recorded
    struct Edit { WTSynthProcessor& p; explicit Edit (WTSynthProcessor&); ~Edit(); JUCE_DECLARE_NON_COPYABLE (Edit) };                                              // all of it is one step
    void makeRoomForRecording(); float plainOf (int index) const; void watchGestures(); void openEdit(); void touch (int index); void markReplaced(); void levelled (float outTrim);
    Side look() const; void forgetIfReplaced(); bool changedSomething (const Step&, const Side&) const; void applyStep (const Step&, bool back);
    Gestures gestures { *this }; std::unique_ptr<Step> pending; std::deque<std::unique_ptr<Step>> undoSteps, redoSteps;
    int editDepth = 0, muted = 0, outTrimIndex = -1; std::vector<int> openGestures; bool applying = false;      // openGestures: parameters whose gesture is running
    std::atomic<std::uint32_t> historyEpoch { 0 }; std::uint32_t historySeen = 0;          // a loaded project empties the history
    void readDiceValues (wts::dice::Values&) const;
    void writeDiceValues (const wts::dice::Values&, const wts::dice::Values* before);
    std::atomic<int> diceLockMask { 0 }, diceTargetCls { 0 };
    int diceClass = -1;                                      // class of the sound being edited (set by presets and Smart Dice)
    int effectiveDiceLocks() const noexcept { return diceLockMask.load() | (pArpOn != nullptr && pArpOn->load() < 0.5f ? wts::dice::kLockArp : 0); }
    int diceCategory = -1; uint32_t diceRngCounter = 0;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override
    {
        if constexpr (! wts::kFxEdition) { regenerateIfNeeded(); diceLevelPoll(); soundPoll(); }
        roomPoll(); serveEffects (wts::RoomBuilder::When::later);
        if (openGestures.empty() && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) commitEdit();      // wheel, typed value
    }
    void regenerateIfNeeded (bool wait = false); void setPlain (const char* id, float plain);
    wts::Params readParams() const noexcept; void readClassic (wts::FxClassic&) const noexcept;
    static BusesProperties buses(); std::atomic<float> absent { 0.0f };      // absent: what a parameter reads that this plug-in does not have (WT Synth FX)
#if WTSYNTH_FX
    wts::OnsetFinder onsets; wts::InputChord inputChord; wts::BypassLine bypassLine; std::vector<float> mirror; float wayGain[2] {}, waySlide = 0.001f;      // Source/ProcessorInput.cpp
    void prepareInput (double sr); void resetInput() noexcept; void runInput (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
public:
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
private:
#endif

#if ! WTSYNTH_FX
    wts::SynthEngine engine;
    struct KornSnap { std::atomic<int> count[2] {}; std::atomic<float> pos[2][24] {}, lvl[2][24] {}; } kornSnap;
#endif
    std::atomic<int> fxLoads { 0 };              // see FxChain::process: odd while a whole set of effects is being written
    std::mutex fxLoadMutex; int fxLoadDepth = 0;
    struct FxLoad
    {
        WTSynthProcessor& p; bool on;
        FxLoad (WTSynthProcessor& a, bool b) : p (a), on (b)
        {
            if (on) { const std::lock_guard<std::mutex> l (p.fxLoadMutex); if (p.fxLoadDepth++ == 0) p.fxLoads.fetch_add (1, std::memory_order_acq_rel); }
        }
        ~FxLoad()
        {
            p.serveEffects (p.isNonRealtime() ? wts::RoomBuilder::When::now : wts::RoomBuilder::When::quick);
            if (on) { const std::lock_guard<std::mutex> l (p.fxLoadMutex); if (--p.fxLoadDepth == 0) p.fxLoads.fetch_add (1, std::memory_order_acq_rel); }
        }
        JUCE_DECLARE_NON_COPYABLE (FxLoad)
    };
    wts::FxChain fx;                            // distortion, echo, space, hall and the newer effects, in any order
    std::atomic<float>* pFx[wts::kNumFxValues] {};
#if ! WTSYNTH_FX
    std::vector<float> fxModBuf[wts::kNumFxMod];
    std::vector<float> subBuf;                  // sized in prepareToPlay
    std::vector<float> melodyL, melodyR;
#endif
    static bool staysOnPresetChange (const juce::String& id) { return id.startsWith ("gen_") || id == "fx_hall2_presets" || id == "play_scale"; }     // not part of a sound: presets, dice and undo leave it alone
    bool wasPlaying = false, cutKept = false;
    std::mutex fxMemory; bool fxReady = false; void serveEffects (wts::RoomBuilder::When);                  // memory that only some effects need, and the response of the room; message thread
    Room roomFor (const juce::String& key) const; void setRoom (const Room&); wts::RoomRequest roomRequest (const float* v); float roomHz (bool noise);
    Room rm; mutable std::mutex roomLock; wts::RoomLoader roomLoader; wts::RoomBuilder roomBuilder { fx.roomBox() };      // roomBuilder behind fx: it hands over to it
    std::atomic<double> hostBar { 4.0 }; int roomBeatSamples = 0; wts::GenSettings roomRootFor; int roomRoot = -1;
    double nextPpq = -1.0e9; bool jumped (double ppq, double bpm, int n) const noexcept; void setMelodyEcho() noexcept;
    wts::ChordEvent chordEvents[64]; int noteStarts[128], noteOffs[32]; wts::BodyTables bodyTables;
    std::atomic<float>* pSpread = nullptr; std::atomic<float>* pPitchAmt = nullptr; std::atomic<float>* pPitchMs = nullptr; std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pAccent = nullptr; std::atomic<float>* pSubLevel = nullptr; std::atomic<float>* pSubWave = nullptr; std::atomic<float>* pSubOct = nullptr; std::atomic<float>* pSubBypass = nullptr;
    std::atomic<float>* pLfoDest = nullptr; std::atomic<float>* pLfoShape = nullptr; std::atomic<float>* pLfoRate = nullptr; std::atomic<float>* pLfoSync = nullptr; std::atomic<float>* pLfoDepth = nullptr;
    std::atomic<double> hostBpm { 120.0 };                  // written by the audio thread, also read for the length of the tail
    float echoTimeSeconds() const noexcept;
    std::atomic<float>* pDriveMode = nullptr; std::atomic<float>* pEchoMix = nullptr; std::atomic<float>* pEchoSync = nullptr;
    std::atomic<float>* pEchoTime = nullptr; std::atomic<float>* pEchoFb = nullptr; std::atomic<float>* pEchoLp = nullptr; std::atomic<float>* pEchoHp = nullptr;
    juce::SmoothedValue<float> masterGain, trimGain;
    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pWtPos  = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pCutoff = nullptr;
    std::atomic<float>* pRes = nullptr;
    std::atomic<float>* pEnvAmt = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pVoiceMode = nullptr; std::atomic<float>* pGlide = nullptr; std::atomic<float>* pUnison = nullptr; std::atomic<float>* pDetune = nullptr;
    int currentProgram = 0;
    // Melody generator (Stage 3b): pattern made on the message thread, played by the sequencer in the audio thread.
    Play play; void setPlay (const Play&); void writePlay (juce::ValueTree& extra) const; void readPlay (const juce::ValueTree& extra); Play parsePlay (const juce::ValueTree& extra) const;
#if ! WTSYNTH_FX
    wts::PatternExchange patternExchange; std::unique_ptr<wts::PlaceExchange> melodyPlaces = std::make_unique<wts::PlaceExchange>(); bool melodiesGiven = false;
    std::array<wts::SharedArpPattern, wts::kNumArpOwn> arpOwn;
    wts::Sequencer sequencer;
    juce::MidiBuffer seqMidi, arpMidi, scaleMidi; wts::Arpeggiator arp; wts::PlayScale playScale; const juce::MidiBuffer* playInScale (const juce::MidiBuffer&) noexcept;
    bool sequencerActive = false;
    wts::GenSettings genSettings, knobSettings; bool genValid = false;   // message thread only: what the published pattern was made from
    wts::GenPattern displayPattern;                        // message thread only: copy for the editor
    double ownPpq = 0.0;                                   // own clock (audio thread), quarter notes
#endif
    std::atomic<float> *pArpOn = nullptr, *pArpMode = nullptr, *pArpRate = nullptr, *pArpGate = nullptr, *pArpSwing = nullptr, *pArpOct = nullptr, *pArpLatch = nullptr;
    std::atomic<float>* pGenOn = nullptr; std::atomic<float>* pGenProf = nullptr; std::atomic<float>* pGenBuild = nullptr;
    std::atomic<float>* pGenRs = nullptr; std::atomic<float>* pGenTs = nullptr;
    std::atomic<float>* pGenRoot = nullptr; std::atomic<float>* pGenScale = nullptr; std::atomic<float>* pGenLen = nullptr; std::atomic<float>* pGenSource = nullptr;
    std::atomic<float>* pGenReading = nullptr; std::atomic<float>* pGenOffset = nullptr; std::atomic<float>* pGenAuto = nullptr;
    std::atomic<float>* pXoverHz = nullptr; std::atomic<float>* pXoverDry = nullptr; std::atomic<float>* pSubPhase = nullptr; std::atomic<float>* pFundRem = nullptr;
    std::atomic<float>* pDistAa = nullptr; std::atomic<float>* pDistBias = nullptr; std::atomic<float>* pDistFb = nullptr; std::atomic<float>* pDistComp = nullptr;
    std::atomic<float>* pOscOs = nullptr; std::atomic<float>* pOutTrim = nullptr; std::atomic<float>* pEchoDuck = nullptr; std::atomic<float>* pLimiter = nullptr; std::atomic<float>* pWtTable = nullptr; std::atomic<float>* pBendRange = nullptr; std::atomic<float>* pSideMono = nullptr; std::atomic<float>* pAttackCurve = nullptr; std::atomic<float>* pVelAmp = nullptr; std::atomic<float>* pLfo2Voice = nullptr;
    std::atomic<float>* pLfo1Delay = nullptr; std::atomic<float>* pLfo1Fade = nullptr; std::atomic<float>* pLfo2Delay = nullptr; std::atomic<float>* pLfo2Fade = nullptr;
    std::atomic<float>* pLfo1Oneshot = nullptr; std::atomic<float>* pLfo1Phase = nullptr; std::atomic<float>* pLfo1Uni = nullptr; std::atomic<float>* pLfo2Sync = nullptr;
    std::atomic<float>* pMonoPrio = nullptr; std::atomic<float>* pGlideMode = nullptr; std::atomic<float>* pGlideFingered = nullptr; std::atomic<float>* pPolyGlide = nullptr;
    std::atomic<float>* pNoiseLevel = nullptr; std::atomic<float>* pNoiseColor = nullptr; std::atomic<float>* pNoiseHp = nullptr; std::atomic<float>* pClickPre = nullptr;
    std::atomic<float>* pNoisePost = nullptr;
    // parameters of the core rebuild: one table for caching, for the reset by the legacy programs and for Smart Dice (order = enum)
    enum CoreParam { cSvfResComp, cOsc2Level, cOsc2Table, cOsc2Pos, cOsc2Semi, cOsc2Fine, cOsc2Phase, cOsc2Pw, cOsc2Route, cFltEnvFine, cFltAttackCurve, cEnvDecayShape, cPhaseMode, cPhaseAngle, cTimbreDrift, cTimbreRate, cOsc2Unison, cOsc2Detune, cOsc2Spread, cOsc2Pan, cVoiceWidth, cVoiceSpread, cOsc3Level, cOsc3Table, cOsc3Pos, cOsc3Semi, cOsc3Fine, cOsc3Route, cPmEnvAmt, cPmEnvA, cPmEnvD,
        cLfo3Shape, cLfo3Rate, cLfo3Sync, cLfo3Mode, cLfo3Phase, cLfo3Fade, cEnv3A, cEnv3D, cEnv3S, cEnv3R, cEnv4A, cEnv4D, cEnv4S, cEnv4R,
        cCurve1Sync, cCurve1Rate, cCurve1Mode, cCurve1Loop, cCurve1N, cCurve2Sync, cCurve2Rate, cCurve2Mode, cCurve2Loop, cCurve2N,
        cStepRate, cStepN, cStepSmooth, cStepSwing, cStepMode, cStepFollow,
        cOsc1Level, cSpcLevel, cSpcSemi, cSpcFine, cSpcPos, cSpcTempo, cSpcTone, cSpcFormant, cSpcTrack, cSpcNature, cSpcWidth, cSpcStretch, cSpcEvenOdd, cSpcTilt, cSpcMorph, cSpcRoute, cSpcModel, cSpcSaving, kNumCoreParams };
    static constexpr const char* kCoreIds[kNumCoreParams] = { "svf_res_comp", "osc2_level", "osc2_table", "osc2_pos", "osc2_semi", "osc2_fine", "osc2_phase", "osc2_pw", "osc2_route",
        "flt_env_fine", "flt_attack_curve", "env_decay_shape", "phase_mode", "phase_angle", "timbre_drift", "timbre_rate", "osc2_unison", "osc2_detune", "osc2_spread", "osc2_pan", "voice_width", "voice_spread",
        "osc3_level", "osc3_table", "osc3_pos", "osc3_semi", "osc3_fine", "osc3_route", "pm_env_amt", "pm_env_a", "pm_env_d",
        "lfo3_shape", "lfo3_rate", "lfo3_sync", "lfo3_mode", "lfo3_phase", "lfo3_fade", "env3_a", "env3_d", "env3_s", "env3_r", "env4_a", "env4_d", "env4_s", "env4_r",
        "curve1_sync", "curve1_rate", "curve1_mode", "curve1_loop", "curve1_n", "curve2_sync", "curve2_rate", "curve2_mode", "curve2_loop", "curve2_n",
        "step_rate", "step_n", "step_smooth", "step_swing", "step_mode", "step_follow",
        "osc1_level", "spc_level", "spc_semi", "spc_fine", "spc_pos", "spc_tempo", "spc_tone", "spc_formant", "spc_track", "spc_nature", "spc_width", "spc_stretch", "spc_evenodd", "spc_tilt", "spc_morph", "spc_route", "spc_model", "spc_saving" };
    std::atomic<float>* pCore[kNumCoreParams] {};
    std::atomic<float>* pHybrid[wts::kNumHyParams] {};
    std::atomic<float>* pKorn[wts::kNumKoParams] {};
    std::atomic<float>* pPlay[wts::kNumPlParams] {};
    std::atomic<float>* pCore2[wts::kNumC5Params] {}; std::atomic<float>* pCore3[wts::kNumC6Params] {}; std::atomic<float>* pMorph[wts::kNumPzParams] {};
    std::atomic<float>* pMove[kNumMoveData] {};                // drawn curves and steps
    void readMovement (wts::Params&) const noexcept; void readCurve (int, wts::CurveShape&) const noexcept; float envTimes (double bpm) const noexcept;
    void syncMoves();
    void updateFollow();                                       // under buildMutex, never the audio thread
    std::atomic<float> followV[wts::kMaxSteps] {}; std::atomic<int> followN { 0 };
#if ! WTSYNTH_FX
    wts::moves::Drawing lineBuilt; wts::tuning::Scale scaleBuilt; int scaleRoot = 0; wts::own::OwnTablePtr lfoBuilt[wts::kNumLfoTables];      // under buildMutex: what the engine has of the own line and the own LFO shapes
    wts::GenSettings followSettings; wts::GenPattern followPattern; bool followValid = false;
#endif
    std::atomic<float>* pDriftMode = nullptr; std::atomic<float>* pVoiceVar = nullptr;
    std::atomic<float>* pLadderComp = nullptr; std::atomic<float>* pPreSat = nullptr;
    std::atomic<float> *pWarp = nullptr, *pPmDepth = nullptr, *pPmRatio = nullptr, *pSync = nullptr, *pRing = nullptr, *pRingRatio = nullptr, *pClick = nullptr, *pClickMs = nullptr, *pClickCol = nullptr, *pUniShape = nullptr, *pUniRand = nullptr, *pUniWt = nullptr, *pDrift = nullptr, *pVar = nullptr, *pF2Type = nullptr, *pF2Hz = nullptr, *pF2Res = nullptr, *pF2Drive = nullptr, *pF2Env = nullptr, *pF2Key = nullptr, *pF2Acc = nullptr, *pChorusMode = nullptr, *pChorusMix = nullptr, *pDisp = nullptr;
    struct Built { int index = 0; wts::own::OwnTablePtr own; bool operator== (const Built&) const = default; };      // what lies in the engine: a table of the list, or an own one
    std::atomic<int> ownMask { 0 };      // bit per oscillator: an own table lies there
#if ! WTSYNTH_FX
    Built wanted (int osc, int listIndex) const { auto t = ownTableOf (osc); return t != nullptr ? Built { -1, std::move (t) } : Built { listIndex, nullptr }; } static void buildInto (const Built&, wts::WavetableSet&); bool setReady (int osc, const Built&, bool now, std::shared_ptr<wts::WavetableSet>&);
    Built pairBuiltA; int pairBuiltB = 0; void selectTablePair (int b);      // oscillator 1 between two tables
    Built wt2Built, wt3Built; // the same for oscillators 2 and 3
    Built wtBuilt;                // wavetable index currently published to the engine (0 = classic); guarded by buildMutex
#endif
    mutable std::recursive_mutex buildMutex;   // wavetables and generator pattern are built by one thread at a time (never locked on the audio thread)
    std::atomic<std::uint32_t> uiTableVersion { 1 };
    static constexpr float kLimiterCeil = 0.96605f;            // -0.3 dBFS
    std::vector<float> gateBuf, wayBuf[2][2];
#if ! WTSYNTH_FX
    std::vector<float> modDriveBuf, modMixBuf, modFbBuf, modTimeBuf, modSpaceBuf, modRevBuf;
#endif
    // Paket 3 modulation
    std::atomic<float>* pSlot[wts::kNumModSlots][4] {};      // source, target, depth, via
    std::atomic<float> *pModVelCut = nullptr, *pModKeyCut = nullptr, *pModEnvPitch = nullptr, *pModLfo1Cut = nullptr, *pMenvA = nullptr, *pMenvD = nullptr, *pLfo1Retrig = nullptr, *pLfo2Rate = nullptr, *pLfo2Shape = nullptr, *pMacroGrit = nullptr, *pMacroMotion = nullptr;
    std::atomic<float> *pEchoMode = nullptr, *pEchoOff = nullptr, *pRevMix = nullptr, *pRevTime = nullptr, *pRevDamp = nullptr, *pRevPre = nullptr, *pRevLow = nullptr;
    std::atomic<float>* pAmp[4] {};
    std::atomic<float>* pFlt[4] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WTSynthProcessor)
};
