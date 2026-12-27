#pragma once
// What the tests of the orders "Hybrid 1" and "Hybrid 2" share: a plain sound, playing notes with controls that jump, and the checks every new function has to pass.
#include "FxRig.h"
#include "Loudness.h"
#include "PluginProcessor.h"
#include <functional>
#include <set>

namespace synthrig
{
using namespace wts; using fxtest::report; using fxtest::Vec; using fxtest::db;
using Settings = std::vector<std::pair<const char*, float>>;

inline void set (WTSynthProcessor& p, const char* id, float plain)
{
    auto* q = p.apvts.getParameter (id); if (q == nullptr) { report (false, "no parameter %s", id); return; }
    q->setValueNotifyingHost (q->convertTo0to1 (plain));
}
inline void putAll (WTSynthProcessor& p, const Settings& s) { for (auto& [id, v] : s) set (p, id, v); }

// What every instance gets before its settings: a sound in slot A, an own table. Empty = nothing
inline std::function<void (WTSynthProcessor&)> givenFirst;
struct Given { explicit Given (std::function<void (WTSynthProcessor&)> f) { givenFirst = std::move (f); } ~Given() { givenFirst = nullptr; } };

// A plain sound to test on: one sharp saw, no effects, full sustain, all of it through the open filter
// "unison" is a list: 0 = one voice
inline const Settings kPlain { { "wt_table", 0 }, { "wt_pos", 1 }, { "cutoff", 20000 }, { "resonance", 0 }, { "flt_env_amt", 0 }, { "osc2_level", 0 }, { "f2_type", 0 }, { "amp_a", 0.002f }, { "amp_d", 0.3f }, { "amp_s", 1 }, { "amp_r", 0.05f }, { "tone", 20000 }, { "spread", 0 }, { "unison", 0 }, { "detune", 0 }, { "sub_level", 0 },
                               { "drive", 0 }, { "chorus_mix", 0 }, { "echo_mix", 0 }, { "reverb_mix", 0 }, { "click_level", 0 }, { "noise_level", 0 }, { "voice_mode", 0 }, { "fund_remove", 0 }, { "xover_dry", 0 }, { "dist_comp", 0 } };
struct Ev { double at; int note; int vel; };      // vel 0 = off
struct Stereo { Vec l, r; bool operator== (const Stereo& o) const { return l == o.l && r == o.r; } };

// The engine takes the settings over with the first block and glides there: ten milliseconds of silence, then a reset, as the other tests do it
inline void settle (WTSynthProcessor& p) { juce::AudioBuffer<float> b (2, p.getBlockSize()); for (int n = 0; n < 480; n += b.getNumSamples()) { juce::MidiBuffer m; p.processBlock (b, m); } p.reset(); }
inline std::unique_ptr<WTSynthProcessor> make (const Settings& s, double sr = 48000.0, int block = 512, const Settings& base = kPlain)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr, block); p->prepareToPlay (sr, block); p->setCurrentProgram (0); if (givenFirst) givenFirst (*p);
    putAll (*p, base); putAll (*p, s); p->syncWavetable(); p->prepareToPlay (sr, block); settle (*p); return p;
}
// Notes and changes of parameters at exact samples: a change cuts the block, as a host with sample-exact automation does
inline Stereo render (WTSynthProcessor& p, const std::vector<Ev>& ev, double seconds, int block, const std::vector<std::pair<double, Settings>>& turns = {})
{
    const double sr = p.getSampleRate(); const int n = (int) (seconds * sr); Stereo o; o.l.reserve ((size_t) n); o.r.reserve ((size_t) n);
    std::set<int> cuts; for (auto& t : turns) cuts.insert ((int) (t.first * sr));
    juce::AudioBuffer<float> b (2, block); int at = 0;
    while (at < n)
    {
        for (auto& t : turns) if ((int) (t.first * sr) == at) putAll (p, t.second);
        int m = std::min (block, n - at); if (auto c = cuts.upper_bound (at); c != cuts.end()) m = std::min (m, *c - at);
        juce::MidiBuffer mb; for (auto& e : ev) { const int k = (int) (e.at * sr); if (k >= at && k < at + m) mb.addEvent (e.vel > 0 ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), k - at); }
        b.setSize (2, m, false, false, true); p.processBlock (b, mb);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + m); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + m); at += m;
    }
    return o;
}
inline bool sound (const Stereo& o, float& peak) { peak = 0; for (auto* v : { &o.l, &o.r }) for (float x : *v) { if (! std::isfinite (x)) return false; peak = std::max (peak, std::abs (x)); } return peak > 1.0e-3f && peak <= 1.0f; }
inline float bend (const Vec& x, size_t a, size_t b) { float m = 0; for (size_t i = std::max<size_t> (a, 2); i < std::min (b, x.size()); ++i) m = std::max (m, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2])); return m; }      // largest second difference: a click stands out

