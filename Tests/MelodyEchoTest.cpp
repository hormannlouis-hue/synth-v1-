// Tests of the melody echo (docs/Effekte-Plan.md, section 5) through the real processor. What the echo adds = the output with it minus the output without it: that only works because
// the played notes stay the same sample for sample (tested on the engine alone).
#include "FxTest.h"
#include "PluginProcessor.h"
#include "FxChain.h"
#include "ModalFx.h"
#include "Loudness.h"
#include "FactoryPresets.h"
#include <set>
#include "Sequencer.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace fxtest
{
namespace
{
using Vec = std::vector<float>; constexpr double kPi = 3.141592653589793;
Check check;
template <typename... A> void report (bool ok, const char* f, A... a) { char b[500]; std::snprintf (b, sizeof b, f, a...); check (ok, b); }
double db (double v) { return 20.0 * std::log10 (v + 1.0e-12); }
double hzOf (int note) { return 440.0 * std::exp2 ((note - 69) / 12.0); }
struct Out { Vec l, r; };
struct Head : juce::AudioPlayHead { double ppq = 0, bpm = 120; bool playing = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i; } };
struct Ev { double at; int d0, d1, d2; };
struct Song { std::vector<Ev> ev; double sec = 3, sr = 48000, bpm = 120; std::vector<std::pair<const char*, float>> set; std::function<void (WTSynthProcessor&)> more; std::function<void (const wts::GenPattern&)> pattern; std::vector<std::pair<double, double>> jumps; double stopAt = -1; bool host = false; int blk = 480; unsigned seed = 0; std::vector<std::pair<double, std::pair<const char*, float>>> later; };
void setParam (WTSynthProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); if (q == nullptr) { std::printf ("no parameter %s\n", id); return; } q->setValueNotifyingHost (q->convertTo0to1 (v)); }
void note (Song& s, double at, double len, int n, int vel = 100) { s.ev.push_back ({ at, 0x90, n, vel }); s.ev.push_back ({ at + len, 0x80, n, 0 }); }

