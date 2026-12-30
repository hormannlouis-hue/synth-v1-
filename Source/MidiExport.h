#pragma once
// Standard MIDI File (format 0) export of the generator pattern. The notes come from the very same Sequencer that plays them
// (run offline at 120 BPM / 48 kHz, tick = sample * 960 / 24000), so the file contains exactly what the plugin plays: same swing,
// slides, accents, bass rhythm and chords for the given build-up. Message thread only (allocates).
#include "Sequencer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wts
{
struct MidiNote { long long onTick = 0, offTick = 0; int note = 0, velocity = 0; };

// Notes to a file. endTick: length of the track
inline std::vector<std::uint8_t> midiFileOf (const std::vector<MidiNote>& notes, long long endTick, double tempoBpm, const std::string& trackName)
{
    constexpr int kPpq = 960;
    struct Ev { long long t; int order; std::uint8_t b[3]; };
    std::vector<Ev> evs;
    for (auto& n : notes) { evs.push_back ({ n.onTick, 1, { 0x90, (std::uint8_t) n.note, (std::uint8_t) n.velocity } }); evs.push_back ({ n.offTick, 0, { 0x80, (std::uint8_t) n.note, 0 } }); }
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.t != b.t ? a.t < b.t : a.order < b.order; });

    std::vector<std::uint8_t> trk;
    auto vlq = [&] (long long v) { std::uint8_t buf[5]; int k = 0; buf[k++] = (std::uint8_t) (v & 0x7F); while ((v >>= 7) > 0) buf[k++] = (std::uint8_t) ((v & 0x7F) | 0x80); while (k > 0) trk.push_back (buf[--k]); };
    vlq (0); trk.insert (trk.end(), { 0xFF, 0x03, (std::uint8_t) std::min<size_t> (trackName.size(), 100) });
    trk.insert (trk.end(), trackName.begin(), trackName.begin() + (long) std::min<size_t> (trackName.size(), 100));
    const long long us = (long long) std::llround (60000000.0 / std::max (20.0, std::min (400.0, tempoBpm)));
    vlq (0); trk.insert (trk.end(), { 0xFF, 0x51, 0x03, (std::uint8_t) (us >> 16), (std::uint8_t) (us >> 8), (std::uint8_t) us });
    vlq (0); trk.insert (trk.end(), { 0xFF, 0x58, 0x04, 4, 2, 24, 8 });
    long long last = 0;
    for (auto& e : evs) { vlq (e.t - last); last = e.t; trk.insert (trk.end(), { e.b[0], e.b[1], e.b[2] }); }
    vlq (std::max (0LL, endTick - last)); trk.insert (trk.end(), { 0xFF, 0x2F, 0x00 });

    std::vector<std::uint8_t> f { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, (std::uint8_t) (kPpq >> 8), (std::uint8_t) (kPpq & 0xFF), 'M', 'T', 'r', 'k',
                                  (std::uint8_t) (trk.size() >> 24), (std::uint8_t) (trk.size() >> 16), (std::uint8_t) (trk.size() >> 8), (std::uint8_t) trk.size() };
    f.insert (f.end(), trk.begin(), trk.end());
    return f;
}

// Slices of a loop as notes in their order: cuts = beginnings as parts of the loop, beats = length of the loop in quarters
inline std::vector<std::uint8_t> sliceMidiFile (const std::vector<float>& cuts, double beats, double tempoBpm, int firstNote, std::vector<MidiNote>* notesOut = nullptr)
{
    const long long end = std::llround (beats * 960.0); std::vector<MidiNote> notes; auto tick = [&] (size_t k) { return k < cuts.size() ? std::llround ((double) cuts[k] * beats * 960.0) : end; };
    for (size_t k = 0; k < cuts.size() && firstNote + (int) k < 128; ++k) notes.push_back ({ tick (k), std::max (tick (k) + 1, tick (k + 1)), firstNote + (int) k, 100 });
    if (notesOut != nullptr) *notesOut = notes;
    return midiFileOf (notes, end, tempoBpm, "WT Synth Scheiben");
}

inline std::vector<std::uint8_t> exportMidiFile (const GenPattern& pat, float buildup, bool autoBuild, int loops, double tempoBpm, const std::string& trackName,
                                                 std::vector<MidiNote>* notesOut = nullptr)
{
    constexpr int kPpq = 960;
    constexpr double sr = 48000.0, bpm = 120.0, spq = sr * 60.0 / bpm;      // 24000 samples per quarter
    auto tick = [&] (long long smp) { return (long long) std::llround ((double) smp * kPpq / spq); };

    auto ex = std::make_unique<PatternExchange>();
    ex->writeSlot() = pat; ex->publish();
    Sequencer seq;
    std::vector<MidiNote> notes;
    std::vector<int> openIdx (128, -1);
    const long long total = pat.valid ? (long long) std::llround (std::max (1, loops) * pat.len * 0.25 * spq) : 0;
    SeqEvent out[256];
    auto take = [&] (long long base, int c)
    {
        for (int i = 0; i < c; ++i)
        {
            const long long t = tick (base + out[i].sample); const int st = out[i].data[0] & 0xF0, nn = out[i].data[1] & 0x7F;
            if (st == 0x90 && out[i].data[2] > 0)
            {
                if (openIdx[(size_t) nn] >= 0) notes[(size_t) openIdx[(size_t) nn]].offTick = std::max (t, notes[(size_t) openIdx[(size_t) nn]].onTick + 1);   // retrigger of a sounding note
                notes.push_back ({ t, t + 1, nn, out[i].data[2] }); openIdx[(size_t) nn] = (int) notes.size() - 1;
            }
            else if (st == 0x80 || (st == 0x90 && out[i].data[2] == 0))
            {
                if (openIdx[(size_t) nn] >= 0) { auto& n = notes[(size_t) openIdx[(size_t) nn]]; n.offTick = std::max (t, n.onTick + 1); openIdx[(size_t) nn] = -1; }
            }
        }
    };
    long long pos = 0;
    while (pos < total)
    {
        const int n = (int) std::min<long long> (512, total - pos);
        take (pos, seq.process (*ex, true, true, true, (double) pos / spq, bpm, sr, n, buildup, out, 256, autoBuild));
        pos += n;
    }
    take (total, seq.process (*ex, true, false, true, (double) total / spq, bpm, sr, 64, buildup, out, 256, autoBuild));     // transport stop: release what still sounds
    const long long endTick = tick (total);
    for (auto& n : notes) if (n.offTick > endTick) n.offTick = endTick;
    for (auto& n : notes) if (n.offTick <= n.onTick) n.offTick = n.onTick + 1;

    auto f = midiFileOf (notes, endTick, tempoBpm, trackName);
    if (notesOut != nullptr) *notesOut = notes;
    return f;
}
}