inline const std::vector<Ev> kSong { { 0.0, 48, 100 }, { 0.02, 55, 90 }, { 0.05, 63, 110 }, { 0.18, 48, 0 }, { 0.2, 36, 120 }, { 0.27, 55, 0 }, { 0.3, 48, 80 }, { 0.36, 36, 0 } };

// What section 11 of the plan asks of every new function
inline void everywhere (const char* what, const Settings& s)
{
    float peak = 0; char rates[120] = {}; bool ok = true;
    auto first = make (s); const auto a = render (*first, kSong, 0.45, 512); ok = sound (a, peak);
    bool same = true; for (int blk : { 1, 17, 64 }) { auto p = make (s, 48000.0, blk); same = same && render (*p, kSong, 0.45, blk) == a; }
    report (ok && same, "%s: finite, peak %.2f, bit-identical in blocks of 1, 17, 64 and 512", what, peak);
    first->reset(); const auto z = render (*first, kSong, 0.45, 512); const bool again = z == a; if (! again) { int at = 0; float m = 0; for (int i = 0; i < (int) a.l.size(); ++i) { const float d = std::abs (a.l[(size_t) i] - z.l[(size_t) i]); if (d > 0 && at == 0) at = i; m = std::max (m, d); } std::printf ("    first difference at sample %d, at most %.6f\n", at, m); }
    juce::MemoryBlock state; first->getStateInformation (state); auto q = std::make_unique<WTSynthProcessor>(); q->setPlayConfigDetails (0, 2, 48000.0, 512); q->prepareToPlay (48000.0, 512); q->setStateInformation (state.getData(), (int) state.getSize()); q->syncWavetable(); q->prepareToPlay (48000.0, 512); settle (*q);
    report (again && render (*q, kSong, 0.45, 512) == a, "%s: after reset like a fresh instance (%d), saved and loaded the same sound", what, again ? 1 : 0);
    float pk[2] {}; bool fine = true; int k = 0; for (double sr : { 44100.0, 96000.0 }) { auto p = make (s, sr); fine = sound (render (*p, kSong, 0.45, 512), pk[k++]) && fine; }
    std::snprintf (rates, sizeof rates, "%.2f and %.2f", pk[0], pk[1]); report (fine, "%s: 44.1 and 96 kHz sound too (peaks %s, 48 kHz %.2f)", what, rates, peak);
    // many notes at once: every voice is stolen, then legato
    std::vector<Ev> salvo; for (int i = 0; i < 40; ++i) salvo.push_back ({ 0.01 * i, 36 + (i * 7) % 48, 100 }); auto p = make (s); float hard = 0; fine = sound (render (*p, salvo, 0.6, 512), hard);
    Settings mono = s; mono.push_back ({ "voice_mode", 2 }); mono.push_back ({ "glide", 0.05f }); auto m = make (mono); float leg = 0; fine = sound (render (*m, { { 0, 48, 100 }, { 0.1, 60, 100 }, { 0.2, 43, 100 }, { 0.3, 43, 0 }, { 0.35, 60, 0 } }, 0.5, 512), leg) && fine;
    report (fine, "%s: 40 notes on %d voices and legato with glide stay finite (peaks %.2f, %.2f)", what, SynthEngine::kNumVoices, hard, leg);
}
// One control torn between two settings while a note is held: no step that neither of the steady sounds has
inline float torn (const char* what, const Settings& base, const Settings& a, const Settings& b, double limitDb = 3.0, int note = 45, const std::vector<Settings>& between = {}, float least = 0.0f)
{
    const std::vector<Ev> ev { { 0.0, note, 100 } }; Settings sa = base, sb = base; sa.insert (sa.end(), a.begin(), a.end()); sb.insert (sb.end(), b.begin(), b.end());
    auto pa = make (sa), pb = make (sb); const auto x = render (*pa, ev, 0.8, 512), y = render (*pb, ev, 0.8, 512); float calm = std::max ({ least, bend (x.l, 4800, 38400), bend (y.l, 4800, 38400), 1.0e-4f });
    for (auto& m : between) { Settings sm = base; sm.insert (sm.end(), m.begin(), m.end()); auto pm = make (sm); calm = std::max (calm, bend (render (*pm, ev, 0.4, 512).l, 4800, 19200)); }      // a sound that is sharper on the way than at both ends, held still there
    std::vector<std::pair<double, Settings>> turns; for (int k = 0; k < 12; ++k) turns.push_back ({ 0.12 + 0.0517 * k, k % 2 == 0 ? b : a }); auto p = make (sa); const auto z = render (*p, ev, 0.8, 512, turns); const float most = bend (z.l, 4800, 38400);
    if (what != nullptr) report (db (most / calm) <= limitDb, "%s: largest bend of the wave %.4f, in the steady sounds %.4f (%+.1f dB, limit %+.1f)", what, most, calm, db (most / calm), limitDb);
    return most;
}