Out play (const Song& s, float mix)
{
    auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, s.sr, 2048);
    // a plain sound: one oscillator, no other effect. The key and the scale of the melody page: D minor
    for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "sub_level", 0 }, { "drive", 0 }, { "echo_mix", 0 }, { "chorus_mix", 0 }, { "reverb_mix", 0 }, { "limiter", 0 }, { "unison", 0 }, { "amp_a", 0.002f }, { "amp_d", 0.5f }, { "amp_s", 0.8f }, { "amp_r", 0.05f }, { "cutoff", 20000 }, { "flt_env_amt", 0 }, { "click_level", 0 }, { "fx_slot5", (float) wts::fxMelody }, { "mecho_spread", 0 }, { "mecho_fb", 0 }, { "gen_root", 3 }, { "master", -6 } }) setParam (*p, id, v);
    if (auto* sc = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter ("gen_scale"))) for (int k = 0; k < sc->choices.size(); ++k) if (k > 0 && wts::scaleMask (k - 1) == 0x5ADu) { setParam (*p, "gen_scale", (float) k); break; }
    for (auto& [id, v] : s.set) setParam (*p, id, v);
    setParam (*p, "mecho_mix", mix); if (s.more) s.more (*p);
    ((juce::Timer&) *p).timerCallback();      // the pattern and the scale of the melody page are built here
    if (s.pattern) s.pattern (p->displayPatternRef());
    p->prepareToPlay (s.sr, 2048); Head h; h.bpm = s.bpm; if (s.host) p->setPlayHead (&h);
    Out o; const int total = (int) (s.sec * s.sr); o.l.resize ((size_t) total); o.r.resize ((size_t) total); juce::AudioBuffer<float> b (2, 2048); std::mt19937 rnd (s.seed); double shift = 0;
    for (int at = 0; at < total;)
    {
        int n = std::min (total - at, s.seed != 0 ? 1 + (int) (rnd() % 900) : s.blk); for (auto& j : s.jumps) { const int x = (int) (j.first * s.sr); if (x > at && x < at + n) n = x - at; if (x == at) shift = j.second - (double) at / s.sr * s.bpm / 60.0; }
        for (auto& x : s.later) { const int y = (int) (x.first * s.sr); if (y > at && y < at + n) n = y - at; if (y == at) setParam (*p, x.second.first, x.second.second); }
        if (s.stopAt >= 0) { const int x = (int) (s.stopAt * s.sr); if (x > at && x < at + n) n = x - at; h.playing = at < x; }
        h.ppq = (double) at / s.sr * s.bpm / 60.0 + shift; juce::MidiBuffer m;
        for (auto& e : s.ev) { const int x = (int) (e.at * s.sr); if (x >= at && x < at + n) { const juce::uint8 d[3] { (juce::uint8) e.d0, (juce::uint8) e.d1, (juce::uint8) e.d2 }; m.addEvent (d, 3, x - at); } }
        b.setSize (2, n, false, false, true); b.clear(); countMemory (true); p->processBlock (b, m); countMemory (false); std::copy_n (b.getReadPointer (0), n, o.l.begin() + at); std::copy_n (b.getReadPointer (1), n, o.r.begin() + at); at += n;
    }
    p->setPlayHead (nullptr); return o;
}
Out added (const Song& s) { Out a = play (s, 1.0f), d = play (s, 0.0f); for (size_t i = 0; i < a.l.size(); ++i) { a.l[i] -= d.l[i]; a.r[i] -= d.r[i]; } return a; }
double level (const Vec& x, double a, double b, double sr) { double e = 0; const size_t f = (size_t) (a * sr), t = std::min (x.size(), (size_t) (b * sr)); for (size_t i = f; i < t; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / std::max<size_t> (1, t - f)); }
std::complex<double> tone (const Vec& x, double at, double len, double hz, double sr) { std::complex<double> c; const size_t n = (size_t) (len * sr), f = (size_t) (at * sr); for (size_t i = 0; i < n && f + i < x.size(); ++i) c += (double) x[f + i] * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) n)) * std::polar (1.0, -2 * kPi * hz * (double) (f + i) / sr); return 4.0 * c / (double) n; }
double centsOff (const Vec& x, double at, double len, double hz, double sr)      // from the turn of the phase between two windows
{
    const auto a = tone (x, at, len * 0.6, hz, sr), b = tone (x, at + len * 0.4, len * 0.6, hz, sr); return 1200.0 * std::log2 (1.0 + std::arg (b / a) / (2 * kPi * len * 0.4) / hz);
}
constexpr int D = 62;

