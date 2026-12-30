#pragma once
// Level of a preset while its arpeggiator RUNS (the factory trims are calibrated on one held note with the arpeggiator off, which says nothing about a fast arpeggio).
// Shared by the HostTest (limits) and the measurement bench ("arplevel"). Offline only.
#include "PluginProcessor.h"
#include "Loudness.h"
#include <memory>
#include <vector>

namespace arplevel
{
struct Head : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 120.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i; }
};
struct Result { double lufs = -200, rmsL = -200, rmsR = -200, peak = -200; bool finite = true; double balance() const { return rmsL - rmsR; } };

// `program` as it is after a program change, notes held at 120 BPM with the transport running, 48 kHz.
struct Options { double seconds = 10.0; int velocity = 100; bool playing = true; std::vector<std::pair<juce::String, float>> set; };   // set: parameters changed after the program (diagnosis)
inline Result measure (int program, const std::vector<int>& notes, const Options& o = {})
{
    constexpr double sr = 48000.0; constexpr int blk = 512;
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr, blk); p->prepareToPlay (sr, blk); p->setCurrentProgram (program);
    for (auto& s : o.set) if (auto* q = p->apvts.getParameter (s.first)) q->setValueNotifyingHost (q->convertTo0to1 (s.second));
    p->syncWavetable();
    juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m;
    for (int i = 0; i < 8; ++i) { b.clear(); p->processBlock (b, m); }                        // smoothers reach the preset before the first note
    Head head; head.playing = o.playing; p->setPlayHead (&head);
    const int total = (int) (o.seconds * sr) / blk * blk; std::vector<float> l, r; Result q;
    for (int at = 0; at < total; at += blk)
    {
        m.clear(); if (at == 0) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) o.velocity), 0);
        head.ppq = at / sr * head.bpm / 60.0; b.clear(); p->processBlock (b, m);
        l.insert (l.end(), b.getReadPointer (0), b.getReadPointer (0) + blk); r.insert (r.end(), b.getReadPointer (1), b.getReadPointer (1) + blk);
    }
    p->setPlayHead (nullptr);
    double el = 0, er = 0; for (int i = 0; i < total; ++i) { el += (double) l[(size_t) i] * l[(size_t) i]; er += (double) r[(size_t) i] * r[(size_t) i]; q.finite = q.finite && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]); }
    q.rmsL = wts::loud::db10 (el / total); q.rmsR = wts::loud::db10 (er / total);
    q.peak = wts::loud::db20 (std::max (wts::loud::samplePeak (l.data(), total), wts::loud::samplePeak (r.data(), total)));
    q.lufs = wts::loud::integratedLufs (l.data(), r.data(), total);
    return q;
}
}