// Largest difference between blocks of 512 and of 1, 17 and 64 samples
inline float blockMatters (const Settings& s, const Settings& base, const std::vector<Ev>& notes, const std::vector<std::pair<double, Settings>>& turns, double secs, int program = -1)
{
    Stereo first; float most = 0;
    for (int blk : { 512, 1, 17, 64 })
    {
        std::unique_ptr<WTSynthProcessor> p; if (program < 0) p = make (s, 48000.0, blk, base);
        else { p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setCurrentProgram (program); if (givenFirst) givenFirst (*p); putAll (*p, s); p->syncWavetable(); p->prepareToPlay (48000.0, blk); settle (*p); }
        const auto o = render (*p, notes, secs, blk, turns); if (blk == 512) { first = o; continue; }
        for (size_t i = 0; i < o.l.size(); ++i) most = std::max ({ most, std::abs (o.l[i] - first.l[i]), std::abs (o.r[i] - first.r[i]) });
    }
    return most;
}

// Share of everything up to 16 kHz that is no partial of the note, in dB, of one held note through the whole plugin
inline double residue (const Settings& s, int note)
{
    auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 1.75, 512); constexpr int n = 65536; const auto m = fxtest::spectrum (o.l, 16000, n, true); const double f0 = 440.0 * std::exp2 ((note - 69) / 12.0) * n / 48000.0;
    double all = 0, off = 0; const int top = (int) (16000.0 * n / 48000.0); for (int k = 12; k < top; ++k) { const double h = std::round (k / f0), d = std::abs (k - h * f0); all += m[(size_t) k]; if (h < 1.0 || d > 6.0) off += m[(size_t) k]; } return 10.0 * std::log10 (off / all + 1.0e-20);
}
inline const Settings kSteady { { "wt_table", 0 }, { "wt_pos", 0.667f }, { "drift_cents", 0 }, { "timbre_drift", 0 }, { "voice_var", 0 }, { "out_trim", -12 } };
inline double loudness (const Settings& s, int note) { auto p = make (s); const auto o = render (*p, { { 0.0, note, 100 } }, 0.7, 512); return loud::momentaryMaxLu (o.l.data(), o.r.data(), (int) o.l.size()); }
}