void pitchAndTime()
{
    std::puts ("melody echo: time, pitch, scale");
    {
        double worst = 0, late = 0, wrong = -200; int n = 0; const std::map<int, std::vector<int>> want { { D, { 65, 69, 74, 57 } }, { 65, { 69, 72, 77, 60 } }, { 69, { 72, 76, 81, 64 } }, { 66, { 70, 73, 78, 61 } }, { 74, { 77, 81, 86, 69 } } };      // D, F, A, F sharp (outside: counts from F), D
        for (double sr : { 44100.0, 48000.0, 96000.0 }) for (auto& [key, to] : want)
        {
            if (sr != 48000.0 && key != D) continue;
            Song s; s.sr = sr; note (s, 0.1, 0.25, key); const Out o = added (s);
            for (int k = 0; k < 4; ++k) { const double at = 0.1 + 0.375 * (k + 1); const double c = centsOff (o.l, at + 0.03, 0.2, hzOf (to[(size_t) k]), sr); worst = std::max (worst, std::abs (c)); ++n;
                const double here = std::abs (tone (o.l, at + 0.03, 0.2, hzOf (to[(size_t) k]), sr)); for (int j : { -2, -1, 1, 2 }) wrong = std::max (wrong, db (std::abs (tone (o.l, at + 0.03, 0.2, hzOf (to[(size_t) k] + j), sr)) / here));
                size_t i = (size_t) ((at - 0.05) * sr); while (i < o.l.size() && std::abs (o.l[i]) < 2.0e-5f) ++i; late = std::max (late, std::abs ((double) i / sr - at) * 1000.0); }
        }
        report (worst <= 1.0 && wrong < -20, "%d echoes at 44.1, 48 and 96 kHz, notes in and outside of D minor: pitch within %.3f cent (goal 1), start within %.1f ms", n, worst, late);
    }
    {   // groups that come again: quieter by the factor each time, at most four, and nothing afterwards
        Song s; s.sec = 9; s.set = { { "mecho_fb", 0.5f } }; note (s, 0, 0.25, D); const Out o = added (s); double g[5]; for (int w = 0; w < 5; ++w) g[w] = std::abs (tone (o.l, 0.375 * (4 * w + 1) + 0.03, 0.2, hzOf (65), 48000));
        report (g[1] < g[0] * 0.6 && g[2] < g[1] * 0.6 && g[3] < g[2] * 0.6 && g[3] > g[0] * 0.03 && g[4] < g[0] * 1e-3, "repeat 0.5: the group of four comes %s, levels 0 / %.1f / %.1f / %.1f dB, a fifth time %.0f dB", "four times", db (g[1] / g[0]), db (g[2] / g[0]), db (g[3] / g[0]), db (g[4] / g[0]));
    }
    {   // long notes: the echo is as long as the note, also with the pedal
        for (bool pedal : { false, true })
        {
            Song s; s.sec = 4; if (pedal) { s.ev = { { 0, 0xB0, 64, 127 }, { 0.01, 0x90, D, 100 }, { 0.2, 0x80, D, 0 }, { 0.9, 0xB0, 64, 0 } }; } else note (s, 0.01, 0.89, D);
            const Out o = added (s); const double on = std::abs (tone (o.l, 0.375 + 0.75, 0.12, hzOf (65), 48000)), off = std::abs (tone (o.l, 0.9 + 0.375 + 0.12, 0.12, hzOf (65), 48000)); report (on > 30 * off, "a note of 0.9 s%s: its echo ends 0.9 s after it began (%.0f dB before and after)", pedal ? " held by the pedal" : "", db (on / off));
        }
    }
    {   // sides
        Song s; s.set = { { "mecho_spread", 0.65f } }; note (s, 0, 0.25, D); const Out o = added (s); std::string t; bool ok = true; const double want[4] { -0.55, 0.55, -0.3, 0.3 };
        for (int k = 0; k < 4; ++k) { const double at = 0.375 * (k + 1), l = level (o.l, at + 0.03, at + 0.23, 48000), r = level (o.r, at + 0.03, at + 0.23, 48000), pan = 4 / kPi * std::atan2 (r, l) - 1; ok = ok && std::abs (pan - want[k]) < 0.05; char b[20]; std::snprintf (b, sizeof b, " %+.2f", pan); t += b; }
        report (ok, "every echo has its own side:%s (goal -0.55 +0.55 -0.30 +0.30)", t.c_str());
    }
}

