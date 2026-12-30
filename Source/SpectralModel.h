#pragma once
// Second sound engine ("Aufnahme"): a recording is taken apart into partials, 16 noise bands and the residual of its attack, and is played back from that model.
// Pure C++ without JUCE. Everything in this file belongs to a worker or the message thread (it allocates); the audio thread only reads finished models (SpectralVoice.h).
// Own implementation after docs/Motor-2-Plan.md and the prototype in Tools/spektral_prototyp.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wts::spec
{
inline constexpr double kRate = 48000.0;             // all models are analysed at this rate
inline constexpr int kHop = 512;                     // samples between two frames of a model
inline constexpr double kFrameSec = kHop / kRate;
inline constexpr int kMaxPartials = 192, kNoiseBands = 16, kMaxZones = 4;
inline constexpr float kFloorDb = -120.0f, kDbStep = 0.5f;      // levels are stored as bytes: 0 = silent, v = kFloorDb + v * kDbStep
inline constexpr double kMaxSeconds = 10.0;
inline constexpr double kBandLo = 60.0, kBandHi = 20000.0;      // the noise bands divide this range evenly in octaves

inline float dbOf (uint8_t v) noexcept { return kFloorDb + kDbStep * (float) v; }
inline uint8_t byteOf (double lin) noexcept
{
    const double d = (20.0 * std::log10 (lin + 1.0e-9) - (double) kFloorDb) / (double) kDbStep;
    return (uint8_t) (d <= 0.0 ? 0 : d >= 255.0 ? 255 : (int) (d + 0.5));
}
double bandEdge (int b) noexcept;                    // lower edge of noise band b (0..16)

// One recording of one pitch. "Harmonic": level of every multiple of the (moving) fundamental per frame. "Free": partials at fixed frequencies (glass, bells).
// Own recordings carry both, so that the user can switch; the factory library only the better one.
struct Model
{
    int frames = 0;
    float rootHz = 220.0f, conf = 0.0f;              // median fundamental, median confidence of the pitch tracker
    float distH = -1.0f, distF = -1.0f;              // spectral distance to the recording in dB (harmonic, free), -1 = not measured
    bool preferFree = false;
    // harmonic
    int nHarm = 0;                                   // partials per frame
    std::vector<uint8_t> harm;                       // [frame * nHarm + k]
    std::vector<float> dev;                          // [frame] deviation from rootHz in octaves
    std::vector<uint8_t> noiseH;                     // [frame * 16] rms of the noise bands
    // free
    int nFree = 0;
    std::vector<float> freeHz;                       // [nFree], ascending
    std::vector<uint8_t> freeAmp;                    // [frame * nFree + k]
    std::vector<uint8_t> noiseF;
    // residual of the attack (recording without its partials), 48 kHz
    std::vector<int16_t> atkH, atkF; float atkGainH = 0.0f, atkGainF = 0.0f;
    // where a held note may walk to and fro (frames); loopB <= loopA: no loop, the sound ends by itself
    int loopA = 0, loopB = 0;
    float gain = 1.0f;                               // brings the recording to the common playing level
    static constexpr int kColour = 27; float colour[kColour] {};     // averaged colour of the partials in dB, three steps per octave from 60 Hz (formant shift of the free model)

    bool hasHarm() const noexcept { return nHarm > 0; }
    bool hasFree() const noexcept { return nFree > 0; }
    bool usesFree (int mode) const noexcept { return mode == 1 ? ! hasHarm() : mode == 2 ? hasFree() : (preferFree && hasFree()) || ! hasHarm(); }   // mode 0 = the better one, 1 = harmonic, 2 = free
    double seconds() const noexcept { return frames * kFrameSec; }
    bool valid() const noexcept;                     // sizes and values consistent (everything the audio thread relies on)
    size_t bytes() const noexcept;
};

// What one slot plays: the same instrument at 1..4 pitches (ascending roots)
struct Sound
{
    std::string name;
    std::vector<Model> zones;
    bool valid() const noexcept;
    size_t bytes() const noexcept;
};

// ---- analysis
struct Progress { std::atomic<float> done { 0.0f }; std::atomic<bool> cancel { false }; };
struct AnalysisInfo
{
    bool ok = false, cancelled = false; std::string error;      // error: why nothing could be made of it (German, for the user)
    double seconds = 0.0, cutFront = 0.0, cutBack = 0.0;        // length used, silence removed
    float conf = 0.0f, distance = 0.0f; bool poorFit = false, chord = false;   // chord: more than one harmonic series in it; poorFit: the model stands far from the recording (chords, speech with a lot going on)
};
struct AnalysisOptions
{
    bool trim = true;                                // cut silence before and after
    bool keepBoth = true;                            // false: keep only the better model
    double maxSeconds = kMaxSeconds;
    double rootHint = 0.0;                           // > 0: pitch is known (library script), used to resolve octave errors
    double rootFixed = 0.0;                          // > 0: this is the pitch, whatever the tracker says (file name, when the tracker is unsure)
};
bool analyse (const float* mono, int n, double sampleRate, Model& out, AnalysisInfo& info, const AnalysisOptions& = {}, Progress* = nullptr);

// Pieces that the tests measure on their own
void trackPitch (const std::vector<float>& x, std::vector<double>& f0, std::vector<double>& conf, double lo = 35.0, double hi = 2000.0);
std::vector<float> resampleTo48k (const float* x, int n, double sr);
void trimSilence (std::vector<float>& x, double& cutFront, double& cutBack);
double spectralDistance (const std::vector<float>& a, const std::vector<float>& b, double lo = 80.0, double hi = 8000.0);     // dB, as in the prototype (lsd)
std::vector<float> renderNatural (const Model&, int mode, int partials = kMaxPartials);                                        // the model as it is, at its own pitch, 48 kHz

bool looksLikeChord (const Model&, float* share = nullptr);       // share: part of the energy that belongs to a second harmonic series

// ---- storage: versioned, checked; a damaged block is refused, never half read
void write (const Sound&, std::vector<uint8_t>& out);
bool read (const uint8_t* data, size_t size, Sound& out);
}