void chordsAndModes()
{
    std::puts ("melody echo: chords, mono, legato, chord mode, pattern mode");
    auto has = [] (const Out& o, double at, std::vector<int> want, double& worst)      // the wanted notes sound, the other notes of the octaves around do not
    {
        double least = 1e9, other = 0; for (int n = 48; n < 90; ++n) { const double v = std::abs (tone (o.l, at + 0.03, 0.2, hzOf (n), 48000)); if (std::count (want.begin(), want.end(), n) > 0) least = std::min (least, v); else { bool partial = false; for (int w : want) for (double h : { 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0 }) if (std::abs (12 * std::log2 (hzOf (n) / hzOf (w) / h)) < 1.6) partial = true; if (! partial) other = std::max (other, v); } }
        worst = std::min (worst, db (least / other));
    };
    {
        Song s; for (int n : { 62, 65, 69 }) note (s, 0, 0.25, n); const Out o = added (s); double w = 999; has (o, 0.375, { 65, 69, 72 }, w); has (o, 0.75, { 69, 72, 76 }, w); has (o, 1.125, { 74, 77, 81 }, w); has (o, 1.5, { 57, 60, 64 }, w);
        report (w > 15, "a chord of three (D minor): every echo is a chord of the scale again, wrong notes at least %.0f dB below", w);
    }
    {
        Song s; s.set = { { "mecho_mode", 1 } }; for (int n : { 60, 64, 67 }) note (s, 0, 0.25, n); const Out o = added (s); double w = 999; has (o, 0.375, { 64, 67, 72 }, w); has (o, 0.75, { 67, 72, 76 }, w); has (o, 1.125, { 72, 76, 79 }, w); has (o, 1.5, { 55, 60, 64 }, w);
        report (w > 15, "chord mode (C major): the echoes climb through the chord itself, wrong notes at least %.0f dB below", w);
    }
    {
        Song s; s.set = { { "mecho_mode", 1 } }; note (s, 0, 0.25, D); const Out o = added (s); double w = 999; has (o, 0.375, { 62 }, w); has (o, 0.75, { 74 }, w); has (o, 1.125, { 62 }, w); has (o, 1.5, { 50 }, w); report (w > 15, "chord mode, one note alone: it answers in octaves (%.0f dB)", w);
    }
    for (int mode : { 1, 2 })
    {   // two overlapping keys: the played voice glides from one to the other, the echoes are notes of their own
        Song s; s.set = { { "voice_mode", (float) mode } }; note (s, 0, 0.4, 62); note (s, 0.2, 0.3, 69); const Out o = added (s); double w = 999; has (o, 0.375 + 0.2, { 72 }, w); const double a = db (std::abs (tone (o.l, 0.375 + 0.02, 0.15, hzOf (65), 48000)) / std::abs (tone (o.l, 0.375 + 0.02, 0.15, hzOf (72), 48000)));
        const double both = db (std::abs (tone (o.l, 0.585, 0.15, hzOf (65), 48000)) / std::abs (tone (o.l, 0.585, 0.15, hzOf (72), 48000))); report (a > 20 && std::abs (both) < 15, "%s: the echoes of two overlapping keys sound side by side (first alone %.0f dB, then both %+.0f dB apart)", mode == 1 ? "mono" : "legato", a, both); (void) w;
    }
    {   // pattern mode: the next notes of the melody page, near the played note
        Song s; s.set = { { "mecho_mode", 2 } }; note (s, 0, 0.25, D); std::vector<int> want; s.pattern = [&want] (const wts::GenPattern& g) { want.clear(); for (int k = 1; k <= g.len && want.size() < 4; ++k) if (g.steps[k % g.len].on) { int t = g.steps[k % g.len].pitch; while (t > D + 12) t -= 12; while (t < D - 12) t += 12; want.push_back (t); } };
        const Out o = added (s); double worst = 0; std::string t; for (size_t k = 0; k < want.size(); ++k) { worst = std::max (worst, std::abs (centsOff (o.l, 0.375 * (double) (k + 1) + 0.03, 0.2, hzOf (want[k]), 48000))); t += " " + std::to_string (want[k]); } report (want.size() == 4 && worst < 1.0, "pattern mode: the echoes play the next notes of the melody page (%s ), within %.3f cent", t.c_str(), worst);
    }
    {   // the notes of the melody page and of the arpeggiator are answered too
        for (const char* id : { "gen_on", "arp_on" }) { Song s; s.sec = 4; s.host = true; s.set = { { id, 1 } }; if (std::string (id) == "arp_on") for (int n : { 62, 65, 69 }) note (s, 0, 3.0, n); const Out o = added (s); report (level (o.l, 1, 4, 48000) > 1e-3, "%s: its notes are answered (%.0f dBFS)", id, db (level (o.l, 1, 4, 48000))); }
    }
}

void stopAndSteal()
{
    std::puts ("melody echo: stop, jump, loop, all notes off; the played notes stay untouched");
    auto rest = [] (Song s, double from, double to) { const Out o = added (s); return db (level (o.l, from, to, 48000)); };
    Song s; s.sec = 4; s.host = true; s.set = { { "mecho_fb", 0.7f } }; note (s, 0.1, 0.3, D); const double sound = rest (s, 0.7, 3.5);
    { Song t = s; t.stopAt = 0.6; const double v = rest (t, 0.75, 3.5); report (sound > -60 && v < -120, "stop: no echo comes any more (%.0f dBFS, without the stop %.0f)", v, sound); }
    { Song t = s; t.jumps = { { 0.6, 9.3 } }; const double v = rest (t, 0.75, 3.5); report (v < -120, "jump forwards: no echo comes any more (%.0f dBFS)", v); }
    { Song t = s; t.jumps = { { 0.6, 0.2 } }; const double v = rest (t, 0.75, 3.5); report (v < -120, "jump backwards: no echo comes any more (%.0f dBFS)", v); }
    { Song t = s; t.bpm = 240; t.set.push_back ({ "mecho_sync", 5 }); t.jumps = { { 1.0, 0.0 } }; const double v = rest (t, 1.1, 3.5); report (v > -60, "a loop starts over at the bar: the echoes go on (%.0f dBFS)", v); }
    for (int cc : { 123, 120 }) { Song t = s; t.ev.push_back ({ 0.6, 0xB0, cc, 0 }); const double v = rest (t, 0.75, 3.5); report (v < -120, "controller %d: no echo comes any more (%.0f dBFS)", cc, v); }
    {   // engine alone: 16 held notes and a fast line on top, with and without echoes: the played sound is the same sample for sample, nobody is stolen
        for (int saving : { 0, 1 })
        {
            double diff = 0; int most = 0, played = 0; for (int mode : { 0, 1, 2 })
            {
                std::unique_ptr<wts::SynthEngine> e[2]; juce::AudioBuffer<float> out[2]; Vec ml (512), mr (512), fxb (512);
                for (int k : { 0, 1 }) { e[k] = std::make_unique<wts::SynthEngine>(); wts::Params q; q.voiceMode = mode; q.unison = 3; q.driftCents = 3; q.driftMode = 1; q.varAmt = 0.5f; q.voiceVar = 0.5f; q.timbreDrift = 0.6f; q.uniRandPhase = true; q.noiseLevel = 0.1f; q.slots[0] = { 7, 7, 0, 0.3f }; e[k]->setParams (q); e[k]->prepare (48000); wts::MelodyEchoParams m; m.on = k == 1; m.step = 6000; m.fb = 0.8f; m.voices = saving ? 4 : 8; e[k]->setMelodyEcho (m); out[k].setSize (2, 512); }
                std::mt19937 rnd (3); for (int b = 0; b < 400; ++b)
                {
                    juce::MidiBuffer m; if (b < 16) m.addEvent (juce::MidiMessage::noteOn (1, 40 + 3 * b, (juce::uint8) 90), 7); if (b > 40 && b % 7 == 0) { const int n = 40 + 3 * (int) (rnd() % 16); m.addEvent (juce::MidiMessage::noteOff (1, n), 100); m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 200); }
                    for (int k : { 0, 1 }) { Vec d[6]; for (auto& x : d) x.assign (512, 0); wts::SynthEngine::FxModOut f { d[0].data(), d[1].data(), d[2].data(), false }; f.melodyL = ml.data(); f.melodyR = mr.data(); e[k]->render (out[k], m, 0, 512, nullptr, nullptr, &f); }
                    for (int c : { 0, 1 }) for (int i = 0; i < 512; ++i) diff = std::max (diff, (double) std::abs (out[0].getSample (c, i) - out[1].getSample (c, i))); most = std::max (most, e[1]->activeEchoes()); played = std::max (played, e[1]->activeVoices());
                }
            }
            report (diff == 0.0 && played == 16 && most == (saving ? 4 : 8), "16 held notes with a fast line, poly, mono and legato%s: the played sound is identical with and without echoes (difference %g), %d played and at most %d answering voices", saving ? ", saving mode" : "", diff, played, most);
        }
    }
}

void clicks()
{
    std::puts ("melody echo: high ticks, blocks, load");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    // How high does the sound above 9 kHz jump, against the loudest moment of the whole sound? Between the starts of the notes nothing may stick out
    auto spikes = [] (const Out& o, std::vector<double> starts, double& at)
    {
        const double sr = 48000; Vec h (o.l.size()); double z[8] {}; const double g = std::tan (kPi * 9000 / sr), k1 = 1 / (1 + g * (g + 1.41421356)); for (size_t i = 0; i < h.size(); ++i) { double x = o.l[i]; for (int q = 0; q < 2; ++q) { double* s = z + 2 * q; const double hp = (x - (1.41421356 + g) * s[0] - s[1]) * k1, bp = g * hp + s[0], lp = g * bp + s[1]; s[0] = g * hp + bp; s[1] = g * bp + lp; x = hp; } h[i] = (float) x; }
        double loud = 0; for (float x : o.l) loud = std::max (loud, (double) std::abs (x)); double top = 0; at = 0; for (size_t i = 0; i < h.size(); ++i) { const double t = (double) i / sr; bool start = false; for (double s : starts) start = start || (t > s - 0.002 && t < s + 0.03); if (! start && std::abs (h[i]) > top) { top = std::abs (h[i]); at = t; } } return db (top / loud);
    };
    for (const char* name : { "", "PLK Kammerton", "PAD Atem neu" })
    {
        Song s; s.sec = 6; s.set = { { "mecho_fb", 0.45f }, { "cutoff", 1200 }, { "wt_table", 0 }, { "wt_pos", 0 } }; std::vector<double> starts; int k = 0;
        for (double at : { 0.0, 0.375, 0.75, 1.5, 1.875 }) { static const int line[5] { 62, 65, 69, 67, 60 }; note (s, at, 0.33, line[k++]); starts.push_back (at); for (int e = 1; e <= 16; ++e) { starts.push_back (at + 0.375 * e); } }
        const std::string sound = name; if (! sound.empty()) s.more = [&sound] (WTSynthProcessor& p) { for (int q = 0; q < p.getNumPrograms(); ++q) if (p.getProgramName (q) == juce::String (sound)) { p.setCurrentProgram (q); break; } p.syncWavetable(); for (const char* id : { "arp_on", "limiter", "reverb_mix", "echo_mix", "chorus_mix", "drive" }) setParam (p, id, 0); setParam (p, "fx_slot5", (float) wts::fxMelody); setParam (p, "mecho_spread", 0); };
        float mix = 0; { auto f = s.more; s.more = [&, f] (WTSynthProcessor& p) { if (f) f (p); setParam (p, "mecho_mix", mix); }; } mix = 1; Out a = play (s, 1); mix = 0; const Out d = play (s, 0); for (size_t i = 0; i < a.l.size(); ++i) a.l[i] -= d.l[i];
        double at = 0, dryAt = 0; const double v = spikes (a, starts, at), dryV = spikes (d, starts, dryAt); report (v < std::max (-60.0, dryV + 3.0), "%s: above 9 kHz between the starts of the notes %.0f dB against the loudest moment (at %.3f s; the played sound itself %.0f dB)", sound.empty() ? "dark sine" : name, v, at, dryV);
    }
    {   // cut off while the echoes sound: mix to 0, off, taken out, stop
        double worst = -200; const char* what = ""; for (int w = 0; w < 4; ++w) { Song s; s.sec = 3; s.host = true; s.set = { { "mecho_fb", 0.7f }, { "cutoff", 500 } }; for (int k = 0; k < 6; ++k) note (s, 0.1 + 0.25 * k, 0.2, 50 + 5 * k); static const std::pair<const char*, float> turn[] { { "mecho_mix", 0 }, { "fx_on5", 0 }, { "fx_slot5", 0 } }; if (w < 3) s.later = { { 1.9, turn[w] } }; else s.stopAt = 1.9;
            const Out o = play (s, 1); double loud = 0, sharp = 0, usual = 0; for (size_t i = 3; i < o.l.size(); ++i) { loud = std::max (loud, (double) std::abs (o.l[i])); const double bend = std::abs ((double) o.l[i] - 3.0 * o.l[i - 1] + 3.0 * o.l[i - 2] - o.l[i - 3]); if (i > 91100 && i < 93000) sharp = std::max (sharp, bend); if (i > 67200 && i < 91000 && (i / 48) % 250 > 60) usual = std::max (usual, bend); } const double v = db (0.5 * sharp / loud); static const char* const names[] { "mix to 0", "module off", "module taken out", "stop" }; const double over = db (sharp / usual); std::printf ("    %s: %.0f dB, %+.1f dB against the sound before\n", names[w], v, over); if (v < -60) continue; if (over > worst) { worst = over; what = names[w]; } }
        report (worst < 6, "cut off while echoes sound: at most %+.1f dB sharper than the sound before (%s; click = over +6 dB and a step over -60 dB)", worst, what);
    }
    {
        double diff = 0; for (int mode : { 0, 1, 2 }) { Song s; s.sec = 2.5; s.host = true; s.set = { { "mecho_mode", (float) mode }, { "mecho_fb", 0.6f }, { "mecho_spread", 1 }, { "gen_on", mode == 2 ? 1.0f : 0.0f }, { "voice_mode", mode == 1 ? 2.0f : 0.0f } }; for (int k = 0; k < 12; ++k) note (s, 0.013 + 0.12 * k, 0.17, 50 + (k * 7) % 24); const Out a = play (s, 1); for (int v : { 1, 17, 64, 1000, -1 }) { if (v == 1 && mode != 0) continue; Song t = s; if (v < 0) t.seed = 9; else t.blk = v; const Out b = play (t, 1); for (size_t i = 0; i < a.l.size(); ++i) diff = std::max (diff, (double) std::max (std::abs (a.l[i] - b.l[i]), std::abs (a.r[i] - b.r[i]))); } }
        report (diff < 1e-6, "blocks of 1, 17, 64, 480, 1000 and random give the same sound (difference %g)", diff);
    }
}
// ------------------------------------------------ the two reverbs made of single partials, with real sounds and played notes
double loudness (const Out& o) { return wts::loud::momentaryMaxLu (o.l.data(), o.r.data(), (int) o.l.size()); }
void ownReverbs()
{
    std::puts ("body reverb and chord reverb with played notes: level, wandering from sound A to sound B, memory");
    juce::SharedResourcePointer<wts::SoundLibrary> lib; lib->useFile (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName));
    std::set<std::string> keys; for (int k = 0; k < wts::kNumFactoryPresets; ++k) { const auto& f = wts::kFactoryPresets[k]; if (f.soundA != nullptr && *f.soundA != 0) keys.insert (f.soundA); if (f.soundB != nullptr && *f.soundB != 0) keys.insert (f.soundB); }
    const long long before = memoryCalls(); double top = -99, low = 99, sum = 0; std::string topAt, lowAt; int tones = 0;
    // a sine exactly on the three strongest partials of every library sound: the worst case, noise is up to 45 dB kinder
    for (auto& key : keys)
    {
        wts::ModalTable t; { auto p = std::make_unique<WTSynthProcessor>(); p->chooseSound (0, juce::String::fromUTF8 (key.c_str())); t = wts::modalTableOf (p->soundSlot (0).sound.get()); } if (t.n == 0) { report (false, "%s: no partials", key.c_str()); continue; }
        std::vector<int> order; for (int k = 0; k < t.n; ++k) if (t.hz[k] < 2500) order.push_back (k); std::sort (order.begin(), order.end(), [&] (int a, int b) { return t.amp[a] > t.amp[b]; });
        for (int k = 0; k < std::min (3, (int) order.size()); ++k)
        {
            const double n = 69 + 12 * std::log2 (t.hz[order[(size_t) k]] / 440.0); const int key2 = (int) std::lround (n); Song s; s.sec = 3; note (s, 0.05, 2.0, key2); float mix = 0;
            s.set = { { "wt_table", 0 }, { "wt_pos", 0 }, { "fx_slot4", (float) wts::fxBody }, { "body_tune", (float) (key2 - n) }, { "body_decay", 3.2f }, { "fx_slot5", 0 } }; s.more = [&] (WTSynthProcessor& p) { p.chooseSound (0, juce::String::fromUTF8 (key.c_str())); setParam (p, "body_mix", mix); };
            const Out d = play (s, 0); mix = 1; Out o = play (s, 0); const double dry = loudness (d); sum = std::max (sum, loudness (o) - dry); for (size_t i = 0; i < o.l.size(); ++i) { o.l[i] -= d.l[i]; o.r[i] -= d.r[i]; } const double wet = loudness (o) - dry; ++tones; if (wet > top) { top = wet; topAt = key; } if (wet < low) { low = wet; lowAt = key; }
        }
    }
    report (top <= 3.0, "body reverb: %d tones exactly on the partials of %d library sounds: wet against dry at most %+.1f LU (%s; goal +3), least %+.1f LU (%s)", tones, (int) keys.size(), top, topAt.c_str(), low, lowAt.c_str());
    std::printf ("  [info] both together: at most %+.1f LU over dry\n", sum); top = -99; low = 99; sum = 0;
    for (int sound = 0; sound < 2; ++sound) for (int c = 0; c < 6; ++c) for (float dec : { 0.8f, 3.5f, 8.0f })
    {
        static const std::vector<int> chords[6] { { 57 }, { 69 }, { 50, 57, 62, 65 }, { 60, 64, 67, 71 }, { 48, 55, 64, 67, 72, 76 }, { 81, 84, 88 } }; Song s; s.sec = 3; for (int n : chords[c]) note (s, 0.05, 2.0, n, 90); float mix = 0;
        s.set = { { "wt_table", 0 }, { "wt_pos", sound == 0 ? 0.0f : 1.0f }, { "fx_slot4", (float) wts::fxChord }, { "chord_decay", dec }, { "fx_slot5", 0 } }; s.more = [&] (WTSynthProcessor& p) { setParam (p, "chord_mix", mix); };
        const Out d = play (s, 0); mix = 1; Out o = play (s, 0); const double dry = loudness (d); sum = std::max (sum, loudness (o) - dry); for (size_t i = 0; i < o.l.size(); ++i) { o.l[i] -= d.l[i]; o.r[i] -= d.r[i]; } const double wet = loudness (o) - dry; char at[60]; std::snprintf (at, sizeof at, "%s, chord %d, %.1f s", sound == 0 ? "sine" : "bright", c, (double) dec); if (wet > top) { top = wet; topAt = at; } if (wet < low) { low = wet; lowAt = at; }
    }
    report (top <= 3.0, "chord reverb: 36 single notes and chords, three decays: wet against dry at most %+.1f LU (%s; goal +3), least %+.1f LU (%s)", top, topAt.c_str(), low, lowAt.c_str());
    std::printf ("  [info] both together: at most %+.1f LU over dry\n", sum);
    report (memoryCalls() == before, "while playing: %lld requests for memory in processBlock", memoryCalls() - before);
}
void memory()
{
    std::puts ("melody echo: memory"); const long long before = memoryCalls();
    for (int mode : { 0, 1, 2 }) for (int voice : { 0, 1, 2 }) { Song s; s.sec = 3; s.host = true; s.stopAt = 2.6; s.jumps = { { 1.7, 9.0 } }; s.set = { { "mecho_mode", (float) mode }, { "mecho_fb", 0.7f }, { "voice_mode", (float) voice }, { "gen_on", mode == 2 ? 1.0f : 0.0f } }; for (int k = 0; k < 40; ++k) note (s, 0.05 + 0.06 * k, 0.2, 40 + (k * 7) % 40); play (s, 1); }
    report (memoryCalls() == before, "three modes, poly / mono / legato, 40 notes, a jump and a stop: %lld requests for memory in processBlock", memoryCalls() - before);
}
using Part = void (*)(); constexpr Part parts3[] { pitchAndTime, chordsAndModes, stopAndSteal, clicks, ownReverbs, memory };
}
int melodyCount() { return (int) std::size (parts3); }
void runMelody (int part, Check c) { check = c; parts3[part](); }
}
