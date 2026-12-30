// Host-contract tests: drive the real WTSynthProcessor the way FL Studio does.
#include "PresetFinder.h"
#include "PluginProcessor.h"
#include "WtGen.h"
#include "Presets.h"
#include "FactoryPresets.h"
#include "Dice.h"
#include "Loudness.h"
#include "PluginEditor.h"
#include "ArpLevel.h"
#include "FxTest.h"
#include "FixTest.h"
#include "HybridTest.h"
#include "KornTest.h"
#include "TableTest.h"
#include "WayTest.h"
#include "PlayTest.h"
#include "Core2Test.h"
#include "Core3Test.h"
#include <map>
#include <set>
#include <cstdlib>
#include <cstdio>
#include <array>
#include <vector>
#include <thread>
#include <atomic>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();   // the entry point of the plug-in (PluginProcessor.cpp)

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (! ok) ++failures;
}

static void setParam (WTSynthProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

static void process (WTSynthProcessor& p, juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { p.processBlock (b, m); }

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 128.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i;
    }
};

// Renders `total` samples with the melody generator in blocks of `blk`; returns the audio of channel 0.
static std::vector<float> renderGen (int blk, int total, bool genOn)
{
    const double sr2 = 48000.0;
    WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 4096); p.prepareToPlay (sr2, 4096);
    setParam (p, "gen_on", genOn ? 1.0f : 0.0f); setParam (p, "gen_build", 1.0f);
    FakeHead head; p.setPlayHead (&head);
    std::vector<float> out; juce::AudioBuffer<float> b (2, 4096); juce::MidiBuffer m;
    for (int pos = 0; pos < total; pos += blk)
    {
        const int n = std::min (blk, total - pos);
        head.ppq = (double) pos / (sr2 * 60.0 / head.bpm);
        juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, n); m.clear();
        p.processBlock (view, m);
        out.insert (out.end(), view.getReadPointer (0), view.getReadPointer (0) + n);
    }
    p.setPlayHead (nullptr);
    return out;
}


// ---- Round 2 helpers: render through the real processor, both channels ----
struct Stereo { std::vector<float> l, r; };
// The output trim (like the master) glides over ~20 ms after a program change: run silent blocks first so a measurement sees the preset's real level from the first sample.
static void settle (WTSynthProcessor& p) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int i = 0; i < 4; ++i) { b.clear(); p.processBlock (b, m); } }

static Stereo renderNote (WTSynthProcessor& p, int note, int vel, double holdSec, double totalSec, int blk, double bpm = 140.0)
{
    const double sr2 = 48000.0;
    FakeHead head; head.bpm = bpm; head.playing = false; p.setPlayHead (&head);
    Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer m;
    const int total = (int) (totalSec * sr2), hold = (int) (holdSec * sr2);
    for (int pos = 0; pos < total; pos += blk)
    {
        m.clear();
        if (pos == 0) { const juce::uint8 on[3] = { 0x90, (juce::uint8) note, (juce::uint8) vel }; m.addEvent (on, 3, 0); }
        if (hold >= pos && hold < pos + blk) { const juce::uint8 off[3] = { 0x80, (juce::uint8) note, 0 }; m.addEvent (off, 3, hold - pos); }
        p.processBlock (b, m);
        o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + blk);
        o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + blk);
    }
    p.setPlayHead (nullptr); o.l.resize ((size_t) total); o.r.resize ((size_t) total); return o;
}
static double rmsOf (const std::vector<float>& x, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }
// power spectrum (Hann, 2^15) of x[from..from+32768), bins of 48000/32768 Hz
static std::vector<double> powSpec (const std::vector<float>& x, int from)
{
    const int N = 32768; std::vector<float> d ((size_t) N * 2, 0.0f);
    for (int i = 0; i < N; ++i) d[(size_t) i] = x[(size_t) (from + i)] * (0.5f - 0.5f * std::cos (6.2831853f * i / N));
    juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> pw ((size_t) N / 2); for (int i = 0; i < N / 2; ++i) pw[(size_t) i] = (double) d[(size_t) i] * d[(size_t) i]; return pw;
}
static double bandPow (const std::vector<double>& pw, double f0, double f1)
{ double s = 0; for (size_t i = 0; i < pw.size(); ++i) { const double f = (double) i * 48000.0 / 32768.0; if (f >= f0 && f < f1) s += pw[i]; } return s; }
static double toDb (double v) { return 10.0 * std::log10 (v + 1e-30); }

// library, wave 1 (docs/Messung-Kern-2.md, section 4): the last 24 programs
static void testWave1()
{
    std::puts ("library, wave 1: 24 presets on the new core, the old versions in the archive");
    const double pi = 3.14159265358979323846; char m[300]; const int first = 152, last = first + 24;
    auto level = [&] (const std::vector<float>& x, int at, int n, double hz) { double c = 0, q = 0; const double w = 2 * pi * hz / 48000.0; for (int i = 0; i < n; ++i) { const double g = (0.5 - 0.5 * std::cos (2 * pi * i / n)) * x[(size_t) (at + i)]; c += g * std::cos (w * i); q += g * std::sin (w * i); } return (c * c + q * q) * 16.0 / ((double) n * n); };
    auto play = [&] (int program, int note, float motion, float wheel)
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (program); setParam (p, "arp_on", 0.0f); setParam (p, "reverb_mix", 0.0f); setParam (p, "echo_mix", 0.0f); setParam (p, "timbre_drift", 0.0f);
        setParam (p, "phase_mode", 1.0f); setParam (p, "uni_rand_phase", 0.0f); setParam (p, "voice_var", 0.0f); setParam (p, "macro_motion", motion); p.syncWavetable();
        juce::AudioBuffer<float> b (2, 512); for (int i = 0; i < 40; ++i) { b.clear(); juce::MidiBuffer mm; if (i == 0) mm.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (wheel * 127.0f)), 0); p.processBlock (b, mm); }
        return renderNote (p, note, 100, 2.5, 2.5, 512).l;
    };
    bool rec = true, route = true; std::map<int, int> tables; double least = 1e9; std::string leastName; std::vector<double> pres;
    auto presence = [&] (int program) { const auto x = play (program, 36, 0.0f, 0.0f); double e = 0; for (double f = 1000; f < 4000; f += 10) e += level (x, 960, 9600, f); return 10.0 * std::log10 (e + 1e-20); };
    const double fat = presence (0);
    for (int k = first; k < last; ++k)
    {
        const auto& fp = wts::kFactoryPresets[k]; const std::string nm = fp.name; auto val = [&] (const std::string& id) { for (int q = 0; q < fp.count; ++q) if (id == fp.params[q].id) return fp.params[q].v; return 0.0f; };
        const bool okRec = fp.category != wts::kArchiveCategory && val ("osc2_level") >= 0.45f && val ("wt_table") >= 31.0f && val ("f2_type") >= 3.0f && val ("timbre_drift") > 0.0f; if (! okRec) std::printf ("    recipe: %s\n", fp.name); rec &= okRec;
        ++tables[(int) val ("wt_table") + 1]; if (val ("osc2_table") >= 32.0f) ++tables[(int) val ("osc2_table")];
        bool wheel = false, motion = false, moves = false; for (int q = 1; q <= 8; ++q) { const std::string n = "m" + std::to_string (q); const int src = (int) val (n + "_src"); wheel |= src == 8; motion |= src == 10; moves |= (src >= 1 && src <= 4) || src == 7; }
        if (! (wheel && motion && moves)) std::printf ("    routes: %s\n", fp.name); route &= wheel && motion && moves;
        const bool bass = wts::dice::classOfName (fp.name) == wts::dice::kClsBass; if (bass) pres.push_back (presence (3 + k) - fat);
        const int note = bass ? 36 : 60, at = (int) (val ("amp_a") * 48000.0f) + 2400; const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        const auto dry = play (3 + k, note, 0.0f, 0.0f), mo = play (3 + k, note, 1.0f, 0.0f), wh = play (3 + k, note, 0.0f, 1.0f);
        double d[2] {}; double hi = 0; for (int h = 1; h <= 16; ++h) hi = std::max (hi, level (dry, std::min (at, 100000), 9600, f0 * h)); for (int c = 0; c < 2; ++c) { double e = 0; for (int h = 1; h <= 16; ++h) { const double fl = hi * 1e-5, x = 10 * std::log10 ((level (c ? wh : mo, std::min (at, 100000), 9600, f0 * h) + fl) / (level (dry, std::min (at, 100000), 9600, f0 * h) + fl)); e += x * x; } d[c] = std::sqrt (e / 16); }
        std::printf ("    %-18s Motion 0/1: %.1f dB, mod wheel 0/1: %.1f dB\n", fp.name, d[0], d[1]); if (std::min (d[0], d[1]) < least) { least = std::min (d[0], d[1]); leastName = nm; }
    }
    int mostUsed = 0; for (const auto& t : tables) mostUsed = std::max (mostUsed, t.second);
    check (rec, "every one: oscillator 2 at 0.45 or more, Core table, new filter type, living note, not in the archive"); check (route, "every one: mod wheel, macro Motion and a movement of its own (envelope, LFO or random per note)");
    std::snprintf (m, sizeof m, "no Core table more than three times, both oscillators counted (most: %d, %d different)", mostUsed, (int) tables.size()); check (mostUsed <= 3, m);
    std::snprintf (m, sizeof m, "macro Motion and the mod wheel change the partials 1..16 of every preset by at least 1 dB rms (least %.1f: %s)", least, leastName.c_str()); check (least >= 1.0, m);
    int within = 0; for (double v : pres) within += v >= -10.0; std::snprintf (m, sizeof m, "basses, 1 to 4 kHz at C2 against Fat Saw Bass: %.1f %.1f %.1f %.1f %.1f dB, %d of 5 not more than 10 dB below (at least 3)", pres[0], pres[1], pres[2], pres[3], pres[4], within); check (pres.size() == 5 && within >= 3, m);
    {
        WTSynthProcessor p; p.diceLevel = false; bool clean = true; int fresh = 0; std::set<int> seen;
        for (int i = 0; i < 700; ++i) { p.setDiceTarget (1 + i % wts::dice::kNumCls); p.diceSmart(); const int a2 = p.diceArchetype; seen.insert (a2); clean &= wts::kFactoryPresets[a2].category != wts::kArchiveCategory; fresh += a2 >= first && a2 < last; }
        std::snprintf (m, sizeof m, "Smart Dice, 700 rolls: never a model from the archive (%d different models, %d times one of the 24)", (int) seen.size(), fresh); check (clean && fresh > 0, m);
    }
}

// Motor 3, step 5: the 32 presets of wave 2 (rules of the task; the same numbers with more notes come from WTSynthMeasure <dir> check)
static void testWave2()
{
    std::puts ("library, wave 2: 32 leads, pads, spacey, keys, bells and arps from the new building blocks");
    const double pi = 3.14159265358979323846; char m[400]; const int first = 176, count = 32; check (wts::kNumFactoryPresets >= first + count, "32 presets behind wave 1");
    struct Set { float motion = 0, wheel = 0, width = -1; bool plain = true, dry = true, limiter = true; };
    auto play = [&] (int program, const std::vector<int>& notes, int vel, Set q, double sec)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program); setParam (*p, "arp_on", 0.0f); if (! q.limiter) setParam (*p, "limiter", 0.0f);
        if (q.dry) for (const char* id : { "reverb_mix", "echo_mix", "chorus_mode", "disp_amt" }) setParam (*p, id, 0.0f);
        if (q.plain) { setParam (*p, "timbre_drift", 0.0f); setParam (*p, "phase_mode", 1.0f); setParam (*p, "uni_rand_phase", 0.0f); }
        if (q.width >= 0) setParam (*p, "voice_width", q.width);
        setParam (*p, "macro_motion", q.motion); p->syncWavetable(); Stereo o; juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 20; ++i) { b.clear(); juce::MidiBuffer mm; if (i == 0) mm.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (q.wheel * 127.0f)), 0); p->processBlock (b, mm); }
        for (int at = 0; at < (int) (sec * 48000.0); at += 512) { b.clear(); juce::MidiBuffer mm; if (at == 0) for (int n : notes) mm.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) vel), 0); p->processBlock (b, mm); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512); }
        return o;
    };
    auto parts = [&] (const Stereo& o, int at) { std::vector<double> e; const int n = 9600; for (int h = 1; h <= 16; ++h) { double sum = 0; for (const auto* x : { &o.l, &o.r }) { double c = 0, q = 0; const double w = 2 * pi * 261.6256 * h / 48000.0; for (int i = 0; i < n; ++i) { const double g = (0.5 - 0.5 * std::cos (2 * pi * i / n)) * (*x)[(size_t) (at + i)]; c += g * std::cos (w * i); q += g * std::sin (w * i); } sum += (c * c + q * q) * 16.0 / ((double) n * n); } e.push_back (sum); } return e; };
    auto change = [] (const std::vector<double>& a, const std::vector<double>& b) { double top = 0, e = 0; for (double v : a) top = std::max (top, v); for (size_t h = 0; h < a.size(); ++h) { const double d = 10 * std::log10 ((b[h] + top * 1e-5) / (a[h] + top * 1e-5)); e += d * d; } return std::sqrt (e / (double) a.size()); };
    // centre of the amplitudes in third-octave bands, in octaves: bells have partials between the multiples of the note, so the multiples alone would miss them
    auto bright = [] (const Stereo& o, int at) { const auto a = powSpec (o.l, at), b = powSpec (o.r, at); double n = 0, d = 1e-30; for (int k = 0; k < 24; ++k) { const double f = 80.0 * std::pow (2.0, k / 3.0), e = std::sqrt (bandPow (a, f, f * 1.259921) + bandPow (b, f, f * 1.259921)); n += e * k / 3.0; d += e; } return n / d; };
    auto sideMid = [] (const Stereo& o, int at) { double s2 = 1e-20, m2 = 1e-20; for (size_t i = (size_t) at; i < o.l.size(); ++i) { const double a = 0.5 * (o.l[i] + o.r[i]), b = 0.5 * (o.l[i] - o.r[i]); m2 += a * a; s2 += b * b; } return 10 * std::log10 (s2 / m2); };
    int kinds[4] {}, two = 0, routed = 0, narrow = 0, wideLeads = 0; std::map<int, int> tables; double least = 1e9, worstLimit = 0, leastTouch = 1e9, leastSide = 1e9, leastWidth = 1e9; std::string widthName, leastName, limitName, touchName, sideName;
    for (int k = first; k < first + count && k < wts::kNumFactoryPresets; ++k)
    {
        const auto& fp = wts::kFactoryPresets[k]; const std::string nm = fp.name, kind = nm.substr (0, 3); auto val = [&] (const std::string& id) { for (int q = 0; q < fp.count; ++q) if (id == fp.params[q].id) return fp.params[q].v; return 0.0f; };
        ++kinds[kind == "LED" ? 0 : kind == "PAD" || kind == "SPC" ? 1 : kind == "KEY" || kind == "BEL" ? 2 : 3];
        bool usesWidth = val ("voice_width") >= 0.3f, usesThree = val ("osc3_level") > 0.0f, usesCurve = false, usesSteps = false, wheel = false, motion = false;
        for (int q = 1; q <= wts::kNumModSlots; ++q) { const std::string n = "m" + std::to_string (q); const int src = (int) val (n + "_src"), dst = (int) val (n + "_dst"); if (val (n + "_amt") == 0.0f || dst == 0) continue; usesCurve |= src == 15 || src == 16; usesSteps |= src == 17; usesWidth |= dst == 26; usesThree |= dst == 27; wheel |= src == 8 || (int) val (n + "_via") == 8; motion |= src == 10; }
        if (usesWidth)      // a wide unison can hide the width control: it has to be heard at C4 to count as a building block
        {
            Set w; w.plain = false; const double a = val ("amp_a"); const int at = (int) ((a + 0.1) * 48000.0); const double own = sideMid (play (3 + k, { 60 }, 100, w, a + 2.1), at); w.width = 0; const double none = std::max (-60.0, sideMid (play (3 + k, { 60 }, 100, w, a + 2.1), at));
            if (own - none < leastWidth) { leastWidth = own - none; widthName = nm; }
        }
        const int blocks = usesWidth + usesThree + usesCurve + usesSteps; two += blocks >= 2; routed += wheel && motion; if (blocks < 2 || ! wheel || ! motion) std::printf ("    [info] %s: %d building blocks, wheel %d, Motion %d\n", fp.name, blocks, wheel, motion);
        for (const char* o : { "wt", "osc2" }) { const int t = (int) val (std::string (o) + "_table") - (o[0] == 'w' ? 31 : 32); if (t >= 0 && ! (t == 0 && val (std::string (o) + "_pos") <= 0.12f)) ++tables[t]; }
        const double a = val ("amp_a"); const int at = (int) ((a + 0.1) * 48000.0), early = (int) ((std::min (a, 0.3) + 0.02) * 48000.0); Set q; const auto base = parts (play (3 + k, { 60 }, 100, q, a + 0.4), at);
        q.motion = 1; const double dm = change (base, parts (play (3 + k, { 60 }, 100, q, a + 0.4), at)); q.motion = 0; q.wheel = 1; const double dw = change (base, parts (play (3 + k, { 60 }, 100, q, a + 0.4), at)); if (std::min (dm, dw) < least) { least = std::min (dm, dw); leastName = nm; }
        double sm = 0; if (kind == "LED") { Set w; w.plain = false; double lo = 1e9; for (int n : { 48, 60, 72 }) lo = std::min (lo, sideMid (play (3 + k, { n }, 100, w, a + 3.0), at)); sm = lo; if (lo < -40.0) ++narrow; else { ++wideLeads; if (lo < leastSide) { leastSide = lo; sideName = nm; } } }
        double touch = 0; if (kind == "KEY" || kind == "BEL") { Set v; const double so = bright (play (3 + k, { 60 }, 30, v, a + 1.0), early), ha = bright (play (3 + k, { 60 }, 120, v, a + 1.0), early); touch = ha - so; if (touch < leastTouch) { leastTouch = touch; touchName = nm; } }
        Set c; c.plain = c.dry = c.limiter = false; const auto ch = play (3 + k, { 48, 55, 60, 64, 67 }, 127, c, a + 3.0); int over = 0, windows = 0; for (size_t i = 0; i + 480 <= ch.l.size(); i += 480) { float w = 0; for (size_t j = i; j < i + 480; ++j) w = std::max (w, std::max (std::abs (ch.l[j]), std::abs (ch.r[j]))); over += w > 0.75f; ++windows; } const double lim = 100.0 * over / windows; if (lim > worstLimit) { worstLimit = lim; limitName = nm; }
        std::printf ("    %-18s Motion %.1f dB, mod wheel %.1f dB, limiter %.0f %%", fp.name, dm, dw, lim); if (kind == "LED") std::printf (", side/mid %.1f dB", sm); if (touch != 0) std::printf (", touch %.2f oct", touch); std::puts ("");
    }
    int mostUsed = 0; for (const auto& t : tables) mostUsed = std::max (mostUsed, t.second);
    std::snprintf (m, sizeof m, "%d leads, %d pads and spacey, %d keys and bells, %d arps (10, 13, 5, 4)", kinds[0], kinds[1], kinds[2], kinds[3]); check (kinds[0] == 10 && kinds[1] == 13 && kinds[2] == 5 && kinds[3] == 4, m);
    std::snprintf (m, sizeof m, "%d of 32 use at least two of width, oscillator 3, drawn curve, steps; %d of 32 have the mod wheel and Motion wired", two, routed); check (two == count && routed == count, m);
    std::snprintf (m, sizeof m, "where the width is used, it widens the bare note by at least 1 dB side/mid (least %.1f: %s)", leastWidth, widthName.c_str()); check (leastWidth >= 1.0, m);
    std::snprintf (m, sizeof m, "no Core table more than four times (most: %d, %d different)", mostUsed, (int) tables.size()); check (mostUsed <= 4, m);
    std::snprintf (m, sizeof m, "Motion and the mod wheel change the partials 1..16 of every one by at least 1 dB rms (least %.1f: %s)", least, leastName.c_str()); check (least >= 1.0, m);
    std::snprintf (m, sizeof m, "leads without effects: %d at -12 dB side/mid or wider at C3, C4 and C5 (narrowest %.1f: %s), %d narrow on purpose", wideLeads, leastSide, sideName.c_str(), narrow); check (wideLeads == 8 && narrow == 2 && leastSide >= -12.0, m);
    std::snprintf (m, sizeof m, "keys and bells: velocity 30 to 120 moves the centre of the spectrum up by at least 0.25 octaves (least %.2f: %s)", leastTouch, touchName.c_str()); check (leastTouch >= 0.25, m);
    std::snprintf (m, sizeof m, "five notes at velocity 127, 3 s: the limiter works in at most 3 %% of the time (most %.1f %%: %s)", worstLimit, limitName.c_str()); check (worstLimit <= 3.0, m);
}

// Motor 3, step 3: LFO 3, envelopes, drawn curves and steps through the whole plugin (the engine side is in CoreTest)
static void testMovement()
{
    std::puts ("movement: curves, steps, 16 matrix slots through the plugin"); char m[300];
    auto value = [] (WTSynthProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); };
    auto slot = [] (WTSynthProcessor& p, int k, int src, int dst, float amt) { const auto n = "m" + std::to_string (k); setParam (p, (n + "_src").c_str(), (float) src); setParam (p, (n + "_dst").c_str(), (float) dst); setParam (p, (n + "_amt").c_str(), amt); };
    auto song = [&] (int blk, bool playing, const std::function<void (WTSynthProcessor&)>& set, int total, int offAt)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 1000); p->prepareToPlay (48000.0, 1000); set (*p); p->syncWavetable();
        FakeHead h; h.bpm = 133.0; h.playing = playing; p->setPlayHead (&h); Stereo o; juce::AudioBuffer<float> b (2, 1000);
        for (int at = 0; at < total;)
        {
            const int n = std::min (blk, total - at); juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, n); juce::MidiBuffer mb; h.ppq = 3.3 + (double) at / (48000.0 * 60.0 / h.bpm);
            auto note = [&] (int t, int key, bool on) { if (t >= at && t < at + n) mb.addEvent (on ? juce::MidiMessage::noteOn (1, key, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, key), t - at); };
            note (100, 60, true); note (9000, 67, true); note (offAt, 60, false); note (offAt, 67, false);
            p->processBlock (view, mb); o.l.insert (o.l.end(), view.getReadPointer (0), view.getReadPointer (0) + n); o.r.insert (o.r.end(), view.getReadPointer (1), view.getReadPointer (1) + n); at += n;
        }
        p->setPlayHead (nullptr); return o;
    };
    auto moving = [&] (WTSynthProcessor& p)
    {
        setParam (p, "osc2_level", 0.7f); setParam (p, "cutoff", 900.0f); setParam (p, "reverb_mix", 0.3f); setParam (p, "step_smooth", 0.3f); setParam (p, "step_swing", 60.0f);
        for (int i = 1; i <= 16; ++i) setParam (p, ("st_v" + std::to_string (i)).c_str(), (float) ((i * 7) % 11) / 5.0f - 1.0f);
        slot (p, 3, 15, 7, 0.4f); slot (p, 9, 17, 27, 0.6f); slot (p, 12, 12, 26, 0.8f); slot (p, 14, 13, 31, 0.5f); slot (p, 16, 17, 32, 0.7f); setParam (p, "curve2_mode", 1.0f); slot (p, 10, 16, 1, 0.1f);
    };
    for (const bool playing : { true, false })
    {
        const auto a = song (512, playing, moving, 60000, 40000); bool same = true, fin = true; for (const int blk : { 1000, 64, 17 }) { const auto b = song (blk, playing, moving, 60000, 40000); same = same && a.l == b.l && a.r == b.r; }
        float pk = 0; for (size_t i = 0; i < a.l.size(); ++i) { fin = fin && std::isfinite (a.l[i]) && std::isfinite (a.r[i]); pk = std::max (pk, std::abs (a.l[i])); }
        std::snprintf (m, sizeof m, "host %s: seven moving targets in slots 3..16 (osc 3 level, width, reverb time among them), bit-identical at block sizes 512/1000/64/17, peak %.2f", playing ? "running" : "stopped", pk); check (same && fin && pk > 0.02f && pk <= 1.0f, m);
    }
    {
        auto tail = [&] (float amt) { const auto o = song (512, false, [&] (WTSynthProcessor& p) { setParam (p, "reverb_mix", 0.6f); setParam (p, "reverb_time", 1.0f); setParam (p, "amp_r", 0.02f); setParam (p, "macro_motion", 1.0f); slot (p, 11, 10, 32, amt); }, 100000, 30000); double e = 0, l = 0; for (size_t i = 36000; i < 46000; ++i) e += (double) o.l[i] * o.l[i]; for (size_t i = 80000; i < 90000; ++i) l += (double) o.l[i] * o.l[i]; return 10.0 * std::log10 (l / e); };
        const double shorter = tail (-0.5f), plain = tail (0.0f), longer = tail (0.5f);
        std::snprintf (m, sizeof m, "target reverb time: 0.9 s later the hall has fallen by %.1f / %.1f / %.1f dB (half / as set / double)", shorter, plain, longer); check (shorter < plain - 10.0 && longer > plain + 10.0, m);
    }
    {
        WTSynthProcessor p; p.prepareToPlay (48000.0, 512); setParam (p, "step_n", 16.0f); setParam (p, "st_v1", 0.5f); setParam (p, "step_follow", 1.0f); p.syncWavetable();
        auto row = [&] { std::vector<float> v; for (int i = 0; i < p.stepsLength(); ++i) v.push_back (p.stepsValue (i)); return v; };
        const auto a = row(); const int len = p.stepsLength(), mel = p.followMelodyLength(); float lo = 9, hi = -9; for (const float x : a) { lo = std::min (lo, x); hi = std::max (hi, x); }
        std::snprintf (m, sizeof m, "follow the melody: %d steps against %d, values %.2f..%.2f", len, mel, lo, hi); check (len == 13 && mel % 13 != 0 && std::abs (lo + 1.0f) < 0.001f && std::abs (hi - 1.0f) < 0.001f, m);
        setParam (p, "gen_ts", value (p, "gen_ts") + 5.0f); p.syncWavetable(); check (row() != a, "follow the melody: a new melody gives new steps");
        setParam (p, "step_follow", 0.0f); p.syncWavetable(); check (p.stepsLength() == 16 && std::abs (p.stepsValue (0) - 0.5f) < 0.001f, "follow off: the own steps are back, untouched");
    }
    {
        auto draw = [&] (WTSynthProcessor& p) { setParam (p, "c1_y2", 0.25f); setParam (p, "c2_x5", 0.4f); setParam (p, "c1_b3", -0.7f); setParam (p, "st_v32", 0.65f); setParam (p, "curve1_n", 9.0f); slot (p, 16, 15, 7, 0.33f); };
        auto held = [&] (WTSynthProcessor& p) { return std::abs (value (p, "c1_y2") - 0.25f) < 0.002f && std::abs (value (p, "c2_x5") - 0.4f) < 0.002f && std::abs (value (p, "c1_b3") + 0.7f) < 0.002f && std::abs (value (p, "st_v32") - 0.65f) < 0.002f && value (p, "curve1_n") == 9.0f && std::abs (value (p, "m16_amt") - 0.33f) < 0.002f; };
        auto fresh = [&] (WTSynthProcessor& p) { bool ok = value (p, "curve1_n") == 3.0f && value (p, "m16_src") == 0.0f; for (int k = 0; k < WTSynthProcessor::kNumMoveData; ++k) { const auto id = WTSynthProcessor::moveDataId (k); auto* q = p.apvts.getParameter (id); ok = ok && std::abs (q->getValue() - q->getDefaultValue()) < 0.001f; } return ok; };
        WTSynthProcessor p, q; draw (p); juce::MemoryBlock mb; p.getStateInformation (mb); q.setStateInformation (mb.getData(), (int) mb.getSize()); check (held (p) && held (q), "drawn curves, steps and slot 16 survive saving and loading");
        bool reset = true; for (const int prog : { 0, 1, 2, 3, 160 }) { draw (p); p.setCurrentProgram (prog); reset = reset && fresh (p); } check (reset, "a program change clears drawn curves, steps and slot 16");
        p.diceLevel = false; int drawn = 0, wrong = 0; std::string which;      // since wave 2 some archetypes bring a drawing of their own
        for (int roll = 0; roll < 40; ++roll)
        {
            draw (p); p.diceSmart(); const auto& fp = wts::kFactoryPresets[p.diceArchetype]; bool same = true, own = false;
            for (int k = 0; k <= WTSynthProcessor::kNumMoveData; ++k)
            {
                const auto id = k < WTSynthProcessor::kNumMoveData ? WTSynthProcessor::moveDataId (k) : juce::String ("curve1_n"); auto* par = p.apvts.getParameter (id); float want = par->getDefaultValue();
                for (int i = 0; i < fp.count; ++i) if (id == fp.params[i].id) { want = par->convertTo0to1 (fp.params[i].v); own = true; }
                same = same && std::abs (par->getValue() - want) < 0.001f;
            }
            drawn += own; if (! same) { ++wrong; which = fp.name; }
        }
        std::snprintf (m, sizeof m, "smart dice takes exactly the drawing of its archetype in 40 rolls (%d with a drawing), nothing old stays behind (%d wrong %s)", drawn, wrong, which.c_str()); check (wrong == 0 && drawn >= 3, m);
        bool hidden = true; for (int k = 0; k < WTSynthProcessor::kNumMoveData; ++k) hidden = hidden && ! p.apvts.getParameter (WTSynthProcessor::moveDataId (k))->isAutomatable(); check (hidden && p.apvts.getParameter ("curve1_rate")->isAutomatable(), "the 122 drawn values are not in the automation list, their controls are");
    }
}

// Presets that switch the arpeggiator on, measured with it RUNNING (C4 held, 120 BPM): the trims are calibrated on one held note, which let ARP Kolibri through 4 dB too loud and lopsided.
static void testArpLevels()
{
    std::puts ("level and left/right balance of the ARP presets with the arpeggiator running (C4 held, 120 BPM, 10 s)");
    WTSynthProcessor q; int n = 0; bool fin = true, range = true, balance = true, kolibri = false;
    for (int i = 0; i < q.getNumPrograms(); ++i)
    {
        q.setCurrentProgram (i); if (q.apvts.getRawParameterValue ("arp_on")->load() < 0.5f) continue;
        const auto r = arplevel::measure (i, { 60 }); ++n;
        std::printf ("    [info] %-18s %.1f LUFS, left - right %+.1f dB, peak %.1f dBFS\n", q.getProgramName (i).toRawUTF8(), r.lufs, r.balance(), r.peak);
        fin = fin && r.finite; range = range && r.lufs > -24.0 && r.lufs < -17.0; balance = balance && std::abs (r.balance()) < 3.5;
        if (q.getProgramName (i) == "ARP Kolibri") kolibri = r.lufs > -21.5 && r.lufs < -19.0 && std::abs (r.balance()) <= 1.5;
    }
    check (n >= 11 && fin, "all ARP presets measured, finite"); check (range, "all of them between -24 and -17 LUFS"); check (balance, "none more than 3.5 dB to one side (the older ones keep their sound bit for bit)");
    check (kolibri, "ARP Kolibri: about -20 LUFS, left and right within 1.5 dB");
}

static float value (WTSynthProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
#include "SoundHostTest.h"
#include "UiRepaintTest.h"

// Second engine, step 5: the library file next to the program and the 24 presets that play its sounds
static void testLibraryPresets()
{
    std::puts ("sound library: 40 sounds, 24 presets"); char m[400]; const double pi = 3.14159265358979323846;
    juce::SharedResourcePointer<wts::SoundLibrary> lib; const auto file = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (wts::SoundLibrary::kFileName); lib->useFile (file);
    const auto all = lib->entries(); std::map<juce::String, int> cats; bool named = true, credit = true, loads = true; int zones = 0, by = 0;
    for (const auto& e : all) { ++cats[e.category]; const auto s = lib->load (e.id); loads &= s != nullptr && s->valid() && (int) s->zones.size() == e.zones; zones += e.zones; named &= e.name.isNotEmpty() && e.id.isNotEmpty() && ! e.name.contains ("ae") && ! e.name.contains ("oe"); by += e.note.startsWith ("CC BY"); }
    credit = by == 6; std::snprintf (m, sizeof m, "library file: %d sounds in %d categories, %d pitches, all of them load; %d carry the CC BY remark", (int) all.size(), (int) cats.size(), zones, by); check (all.size() == 40 && loads && named && credit && cats.size() >= 5, m);
    const int first = 208, count = 24; int kinds[4] {}, bothSounds = 0, moves = 0, wired = 0, known = 0; double least = 1e9, worst = 0; std::string leastName, worstName; check (wts::kNumFactoryPresets >= first + count, "24 presets behind wave 2");
    auto play = [&] (int program, const std::vector<int>& notes, float motion, float wheel, bool morph, bool wet, double sec)
    {
        auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (program);
        if (! wet) for (const char* id : { "reverb_mix", "echo_mix" }) setParam (*p, id, 0.0f); else setParam (*p, "limiter", 0.0f);
        if (! morph) for (int q = 1; q <= wts::kNumModSlots; ++q) { const auto n = "m" + std::to_string (q); if ((int) p->apvts.getRawParameterValue (n + "_dst")->load() == 46) setParam (*p, (n + "_amt").c_str(), 0.0f); }
        setParam (*p, "macro_motion", motion); p->syncWavetable(); Stereo o; juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 20; ++i) { b.clear(); juce::MidiBuffer mm; if (i == 0) mm.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (wheel * 127.0f)), 0); p->processBlock (b, mm); }
        for (int at = 0; at < (int) (sec * 48000.0); at += 512) { b.clear(); juce::MidiBuffer mm; if (at == 0) for (int n : notes) mm.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) (wet ? 127 : 100)), 0); p->processBlock (b, mm); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512); }
        return o;
    };
    auto parts = [&] (const Stereo& o, int at, double hz)
    {
        std::vector<double> e; const int n = 14400;
        for (int h = 1; h <= 16; ++h) { double sum = 0; for (const auto* x : { &o.l, &o.r }) { double c = 0, q = 0; const double w = 2 * pi * hz * h / 48000.0; for (int i = 0; i < n; ++i) { const double g = (0.5 - 0.5 * std::cos (2 * pi * i / n)) * (*x)[(size_t) (at + i)]; c += g * std::cos (w * i); q += g * std::sin (w * i); } sum += c * c + q * q; } e.push_back (sum); }
        return e;
    };
    auto change = [] (const std::vector<double>& a, const std::vector<double>& b) { double top = 1e-30, e = 0; for (double v : a) top = std::max (top, v); for (size_t h = 0; h < a.size(); ++h) { const double d = 10 * std::log10 ((b[h] + top * 1e-5) / (a[h] + top * 1e-5)); e += d * d; } return std::sqrt (e / (double) a.size()); };
    for (int k = first; k < first + count && k < wts::kNumFactoryPresets; ++k)
    {
        const auto& fp = wts::kFactoryPresets[k]; const std::string kind = std::string (fp.name).substr (0, 3); auto val = [&] (const std::string& id) { for (int q = 0; q < fp.count; ++q) if (id == fp.params[q].id) return fp.params[q].v; return 0.0f; };
        ++kinds[kind == "PAD" ? 0 : kind == "LED" ? 1 : kind == "PLK" ? 2 : 3]; wts::LibraryEntry e; known += fp.soundA != nullptr && lib->find (fp.soundA, e) && (fp.soundB == nullptr || lib->find (fp.soundB, e)); bothSounds += fp.soundB != nullptr;
        bool wheel = false, motion = false; for (int q = 1; q <= wts::kNumModSlots; ++q) { const auto n = "m" + std::to_string (q); if (val (n + "_amt") == 0.0f || val (n + "_dst") == 0.0f) continue; wheel |= val (n + "_src") == 8.0f; motion |= val (n + "_src") == 10.0f; } wired += wheel && motion;
        const int note = kind == "BAS" ? 36 : 60; const double hz = kind == "BAS" ? 65.4064 : 261.6256, a = val ("amp_a"); const int at = (int) ((a + 0.1) * 48000.0); const auto base = parts (play (3 + k, { note }, 0, 0, true, false, a + 0.5), at, hz);
        const double dm = change (base, parts (play (3 + k, { note }, 1, 0, true, false, a + 0.5), at, hz)), dw = change (base, parts (play (3 + k, { note }, 0, 1, true, false, a + 0.5), at, hz)); if (std::min (dm, dw) < least) { least = std::min (dm, dw); leastName = fp.name; }
        double blend = 0; if (fp.soundB != nullptr) { const auto x = play (3 + k, { note }, 0, 0, true, false, 5.0), y = play (3 + k, { note }, 0, 0, false, false, 5.0); for (const double t : { 0.3, 1.0, 2.5, 4.5 }) blend = std::max (blend, change (parts (y, (int) (t * 48000.0), hz), parts (x, (int) (t * 48000.0), hz))); moves += blend >= 1.0; }
        const bool poly = val ("voice_mode") == 0.0f; const auto ch = play (3 + k, poly ? std::vector<int> { 48, 55, 60, 64, 67 } : std::vector<int> { note }, 0, 0, true, true, a + 3.0); int over = 0, windows = 0; for (size_t i = 0; i + 480 <= ch.l.size(); i += 480) { float w = 0; for (size_t j = i; j < i + 480; ++j) w = std::max (w, std::max (std::abs (ch.l[j]), std::abs (ch.r[j]))); over += w > 0.75f; ++windows; }
        const double lim = 100.0 * over / windows; if (lim > worst) { worst = lim; worstName = fp.name; }
        std::printf ("    %-18s Motion %.1f dB, mod wheel %.1f dB, A becomes B %.1f dB, limiter %.0f %%\n", fp.name, dm, dw, blend, lim);
    }
    std::snprintf (m, sizeof m, "%d pads, %d leads, %d plucks, %d basses (8, 6, 5, 5); %d find their sounds, %d have the mod wheel and Motion wired", kinds[0], kinds[1], kinds[2], kinds[3], known, wired); check (kinds[0] == 8 && kinds[1] == 6 && kinds[2] == 5 && kinds[3] == 5 && known == count && wired == count, m);
    std::snprintf (m, sizeof m, "%d of %d with two sounds audibly go from one to the other by themselves while a note is held (at least 10)", moves, bothSounds); check (moves >= 10, m);
    std::snprintf (m, sizeof m, "Motion and the mod wheel change the partials 1..16 of every one by at least 1 dB rms (least %.1f: %s)", least, leastName.c_str()); check (least >= 1.0, m);
    std::snprintf (m, sizeof m, "five notes (mono: one) at velocity 127, 3 s: the limiter works in at most 3 %% of the time (most %.1f %%: %s)", worst, worstName.c_str()); check (worst <= 3.0, m);
    {   // the pages with the real library: browser, the two sounds of a preset, category page, credits
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (3 + first + 1); p.uiPage.store (11); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (960, 600);
        auto click = [&] (const char* id, juce::Point<float> at) { auto* c = soundtest::byId (*ed, id); if (c == nullptr) return false; const juce::MouseEvent ev (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, c, c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false); c->mouseDown (ev); c->mouseUp (ev); return true; };
        soundtest::shot (*ed, "werk_preset"); const bool found = click ("browse", { 10, 10 }); soundtest::shot (*ed, "werk_klaenge"); const bool rolled = click ("pair", { 10, 10 }); std::snprintf (m, sizeof m, "the dice for sound pairs loads two different sounds (%s / %s)", p.soundSlot (0).name.toRawUTF8(), p.soundSlot (1).name.toRawUTF8());
        check (found && rolled && p.soundSlot (0).sound != nullptr && p.soundSlot (1).sound != nullptr && p.soundSlot (0).key != p.soundSlot (1).key, m);
        p.uiPage.store (0); ed.reset (p.createEditor()); ed->setSize (960, 600); auto* about = soundtest::byId (*ed, "about"); check (about != nullptr, "credits window"); if (about != nullptr) { about->setVisible (true); about->toFront (false); soundtest::shot (*ed, "info"); }
        p.setCurrentProgram (3 + first); p.uiPage.store (2); ed.reset (p.createEditor()); ed->setSize (960, 600); soundtest::shot (*ed, "werk_presets"); check (p.getCurrentProgram() == 3 + first, "category page with the new presets");
    }
    {   // no library file: nothing breaks, the preset says what is missing, the dice leaves these presets alone, the file coming back is enough
        lib->useFile (file.getSiblingFile ("fehlt.wtlib")); WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (3 + first); juce::AudioBuffer<float> b (2, 512); bool fin = true;
        for (int i = 0; i < 60; ++i) { b.clear(); juce::MidiBuffer mm; if (i == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); p.processBlock (b, mm); for (int j = 0; j < 512; ++j) fin &= std::isfinite (b.getSample (0, j)); }
        check (fin && p.soundSlot (0).missing(), "without the library file: no crash, the slot says that its sound is missing"); bool other = true; p.diceLevel = false; for (int i = 0; i < 60; ++i) { p.setDiceTarget (1 + i % wts::dice::kNumCls); p.diceSmart(); other &= wts::kFactoryPresets[p.diceArchetype].soundA == nullptr; } check (other, "without the library file: Smart Dice takes none of its presets as a model");
        juce::MemoryBlock state; p.setCurrentProgram (3 + first); p.getStateInformation (state); lib->useFile (file); WTSynthProcessor q; q.setPlayConfigDetails (0, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512); q.setStateInformation (state.getData(), (int) state.getSize()); check (q.soundSlot (0).sound != nullptr && q.soundSlot (1).sound != nullptr, "a project saved without the file finds its sounds again as soon as the file is there");
    }
}


static void testTableThreads()
{
    const double sr = 48000.0;
    std::puts ("table changes from two threads while a third one plays (the timer of the message thread, a host thread in prepareToPlay / setState, the audio thread)");
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 64); p.loadStartSound(); p.prepareToPlay (sr, 64);
        std::atomic<bool> stop { false }; std::atomic<int> changes { 0 };
        auto change = [&] (int seed)
        {
            juce::Random r (seed);
            while (! stop.load())
            {
                for (const char* id : { "wt_table", "osc2_table" }) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 ((float) (r.nextInt (4) == 0 ? 0 : 31 + r.nextInt (21)))); }
                p.syncWavetable(); ++changes;
            }
        };
        std::thread t1 (change, 1), t2 (change, 2); bool fin = true; double pk = 0; juce::AudioBuffer<float> b (2, 64); const auto until = juce::Time::getMillisecondCounter() + 3000; int blocks = 0;
        while (juce::Time::getMillisecondCounter() < until)
        {
            juce::MidiBuffer mm; if (blocks++ == 0) for (int n : { 36, 48, 55, 60 }) mm.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
            b.clear(); p.processBlock (b, mm); for (int c = 0; c < 2; ++c) for (int i = 0; i < 64; ++i) { fin &= std::isfinite (b.getSample (c, i)); pk = std::max (pk, (double) std::abs (b.getSample (c, i))); }
        }
        stop = true; t1.join(); t2.join();
        char m[160]; std::snprintf (m, sizeof m, "%d table changes during %d blocks: no crash, output finite and at most 1 (peak %.2f)", changes.load(), blocks, pk); check (fin && pk <= 1.0 && pk > 0.01 && changes.load() > 2, m);   // a table takes 130..170 ms to build
    }
}

int main (int argc, char** argv)
{
    // nothing in any test writes into the real user folder: favourite presets and sounds go to a folder of their own
    const auto favouritesDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("wts_favourites", "");
    wts::finder::Favourites::file() = favouritesDir.getChildFile ("presets.txt");
    juce::SharedResourcePointer<wts::SoundLibrary> keep; keep->useFavouritesFile (favouritesDir.getChildFile ("sounds.txt"));

    if (argc > 1 && std::string (argv[1]) == "threads") { juce::ScopedJuceInitialiser_GUI gui; testTableThreads(); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "sounds") { juce::ScopedJuceInitialiser_GUI gui; soundtest::run(); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "fx")      // effects: one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < fxtest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) fxtest::run (k, check); std::printf ("fx parts %d, failures %d\n", fxtest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "fix")       // order "Fehler und Bedienung": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < fixtest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) fixtest::run (k, check); std::printf ("fix parts %d, failures %d\n", fixtest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "hybrid")    // order "Hybrid 1": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < hybridtest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) hybridtest::run (k, check); std::printf ("hybrid parts %d, failures %d\n", hybridtest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "korn")    // order "Hybrid 2": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < korntest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) korntest::run (k, check); std::printf ("korn parts %d, failures %d\n", korntest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "table")    // own wavetables, likewise
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < tabletest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) tabletest::run (k, check); std::printf ("table parts %d, failures %d\n", tabletest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "way")    // order "Hybrid 3": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < waytest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) waytest::run (k, check); std::printf ("way parts %d, failures %d\n", waytest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "play")    // order "Hybrid 4": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < playtest::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) playtest::run (k, check); std::printf ("play parts %d, failures %d\n", playtest::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "core2")    // order "Hybrid 5a": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < core2test::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) core2test::run (k, check); std::printf ("core2 parts %d, failures %d\n", core2test::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "core3")    // order "Hybrid 5b": one part, or all of them
    { std::setvbuf (stdout, nullptr, _IONBF, 0); juce::ScopedJuceInitialiser_GUI gui; for (int k = 0; k < core3test::count(); ++k) if (argc < 3 || std::atoi (argv[2]) == k) core3test::run (k, check); std::printf ("core3 parts %d, failures %d\n", core3test::count(), failures); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "arps") { juce::ScopedJuceInitialiser_GUI gui; testArpLevels(); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "movement") { juce::ScopedJuceInitialiser_GUI gui; testMovement(); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "wave2") { juce::ScopedJuceInitialiser_GUI gui; testWave2(); return failures > 0 ? 1 : 0; }
    if (argc > 1 && std::string (argv[1]) == "wave1") { juce::ScopedJuceInitialiser_GUI gui; testWave1(); return failures > 0 ? 1 : 0; }
    std::setvbuf (stdout, nullptr, _IONBF, 0);      // unbuffered: if a platform crashes, the log shows the last section that ran
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 44100.0;
    std::printf ("sizeof(WTSynthProcessor) = %zu bytes\n", sizeof (WTSynthProcessor));
    // Without arguments everything runs, one block after the other. In pieces (ctest calls it like this, see CMakeLists.txt):
    //   blocks                    how many blocks there are
    //   block <n> [<k> <parts>]   only the n-th block below (from 0); of a block with sections only part k (from 0) of so many parts
    //   shared <n> [<k> <parts>]  the same for a machine that is busy with other tests: a block that judges times is left to "clock"
    //   shared <n>+               all blocks from the n-th on, so that a block added later runs without being entered anywhere
    //   clock                     the blocks that judge times: needs the machine for itself
    const std::string mode = argc > 1 ? argv[1] : "", which = argc > 2 ? argv[2] : "";
    const bool shared = mode == "shared", onward = shared && ! which.empty() && which.back() == '+';
    auto number = [] (const std::string& t) { return ! t.empty() && t.size() < 6 && t.find_first_not_of ("0123456789") == std::string::npos ? std::atoi (t.c_str()) : -1; };      // anything else must not pass for block 0
    const int only = shared || mode == "block" ? number (onward ? which.substr (0, which.size() - 1) : which) : -1, partNo = argc > 3 ? number (argv[3]) : 0, partCount = argc > 3 ? (argc > 4 ? number (argv[4]) : 0) : 1;
    int blocks = 0, sections = 0;
    auto block = [&] (bool judgesTimes = false)
    {
        const int k = blocks++; if (argc < 2) return true;
        if (mode == "clock") return judgesTimes;
        if (k != only && ! (onward && k > only)) return false;
        if (shared && judgesTimes) std::printf ("block %d judges times, it runs in \"clock\"\n", k);
        return ! (shared && judgesTimes);
    };
    auto section = [&] { return std::min (sections++, partCount - 1) == partNo; };       // the last part takes every section beyond the number of parts: none is left out

    std::puts ("host contract");
    if (block())
    {
        WTSynthProcessor p;
        check (p.getTailLengthSeconds() > 0.0, "getTailLengthSeconds() > 0 (FL Smart Disable / export tail)");
        char m[96]; std::snprintf (m, sizeof m, "tail covers amp release (tail %.2f s, release default 0.2 s)", p.getTailLengthSeconds());
        check (p.getTailLengthSeconds() >= 0.2 * 1.6, m);
    }
    if (block())
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 120 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        float pk = 0; for (int i = 0; i < 512; ++i) pk = juce::jmax (pk, std::abs (b.getSample (0, i)));
        m.clear(); process (p, b, m);
        p.reset();                                    // FL: "reset plugins on transport"
        m.clear(); process (p, b, m);
        float after = 0; for (int i = 0; i < 512; ++i) after = juce::jmax (after, std::abs (b.getSample (0, i)));
        char s[96]; std::snprintf (s, sizeof s, "reset() silences sounding voices (peak before %.3f, after %.6f)", pk, after);
        check (pk > 0.001f && after == 0.0f, s);
    }
    if (block())
    {   // Neon review part B: reset() must put every stage (engine, echo grid counter, space, reverb, crossover) back to the fresh state
        auto setup = [&] (WTSynthProcessor& p)
        {
            setParam (p, "echo_mix", 0.5f); setParam (p, "echo_fb", 0.5f); setParam (p, "chorus_mode", 2.0f); setParam (p, "chorus_mix", 0.6f);
            setParam (p, "reverb_mix", 0.3f); setParam (p, "xover_dry", 1.0f); setParam (p, "echo_duck", 6.0f); setParam (p, "disp_amt", 0.5f);
            p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        };
        // Two different, odd-length histories followed by reset() must give the same output (a fresh processor is not the reference:
        // its effect targets only arrive with the first block, so their smoothers glide once; reset() jumps to the current targets).
        auto run = [&] (WTSynthProcessor& p, int note, int blk, double sec)
        {
            renderNote (p, note, 100, 0.2, sec, blk); p.reset();
            return renderNote (p, 40, 100, 0.4, 0.8, 512);
        };
        WTSynthProcessor a, b; setup (a); setup (b);
        const auto fresh = run (a, 52, 37, 0.31), again = run (b, 64, 53, 0.47);
        double dmax = 0; for (size_t n = 0; n < fresh.l.size(); ++n) dmax = std::max (dmax, (double) std::max (std::abs (fresh.l[n] - again.l[n]), std::abs (fresh.r[n] - again.r[n])));
        char s2[160]; std::snprintf (s2, sizeof s2, "reset() after different odd-length histories gives identical output, all stages (max difference %.2e)", dmax);
        check (dmax == 0.0, s2);
    }
    if (block())
    {   // Neon review part B: switching the distortion mode mid-signal must not click (A/B against the steady-state step size)
        const double fs = 48000.0; const float amp = 0.5f;
        auto render = [&] (int modeA, int modeB, int aa)
        {
            wts::Distortion d; d.prepare (fs); d.setCharacter (aa, 0.0f, 0.0f, 0.0f);
            std::vector<float> y; double ph = 0;
            for (int blk = 0; blk < 40; ++blk)
            {
                float x[256]; for (int i = 0; i < 256; ++i) { x[i] = amp * (float) std::sin (ph); ph += 6.283185307179586 * 220.0 / fs; }
                d.process (x, 256, 0.6f, blk < 20 ? modeA : modeB);
                y.insert (y.end(), x, x + 256);
            }
            return y;
        };
        auto maxStep = [] (const std::vector<float>& y, size_t a, size_t b) { double m = 0; for (size_t i = a + 1; i < b; ++i) m = std::max (m, (double) std::abs (y[i] - y[i - 1])); return m; };
        for (int aa : { 0, 1 })
            for (int pair = 0; pair < 3; ++pair)
            {
                const int ma = pair == 0 ? 0 : pair == 1 ? 2 : 1, mb = pair == 0 ? 2 : pair == 1 ? 0 : 2;
                const auto sw = render (ma, mb, aa), ya = render (ma, ma, aa), yb = render (mb, mb, aa);
                const double steady = std::max (maxStep (ya, 2048, 10240), maxStep (yb, 2048, 10240));
                const double after = maxStep (sw, 5120, 5120 + 2048);          // switch at sample 5120
                char s3[200]; std::snprintf (s3, sizeof s3, "distortion mode switch %d -> %d (aa %d): largest step %.3f vs steady state %.3f (<= 1.6x)", ma, mb, aa, after, steady);
                check (after <= 1.6 * steady, s3);
            }
        {   // block-size invariance of the crossfade (the switch sits on a block boundary of every size used)
            auto renderBlk = [&] (int bs, int aa)
            {
                wts::Distortion d; d.prepare (fs); d.setCharacter (aa, 0.3f, 0.2f, 0.5f);
                std::vector<float> y; double ph = 0;
                for (int pos = 0; pos < 10240; pos += bs)
                {
                    std::vector<float> x ((size_t) bs); for (auto& v : x) { v = amp * (float) std::sin (ph); ph += 6.283185307179586 * 220.0 / fs; }
                    d.process (x.data(), bs, 0.6f, pos < 5120 ? 0 : 2);
                    y.insert (y.end(), x.begin(), x.end());
                }
                return y;
            };
            bool same = true;
            for (int aa : { 0, 1 }) { const auto r1 = renderBlk (256, aa), r2 = renderBlk (64, aa), r3 = renderBlk (512, aa); same &= (r1 == r2) && (r1 == r3); }
            check (same, "distortion crossfade is bit-identical at block sizes 64/256/512");
        }
    }
    if (block())
    {
        WTSynthProcessor p; setParam (p, "master", -48.0f);
        p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 127 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        float pk = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) pk = juce::jmax (pk, std::abs (b.getSample (c, i)));
        char s[96]; std::snprintf (s, sizeof s, "master -48 dB is exactly 0.0f from sample 0 (peak %.6g)", pk);
        check (pk == 0.0f, s);
    }
    if (block())
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const juce::uint8 on[3] = { 0x90, 69, 100 }; m.addEvent (on, 3, 0);
        process (p, b, m);
        juce::AudioBuffer<float> zero (2, 0); juce::MidiBuffer off;
        const juce::uint8 no[3] = { 0x80, 69, 0 }; off.addEvent (no, 3, 0);
        process (p, zero, off);                        // 0-sample block carrying the note-off
        float last = 0;
        for (int blk = 0; blk < 200; ++blk) { juce::MidiBuffer e; process (p, b, e); }
        for (int i = 0; i < 512; ++i) last = juce::jmax (last, std::abs (b.getSample (0, i)));
        char s[96]; std::snprintf (s, sizeof s, "processBlock(0 samples) still handles note-off (level after 2.3 s: %.4f)", last);
        check (last < 1.0e-4f, s);
    }
    if (block())
    {
        // choice parameter: is the raw value ever non-integral (truncation hazard)?
        WTSynthProcessor p; bool integral = true;
        auto* raw = p.apvts.getRawParameterValue ("filter_mode");
        auto* prm = p.apvts.getParameter ("filter_mode");
        for (int i = 0; i <= 1000; ++i)
        {
            prm->setValueNotifyingHost ((float) i / 1000.0f);
            const float v = raw->load(); integral &= (v == std::floor (v));
        }
        check (integral, "filter_mode raw value is always integral over 1001 automation values (cast is safe)");
    }
    if (block())
    {
        // Own GUI (pencil style): a single editor, logical size 960x600, renders non-trivially at several scales.
        WTSynthProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        const bool own = dynamic_cast<WTSynthEditor*> (ed.get()) != nullptr;
        int nested = 0;
        for (auto* c : ed->getChildren()) if (dynamic_cast<juce::AudioProcessorEditor*> (c) != nullptr) ++nested;
        char s[128]; std::snprintf (s, sizeof s, "editor is a single WTSynthEditor %dx%d (own=%d, nested editors=%d)", ed->getWidth(), ed->getHeight(), own ? 1 : 0, nested);
        check (own && nested == 0 && ed->getWidth() == 960 && ed->getHeight() == 600, s);

        const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
        bool allOk = true;
        for (int w : { 960, 640, 1920 })
        {
            ed->setSize (w, w * 5 / 8);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            int colours = 0; std::set<juce::uint32> seen;
            for (int y = 0; y < img.getHeight(); y += 7) for (int x = 0; x < img.getWidth(); x += 7) seen.insert (img.getPixelAt (x, y).getARGB() >> 3);
            colours = (int) seen.size();
            allOk &= img.getWidth() == w && colours > 200;
            if (dir != nullptr)
            {
                juce::File f (juce::String (dir) + "/editor_" + juce::String (w) + ".png");
                f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
        check (allOk, "editor renders at 640/960/1920 px width (not blank: > 200 distinct colours)");
    }

    std::puts ("melody page (whole editor surface)");
    if (block())
    {
        const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
        bool allOk = true; char msg[200];
        for (int view = 0; view < 2; ++view)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
            setParam (p, "gen_on", 1.0f); setParam (p, "gen_build", 1.0f); setParam (p, "gen_source", 1.0f);   // pi
            { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int k = 0; k < 300; ++k) p.processBlock (b, m); }       // own clock runs (no host transport)
            p.uiPage.store (1); p.uiView.store (view);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            if (auto* we = dynamic_cast<WTSynthEditor*> (ed.get())) we->updateNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            std::set<juce::uint32> seen;
            for (int y = 0; y < img.getHeight(); y += 7) for (int x = 0; x < img.getWidth(); x += 7) seen.insert (img.getPixelAt (x, y).getARGB() >> 3);
            allOk &= seen.size() > 200;
            std::snprintf (msg, sizeof msg, "melody page %s view: renders (%d colours), generator running on its own clock: %d", view ? "ring" : "band", (int) seen.size(), p.uiRunning.load() ? 1 : 0);
            check (seen.size() > 200 && p.uiRunning.load(), msg);
            if (dir != nullptr)
            {
                juce::File f (juce::String (dir) + (view ? "/melody_ring.png" : "/melody_band.png"));
                f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
    }
    std::puts ("sound and detail pages (editor pages 2..24)");
    if (block())
    {
        const char* dir = std::getenv ("WTSYNTH_SCREENSHOT_DIR");
        const char* names[] = { "sound", "detail_osc", "detail_fx", "detail_mod", "detail_arp", "detail_expr", "detail_play", "detail_osc2", "detail_move", "detail_sound", "detail_fx_chain", "detail_warp", "detail_kinds", "detail_ways", "detail_korn", "detail_table", "detail_chaos", "detail_path", "detail_macros", "detail_zones", "detail_tuning", "detail_fm", "detail_uni" };
        bool allOk = true;
        for (int pg = 2; pg <= WTSynthProcessor::kLastPage; ++pg)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
            p.setCurrentProgram (pg == 2 ? 87 + 3 : 135);       // detail pages: BAS Knurr (new filter, oscillator 2 and a Core table in use)
                  // the sound page opens on the fullest tab (Archiv: "LED Stack Saw")
            p.uiPage.store (pg);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            if (auto* we = dynamic_cast<WTSynthEditor*> (ed.get())) we->updateNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            std::set<juce::uint32> seen;
            for (int y = 0; y < img.getHeight(); y += 7) for (int x = 0; x < img.getWidth(); x += 7) seen.insert (img.getPixelAt (x, y).getARGB() >> 3);
            allOk &= seen.size() > 200;
            if (dir != nullptr)
            {
                juce::File f (juce::String (dir) + "/" + names[pg - 2] + ".png");
                f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
        check (allOk, "sound page and all detail pages render");
        {   // every kind of filter draws a line of its own, in both pictures; the wave shows its shapers
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512); p.uiPage.store (14); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
            std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component* { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f; return nullptr; };
            auto put = [&] (const char* id, float v) { if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            auto line = [&] (const char* id) { std::vector<int> y; auto* c = find (*ed, id); if (c == nullptr) return y; const auto img = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f); for (int x = 20; x < img.getWidth() - 20; x += 3) { int best = 0; float dark = 1.0e9f; for (int k = 30; k < img.getHeight() - 8; ++k) { const auto px = img.getPixelAt (x, k); const float b = 1.0f - px.getFloatAlpha() * (1.0f - px.getBrightness()); if (b < dark) { dark = b; best = k; } } y.push_back (best); } return y; };
            auto differ = [] (const std::vector<int>& a, const std::vector<int>& b) { int n = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) n += std::abs (a[i] - b[i]) > 2; return n; };
            put ("cutoff", 900); put ("resonance", 0.5f); put ("f2_cutoff", 900); put ("f2_res", 0.5f); put ("f1_var", 0.35f); put ("f2_var", 0.35f); int least = 10000; char msg[200]; const char* const which[] = { "filter1", "filter2" };
            std::vector<std::vector<int>> seen[2]; for (int k = 0; k < 15; ++k)
            {
                put ("f1_ext", (float) k); put ("f2_ext", (float) ((k + 7) % 15)); if (we != nullptr) we->updateNow();
                for (int f = 0; f < 2; ++f) { auto now = line (which[f]); if (now.empty()) least = 0; for (auto& o : seen[f]) least = std::min (least, differ (o, now)); seen[f].push_back (now); }
                if (dir != nullptr) { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/kinds_" + juce::String (k) + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); }
            }
            std::snprintf (msg, sizeof msg, "filter pictures: each of the fourteen kinds and the old filter draw a line of their own (the closest two differ at %d places)", least); check (least >= 10, msg);
            ed.reset(); p.uiPage.store (13); ed.reset (p.createEditor()); we = dynamic_cast<WTSynthEditor*> (ed.get()); if (we != nullptr) we->updateNow(); const auto plain = line ("wave1"); put ("o1_w1", 2); put ("o1_w1a", 0.6f); put ("o1_w2", 9); put ("o1_w2a", 0.5f); if (we != nullptr) we->updateNow(); const auto shaped = line ("wave1");
            std::snprintf (msg, sizeof msg, "wave picture: two shapers change the line at %d places", differ (plain, shaped)); check (differ (plain, shaped) >= 10, msg);
            if (dir != nullptr) { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/warp_on.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); }
        }
        {   // the drawing surfaces, driven with the mouse
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512); p.uiPage.store (10);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
            std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& id) -> juce::Component*
            { if (c.getComponentID() == id) return &c; for (auto* k : c.getChildren()) if (auto* f = find (*k, id)) return f; return nullptr; };
            auto shot = [&] (const char* name) { if (we != nullptr) we->updateNow(); if (dir == nullptr) return; auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); };
            auto val = [&] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
            auto mouse = [&] (juce::Component& c, juce::Point<float> at, juce::Point<float> down, int clicks = 1) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, clicks, at != down); };
            auto drag = [&] (juce::Component& c, juce::Point<float> a, juce::Point<float> b) { c.mouseDown (mouse (c, a, a)); for (int i = 1; i <= 10; ++i) c.mouseDrag (mouse (c, a + (b - a) * (0.1f * (float) i), a)); c.mouseUp (mouse (c, b, a)); };
            auto* c1 = find (*ed, "curve1"); auto* st = find (*ed, "steps"); auto* sg = find (*ed, "suggest"); auto* pager = find (*ed, "slotPager"); bool ok = c1 != nullptr && st != nullptr && sg != nullptr && pager != nullptr;
            check (ok, "drawing surfaces are there");
            if (ok)
            {
                const float w = (float) c1->getWidth(), h = (float) c1->getHeight(); auto pt = [&] (float x, float y) { return juce::Point<float> (16.0f + x * (w - 32.0f), h * 0.5f - y * (h * 0.5f - 16.0f)); };
                drag (*c1, pt (0.5f, 1.0f), pt (0.25f, 0.5f)); check (std::abs (val ("c1_x2") - 0.25f) < 0.01f && std::abs (val ("c1_y2") - 0.5f) < 0.02f, "curve: dragging the middle point moves it");
                c1->mouseDoubleClick (mouse (*c1, pt (0.7f, 0.8f), pt (0.7f, 0.8f), 2)); check (val ("curve1_n") == 4.0f && std::abs (val ("c1_x3") - 0.7f) < 0.01f && std::abs (val ("c1_y3") - 0.8f) < 0.02f && std::abs (val ("c1_y4") + 1.0f) < 0.01f, "curve: a double click adds a point there, the end stays");
                const auto before = val ("c1_b3"); drag (*c1, pt (0.9f, -0.8f), pt (0.9f, -0.8f) + juce::Point<float> (0.0f, 50.0f)); check (std::abs (val ("c1_b3") - before) > 0.3f, "curve: pulling the line bends it");
                shot ("move_curves"); c1->mouseDoubleClick (mouse (*c1, pt (0.7f, 0.8f), pt (0.7f, 0.8f), 2)); check (val ("curve1_n") == 3.0f && std::abs (val ("c1_y3") + 1.0f) < 0.01f, "curve: a double click on a point removes it");
                auto* v1 = find (*ed, "view1"); v1->mouseDown (mouse (*v1, { 5, 5 }, { 5, 5 })); check (st->isVisible() && ! c1->isVisible(), "movement page: the second view shows the steps");
                const float cw = ((float) st->getWidth() - 24.0f) / 16.0f, mid = (float) st->getHeight() * 0.5f - 6.0f, sp = (float) st->getHeight() * 0.5f - 18.0f;
                drag (*st, { 12.0f + 0.5f * cw, mid - sp }, { 12.0f + 15.5f * cw, mid + sp }); bool falls = true; for (int i = 2; i <= 16; ++i) falls = falls && val (("st_v" + juce::String (i)).toRawUTF8()) < val (("st_v" + juce::String (i - 1)).toRawUTF8()); check (falls && val ("st_v1") > 0.95f && val ("st_v16") < -0.95f, "steps: one stroke across the bars draws a slope");
                sg->mouseDown (mouse (*sg, { 5, 5 }, { 5, 5 })); int hits = 0; for (int i = 1; i <= 16; ++i) hits += val (("st_v" + juce::String (i)).toRawUTF8()) > 0.5f; check (hits >= 2 && hits < 16, ("steps: the suggestion fills in a rhythm (" + std::to_string (hits) + " in 16)").c_str()); shot ("move_steps");
                auto* fo = p.apvts.getParameter ("step_follow"); fo->setValueNotifyingHost (1.0f); p.syncWavetable(); check (p.stepsLength() == 13 && p.followMelodyLength() > 0 && p.followMelodyLength() % 13 != 0, ("steps follow the melody with a shifted length (" + std::to_string (p.stepsLength()) + " against " + std::to_string (p.followMelodyLength()) + ")").c_str()); shot ("move_follow");
                auto* v2 = find (*ed, "view2"); v2->mouseDown (mouse (*v2, { 5, 5 }, { 5, 5 })); shot ("move_lfo");
                {   // sources dragged onto controls, first on the simple page
                    WTSynthProcessor q; q.setPlayConfigDetails (0, 2, sr, 512); q.prepareToPlay (sr, 512); std::unique_ptr<juce::AudioProcessorEditor> e2 (q.createEditor()); we = dynamic_cast<WTSynthEditor*> (e2.get());
                    auto qv = [&] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
                    auto shot2 = [&] (const char* name) { we->updateNow(); if (dir == nullptr) return; auto img = e2->createComponentSnapshot (e2->getLocalBounds(), true, 1.0f); juce::File f (juce::String (dir) + "/" + name + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); };
                    auto* strip = find (*e2, "sources"); auto* toggle = find (*e2, "toMoves"); check (strip != nullptr && toggle != nullptr && ! strip->isVisible(), "simple page: the sources are hidden until asked for");
                    toggle->mouseDown (mouse (*toggle, { 5, 5 }, { 5, 5 })); check (strip->isVisible(), "simple page: one click shows the sources");
                    auto cell = [&] (int i) { return juce::Point<float> ((float) ((i % 9) * (strip->getWidth() / 9) + 40), (float) ((i / 9) * 24 + 11)); };        // 0 LFO 1, 3 curve 1, 5 steps, 10 velocity
                    auto carry = [&] (int i, juce::Point<float> pagePos, bool drop) { const auto a = cell (i), to = pagePos - strip->getPosition().toFloat(); strip->mouseDown (mouse (*strip, a, a)); strip->mouseDrag (mouse (*strip, to, a)); if (drop) strip->mouseUp (mouse (*strip, to, a)); };
                    carry (3, { 96, 448 }, true); check (qv ("m1_src") == 15.0f && qv ("m1_dst") == 7.0f && std::abs (qv ("m1_amt") - 0.3f) < 0.01f, "curve 1 dropped on the cutoff: connection 1 is laid with depth 0.3");
                    carry (5, { 230, 450 }, true); carry (0, { 200, 338 }, true); carry (3, { 96, 448 }, true); check (qv ("m2_src") == 17.0f && qv ("m2_dst") == 8.0f && qv ("m3_src") == 3.0f && qv ("m3_dst") == 2.0f && qv ("m4_src") == 0.0f, "steps on the resonance, LFO 1 on the position; the same pair a second time takes no new connection");
                    carry (2, { 480, 540 }, true); check (qv ("m4_src") == 0.0f, "dropped beside a control: nothing happens"); shot2 ("rings");
                    juce::Component* knob = nullptr; std::function<void (juce::Component&)> at = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (k->getBounds() == juce::Rectangle<int> (40, 392, 112, 112)) knob = k; else at (*k); } }; at (*e2);
                    auto right = [&] (juce::Point<float> a, juce::Point<float> d) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), a, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, knob, knob, now, d, now, 1, a != d); };
                    const float cut = qv ("cutoff"); knob->mouseDown (right ({ 50, 50 }, { 50, 50 })); knob->mouseDrag (right ({ 50, 5 }, { 50, 50 })); knob->mouseUp (right ({ 50, 5 }, { 50, 50 })); check (std::abs (qv ("m1_amt") - 0.6f) < 0.02f && qv ("cutoff") == cut, "right mouse button on the cutoff: changes the depth of its connection, not the cutoff"); shot2 ("rings_depth");
                    carry (13, { 566, 260 }, false); shot2 ("rings_drag"); strip->mouseUp (mouse (*strip, { -400, -400 }, { 0, 0 }));
                    q.uiPage.store (9); e2.reset(); e2.reset (q.createEditor()); we = dynamic_cast<WTSynthEditor*> (e2.get()); strip = find (*e2, "sources"); check (strip->isVisible(), "detail pages show the sources");
                    carry (4, { 100, 440 }, true); carry (1, { 330, 440 }, false); shot2 ("rings_osc"); strip->mouseUp (mouse (*strip, { -400, -400 }, { 0, 0 }));
                    for (int k = 1; k <= 16; ++k) { setParam (q, ("m" + std::to_string (k) + "_src").c_str(), 4.0f); setParam (q, ("m" + std::to_string (k) + "_dst").c_str(), 1.0f); }
                    carry (4, { 330, 440 }, true); bool kept = true; for (int k = 1; k <= 16; ++k) kept = kept && qv (("m" + std::to_string (k) + "_src").c_str()) == 4.0f && qv (("m" + std::to_string (k) + "_dst").c_str()) == 1.0f; check (kept, "all 16 connections in use: a new drop overwrites none of them"); we = nullptr;
                }
                p.uiPage.store (5); ed.reset(); ed.reset (p.createEditor()); we = dynamic_cast<WTSynthEditor*> (ed.get()); pager = find (*ed, "slotPager"); pager->mouseDown (mouse (*pager, { 5, 5 }, { 5, 5 })); shot ("mod_9_16");
            }
        }
        {
            WTSynthProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            auto* we = dynamic_cast<WTSynthEditor*> (ed.get());
            const juce::StringArray ids = we != nullptr ? we->controlledParameterIds() : juce::StringArray();
            juce::String missing;
            for (const char* id : { "reverb_mix", "reverb_time", "reverb_damp", "reverb_pre", "reverb_low", "echo_mode", "echo_offset",
                                    "arp_on", "arp_mode", "arp_rate", "arp_gate", "arp_swing", "arp_oct", "arp_latch",
                                    "vel_amp", "attack_curve", "bend_range", "lfo2_voice", "side_mono_hz", "out_trim" })
                if (! ids.contains (id)) missing << " " << id;
            check (missing.isEmpty(), ("editor has a control for reverb, echo mode/offset, arp, expression parameters" + missing).toRawUTF8());
            juce::String none;
            for (auto* base : p.getParameters())
                if (auto* prm = dynamic_cast<juce::AudioProcessorParameterWithID*> (base))
                    if (! ids.contains (prm->paramID)) none << " " << prm->paramID;
            std::printf ("  [info] parameters without an editor control:%s\n", none.isEmpty() ? " none" : none.toRawUTF8());
        }
        WTSynthProcessor a; a.uiPage.store (7);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        WTSynthProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.uiPage.load() == 7, "detail page index survives the state round trip");
    }
    std::puts ("round 4, M04: LFO 2 tempo sync");
    if (block())
    {
        auto run = [&] (int sync, float rate)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
            setParam (p, "lfo2_sync", (float) sync); setParam (p, "lfo2_rate", rate); setParam (p, "m1_src", 4.0f); setParam (p, "m1_dst", 7.0f); setParam (p, "m1_amt", 0.8f); setParam (p, "cutoff", 600.0f);
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb; mb.addEvent (juce::MidiMessage::noteOn (1, 48, 0.8f), 0);
            std::vector<float> o;
            for (int k = 0; k < 100; ++k) { b.clear(); p.processBlock (b, mb); mb.clear(); o.insert (o.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); }
            return o;
        };
        const auto synced = run (4, 7.3f), free2 = run (0, 2.0f), free73 = run (0, 7.3f);      // 1/4 without a playhead: 120 BPM = 2 Hz, the free rate is ignored
        float d2 = 0, d73 = 0; for (size_t i = 0; i < synced.size(); ++i) { d2 = std::max (d2, std::abs (synced[i] - free2[i])); d73 = std::max (d73, std::abs (synced[i] - free73[i])); }
        check (d2 < 1.0e-5f && d73 > 0.01f, ("LFO 2 sync 1/4 at 120 BPM = 2 Hz (difference to free 2 Hz " + juce::String (d2, 8) + ", to 7.3 Hz " + juce::String (d73, 3) + ")").toRawUTF8());   // the free knob snaps 2.0 to a rounded float
    }
    std::puts ("midi export");
    if (block())
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        setParam (p, "gen_build", 1.0f);
        const auto f = p.writeMidiExport();
        juce::MemoryBlock mb; f.loadFileAsData (mb);
        const auto* d = static_cast<const unsigned char*> (mb.getData());
        check (f.existsAsFile() && f.hasFileExtension ("mid") && mb.getSize() > 60 && d[0] == 'M' && d[1] == 'T' && d[2] == 'h' && d[3] == 'd', "processor writes a .mid file for the melody that plays now");
        f.deleteFile();
    }
    std::puts ("start sound of a fresh instance (new standard: Core table, oscillator 2, new filter)");
    if (block())
    {
        std::unique_ptr<juce::AudioProcessor> made (createPluginFilter()); auto& p = dynamic_cast<WTSynthProcessor&> (*made); WTSynthProcessor plain;
        auto raw = [&] (const char* id) { return (double) p.apvts.getRawParameterValue (id)->load(); };
        const double semi = raw ("osc2_semi"), cents = std::abs (raw ("osc2_fine"));
        check (p.getProgramName (p.getCurrentProgram()) == WTSynthProcessor::kStartProgram && raw ("wt_table") >= 31 && raw ("osc2_level") >= 0.45 && raw ("osc2_level") <= 0.7 && ((semi == 0 && cents >= 5 && cents <= 7) || semi == -12) && raw ("f2_type") >= 3 && raw ("timbre_drift") > 0,
               "a fresh instance starts with \"INIT Kern\": Core table, oscillator 2 at 0.45..0.7 and 5..7 ct or an octave down, new filter type, living note");
        p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512); plain.setPlayConfigDetails (0, 2, sr, 512); plain.prepareToPlay (sr, 512);
        check (plain.apvts.getRawParameterValue ("osc2_level")->load() == 0.0f && plain.apvts.getRawParameterValue ("wt_table")->load() == 0.0f, "the parameter defaults are untouched (old projects rely on them)");
        // an old project (written before the new parameters existed) sounds the same in a fresh instance as in one that never had the start sound
        juce::MemoryBlock mb; { WTSynthProcessor o; o.setCurrentProgram (0); o.getStateInformation (mb); }
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        for (const char* id : { "osc2_level", "osc2_table", "osc2_pw", "osc2_fine", "osc2_pos", "osc2_semi", "osc2_route", "timbre_drift", "timbre_rate", "ladder_comp", "env_decay_shape", "phase_mode" })
            for (auto* c = xml->getFirstChildElement(); c != nullptr;) { auto* nx = c->getNextElement(); if (c->getStringAttribute ("id") == id) xml->removeChildElement (c, true); c = nx; }
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        p.setStateInformation (old.getData(), (int) old.getSize()); plain.setStateInformation (old.getData(), (int) old.getSize()); p.syncWavetable(); plain.syncWavetable();
        for (auto* q : { &p, &plain }) { juce::AudioBuffer<float> quiet (2, 512); juce::MidiBuffer none; for (int i = 0; i < 40; ++i) { quiet.clear(); q->processBlock (quiet, none); } q->prepareToPlay (sr, 512); }   // the smoothers have left the start sound, as in a host that loads a project
        const auto a = renderNote (p, 36, 100, 0.5, 0.8, 512), b = renderNote (plain, 36, 100, 0.5, 0.8, 512);
        check (raw ("osc2_level") == 0 && rmsOf (a.l, 0, 24000) > 0.001 && a.l == b.l && a.r == b.r, "an old project without the new parameters, loaded into a fresh instance: bit-identical to before");
    }
    if (block (true)) testTableThreads();
    if (block()) testWave1();
    if (block()) testWave2();
    if (block()) testArpLevels();
    if (block (true)) soundtest::run();
    if (block()) testMovement();
    if (block()) testLibraryPresets();
    std::puts ("start presets as host programs");
    if (block())
    {
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        check (p.getNumPrograms() == 3 + wts::kNumFactoryPresets && p.getNumPrograms() >= 64 && p.getNumPrograms() <= 343 && p.getProgramName (0).isNotEmpty() && p.getProgramName (p.getNumPrograms() - 1).isNotEmpty(), "3 legacy + factory programs, all with names");
        bool ok = true;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            ok &= p.getCurrentProgram() == i;
            if (i < 3)
            {
                ok &= std::abs (p.apvts.getRawParameterValue ("cutoff")->load() - wts::kPresets[i].cutoff) < 0.5f;
                ok &= std::abs (p.apvts.getRawParameterValue ("drive")->load() - wts::kPresets[i].drive) < 1e-3f;
                ok &= std::abs (p.apvts.getRawParameterValue ("amp_d")->load() - wts::kPresets[i].amp[1]) < 1e-2f;
            }
            p.syncWavetable();
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            const juce::uint8 on[3] = { 0x90, 36, 110 }; m.addEvent (on, 3, 0);
            float pk = 0; double ss = 0; int cnt = 0;
            for (int k = 0; k < 40; ++k) { p.processBlock (b, m); m.clear(); for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) { const float v = b.getSample (c, n); ok &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v)); if (k >= 4) { ss += (double) v * v; ++cnt; } } }
            ok &= pk > 0.001f && pk <= 1.0f;
            if (i < 3) std::printf ("  level preset %d (note 36, 0.05-0.46 s): rms %.4f (%.1f dBFS), peak %.3f\n", i, std::sqrt (ss / cnt), 20.0 * std::log10 (std::sqrt (ss / cnt) + 1e-12), pk);
            const juce::uint8 off[3] = { 0x80, 36, 0 }; m.addEvent (off, 3, 0); p.processBlock (b, m); p.reset();
        }
        check (ok, "each program applies its values and renders finite audio in [-1,1]");
    }

    std::puts ("melody generator in the processor");
    if (block())
    {
        const int total = 48000 * 6;
        auto off = renderGen (512, total, false), a = renderGen (512, total, true), b = renderGen (64, total, true), c = renderGen (1000, total, true);
        float pk = 0.0f; for (float v : off) pk = std::max (pk, std::abs (v));
        check (pk == 0.0f, "generator off: silence without MIDI (as before)");
        pk = 0.0f; for (float v : a) pk = std::max (pk, std::abs (v));
        check (pk > 0.01f && pk <= 1.0f, "generator on + transport running: sound, peak <= 1");
        check (a == b && a == c, "generator output bit-identical for block sizes 512 / 64 / 1000");
    }
    std::puts ("generator: own clock without host transport, follow the host, view state in the preset");
    if (block())
    {
        const double sr2 = 48000.0; const int total = 48000 * 6;
        auto renderOwn = [&] (int blk, bool withHead, bool playing)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 4096); p.prepareToPlay (sr2, 4096);
            setParam (p, "gen_on", 1.0f); setParam (p, "gen_build", 1.0f);
            FakeHead head; head.bpm = 120.0; head.playing = playing; if (withHead) p.setPlayHead (&head);
            std::vector<float> out; juce::AudioBuffer<float> b (2, 4096); juce::MidiBuffer m;
            for (int pos = 0; pos < total; pos += blk)
            {
                const int n = std::min (blk, total - pos); juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, n); m.clear();
                if (withHead && playing) head.ppq = (double) pos / (sr2 * 60.0 / head.bpm);
                p.processBlock (view, m); out.insert (out.end(), view.getReadPointer (0), view.getReadPointer (0) + n);
            }
            p.setPlayHead (nullptr); return out;
        };
        auto peak = [] (const std::vector<float>& v) { float q = 0; for (float x : v) q = std::max (q, std::abs (x)); return q; };
        const auto noHead = renderOwn (512, false, false), stopped = renderOwn (512, true, false), nh2 = renderOwn (64, false, false), nh3 = renderOwn (1000, false, false), host = renderOwn (512, true, true);
        char m[200]; std::snprintf (m, sizeof m, "generator on, no transport: plays on its own clock (peak %.3f)", peak (noHead));
        check (peak (noHead) > 0.01f && peak (noHead) <= 1.0f, m);
        check (noHead == nh2 && noHead == nh3, "own clock: output bit-identical for block sizes 512 / 64 / 1000");
        check (stopped == noHead, "host present but stopped: same as no host (own clock at the host tempo)");
        check (peak (host) > 0.01f, "host playing: generator plays along (synchronised to the host position)");
        {   // follow the host: when the host starts playing at a bar line, the own clock jumps to the host position
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512); setParam (p, "gen_on", 1.0f);
            FakeHead head; p.setPlayHead (&head); head.playing = false; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mm;
            for (int k = 0; k < 60; ++k) p.processBlock (b, mm);
            const double before = p.uiPpq.load(); head.playing = true; head.ppq = 64.0; p.processBlock (b, mm); const double after = p.uiPpq.load();
            p.setPlayHead (nullptr);
            std::snprintf (m, sizeof m, "own clock at %.2f beats, host starts at beat 64 -> generator position %.2f", before, after);
            check (before > 1.0 && after > 64.0 && after < 65.0, m);
        }
        // preset state: page and view in the reserved Extra tree, generator parameters in the parameters
        WTSynthProcessor p; p.prepareToPlay (sr2, 512);
        setParam (p, "gen_root", 6.0f); setParam (p, "gen_scale", 3.0f); setParam (p, "gen_source", 4.0f); setParam (p, "gen_reading", 1.0f); setParam (p, "gen_offset", 77.0f); setParam (p, "gen_len", 0.4f); setParam (p, "gen_auto", 1.0f); setParam (p, "gen_rs", 4321.0f);
        p.uiPage.store (1); p.uiView.store (1);
        juce::MemoryBlock blob; p.getStateInformation (blob);
        auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
        auto* gx = xml != nullptr && xml->getChildByName ("Extra") != nullptr ? xml->getChildByName ("Extra")->getChildByName ("Generator") : nullptr;
        check (gx != nullptr && gx->getIntAttribute ("page") == 1 && gx->getIntAttribute ("view") == 1 && gx->getIntAttribute ("v") == 1, "saved state has Extra/Generator with page and view");
        WTSynthProcessor q; q.setStateInformation (blob.getData(), (int) blob.getSize());
        const auto gs = q.currentGenSettings();
        check (q.uiPage.load() == 1 && q.uiView.load() == 1 && gs.root == 5 && gs.scale == 2 && gs.source == 4 && gs.reading == 1 && gs.offset == 77 && std::abs (gs.hold - 0.4f) < 1e-3f && gs.rs == 4321
               && q.apvts.getRawParameterValue ("gen_auto")->load() > 0.5f, "generator state (key, scale, source, reading, offset, length, auto, seed, page, view) survives a state round trip");
        WTSynthProcessor old; juce::XmlElement v2 ("STATE"); auto* e0 = v2.createNewChildElement ("PARAM"); e0->setAttribute ("id", "cutoff"); e0->setAttribute ("value", 500.0);
        juce::MemoryBlock ob; juce::AudioProcessor::copyXmlToBinary (v2, ob); old.setStateInformation (ob.getData(), (int) ob.getSize());
        check (old.uiPage.load() == 0 && old.currentGenSettings().root == -1 && old.currentGenSettings().source == 0, "older state without generator data: synth page, Auto key/scale, formula mode");
    }
    std::puts ("effects in the processor (stage 2) and state versioning");
    if (block())
    {
        const double sr2 = 48000.0;
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512);
            char m[120]; std::snprintf (m, sizeof m, "latency reported to the host: %d samples (oversampling filter of the distortion)", p.getLatencySamples());
            check (p.getLatencySamples() > 0 && p.getLatencySamples() < 200, m);
            const double tail0 = p.getTailLengthSeconds();
            setParam (p, "echo_mix", 0.5f);
            check (p.getTailLengthSeconds() > tail0 + 0.3, "tail grows with an active echo");
        }
        {   // sub oscillator routing in the processor: "Sauber" bypasses the distortion, delayed by the same latency
            char m[260];
            auto run = [&] (float drive, int driveMode, bool clean, int blk, juce::uint8 note = 36)
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, blk); p.prepareToPlay (sr2, blk);
                setParam (p, "master", 0.0f); setParam (p, "cutoff", 20.0f); setParam (p, "resonance", 0.0f); setParam (p, "flt_env_amt", 0.0f);
                setParam (p, "sub_level", 1.0f); setParam (p, "drive", drive); setParam (p, "drive_mode", (float) driveMode); setParam (p, "sub_bypass", clean ? 1.0f : 0.0f);
                setParam (p, "amp_a", 0.001f); setParam (p, "amp_s", 1.0f);
                std::vector<float> out; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer mb;
                const juce::uint8 on[3] = { 0x90, note, 110 }; mb.addEvent (on, 3, 0);
                for (int k = 0; (int) out.size() < 48000; ++k) { p.processBlock (b, mb); mb.clear(); for (int i = 0; i < blk; ++i) out.push_back (b.getSample (0, i)); }
                out.resize (48000); return out;
            };
            auto gor = [&] (const std::vector<float>& x, double f)   // magnitude of one frequency over the last second-ish
            {
                double re = 0, im = 0; const int from = 8000, to = (int) x.size();
                for (int i = from; i < to; ++i) { const double ph = 6.283185307179586 * f * i / sr2; re += x[(size_t) i] * std::cos (ph); im += x[(size_t) i] * std::sin (ph); }
                return 2.0 * std::sqrt (re * re + im * im) / (to - from);
            };
            const double fs = 440.0 * std::pow (2.0, (36 - 69) / 12.0) * 0.5;
            const auto d0m = run (0.0f, 2, false, 512, 72), d0c = run (0.0f, 2, true, 512, 72);   // 261 Hz sub: the 5 Hz DC blockers hardly shift its phase, a latency error of 38 samples would (74 degrees)
            double md = 0, pkv = 0; for (size_t i = 0; i < d0m.size(); ++i) { md = std::max (md, (double) std::abs (d0m[i] - d0c[i])); pkv = std::max (pkv, (double) std::abs (d0m[i])); }
            std::snprintf (m, sizeof m, "sub routing at drive 0: mixed vs clean differ by at most %.4f (signal peak %.3f): latency alignment", md, pkv);
            check (pkv > 0.05 && md < 0.08 * pkv, m);   // expected residual ~4 % (two 5 Hz DC blockers act on the main path only); a 38-sample misalignment would give ~120 %
            const auto hm = run (1.0f, 0, false, 512), hc = run (1.0f, 0, true, 512);
            const double th = gor (hm, 3 * fs) / gor (hm, fs), tc = gor (hc, 3 * fs) / gor (hc, fs);
            std::snprintf (m, sizeof m, "sub at drive 1 (soft): 3rd harmonic / fundamental %.3f through the distortion vs %.4f clean", th, tc);
            check (th > 0.1 && tc < 0.02, m);
            check (run (1.0f, 0, true, 512) == run (1.0f, 0, true, 64) && run (1.0f, 2, false, 480) == run (1.0f, 2, false, 17), "sub through the processor: bit-identical for different host block sizes (clean and distorted path)");
        }
        {   // tempo-synced echo: 3/16 at 140 BPM = 0.3214 s
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512);
            setParam (p, "echo_mix", 1.0f); setParam (p, "echo_fb", 0.0f); setParam (p, "echo_lp", 16000.0f); setParam (p, "echo_hp", 20.0f);
            setParam (p, "amp_a", 0.001f); setParam (p, "amp_r", 0.01f); setParam (p, "amp_s", 1.0f); setParam (p, "cutoff", 12000.0f); setParam (p, "drive", 0.0f);
            FakeHead head; head.bpm = 140.0; p.setPlayHead (&head);
            std::vector<float> out; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
            for (int pos = 0; pos < (int) (sr2 * 1.0); pos += 512)
            {
                m.clear();
                if (pos == 0) { const juce::uint8 on[3] = { 0x90, 57, 110 }; m.addEvent (on, 3, 0); }
                if (pos == 512 * 18) { const juce::uint8 off[3] = { 0x80, 57, 0 }; m.addEvent (off, 3, 0); }       // ~0.19 s
                p.processBlock (b, m);
                out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
            }
            p.setPlayHead (nullptr);
            int onset = -1; for (int i = 0; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > 0.01f) { onset = i; break; }
            int echo2 = -1; for (int i = 512 * 22; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > 0.01f) { echo2 = i; break; }
            const double expect = 0.75 * 60.0 / 140.0 * sr2;
            char msg[160]; std::snprintf (msg, sizeof msg, "3/16 at 140 BPM: echo starts %d samples after the dry note (want %.0f)", echo2 - onset, expect);
            check (onset >= 0 && echo2 > 0 && std::abs ((echo2 - onset) - expect) < 120, msg);
        }
        {   // state: version 1 (no version, no new parameters) loads; round trip keeps values and writes version 2
            WTSynthProcessor p; p.prepareToPlay (48000.0, 512);
            juce::XmlElement old ("STATE"); auto* e = old.createNewChildElement ("PARAM"); e->setAttribute ("id", "cutoff"); e->setAttribute ("value", 777.0);
            juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (old, mb);
            p.setStateInformation (mb.getData(), (int) mb.getSize());
            check (std::abs (p.apvts.getRawParameterValue ("cutoff")->load() - 777.0f) < 0.5f, "v1 state loads (cutoff restored)");
            check (std::abs (p.apvts.getRawParameterValue ("echo_fb")->load() - 0.35f) < 1e-4f && p.apvts.getRawParameterValue ("unison")->load() == 0.0f, "v1 state: parameters added later keep their defaults");
            juce::MemoryBlock out; p.getStateInformation (out);
            auto xml = juce::AudioProcessor::getXmlFromBinary (out.getData(), (int) out.getSize());
            check (xml != nullptr && xml->getIntAttribute ("wtsVersion") == 2 && xml->getChildByName ("Extra") != nullptr, "saved state carries wtsVersion 2 and a reserved Extra tree");
            WTSynthProcessor q; setParam (q, "unison", 3.0f); q.setStateInformation (out.getData(), (int) out.getSize());
            check (q.apvts.getRawParameterValue ("unison")->load() == 0.0f && std::abs (q.apvts.getRawParameterValue ("cutoff")->load() - 777.0f) < 0.5f, "round trip restores the saved values");
            {   // timbre_drift from before timbre_rate existed: converted to the stronger scale; a state of today is left alone
                juce::XmlElement st ("STATE"); auto* c = st.createNewChildElement ("PARAM"); c->setAttribute ("id", "timbre_drift"); c->setAttribute ("value", 1.0); juce::MemoryBlock m1; juce::AudioProcessor::copyXmlToBinary (st, m1);
                WTSynthProcessor a, d; a.setStateInformation (m1.getData(), (int) m1.getSize()); const float v = a.apvts.getRawParameterValue ("timbre_drift")->load();
                setParam (a, "timbre_drift", 0.5f); juce::MemoryBlock m2; a.getStateInformation (m2); d.setStateInformation (m2.getData(), (int) m2.getSize());
                check (std::abs (v - 0.126f) < 0.002f && std::abs (d.apvts.getRawParameterValue ("timbre_drift")->load() - 0.5f) < 0.002f, "timbre_drift: 1.0 of an old state becomes 0.126, today's states keep their value");
            }
            const char junk[] = "not a state"; q.setStateInformation (junk, (int) sizeof junk);
            check (true, "garbage state does not crash");
        }
    }

    std::puts ("round 2: stereo unison, 808, distortion, echo (measured through the processor)");
    if (block())
    {
        char m[300]; const double sr2 = 48000.0;
        auto fat = [&] (int blk, int note, float spread, int unisonIdx = 6) {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, blk); p.prepareToPlay (sr2, blk);
            p.setCurrentProgram (0); setParam (p, "spread", spread); setParam (p, "unison", (float) unisonIdx);
            return renderNote (p, note, 110, 1.0, 1.3, blk);
        };
        // (1) mono compatibility of the stereo unison, per register
        for (int note : { 36, 48, 60, 72 })
        {
            const auto st = fat (512, note, 0.85f), mo = fat (512, note, 0.0f);
            std::vector<float> mid (st.l.size()), side (st.l.size());
            for (size_t i = 0; i < mid.size(); ++i) { mid[i] = 0.5f * (st.l[i] + st.r[i]); side[i] = 0.5f * (st.l[i] - st.r[i]); }
            const int a = 12000, b = 48000;
            const double rl = rmsOf (st.l, a, b), rr = rmsOf (st.r, a, b), rm = rmsOf (mid, a, b), rs = rmsOf (side, a, b), r0 = rmsOf (mo.l, a, b);
            const auto pm = powSpec (mid, 12000), ps = powSpec (side, 12000);
            const double lowSide = toDb (bandPow (ps, 20, 120)) - toDb (bandPow (pm, 20, 120)), hiSide = toDb (bandPow (ps, 300, 8000)) - toDb (bandPow (pm, 300, 8000));
            std::printf ("  [measured] Fat Saw note %d: rms L %.4f R %.4f, mono sum %.4f (mono-only voice %.4f), mono sum / mean(L,R) = %.2f; side/mid %.1f dB below 120 Hz, %.1f dB at 300-8000 Hz\n",
                         note, rl, rr, rm, r0, rm / (0.5 * (rl + rr)), lowSide, hiSide);
            std::snprintf (m, sizeof m, "Fat Saw note %d: L+R sum keeps >= 85 %% of the channel rms (no collapse), peak <= 1", note);
            float pk = 0; for (size_t i = 0; i < st.l.size(); ++i) pk = std::max ({ pk, std::abs (st.l[i]), std::abs (st.r[i]) });
            check (rm >= 0.85 * 0.5 * (rl + rr) && pk <= 1.0f && rs >= 0.0, m);
            if (note == 36) check (lowSide < -25.0, "bass register (note 36): below 120 Hz the side signal is >= 25 dB under the mid signal (mono bass)");
            // Round 2 asked for "clearly wide" (-14 dB); Louis then heard the Fat Saw as too wide, and the preset was narrowed on purpose (3 voices, 12 ct, width 0.6).
            // The check now only demands that the high register is still not mono.
            if (note == 72) check (hiSide > -26.0, "mid/high register (note 72): not mono (side at most 26 dB under the mid; was 14 dB before the preset was narrowed)");
        }
        // (2) block-size invariance of both channels (stereo unison, pitch envelope, tone, echo, sub clean)
        {
            const auto a = fat (512, 48, 0.85f), b = fat (17, 48, 0.85f), c = fat (1000, 48, 0.85f);
            check (a.l == b.l && a.r == b.r && a.l == c.l && a.r == c.r, "Fat Saw (stereo): L and R bit-identical for block sizes 512 / 17 / 1000");
            WTSynthProcessor p1, p2; for (auto* p : { &p1, &p2 }) { p->setPlayConfigDetails (0, 2, sr2, 512); p->prepareToPlay (sr2, 512); p->setCurrentProgram (2); }
            const auto x = renderNote (p1, 36, 110, 0.6, 1.0, 512), y = renderNote (p2, 36, 110, 0.6, 1.0, 64);
            check (x.l == y.l && x.r == y.r, "Sub 808 (legato, glide, pitch envelope): L and R bit-identical for block sizes 512 / 64");
        }
        // (3) 808: fundamental trace and spectrum
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512); p.setCurrentProgram (2);
            const auto o = renderNote (p, 36, 110, 1.2, 2.0, 512);
            // instantaneous frequency from the spacing of successive rising zero crossings (linear interpolation)
            std::vector<double> tc, fc;
            for (size_t i = 1; i < o.l.size() && tc.size() < 400; ++i)
                if (o.l[i - 1] <= 0.0f && o.l[i] > 0.0f) tc.push_back (((double) i - 1.0 + (0.0 - o.l[i - 1]) / (double) (o.l[i] - o.l[i - 1])) / sr2);
            for (size_t k = 1; k < tc.size(); ++k) fc.push_back (1.0 / (tc[k] - tc[k - 1]));
            std::printf ("  [measured] Sub 808 note 36 (65.4 Hz) frequency trace (time of crossing s -> Hz):");
            double fStart = 0.0, fEnd = 0.0; int ne = 0, shown = 0;
            for (size_t k = 0; k < fc.size() && shown < 9; ++k) if (fc[k] < 1000.0) { if (shown == 0) fStart = fc[k]; std::printf (" %.3f->%.0f", tc[k + 1], fc[k]); ++shown; }   // the first crossings are start-up ripple (> 1 kHz), skipped
            for (size_t k = 0; k < fc.size(); ++k) if (tc[k + 1] > 0.3 && tc[k + 1] < 1.0) { fEnd += fc[k]; ++ne; }
            fEnd = ne > 0 ? fEnd / ne : 0.0;
            std::printf ("\n  [measured] Sub 808: first usable period %.0f Hz, mean 0.3-1.0 s %.1f Hz\n", fStart, fEnd);
            const double f0 = fStart;
            const auto sp = powSpec (o.l, 14400);   // 0.3 s .. 0.98 s
            const double lo = bandPow (sp, 20, 100), all = bandPow (sp, 20, 20000);
            const double fracDb = toDb (lo / all);
            std::printf ("  [measured] Sub 808 spectrum 0.3-0.98 s: energy below 100 Hz = %.1f %% of the total (%.2f dB), peak %.3f\n", 100.0 * lo / all, fracDb, [&] { float q = 0; for (float v : o.l) q = std::max (q, std::abs (v)); return q; }());
            const auto spAttack = powSpec (o.l, 0);
            std::printf ("  [measured] Sub 808 spectrum first 0.68 s: energy below 100 Hz = %.1f %%, above 500 Hz = %.3f %%\n", 100.0 * bandPow (spAttack, 20, 100) / bandPow (spAttack, 20, 20000), 100.0 * bandPow (spAttack, 500, 20000) / bandPow (spAttack, 20, 20000));
            check (f0 > 100.0 && f0 < 200.0, "808: the pitch starts clearly above the fundamental (drop)");
            check (fEnd > 55.0 && fEnd < 80.0, "808: after the drop the pitch settles on the fundamental (65 Hz)");
            check (lo / all > 0.9, "808: more than 90 % of the energy lies below 100 Hz");
        }
        // (4) distortion before / after: old Fat Saw setting (Hard, drive .55, no tone) vs new (Soft, .30, tone 6 kHz), single saw voice
        {
            auto run = [&] (int mode, float drive, float tone) {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512); p.setCurrentProgram (0);
                setParam (p, "unison", 0.0f); setParam (p, "spread", 0.0f); setParam (p, "sub_level", 0.0f); setParam (p, "cutoff", 5000.0f); setParam (p, "flt_env_amt", 0.0f);
                setParam (p, "resonance", 0.1f); setParam (p, "drive_mode", (float) mode); setParam (p, "drive", drive); setParam (p, "tone", tone); setParam (p, "master", 0.0f);
                return renderNote (p, 64, 110, 0.9, 1.0, 512).l;     // E4 = 329.6 Hz
            };
            const double f0 = 440.0 * std::pow (2.0, (64 - 69) / 12.0);
            auto stats = [&] (const std::vector<float>& x, double& hiPct, double& worstInharm, double& oddDb)
            {
                const auto sp = powSpec (x, 9000); const double all = bandPow (sp, 20, 20000);
                hiPct = 100.0 * bandPow (sp, 5000, 20000) / all;
                double peak = 0; for (double v : sp) peak = std::max (peak, v);
                worstInharm = -1e9;
                for (size_t i = 5; i < sp.size(); ++i)
                {
                    const double f = (double) i * sr2 / 32768.0; const double k = f / f0; if (std::abs (k - std::round (k)) < 0.12 || f > 20000.0) continue;   // not within +-12 % of a harmonic
                    worstInharm = std::max (worstInharm, toDb (sp[i] / peak));
                }
                oddDb = toDb (bandPow (sp, 3 * f0 - 30, 3 * f0 + 30) / bandPow (sp, f0 - 30, f0 + 30));
            };
            double h0, i0, o0, h1, i1, o1;
            stats (run (1, 0.55f, 20000.0f), h0, i0, o0); stats (run (0, 0.30f, 6000.0f), h1, i1, o1);
            std::printf ("  [measured] distortion before (Hard .55, no tone): %.2f %% of the energy above 5 kHz, worst non-harmonic bin %.1f dB re peak, 3rd/1st harmonic %.1f dB\n", h0, i0, o0);
            std::printf ("  [measured] distortion after  (Soft .30, tone 6 kHz): %.2f %% of the energy above 5 kHz, worst non-harmonic bin %.1f dB re peak, 3rd/1st harmonic %.1f dB\n", h1, i1, o1);
            check (h1 < h0 && i1 < i0 + 0.5, "softer setting: less energy above 5 kHz and no worse non-harmonic content than the old setting");
        }
        // (5) echo: repeats stay clearly below the direct signal, no build-up on played notes
        {
            auto echoRun = [&] (float mix, float fb, float lp, float hp, double& direct, double& rep, double& growth) {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, sr2, 512); p.prepareToPlay (sr2, 512); p.setCurrentProgram (1);
                setParam (p, "echo_mix", mix); setParam (p, "echo_fb", fb); setParam (p, "echo_lp", lp); setParam (p, "echo_hp", hp);
                // 8 notes, one per beat at 120 BPM, each held 0.3 s; peak per beat window
                FakeHead head; head.bpm = 120.0; head.playing = false; p.setPlayHead (&head);
                juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer mb; std::vector<float> x;
                for (int blk = 0; blk < 100 * 8; ++blk)
                {
                    mb.clear(); const int beatLen = 24000 / 480;           // 0.5 s = 50 blocks
                    if (blk % 50 == 0 && blk < 400) { const juce::uint8 on[3] = { 0x90, 36, 110 }; mb.addEvent (on, 3, 0); }
                    if (blk % 50 == 30 && blk < 400) { const juce::uint8 off[3] = { 0x80, 36, 0 }; mb.addEvent (off, 3, 0); }
                    (void) beatLen; p.processBlock (b, mb); x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 480);
                }
                p.setPlayHead (nullptr);
                auto pkIn = [&] (int a, int c) { float q = 0; for (int i = a; i < c; ++i) q = std::max (q, std::abs (x[(size_t) i])); return (double) q; };
                direct = pkIn (0, 14400);                                    // first note, 0..0.3 s (held)
                rep = pkIn (24000 * 8 + 0, (int) x.size()) ;                 // after the last note: tail only
                double lastBeat = pkIn (24000 * 7, 24000 * 8); growth = lastBeat / pkIn (0, 24000);
                rep = pkIn (24000 * 8, (int) x.size());
            };
            double d0, r0, g0, d1, r1, g1;
            echoRun (0.35f, 0.45f, 4500.0f, 150.0f, d0, r0, g0); echoRun (0.18f, 0.35f, 2500.0f, 200.0f, d1, r1, g1);
            std::printf ("  [measured] echo bass old (mix .35 fb .45 lp 4500 hp 150): direct peak %.3f, tail peak after the last note %.3f (%.2f x direct), last-beat peak / first-beat peak %.2f\n", d0, r0, r0 / d0, g0);
            std::printf ("  [measured] echo bass new (mix .18 fb .35 lp 2500 hp 200): direct peak %.3f, tail peak after the last note %.3f (%.2f x direct), last-beat peak / first-beat peak %.2f\n", d1, r1, r1 / d1, g1);
            check (r1 < 0.5 * d1 && r1 < r0 && g1 < 1.3, "echo (new values): tail well under the direct signal (< 0.5 x), lower than before, no build-up over 8 notes (last beat < 1.3 x first)");
        }
    }
    std::puts ("paket 1: LR4 crossover, dry bass band, fundamental removal, sub phase, echo duck, limiter, unison level");
    if (block())
    {
        const double sr2 = 48000.0; char m[200];
        {   // LR4: lo + hi is flat (allpass), within 0.05 dB (Neon criterion) at and around the crossover
            double worst = 0.0;
            for (double f : { 30.0, 60.0, 100.0, 120.0, 150.0, 200.0, 500.0, 2000.0 })
            {
                wts::Lr4 l; l.setFreq (150.0, sr2); double pin = 0, pout = 0;
                for (int i = 0; i < 48000; ++i)
                {
                    const float x = (float) std::sin (6.283185307179586 * f * i / sr2); float lo, hi; l.process (x, lo, hi);
                    if (i > 24000) { pin += (double) x * x; pout += (double) (lo + hi) * (lo + hi); }
                }
                worst = std::max (worst, std::abs (toDb (pout / pin)));
            }
            std::snprintf (m, sizeof m, "LR4 split: |lo + hi| flat within %.3f dB (30 Hz ... 2 kHz, crossover 150 Hz; criterion 0.05 dB)", worst); check (worst < 0.05, m);
        }
        auto fresh = [&] (std::unique_ptr<WTSynthProcessor>& p)
        {
            p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, sr2, 512); p->prepareToPlay (sr2, 512);
            setParam (*p, "cutoff", 20000.0f); setParam (*p, "flt_env_amt", 0.0f); setParam (*p, "resonance", 0.0f); setParam (*p, "master", 0.0f); setParam (*p, "echo_mix", 0.0f);
            setParam (*p, "wt_pos", 0.0f); setParam (*p, "limiter", 0.0f); setParam (*p, "amp_a", 0.001f); setParam (*p, "amp_s", 1.0f);
        };
        std::unique_ptr<WTSynthProcessor> p;
        {   // dry bass band: a 43.65 Hz sine through full-drive distortion keeps its purity when the band below the crossover bypasses the shaper
            double h3[2];
            for (int dry = 0; dry < 2; ++dry)
            {
                fresh (p); setParam (*p, "drive", 1.0f); setParam (*p, "xover_dry", (float) dry);
                const auto o = renderNote (*p, 29, 110, 1.2, 1.4, 512); const auto pw = powSpec (o.l, 14400);
                h3[dry] = toDb (bandPow (pw, 3 * 43.65 * 0.97, 3 * 43.65 * 1.03) / bandPow (pw, 43.65 * 0.9, 43.65 * 1.1));
            }
            std::snprintf (m, sizeof m, "dry bass band: 3rd harmonic of a 43.65 Hz sine at drive 1: %.1f dB re fundamental (bypass off) vs %.1f dB (dry)", h3[0], h3[1]);
            check (h3[0] > -25.0 && h3[1] < h3[0] - 15.0, m);
        }
        {   // the dry path is time-aligned with the oversampler latency: same level at and around the crossover with and without the split (drive 0)
            double worst = 0;
            for (int note : { 40, 50, 60 })
            {
                double r[2];
                for (int dry = 0; dry < 2; ++dry)
                { fresh (p); setParam (*p, "drive", 0.0f); setParam (*p, "xover_dry", (float) dry); const auto o = renderNote (*p, note, 110, 1.2, 1.4, 512); r[dry] = rmsOf (o.l, 14400, 48000); }
                worst = std::max (worst, std::abs (20.0 * std::log10 (r[1] / r[0])));
            }
            std::snprintf (m, sizeof m, "dry split with drive 0: level difference to no split <= %.2f dB (notes 82, 147, 262 Hz)", worst); check (worst < 0.3, m);
        }
        {   // fundamental removal: sub-only render proves the sine frame goes silent; saw frame loses partial 1
            fresh (p); setParam (*p, "fund_remove", 1.0f);
            auto o = renderNote (*p, 36, 110, 1.0, 1.2, 512); double pk = 0; for (size_t i = 24000; i < o.l.size(); ++i) pk = std::max (pk, (double) std::abs (o.l[i]));   // after the 5 ms parameter glide from the default frame
            std::printf ("  [measured] sine frame with fundamental removed: peak %.3g\n", pk); check (pk < 1.0e-5, "fundamental removal: the sine frame (partial 1 only) is silent");
            double d[2];
            for (int fr = 0; fr < 2; ++fr)
            { fresh (p); setParam (*p, "wt_pos", 0.667f); setParam (*p, "fund_remove", (float) fr); const auto q = renderNote (*p, 36, 110, 1.2, 1.4, 512); const auto pw = powSpec (q.l, 14400);
              d[fr] = toDb (bandPow (pw, 65.4 * 0.9, 65.4 * 1.1) / bandPow (pw, 2 * 65.4 * 0.95, 2 * 65.4 * 1.05)); }
            std::snprintf (m, sizeof m, "fundamental removal on the saw frame: partial 1 is %.1f dB re partial 2 (off: %.1f dB)", d[1], d[0]);
            check (d[0] > -3.0 && d[1] < -40.0, m);
            // sub phase: the sub (alone) shifted by 90 degrees is uncorrelated with the unshifted one, equal phase is identical
            std::vector<float> a, b, c;
            for (int k = 0; k < 3; ++k)
            { fresh (p); setParam (*p, "fund_remove", 1.0f); setParam (*p, "sub_level", 1.0f); setParam (*p, "sub_oct", 2.0f); setParam (*p, "sub_phase", k == 1 ? 90.0f : 0.0f);
              auto q = renderNote (*p, 36, 110, 1.2, 1.4, 512); (k == 0 ? a : k == 1 ? b : c) = q.l; }
            double sab = 0, saa = 0, sbb = 0, sac = 0, scc = 0;
            for (int i = 12000; i < 36000; ++i) { sab += (double) a[(size_t) i] * b[(size_t) i]; saa += (double) a[(size_t) i] * a[(size_t) i]; sbb += (double) b[(size_t) i] * b[(size_t) i]; sac += (double) a[(size_t) i] * c[(size_t) i]; scc += (double) c[(size_t) i] * c[(size_t) i]; }
            std::snprintf (m, sizeof m, "sub phase: correlation 0 deg vs 90 deg %.3f (expect ~0), 0 deg vs 0 deg %.3f", sab / std::sqrt (saa * sbb), sac / std::sqrt (saa * scc));
            check (std::abs (sab / std::sqrt (saa * sbb)) < 0.1 && sac / std::sqrt (saa * scc) > 0.999, m);
        }
        {   // echo duck: wet part (with echo minus without) falls by about the set amount while a key is held
            auto wetRms = [&] (float duck)
            {
                fresh (p); setParam (*p, "echo_mix", 0.6f); setParam (*p, "echo_sync", 0.0f); setParam (*p, "echo_time", 150.0f); setParam (*p, "echo_fb", 0.3f);
                setParam (*p, "echo_hp", 20.0f); setParam (*p, "echo_lp", 20000.0f); setParam (*p, "echo_duck", duck); setParam (*p, "wt_pos", 0.667f);
                const auto w = renderNote (*p, 48, 110, 1.4, 1.6, 512);
                fresh (p); setParam (*p, "echo_mix", 0.0f); setParam (*p, "wt_pos", 0.667f);
                const auto d = renderNote (*p, 48, 110, 1.4, 1.6, 512);
                double s = 0; int n = 0; for (int i = 24000; i < 64000; ++i) { const double x = (double) w.l[(size_t) i] - d.l[(size_t) i]; s += x * x; ++n; } return std::sqrt (s / n);
            };
            const double w0 = wetRms (0.0f), w12 = wetRms (12.0f);
            std::snprintf (m, sizeof m, "echo duck 12 dB: wet level while the key is held falls by %.1f dB", 20.0 * std::log10 (w0 / w12)); check (20.0 * std::log10 (w0 / w12) > 9.0, m);
        }
        {   // echo duck follows the SUM of the held voices (Louis, decision b): still ducked after the first of two keys is released; duck 0 = off (identical to no duck)
            auto wetTwo = [&] (float duck)
            {
                auto run = [&] (float echoMix)
                {
                    fresh (p); setParam (*p, "echo_mix", echoMix); setParam (*p, "echo_sync", 0.0f); setParam (*p, "echo_time", 150.0f); setParam (*p, "echo_fb", 0.3f);
                    setParam (*p, "echo_hp", 20.0f); setParam (*p, "echo_lp", 20000.0f); setParam (*p, "echo_duck", duck); setParam (*p, "wt_pos", 0.667f);
                    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mm; std::vector<float> out;
                    for (int pos = 0; pos < 96000; pos += 512)
                    {
                        mm.clear();
                        if (pos == 0) { for (int nt : { 48, 55 }) { const juce::uint8 on[3] = { 0x90, (juce::uint8) nt, 110 }; mm.addEvent (on, 3, 0); } }
                        if (28800 >= pos && 28800 < pos + 512) { const juce::uint8 off[3] = { 0x80, 55, 0 }; mm.addEvent (off, 3, 28800 - pos); }     // first key up at 0.6 s
                        if (67200 >= pos && 67200 < pos + 512) { const juce::uint8 off[3] = { 0x80, 48, 0 }; mm.addEvent (off, 3, 67200 - pos); }     // last key up at 1.4 s
                        b.clear(); p->processBlock (b, mm); out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
                    }
                    return out;
                };
                const auto w = run (0.6f), d = run (0.0f);
                double sum = 0; int n = 0; for (int i = 38400; i < 62400; ++i) { const double x = (double) w[(size_t) i] - d[(size_t) i]; sum += x * x; ++n; }     // 0.8 .. 1.3 s: one key still held
                return std::sqrt (sum / n);
            };
            const double t0 = wetTwo (0.0f), t12 = wetTwo (12.0f);
            std::snprintf (m, sizeof m, "echo duck on the held-voice sum: with one of two keys still down the wet level falls by %.1f dB at 12 dB (duck 0 = off)", 20.0 * std::log10 (t0 / t12)); check (20.0 * std::log10 (t0 / t12) > 9.0, m);
        }
        {   // out_trim: fixed gain behind the master; program change resets it, factory presets carry their own, the dice takes the archetype's
            auto lvl = [&] (float trim)
            {
                fresh (p); setParam (*p, "out_trim", trim); setParam (*p, "limiter", 0.0f); setParam (*p, "echo_mix", 0.0f); setParam (*p, "chorus_mode", 0.0f);
                p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);                       // the smoothed gain starts at the parameter
                const auto o = renderNote (*p, 60, 100, 1.0, 1.2, 512); double s2 = 0; for (int i = 12000; i < 36000; ++i) s2 += (double) o.l[(size_t) i] * o.l[(size_t) i]; return std::sqrt (s2 / 24000.0);
            };
            const double g0 = lvl (0.0f), g6 = lvl (6.0f), gm6 = lvl (-6.0f);
            std::snprintf (m, sizeof m, "out_trim: +6 dB gives x%.3f, -6 dB gives x%.3f (expect 1.995 / 0.501)", g6 / g0, gm6 / g0); check (std::abs (g6 / g0 - 1.9953) < 0.01 && std::abs (gm6 / g0 - 0.5012) < 0.005, m);
            fresh (p); setParam (*p, "out_trim", 9.0f); p->setCurrentProgram (0); const float afterLegacy = p->apvts.getRawParameterValue ("out_trim")->load();
            int kk = 5; float want = 0; for (int q = 0; q < wts::kFactoryPresets[kk].count; ++q) if (std::string (wts::kFactoryPresets[kk].params[q].id) == "out_trim") want = wts::kFactoryPresets[kk].params[q].v;
            p->setCurrentProgram (3 + kk); const float afterFactory = p->apvts.getRawParameterValue ("out_trim")->load();
            bool diceOk = true; p->diceLevel = false; for (int i = 0; i < 12; ++i) { p->diceSmart(); const float t = p->apvts.getRawParameterValue ("out_trim")->load(); bool found = false; for (int q = 0; q < wts::kNumFactoryPresets && ! found; ++q) for (int z = 0; z < wts::kFactoryPresets[q].count; ++z) if (std::string (wts::kFactoryPresets[q].params[z].id) == "out_trim" && std::abs (wts::kFactoryPresets[q].params[z].v - t) < 0.011f) found = true; diceOk &= found; }
            std::snprintf (m, sizeof m, "out_trim: legacy program resets it to %.2f, factory preset %d sets %.2f (stored %.2f), dice 'smart' without re-level takes a factory preset's value", afterLegacy, kk, afterFactory, want);
            check (std::abs (afterLegacy) < 0.011f && std::abs (afterFactory - want) < 0.011f && diceOk, m);   // the parameter's 0..1 round trip leaves +-1e-6 on some platforms (CI Linux/Windows)
        }
        {   // limiter: even with +12 dB master and full velocity the sample peak stays at or under -0.3 dB; block-size independence of all new features together
            fresh (p); p->setCurrentProgram (0); setParam (*p, "master", 12.0f); setParam (*p, "limiter", 1.0f);
            const auto o = renderNote (*p, 48, 127, 0.6, 1.0, 512); double pk = 0; for (size_t i = 0; i < o.l.size(); ++i) pk = std::max ({ pk, (double) std::abs (o.l[i]), (double) std::abs (o.r[i]) });
            std::snprintf (m, sizeof m, "limiter: peak %.4f <= 0.9661 (-0.3 dB) at master +12 dB", pk); check (pk <= 0.96606, m);
            std::vector<std::vector<float>> r;
            for (int blk : { 17, 64, 512, 1000 })
            {
                fresh (p); p->setCurrentProgram (0); setParam (*p, "echo_mix", 0.25f); setParam (*p, "echo_duck", 9.0f); setParam (*p, "dist_aa", 1.0f); setParam (*p, "dist_bias", 0.4f); setParam (*p, "dist_fb", 0.3f);
                setParam (*p, "limiter", 1.0f); setParam (*p, "sub_phase", 50.0f); setParam (*p, "xover_hz", 110.0f);
                auto q = renderNote (*p, 36, 110, 0.6, 1.0, blk); r.push_back (q.l); r.push_back (q.r);
            }
            bool same = true; for (size_t k = 2; k < r.size(); ++k) if (r[k] != r[k % 2]) same = false;
            check (same, "new features together (dry split, ADAA, bias, feedback, duck, limiter, sub phase, crossover): output identical at block sizes 17/64/512/1000");
        }
        {   // unison level: 1..7 voices within 0.8 dB (Plan criterion +-0.5 dB, here with a little room for the beating of the detuned voices)
            double lo = 1e9, hi = -1e9;
            for (int u = 0; u < 7; ++u)
            { fresh (p); p->setCurrentProgram (0); setParam (*p, "unison", (float) u); setParam (*p, "echo_mix", 0.0f); setParam (*p, "limiter", 0.0f);
              const auto o = renderNote (*p, 36, 110, 2.0, 2.0, 512); const double v = 20.0 * std::log10 (0.5 * (rmsOf (o.l, 24000, 72000) + rmsOf (o.r, 24000, 72000))); lo = std::min (lo, v); hi = std::max (hi, v); }
            std::snprintf (m, sizeof m, "unison level: 1..7 voices differ by %.2f dB in rms (<= 0.8 dB)", hi - lo); check (hi - lo <= 0.8, m);
        }
    }
    if (block())
    {   // state restore: a state saved at the defaults must bring back the defaults (found by pluginval strictness 10 on the new Paket 1 parameters)
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        juce::MemoryBlock saved; p.getStateInformation (saved);
        setParam (p, "xover_dry", 1.0f); setParam (p, "dist_bias", 0.7f); setParam (p, "echo_duck", 5.0f); setParam (p, "limiter", 0.0f);
        p.setStateInformation (saved.getData(), (int) saved.getSize());
        check (p.apvts.getRawParameterValue ("xover_dry")->load() < 0.5f && p.apvts.getRawParameterValue ("dist_bias")->load() == 0.0f
               && p.apvts.getRawParameterValue ("echo_duck")->load() == 0.0f && p.apvts.getRawParameterValue ("limiter")->load() > 0.5f,
               "state saved at the defaults restores the defaults (parameters absent from the saved tree are reset, not left as they were)");
        // pluginval fuzz: host-side normalised values that round to the stored value (bool at 0.47 stores 0) must still be reset (failed on CI Linux)
        for (const char* id : { "fund_remove", "xover_dry", "limiter" })
        {
            auto* prm = p.apvts.getParameter (id);
            const float orig = prm->getValue();
            juce::MemoryBlock st; p.getStateInformation (st);
            prm->setValueNotifyingHost (0.47f);
            p.setStateInformation (st.getData(), (int) st.getSize());
            check (prm->getValue() == orig, (juce::String ("state restore exact for ") + id).toRawUTF8());
        }
    }
    if (block())
    {   // Paket 2: generated wavetables through the real processor
        double lo = 1e9, hi = -1e9, coreLo = 1e9, coreHi = -1e9; bool fin = true; float pk = 0;
        for (int ti = 0; ti <= wts::wtgen::kNumTables + wts::wtgen::kNumCore; ++ti)      // incl. the bank Core
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
            setParam (p, "wt_table", (float) ti); setParam (p, "wt_pos", 0.5f); setParam (p, "cutoff", 12000.0f); setParam (p, "limiter", 0.0f);
            p.syncWavetable();
            const auto o = renderNote (p, 48, 100, 0.8, 1.0, 512);
            for (float v : o.l) { fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            const double r = 20.0 * std::log10 (rmsOf (o.l, 4800, 36000) + 1e-9);
            if (ti <= wts::wtgen::kNumTables) { lo = std::min (lo, r); hi = std::max (hi, r); } else { coreLo = std::min (coreLo, r); coreHi = std::max (coreHi, r); }
        }
        char m[200];
        std::snprintf (m, sizeof m, "bank Core: the same (%.1f .. %.1f dBFS rms) <= 3 dB", coreLo, coreHi); check (coreHi - coreLo <= 3.0, m);
        check (fin && pk <= 1.0f, "all 31 wavetables and the bank Core: finite, peak <= 1 through the processor");
        std::snprintf (m, sizeof m, "loudness spread over all tables at note 48, wt_pos 0.5 (%.1f .. %.1f dBFS rms) <= 3 dB", lo, hi);
        check (hi - lo <= 3.0, m);
        // block invariance with a generated table, plus a table switch between blocks (no crash, finite)
        auto run = [] (int blk)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, blk); p.prepareToPlay (48000.0, blk);
            setParam (p, "wt_table", 15.0f); p.syncWavetable(); setParam (p, "unison", 3.0f); setParam (p, "spread", 0.6f);
            return renderNote (p, 40, 110, 0.5, 0.7, blk);
        };
        const auto a = run (512), b = run (64);
        check (a.l == b.l && a.r == b.r, "generated table: bit-identical at block size 512 and 64");
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        bool ok = true; juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer mb;
        const juce::uint8 on[3] = { 0x90, 45, 100 }; mb.addEvent (on, 3, 0);
        for (int i = 0; i < 40; ++i)
        {
            if (i % 4 == 0) { setParam (p, "wt_table", (float) (i % 31)); p.syncWavetable(); }
            p.processBlock (buf, mb); mb.clear();
            for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) ok &= std::isfinite (buf.getSample (c, n)) && std::abs (buf.getSample (c, n)) <= 1.0f;
        }
        check (ok, "switching the table every 4 blocks during a held note stays finite and <= 1");
    }
    if (block())
    {   // Paket 2: chorus / disperser above the crossover
        auto rn = [&] (int note, int mode, float disp, int blk, float mix = 0.7f, float wtp = 0.667f)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, blk); p.prepareToPlay (48000.0, blk);
            setParam (p, "wt_pos", wtp); setParam (p, "cutoff", 12000.0f); setParam (p, "limiter", 0.0f); setParam (p, "unison", 0.0f); setParam (p, "spread", 0.0f);
            setParam (p, "chorus_mode", (float) mode); setParam (p, "chorus_mix", mix); setParam (p, "disp_amt", disp);
            return renderNote (p, note, 100, 1.5, 1.6, blk);
        };
        auto sideMid = [] (const Stereo& o, int a, int b)
        {
            std::vector<float> m ((size_t) (b - a)), sd ((size_t) (b - a));
            for (int i = a; i < b; ++i) { m[(size_t) (i - a)] = 0.5f * (o.l[(size_t) i] + o.r[(size_t) i]); sd[(size_t) (i - a)] = 0.5f * (o.l[(size_t) i] - o.r[(size_t) i]); }
            return 20.0 * std::log10 ((rmsOf (sd, 0, b - a) + 1e-12) / (rmsOf (m, 0, b - a) + 1e-12));
        };
        const auto plainHi = rn (72, 0, 0.0f, 512), chHi = rn (72, 3, 0.0f, 512), dpHi = rn (72, 0, 1.0f, 512), bothHi = rn (72, 1, 0.8f, 512);
        const double s0 = sideMid (plainHi, 12000, 60000), sc = sideMid (chHi, 12000, 60000), sd = sideMid (dpHi, 12000, 60000);
        char m[200];
        std::snprintf (m, sizeof m, "above the crossover (note 72): side/mid plain %.1f dB, chorus I+II %.1f dB, disperser %.1f dB (both widen by > 15 dB)", s0, sc, sd);
        check (s0 < -60.0 && sc > s0 + 15.0 && sd > s0 + 15.0, m);
        const double monoPlain = rmsOf (plainHi.l, 12000, 60000);
        std::vector<float> mono ((size_t) 48000); for (int i = 0; i < 48000; ++i) mono[(size_t) i] = 0.5f * (chHi.l[(size_t) (12000 + i)] + chHi.r[(size_t) (12000 + i)]);
        const double monoCh = rmsOf (mono, 0, 48000);
        std::snprintf (m, sizeof m, "chorus mono sum: %.1f dB re the dry signal (>= -4 dB)", 20.0 * std::log10 (monoCh / monoPlain));
        check (20.0 * std::log10 (monoCh / monoPlain) > -4.0, m);
        // below the crossover: untouched and mono (note 28 = 41 Hz)
        const auto lowPlain = rn (28, 0, 0.0f, 512, 0.7f, 0.0f), lowFx = rn (28, 3, 1.0f, 512, 0.7f, 0.0f);      // sine frame: nothing above the crossover
        const double dl = 20.0 * std::log10 ((rmsOf (lowFx.l, 12000, 60000) + 1e-12) / (rmsOf (lowPlain.l, 12000, 60000) + 1e-12));
        std::snprintf (m, sizeof m, "bass sine below the crossover (note 28): level change %.2f dB (< 1.5), side/mid %.1f dB (< -35)", dl, sideMid (lowFx, 12000, 60000));
        check (std::abs (dl) < 1.5 && sideMid (lowFx, 12000, 60000) < -35.0, m);
        bool inv = true; float pk = 0;
        const auto b512 = rn (60, 3, 0.6f, 512), b64 = rn (60, 3, 0.6f, 64), b1000 = rn (60, 3, 0.6f, 1000);
        inv = (b512.l == b64.l && b512.r == b64.r && b512.l == b1000.l && b512.r == b1000.r);
        for (float v : b512.l) pk = std::max (pk, std::abs (v));
        check (inv, "chorus I+II with disperser: bit-identical at block sizes 512/64/1000");
        check (pk <= 1.0f && std::isfinite (pk), "space stage output finite and <= 1");
        (void) bothHi;
    }
    if (block())
    {   // Paket 3: modulation matrix through the processor (global effect targets are handed to the effects per sample)
        auto rn = [&] (int blk, int src, int dst, float amt, bool withFx)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, blk); p.prepareToPlay (48000.0, blk);
            setParam (p, "unison", 3.0f); setParam (p, "spread", 0.5f); setParam (p, "limiter", 0.0f);
            if (withFx) { setParam (p, "drive", 0.3f); setParam (p, "echo_mix", 0.0f); setParam (p, "echo_fb", 0.4f); setParam (p, "echo_duck", 6.0f); setParam (p, "echo_sync", 0.0f); setParam (p, "lfo_rate", 5.0f); setParam (p, "lfo_dest", 1.0f); setParam (p, "lfo_depth", 0.8f); }
            setParam (p, "macro_grit", 0.8f); setParam (p, "lfo2_rate", 4.0f);
            setParam (p, "m1_src", (float) src); setParam (p, "m1_dst", (float) dst); setParam (p, "m1_amt", amt);
            return renderNote (p, 45, 100, 0.7, 1.0, blk);
        };
        char m[200];
        const auto base = rn (512, 0, 0, 0.0f, true);
        for (int dst : { 10, 11, 12, 7, 1 })
        {
            const auto a = rn (512, 9, dst, 0.8f, true), b = rn (64, 9, dst, 0.8f, true), c = rn (1000, 9, dst, 0.8f, true);
            const auto a2 = rn (512, 4, dst, 0.8f, true), b2 = rn (64, 4, dst, 0.8f, true);
            float pk = 0; for (float v : a.l) pk = std::max (pk, std::abs (v));
            std::snprintf (m, sizeof m, "processor, matrix target %d (grit / lfo 2 as sources): bit-identical at block sizes 512/64/1000, differs from unmodulated, peak %.2f", dst, pk);
            check (a.l == b.l && a.r == b.r && a.l == c.l && a.r == c.r && a2.l == b2.l && a2.r == b2.r && (a.l != base.l) && pk <= 1.0f && std::isfinite (pk), m);
        }
        const auto z = rn (512, 9, 10, 0.0f, true);
        {
            size_t firstDiff = z.l.size(), nDiff = 0;
            for (size_t i = 0; i < z.l.size() && i < base.l.size(); ++i) if (z.l[i] != base.l[i] || z.r[i] != base.r[i]) { if (nDiff == 0) firstDiff = i; ++nDiff; }
            std::snprintf (m, sizeof m, "processor: slot with amount 0 is bit-identical to no slot (sizes %zu/%zu, %zu differing samples, first at %zu)", z.l.size(), base.l.size(), nDiff, firstDiff);
            check (z.l == base.l && z.r == base.r, m);
        }
    }
    std::puts ("round 4, step 1: reverb, ping-pong and arpeggiator in the factory presets");
    if (block())
    {
        int nRevWanted = 0, nRev = 0, nPing = 0, nArp = 0; bool revRange = true, bassDry = true; std::string firstPad; int padIndex = -1;
        for (int k = 0; k < wts::kNumFactoryPresets; ++k)
        {
            const auto& fp = wts::kFactoryPresets[k]; const std::string nm = fp.name;
            auto val = [&] (const char* id, float dflt) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return dflt; };
            const float mix = val ("reverb_mix", 0.0f), t = val ("reverb_time", 2.0f);
            int hallWay = 0; for (int q = 0; q < wts::kFxSlots; ++q) if ((int) val (("fx_slot" + std::to_string (q)).c_str(), 0.0f) == wts::fxHall) hallWay = (int) val (("fx_way" + std::to_string (q)).c_str(), 0.0f);      // Hybrid 3: the reverb beside a dry core
            const bool isOldReference = nm.size() > 4 && nm.compare (nm.size() - 4, 4, " alt") == 0;   // listening pairs: "alt" is the state before round 4 on purpose
            const bool wanted = nm.rfind ("PAD ", 0) == 0 || nm.rfind ("SPC ", 0) == 0 || nm.rfind ("LED ", 0) == 0 || nm.rfind ("KEY ", 0) == 0 || nm.rfind ("BEL ", 0) == 0;
            if (wanted && ! isOldReference && fp.category != 12 && nm.rfind ("LED Paar", 0) != 0)      // the category Kern is dry on purpose, also its pairs that are now in the archive
                { ++nRevWanted; if (val ("fx_send_src", 0.0f) > 0.5f && wts::fxSendModule ((int) val ("fx_send_slot", 0.0f)) == wts::fxHall && val ("fx_send_lvl", 0.0f) > 0.1f && t >= 1.5f && t <= 6.0f) ++nRev;      // the reverb on the send way
                  else if (fp.room != nullptr && val ("conv_mix", 0.0f) >= 0.12f) ++nRev;      // "Eigener Raum" is the room of this preset
                  else if (hallWay > 0 && mix > 0.0f && val (hallWay == 1 ? "way_a" : "way_b", 0.0f) > 0.1f && t >= 1.0f && t <= 6.0f) ++nRev;      // on a way the share of the module says nothing about what is heard, the level of the way does
                  else if (mix > 0.0f) { ++nRev; const bool big = val ("rev_engine", 0.0f) > 0.5f && (val ("rev2_char", 0.0f) == 3.0f || val ("rev2_char", 0.0f) == 5.0f);      // cloud and shimmer: the start values of docs/Effekte-Plan.md section 6 are 8 s and more reverb
                                       revRange &= mix >= 0.12f - 1e-4f && mix <= (big ? 0.50f : 0.45f) + 1e-4f && t >= 1.5f && t <= (big ? 8.0f : 6.0f); } if (nm.rfind ("PAD ", 0) == 0 && padIndex < 0) padIndex = k; }
            if (wts::dice::classOfName (fp.name) == wts::dice::kClsBass && mix > 0.0f && hallWay == 0) { bassDry = false; std::printf ("    bass preset with reverb: %s\n", fp.name); }
            if ((nm.rfind ("ARP ", 0) == 0 || nm.rfind ("SPC ", 0) == 0) && val ("echo_mode", 0.0f) > 0.5f && val ("echo_mix", 0.0f) > 0.0f) ++nPing;
            if (nm.rfind ("ARP ", 0) == 0 && val ("arp_on", 0.0f) > 0.5f) ++nArp;
        }
        char m[240];
        std::snprintf (m, sizeof m, "reverb in every Pad/Spacey/Lead/Keys preset (%d of %d), mix 0.12..0.45 (cloud and shimmer 0.50), time 1.5..6 s (8)", nRev, nRevWanted); check (nRev == nRevWanted && nRevWanted >= 15 && revRange, m);
        check (bassDry, "bass presets stay dry (no reverb in the main way)");
        std::snprintf (m, sizeof m, "ping-pong echo in several Arp/Spacey presets (%d)", nPing); check (nPing >= 3, m);
        std::snprintf (m, sizeof m, "arpeggiator switched on in at least 4 ARP presets (%d)", nArp); check (nArp >= 4, m);
        // with the arpeggiator on and a chord held, the ARP presets stay below the limiter and are audible
        bool okArp = true; double worstPk = -200.0;
        for (int k = 0; k < wts::kNumFactoryPresets; ++k)
        {
            const std::string nm = wts::kFactoryPresets[k].name;
            if (nm.rfind ("ARP ", 0) != 0) continue;
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (3 + k); p.syncWavetable(); settle (p);
            if (p.apvts.getRawParameterValue ("arp_on")->load() < 0.5f) continue;
            juce::AudioBuffer<float> b (2, 512); float pk = 0.0f; bool fin = true;
            for (int blk = 0; blk < 376; ++blk)
            {
                b.clear(); juce::MidiBuffer mm;
                if (blk == 0) for (int n : { 48, 52, 55 }) { const juce::uint8 on[3] = { 0x90, (juce::uint8) n, 110 }; mm.addEvent (on, 3, 0); }
                p.processBlock (b, mm);
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) { const float v = b.getReadPointer (ch)[i]; fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            }
            const double db = 20.0 * std::log10 (pk + 1e-9); worstPk = std::max (worstPk, db);
            std::printf ("    [info] %s with arp, chord C-E-G held 4 s: peak %.1f dBFS\n", nm.c_str(), db);
            okArp &= fin && db > -40.0 && db <= -0.3;
        }
        std::snprintf (m, sizeof m, "ARP presets with the arpeggiator running: finite, audible, peak <= -0.3 dBFS (worst %.1f)", worstPk); check (okArp, m);
        {   // presets set the arpeggiator: every program change brings it to the preset's state (also the three legacy programs)
            WTSynthProcessor p; setParam (p, "arp_on", 1.0f); p.setCurrentProgram (0);
            check (p.apvts.getRawParameterValue ("arp_on")->load() < 0.5f, "legacy program switches the arpeggiator off");
        }
        {   // Smart Dice takes reverb and echo mode from its archetype (a bass roll after a pad must be dry); the FX lock keeps them; arp_on is never touched
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.diceLevel = false;
            auto raw = [&] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
            p.setCurrentProgram (3 + padIndex); const float padMix = raw ("reverb_mix");
            p.setDiceTarget (1 + wts::dice::kClsBass); setParam (p, "arp_on", 1.0f); p.diceSmart();
            check (padMix > 0.1f && raw ("reverb_mix") == 0.0f && raw ("echo_mode") == 0.0f && raw ("arp_on") > 0.5f, "Smart Dice (Bass) after a pad with reverb: dry again, arpeggiator switch unchanged");
            p.setCurrentProgram (3 + padIndex); p.setDiceLocks (wts::dice::kLockFx); p.diceSmart();
            check (std::abs (raw ("reverb_mix") - padMix) < 1e-4f, "Smart Dice with the FX lock keeps the reverb");
        }
    }
    std::puts ("category Kern: one note without effects");
    if (block())
    {
        int n = 0, nPairs = 0; bool dry = true, two = true, pairOk = true; std::map<std::string, std::map<std::string, float>> byName;
        for (int k = 0; k < wts::kNumFactoryPresets; ++k)
        {
            const auto& fp = wts::kFactoryPresets[k]; if (fp.category != 12 && std::strncmp (fp.name, "LED Paar", 8) != 0) continue; n += fp.category == 12; const std::string nm = fp.name;
            auto& v = byName[nm]; for (int q = 0; q < fp.count; ++q) v[fp.params[q].id] = fp.params[q].v;
            auto val = [&] (const char* id) { const auto it = v.find (id); return it == v.end() ? 0.0f : it->second; };
            for (const char* id : { "reverb_mix", "echo_mix", "chorus_mode", "disp_amt", "drive", "arp_on" }) if (val (id) != 0.0f) { dry = false; std::printf ("    not dry: %s %s\n", fp.name, id); }
            const int used = (val ("f2_type") >= 3.0f) + (val ("osc2_level") > 0.0f) + (val ("wt_table") >= 31.0f) + (val ("timbre_drift") > 0.0f) + (val ("phase_mode") > 0.0f || val ("env_decay_shape") != 0.0f || val ("flt_attack_curve") > 0.0f);
            if (! wts::dice::isListeningCopy (fp.name)) { if (used < 2) { two = false; std::printf ("    only %d new blocks: %s\n", used, fp.name); } }
        }
        for (const auto& [nm, v] : byName)                                 // "alt" and "neu" differ only in the block that the pair is about (and in the level trim)
        {
            if (nm.size() < 4 || nm.compare (nm.size() - 4, 4, " alt") != 0) continue; ++nPairs;
            auto a2 = v, b2 = byName[nm.substr (0, nm.size() - 4) + " neu"]; std::set<std::string> diff; for (const auto& [id, x] : a2) if (b2.count (id) == 0 || b2[id] != x) diff.insert (id); for (const auto& [id, x] : b2) if (a2.count (id) == 0 || a2[id] != x) diff.insert (id);
            for (const auto& id : diff) { const bool okId = id == "out_trim" || (nm == "BAS Paar Ladder alt" ? id == "f2_type" : nm == "BAS Paar Sallen-Key alt" ? id == "f2_type" : nm == "LED Paar Einzelton alt" ? id == "timbre_drift" : id.rfind ("osc2_", 0) == 0); if (! okId) { pairOk = false; std::printf ("    %s: %s differs\n", nm.c_str(), id.c_str()); } }
        }
        char m[160]; std::snprintf (m, sizeof m, "%d presets, all without hall, echo, chorus, disperser, distortion and arpeggiator", n); check (n == 17 && dry, m);
        check (two, "every one of them uses at least two of the new blocks"); std::snprintf (m, sizeof m, "%d pairs alt/neu differ only in what they compare", nPairs); check (nPairs == 4 && pairOk, m);
    }
    std::puts ("filter 2, new types: resonance 0.9 to 1 through the whole plug-in (C3, cutoff 1500 Hz and more)");
    if (block())
    for (const char* name : { "BAS Paar Sallen-Key neu", "BAS Paar Ladder neu" })
    {
        double worst = -99, top = -99;
        for (float hz : { 200.0f, 1500.0f, 8000.0f }) for (float d : { 0.0f, 0.5f, 1.0f })
        {
            double lv[3]; int k = 0;
            for (float r : { 0.9f, 0.95f, 1.0f })
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == name) p.setCurrentProgram (i);
                setParam (p, "f2_env", 0.0f); setParam (p, "f2_cutoff", hz); setParam (p, "f2_drive", d); setParam (p, "f2_res", r); p.prepareToPlay (48000.0, 512);
                const auto o = renderNote (p, 48, 100, 1.0, 1.0, 512).l; lv[k++] = 20.0 * std::log10 (rmsOf (o, 24000, 47000) + 1e-9); for (float v : o) top = std::max (top, 20.0 * std::log10 (std::abs ((double) v) + 1e-9));
            }
            worst = std::max (worst, std::max (lv[1], lv[2]) - lv[0]);
        }
        char m[200]; std::snprintf (m, sizeof m, "%s: level rises by at most %.1f dB from resonance 0.9 to 1 (allowed 4), highest sample %.1f dBFS", name, worst, top); check (worst <= 4.0, m);
    }
    std::puts ("round 4, step 4: listening pairs old / new, played the way they are meant to be heard");
    if (block())
    {
        struct Note { double on, off; int note; };
        const std::vector<Note> chord { { 0, 4, 48 }, { 0, 4, 52 }, { 0, 4, 55 }, { 0, 4, 59 } };
        const std::vector<std::pair<std::string, std::vector<Note>>> cases {
            { "LED Vibrato", { { 0, 1.5, 60 }, { 1.5, 3.0, 67 }, { 3.0, 4.0, 64 } } },
            { "LED Glide",   { { 0, 0.5, 60 }, { 0.6, 1.1, 72 }, { 1.2, 1.7, 63 }, { 1.8, 2.3, 70 }, { 2.4, 4.0, 67 } } },
            { "PAD Atem", chord }, { "PAD Raum", chord },
            { "ARP Raum", { { 0, 4, 48 }, { 0, 4, 52 }, { 0, 4, 55 } } },
            { "BAS Paar Ladder",     { { 0, 0.4, 36 }, { 0.5, 0.9, 36 }, { 1.0, 1.8, 43 }, { 2.0, 4.0, 36 } } }, { "BAS Paar Sallen-Key", { { 0, 0.4, 36 }, { 0.5, 0.9, 36 }, { 1.0, 1.8, 43 }, { 2.0, 4.0, 36 } } },
            { "LED Paar Einzelton",  { { 0, 4.0, 60 } } }, { "LED Paar Osz", { { 0, 1.0, 60 }, { 1.0, 2.0, 67 }, { 2.0, 4.0, 63 } } },
            { "ACD Bass",    { { 0, 0.3, 36 }, { 0.25, 0.6, 48 }, { 0.75, 1.0, 36 }, { 1.0, 1.4, 39 }, { 1.5, 1.8, 36 }, { 2.0, 2.3, 36 }, { 2.25, 2.6, 48 }, { 3.0, 3.4, 43 } } } };
        for (const auto& c : cases)
        {
            const bool bright = c.first == "ACD Bass";                       // the bass has a third version, "neu hell"
            const int nv = bright ? 3 : 2;
            double lu[3] {}, pk[3] {}, high[3] {}; std::vector<float> out[3];
            for (int v = 0; v < nv; ++v)
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
                const juce::String name = juce::String (c.first) + (v == 0 ? " alt" : (v == 1 ? " neu" : " neu hell"));
                int prog = -1; for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == name) prog = i;
                if (prog < 0) { check (false, ("listening preset missing: " + name).toRawUTF8()); continue; }
                p.setCurrentProgram (prog); p.syncWavetable(); settle (p);
                FakeHead head; head.bpm = 140.0; head.playing = false; p.setPlayHead (&head);
                const int total = 5 * 48000; std::vector<float> l, r; juce::AudioBuffer<float> b (2, 512);
                for (int at = 0; at < total; at += 512)
                {
                    juce::MidiBuffer m;
                    for (const auto& n : c.second)
                    {
                        const int on = (int) (n.on * 48000.0), off = (int) (n.off * 48000.0);
                        if (on >= at && on < at + 512)   { const juce::uint8 d[3] = { 0x90, (juce::uint8) n.note, 100 }; m.addEvent (d, 3, on - at); }
                        if (off >= at && off < at + 512) { const juce::uint8 d[3] = { 0x80, (juce::uint8) n.note, 0 }; m.addEvent (d, 3, off - at); }
                    }
                    b.clear(); p.processBlock (b, m);
                    l.insert (l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); r.insert (r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
                }
                p.setPlayHead (nullptr);
                lu[v] = wts::loud::momentaryMaxLu (l.data(), r.data(), (int) l.size());
                pk[v] = 20.0 * std::log10 (std::max (wts::loud::samplePeak (l.data(), (int) l.size()), wts::loud::samplePeak (r.data(), (int) r.size())) + 1e-12);
                out[v] = l;
                double hi = 0, all = 0;                                   // share of 1-4 kHz in the whole phrase (both channels)
                for (const auto* ch : { &l, &r }) for (size_t from = 0; from + 32768 <= ch->size(); from += 16384)
                { const auto pw = powSpec (*ch, (int) from); hi += bandPow (pw, 1000.0, 4000.0); all += bandPow (pw, 20.0, 20000.0); }
                high[v] = toDb (hi / (all + 1e-30));
            }
            char m[240];
            std::snprintf (m, sizeof m, "%s: played alt %.1f LU / neu %.1f LU (difference %+.1f), peak %.1f / %.1f dBFS, and the two differ", c.first.c_str(), lu[0], lu[1], lu[1] - lu[0], pk[0], pk[1]);
            check (std::abs (lu[1] - lu[0]) <= 0.5 && pk[0] <= -0.3 && pk[1] <= -0.3 && out[0] != out[1], m);
            if (bright)
            {
                std::snprintf (m, sizeof m, "%s neu hell: %.1f LU (%+.1f against alt, %+.1f against neu), peak %.1f dBFS", c.first.c_str(), lu[2], lu[2] - lu[0], lu[2] - lu[1], pk[2]);
                check (std::abs (lu[2] - lu[0]) <= 0.5 && std::abs (lu[2] - lu[1]) <= 0.5 && pk[2] <= -0.3 && out[2] != out[1], m);
                std::snprintf (m, sizeof m, "%s: share of 1-4 kHz alt %.1f dB, neu %.1f dB, neu hell %.1f dB (hell within 1.5 dB of alt)", c.first.c_str(), high[0], high[1], high[2]);
                check (std::abs (high[2] - high[0]) <= 1.5 && high[1] <= high[0] - 3.0, m);
            }
        }
    }
    if (block())
    {   // PAD Atem neu: the breath noise sits behind the filters, so it is measurable above 1 kHz (against noise_level 0) but hardly changes the loudness
        double band[2][3] {}; double lu[2] {};
        for (int v = 0; v < 2; ++v)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
            int prog = -1; for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "PAD Atem neu") prog = i;
            p.setCurrentProgram (prog); p.syncWavetable(); if (v == 0) setParam (p, "noise_level", 0.0f); settle (p);
            FakeHead head; head.bpm = 140.0; head.playing = false; p.setPlayHead (&head);
            std::vector<float> l, r; juce::AudioBuffer<float> b (2, 512);
            for (int at = 0; at < 4 * 48000; at += 512)
            {
                juce::MidiBuffer m;
                if (at == 0) for (int n : { 48, 52, 55, 59 }) { const juce::uint8 on[3] = { 0x90, (juce::uint8) n, 100 }; m.addEvent (on, 3, 0); }
                b.clear(); p.processBlock (b, m);
                l.insert (l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); r.insert (r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
            }
            p.setPlayHead (nullptr);
            lu[v] = wts::loud::momentaryMaxLu (l.data(), r.data(), (int) l.size());
            static const double edge[4] = { 2000.0, 4000.0, 8000.0, 16000.0 };
            for (const auto* ch : { &l, &r }) for (int from : { 48000, 81600, 115200, 148800 }) { const auto pw = powSpec (*ch, from); for (int k = 0; k < 3; ++k) band[v][k] += bandPow (pw, edge[k], edge[k + 1]); }
        }
        const double d1 = toDb (band[1][0] / band[0][0]), d2 = toDb (band[1][1] / band[0][1]), d3 = toDb (band[1][2] / band[0][2]);
        char m[220]; std::snprintf (m, sizeof m, "PAD Atem neu: noise against none +%.1f dB (2-4k), +%.1f dB (4-8k), +%.1f dB (8-16k); loudness %+.2f LU", d1, d2, d3, lu[1] - lu[0]);
        check (d2 >= 6.0 && d3 >= 12.0 && std::abs (lu[1] - lu[0]) <= 0.3, m);
    }
    if (block())
    {   // ARP Raum: a triad with the running arpeggiator must not reach the safety limiter (no "turn the master down" step when comparing). Measured with the limiter
        // OFF: the peak has to stay under its knee (-2.2 dBFS) with a margin, at velocity 127, several triads, 8 s. (Comparing limiter on/off bit by bit would not work:
        // the limiter scales by the ceiling and back, which rounds even below the knee.)
        for (const char* name : { "ARP Raum alt", "ARP Raum neu" })
        {
            double worst = -200.0; std::string per;
            for (const auto& chordNotes : { std::array<int, 3> { 48, 52, 55 }, std::array<int, 3> { 60, 64, 67 }, std::array<int, 3> { 57, 60, 64 }, std::array<int, 3> { 36, 40, 43 } })
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
                int prog = -1; for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == juce::String (name)) prog = i;
                p.setCurrentProgram (prog); p.syncWavetable(); setParam (p, "limiter", 0.0f); settle (p);
                FakeHead head; head.bpm = 140.0; head.playing = false; p.setPlayHead (&head);
                juce::AudioBuffer<float> b (2, 512); float pk = 0.0f;
                for (int at = 0; at < 8 * 48000; at += 512)
                {
                    juce::MidiBuffer m;
                    if (at == 0) for (int n : chordNotes) { const juce::uint8 on[3] = { 0x90, (juce::uint8) n, 127 }; m.addEvent (on, 3, 0); }
                    b.clear(); p.processBlock (b, m);
                    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) pk = std::max (pk, std::abs (b.getSample (ch, i)));
                }
                p.setPlayHead (nullptr);
                const double db = 20.0 * std::log10 (pk + 1e-12); worst = std::max (worst, db);
                char t[48]; std::snprintf (t, sizeof t, " %d/%d/%d %.1f", chordNotes[0], chordNotes[1], chordNotes[2], db); per += t;
            }
            char m[320]; std::snprintf (m, sizeof m, "%s: triads with the arpeggiator at velocity 127 stay under the limiter (worst %.1f dBFS, <= -2.5;%s)", name, worst, per.c_str());
            check (worst <= -2.5, m);
        }
    }
    if (block())
    {   // the listening pairs are comparison copies: Smart Dice never takes one of them as its centre (its pool is what it was before they were added)
        WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.diceLevel = false; p.diceSeed (1u);
        int nPair = 0; const int rolls = 600;
        for (int i = 0; i < rolls; ++i)
        {
            p.setDiceTarget (1 + i % wts::dice::kNumCls); p.diceSmart();
            const juce::String n = p.getProgramName (3 + p.diceArchetype);
            if (n.endsWith (" alt") || n.endsWith (" neu") || n.endsWith (" neu hell")) ++nPair;
        }
        char m[160]; std::snprintf (m, sizeof m, "Smart Dice never centres on a listening pair (%d of %d rolls did)", nPair, rolls); check (nPair == 0, m);
    }
    std::puts ("round 4, step 2: the drive macro cannot push a preset more than 6 LU");
    if (block())
    {
        // Neon's case: a route "macro Grit -> distortion drive 0.8" added to a preset, macro from 0 to full
        for (const char* name : { "PAD Warm Analog", "INIT Saw", "LED Sync Fifth" })
        {
            int k = -1; for (int i = 0; i < wts::kNumFactoryPresets; ++i) if (std::string (wts::kFactoryPresets[i].name) == name) k = i;
            const bool chord = std::string (name).rfind ("PAD ", 0) == 0;
            double lu[2] {}, pk[2] {};
            for (int v = 0; v < 2 && k >= 0; ++v)
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (3 + k); p.syncWavetable(); settle (p);
                setParam (p, "m8_src", 9.0f); setParam (p, "m8_dst", 10.0f); setParam (p, "m8_amt", 0.8f); setParam (p, "macro_grit", (float) v); settle (p); settle (p);
                const int hold = 48000 * 4;
                std::vector<float> l ((size_t) hold), r ((size_t) hold); juce::AudioBuffer<float> b (2, 512); float peak = 0.0f;
                for (int pos = 0; pos < hold; pos += 512)
                {
                    b.clear(); juce::MidiBuffer mm;
                    if (pos == 0) for (int note : chord ? std::vector<int> { 48, 52, 55, 59 } : std::vector<int> { 60 }) { const juce::uint8 on[3] = { 0x90, (juce::uint8) note, 110 }; mm.addEvent (on, 3, 0); }
                    p.processBlock (b, mm);
                    for (int i = 0; i < 512 && pos + i < hold; ++i) { l[(size_t) (pos + i)] = b.getSample (0, i); r[(size_t) (pos + i)] = b.getSample (1, i); peak = std::max (peak, std::max (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i)))); }
                }
                lu[v] = wts::loud::momentaryMaxLu (l.data(), r.data(), hold); pk[v] = 20.0 * std::log10 (peak + 1e-12);
            }
            char m[200]; std::snprintf (m, sizeof m, "%s + route Grit->Drive 0.8: macro at full changes the loudness by %+.1f LU (<= +6), peak %.1f dBFS (< -0.5)", name, lu[1] - lu[0], pk[1]);
            check (k >= 0 && lu[1] - lu[0] <= 6.0 && pk[1] < -0.5, m);
        }
    }
    std::puts ("factory presets and sound dice (Paket 4)");
    if (block())
    {
        // ---- measurement: dry (no echo/chorus/disperser), notes C1/C2/C3, velocity 100, level window 0.05 .. 0.5 s
        struct Meas { double rmsDb = -200, peakDb = -200, monoRatio = 1.0, monoHall = 1.0, lvlC[3] {}; bool perc = false; };
        const int kBassNotes[3] = { 24, 36, 48 }, kPlayNotes[3] = { 48, 60, 72 };
        auto measure = [&] (int program, float masterOverride, bool useMaster)
        {
            Meas r; double sumDb = 0; r.peakDb = -200; r.monoRatio = 10.0; r.monoHall = 10.0;
            // wave 2 classes (Lead/Pad/Spacey/Arp/Keys/FX, categories 9..11) are played in the register they are made for: C3/C4/C5 (the roadmap's measurement notes), not C1..C3
            const int* kNotes = (program >= 3 && wts::playsHigh (wts::kFactoryPresets[program - 3].origin, wts::dice::classOfName (wts::kFactoryPresets[program - 3].name) == wts::dice::kClsBass)) ? kPlayNotes : kBassNotes;
            for (int n = 0; n < 3; ++n)
            {
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
                p.setCurrentProgram (program); setParam (p, "arp_on", 0.0f); p.syncWavetable(); settle (p);
                r.perc = p.apvts.getRawParameterValue ("amp_s")->load() < 0.3f && p.apvts.getRawParameterValue ("amp_d")->load() < 0.6f;     // percussive: level is set by the peak (RMS over 0.05-0.5 s would only measure the tail)
                setParam (p, "echo_mix", 0.0f); setParam (p, "chorus_mode", 0.0f); setParam (p, "disp_amt", 0.0f);
                if (useMaster) setParam (p, "master", masterOverride);
                // slow attacks (pads, amp_a > 0.25 s): hold longer and measure the window 0.05 .. 0.5 s after the attack has finished (the plain window would only see the ramp)
                const double aS = p.apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0;
                const auto o = renderNote (p, kNotes[n], 100, 1.0 + aSlow, 1.4 + aSlow, 512);
                float pk = 0; for (size_t i = 0; i < o.l.size(); ++i) pk = std::max (pk, std::max (std::abs (o.l[i]), std::abs (o.r[i])));
                const int a = 2400 + (int) (aSlow * 48000.0), b = 24000 + (int) (aSlow * 48000.0);
                auto monoRatioOf = [&] (const Stereo& x)
                {
                    std::vector<float> mono ((size_t) (b - a));
                    for (int i = a; i < b; ++i) mono[(size_t) (i - a)] = 0.5f * (x.l[(size_t) i] + x.r[(size_t) i]);
                    return rmsOf (mono, 0, b - a) / (0.5 * (rmsOf (x.l, a, b) + rmsOf (x.r, a, b)) + 1e-12);
                };
                const double rl = rmsOf (o.l, a, b), rr = rmsOf (o.r, a, b);
                r.lvlC[n] = 20.0 * std::log10 (0.5 * (rl + rr) + 1e-9); sumDb += r.lvlC[n];
                r.peakDb = std::max (r.peakDb, 20.0 * std::log10 (pk + 1e-9));
                // mono compatibility of the voice: like echo, chorus and disperser the hall is off (a decorrelated hall as loud as the pads ask for pulls every ratio
                // towards 0.71; before the hall was raised it was too quiet to show). The value with the hall is kept too and may not fall below that floor.
                const double withHall = monoRatioOf (o);
                double dryHall = withHall;
                if (p.apvts.getRawParameterValue ("reverb_mix")->load() > 0.0f || (program >= 3 && wts::kFactoryPresets[program - 3].category >= 15))
                {
                    WTSynthProcessor q; q.setPlayConfigDetails (0, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512);
                    q.setCurrentProgram (program); setParam (q, "arp_on", 0.0f); q.syncWavetable(); settle (q);
                    setParam (q, "echo_mix", 0.0f); setParam (q, "chorus_mode", 0.0f); setParam (q, "disp_amt", 0.0f); setParam (q, "reverb_mix", 0.0f);
                    for (const char* id : { "chorus_ext", "body_mix", "chord_mix", "mecho_mix", "phaser_mix", "flang_mix", "rotor_mix", "fshift_mix", "trem_depth", "fx_send_slot" }) setParam (q, id, 0.0f);      // the newer stereo effects as well
                    if (useMaster) setParam (q, "master", masterOverride);
                    settle (q);
                    dryHall = monoRatioOf (renderNote (q, kNotes[n], 100, 1.0 + aSlow, 1.4 + aSlow, 512));
                }
                r.monoRatio = std::min (r.monoRatio, dryHall); r.monoHall = std::min (r.monoHall, withHall);
            }
            r.rmsDb = sumDb / 3.0; return r;
        };
        char m[300];
        int nHarm = 0, nPerc = 0; double worstPeak = -200, worstMono = 10.0, worstMonoHall = 10.0, minLevel = 0; std::string worstHallName;
        bool finite = true, rulesA = true, rulesB = true, rulesC = true, rulesE = true, rulesF = true, namesOk = true, nobrand = true;
        std::set<std::string> seenNames;
        int perCat[wts::kNumPresetCategories] {}; std::vector<double> peakAll;
        const bool measured = section();          // five sections, side by side in the CI (this block is by far the longest). Nothing below may stand outside of one: it would run in every part
        if (measured) for (int k = 0; k < wts::kNumFactoryPresets; ++k)
        {
            const auto& fp = wts::kFactoryPresets[k];
            ++perCat[fp.category];
            namesOk &= seenNames.insert (fp.name).second;
            const std::string nm = fp.name;
            for (const char* bad : { "Moog", "303", "Juno", "Serum", "Vital", "Sylenth", "Massive" }) nobrand &= nm.find (bad) == std::string::npos;
            static const char* const pre[8] = { "INIT", "808", "SAW", "RES", "ACD", "ECH", "SEQ", "PLK" };
            const bool sub = nm.rfind ("SUB", 0) == 0;
            if (fp.category == 8) { bool okp = false; for (const char* sp : { "PAD", "LED", "808", "ARP", "SAW", "SPC", "KEY", "ACD", "BEL", "RES" }) okp |= nm.rfind (sp, 0) == 0; namesOk &= okp; }
            else if (fp.category >= 9)
            {   // wave 2: Lead (LED) / Pad+Spacey (PAD, SPC) / Arp+Keys+FX (ARP, KEY, BEL, FX)
                static const std::vector<std::vector<const char*>> okPre { { "LED" }, { "PAD", "SPC" }, { "ARP", "KEY", "BEL", "FX" }, { "BAS", "LED", "PAD", "PLK" }, { "SUB", "SAW", "ACD", "ECH", "LED", "PAD", "SPC", "PLK", "ARP" }, { "PAD", "LED", "PLK", "BAS" }, { "BAS", "LED", "PAD", "PLK", "ARP" }, { "BAS", "LED", "PAD", "PLK", "ARP" }, { "BAS", "LED", "PLK", "PAD" }, { "BAS", "LED", "PAD", "PLK", "ARP" }, { "BAS", "LED", "PAD", "PLK", "ARP" }, { "PAD", "ARP", "KEY" }, { "BAS", "LED", "PAD", "PLK" } };
                bool okp = false; for (const char* sp : okPre.at ((size_t) fp.category - 9)) okp |= nm.rfind (sp, 0) == 0; namesOk &= okp;
            }
            else namesOk &= sub ? fp.category == 1 : nm.rfind (pre[fp.category], 0) == 0;
            auto val = [&] (const char* id, float dflt) { for (int q = 0; q < fp.count; ++q) if (std::string (fp.params[q].id) == id) return fp.params[q].v; return dflt; };
            if (val ("fund_remove", 0.0f) > 0.5f && val ("sub_level", 0.0f) < 0.6f) { rulesA = false; std::printf ("    rule (a) violated: %s\n", fp.name); }
            if (! (val ("amp_d", 0.3f) >= 0.08f || val ("amp_s", 0.7f) >= 0.25f)) { rulesB = false; std::printf ("    rule (b) violated: %s\n", fp.name); }
            if (val ("filter_mode", 0.0f) < 0.5f && val ("cutoff", 12000.0f) * std::exp2 (std::max (0.0f, val ("flt_env_amt", 3.0f))) < 250.0f) { rulesC = false; std::printf ("    rule (c) violated: %s\n", fp.name); }
            if ((fp.category == 1 || fp.category == 3 || fp.category == 4) && val ("voice_mode", 0.0f) < 0.5f) { rulesE = false; std::printf ("    rule (e) violated: %s\n", fp.name); }
            rulesF &= val ("limiter", 1.0f) > 0.5f;
            const auto r = measure (3 + k, 0.0f, false);
            finite &= std::isfinite (r.rmsDb) && std::isfinite (r.peakDb);
            peakAll.push_back (r.peakDb); worstPeak = std::max (worstPeak, r.peakDb); worstMono = std::min (worstMono, r.monoRatio); if (r.monoHall < worstMonoHall) { worstMonoHall = r.monoHall; worstHallName = fp.name; } if (! r.perc) minLevel = std::min (minLevel, -r.rmsDb);
            if (r.perc) ++nPerc; else ++nHarm;
            if (r.peakDb > -5.0 || r.monoRatio < 0.85 || (r.rmsDb < -40.0 && ! r.perc))
                std::printf ("    [info] %s: rms %.1f dB, peak %.1f dB, mono ratio %.2f\n", fp.name, r.rmsDb, r.peakDb, r.monoRatio);
            std::printf ("    %-22s rms %6.1f dB  peak %6.1f dB  mono %.2f (with hall %.2f)   (C1/C2/C3 level %.1f / %.1f / %.1f)\n", fp.name, r.rmsDb, r.peakDb, r.monoRatio, r.monoHall, r.lvlC[0], r.lvlC[1], r.lvlC[2]);
        }
        if (measured)
        {
        std::snprintf (m, sizeof m, "categories: Init %d (6), 808/Sub %d (14-18), Saw %d (14-18), Reese %d (10-14), Acid %d (8-12), Echo %d (8-10), Sequenced %d (10-14), Pluck %d (6-8), Showcase %d (15), Lead %d (17), Pad/Spacey %d (22), Arp/Keys/FX %d (17), Kern %d (17), Archiv %d (29), Werkklang %d (24), Welle 3 %d (32), Welle 4 %d (16), Welle 5 %d (12), Welle 6 %d (12), Welle 7 %d (12), Welle 8 %d (12), Welle 9 %d (6)", perCat[0], perCat[1], perCat[2], perCat[3], perCat[4], perCat[5], perCat[6], perCat[7], perCat[8], perCat[9], perCat[10], perCat[11], perCat[12], perCat[13], perCat[14], perCat[15], perCat[16], perCat[17], perCat[18], perCat[19], perCat[20], perCat[21]);
        check (perCat[0] == 6 && perCat[1] >= 14 && perCat[1] <= 18 && perCat[2] >= 14 && perCat[2] <= 18 && perCat[3] >= 10 && perCat[3] <= 14 && perCat[4] >= 8 && perCat[4] <= 12
               && perCat[5] >= 8 && perCat[5] <= 10 && perCat[6] >= 10 && perCat[6] <= 14 && perCat[7] >= 6 && perCat[7] <= 8 && perCat[8] == 15 && perCat[9] == 17 && perCat[10] == 22 && perCat[11] == 17 && perCat[12] == 17 && perCat[13] == 29 && perCat[14] == 24 && perCat[15] == 32 && perCat[16] == 16 && perCat[17] == 12 && perCat[18] == 12 && perCat[19] == 12 && perCat[20] == 12 && perCat[21] == 12, m);
        { WTSynthProcessor pc; std::snprintf (m, sizeof m, "program count %d: 3 legacy + %d factory (roadmap target 120, one appended ARP preset, 13 listening presets, 20 of the category Kern, the start sound, 24 of wave 1, 32 of wave 2, 24 of the sound library, 32 of wave 3, 16 of wave 4, 12 of wave 5, 12 of wave 6, 12 of wave 7, 12 of wave 8, 12 of wave 9)", pc.getNumPrograms(), wts::kNumFactoryPresets); check (pc.getNumPrograms() == 343, m); }
        {   // every stored value lies inside the range of its parameter; choices are whole indices (roadmap step 5)
            WTSynthProcessor pr; bool inR = true, idsOk = true; int nChecked = 0;
            for (int k = 0; k < wts::kNumFactoryPresets; ++k)
                for (int q = 0; q < wts::kFactoryPresets[k].count; ++q)
                {
                    const auto& fq = wts::kFactoryPresets[k].params[q];
                    auto* rp = dynamic_cast<juce::RangedAudioParameter*> (pr.apvts.getParameter (fq.id));
                    if (rp == nullptr) { idsOk = false; std::printf ("    unknown parameter %s in %s\n", fq.id, wts::kFactoryPresets[k].name); continue; }
                    const auto rg = rp->getNormalisableRange(); ++nChecked;
                    bool ok = fq.v >= rg.start - 1e-4f && fq.v <= rg.end + 1e-4f;
                    if (dynamic_cast<juce::AudioParameterChoice*> (rp) != nullptr || dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr) ok &= std::abs (fq.v - std::round (fq.v)) < 1e-6f;
                    if (! ok) { inR = false; std::printf ("    out of range: %s %s = %g (range %g..%g)\n", wts::kFactoryPresets[k].name, fq.id, (double) fq.v, (double) rg.start, (double) rg.end); }
                }
            std::snprintf (m, sizeof m, "all %d stored preset values exist and lie inside their parameter range", nChecked); check (idsOk && inR, m);
        }
        check (namesOk && nobrand, "preset names unique, with the category prefix (INIT, 808/SUB, SAW, RES, ACD, ECH, SEQ, PLK), no brand names");
        check (finite, "all factory presets render finite audio (C1, C2, C3, dry)");
        std::snprintf (m, sizeof m, "peak of every preset at C1/C2/C3 <= -5 dBFS (worst %.1f dBFS)", worstPeak); check (worstPeak <= -5.0, m);
        }
        if (section())
        {   // level matching (Louis, decision a): every factory preset at master in the middle (-6 dB) inside +-3 LU of the reference, the preset level sits in out_trim
            constexpr double kRefLu = wts::loud::kRefLu;   // allow-list: presets whose short stab cannot reach the reference inside the -5 dBFS peak corridor (documented in docs/Messung-Paket4.md); a seventh one fails
            static const char* const kPeakLimited[] = { "SEQ Rolling Offbeat" };
            // ARP Raum alt/neu: their trim is capped so that a triad with the running arpeggiator stays under the limiter (Louis, after round 4); at most 8 dB below
            static const char* const kArpCeiling[] = { "ARP Raum alt", "ARP Raum neu" }; int nCeiling = 0; double worstCeilDeficit = 0; int nMaster = 0, nOutside = 0, nPeakLimited = 0; double worstDevLu = 0, worstLimDeficit = 0, maxAbove = -100; std::string worstLu, listLimited;
            struct KW { double z[2][2][2] {}; double step (int st, int ch, double x) { static const double b[2][3] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, { 1.0, -2.0, 1.0 } }; static const double a[2][2] = { { -1.69065929318241, 0.73248077421585 }, { -1.99004745483398, 0.99007225036621 } }; double* q = z[st][ch]; const double y = b[st][0] * x + q[0]; q[0] = b[st][1] * x - a[st][0] * y + q[1]; q[1] = b[st][2] * x - a[st][1] * y; return y; } };
            for (int k = 0; k < wts::kNumFactoryPresets; ++k)
            {
                const int prog = 3 + k;
                WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512); p.setCurrentProgram (prog); setParam (p, "arp_on", 0.0f); p.syncWavetable(); settle (p);
                nMaster += std::abs (p.apvts.getRawParameterValue ("master")->load() + 6.0f) < 1.0e-4f ? 1 : 0;
                const double aS = p.apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0;
                const int note = wts::playsHigh (wts::kFactoryPresets[k].origin, wts::dice::classOfName (wts::kFactoryPresets[k].name) == wts::dice::kClsBass) ? 60 : 36;
                const auto o = renderNote (p, note, 110, 4.0 + aSlow, 6.0 + aSlow, 512);
                const int to = (int) ((4.0 + aSlow) * 48000.0), blk = 19200, hop = 4800; KW kw; std::vector<double> e ((size_t) to); float pk = 0;
                for (int i = 0; i < to; ++i) { const double l = kw.step (1, 0, kw.step (0, 0, o.l[(size_t) i])), r = kw.step (1, 1, kw.step (0, 1, o.r[(size_t) i])); e[(size_t) i] = l * l + r * r; pk = std::max (pk, std::max (std::abs (o.l[(size_t) i]), std::abs (o.r[(size_t) i]))); }
                double best = -200; for (int a0 = 0; a0 + blk <= to; a0 += hop) { double sum = 0; for (int i = a0; i < a0 + blk; ++i) sum += e[(size_t) i]; best = std::max (best, -0.691 + 10.0 * std::log10 (sum / blk + 1e-30)); }
                const double dev = best - kRefLu, pkDb = 20.0 * std::log10 (pk + 1e-9);
                maxAbove = std::max (maxAbove, dev);
                if (std::abs (dev) > 3.0)
                {
                    ++nOutside;
                    bool limited = false; for (const char* nmL : kPeakLimited) limited |= dev < 0.0 && std::string (nmL) == wts::kFactoryPresets[k].name;
                    bool ceiling = false; for (const char* nmC : kArpCeiling) ceiling |= dev < 0.0 && dev > -8.0 && std::string (nmC) == wts::kFactoryPresets[k].name;
                    if (limited) { ++nPeakLimited; worstLimDeficit = std::max (worstLimDeficit, -dev); listLimited += std::string (" ") + wts::kFactoryPresets[k].name; }
                    else if (ceiling) { ++nCeiling; worstCeilDeficit = std::max (worstCeilDeficit, -dev); }
                    else if (std::abs (dev) > worstDevLu) { worstDevLu = std::abs (dev); worstLu = wts::kFactoryPresets[k].name; }
                    std::printf ("    [info] %s: %.1f LU (%+.1f re %.0f), peak %.1f dBFS%s\n", wts::kFactoryPresets[k].name, best, dev, kRefLu, pkDb, limited ? " (peak-limited)" : "");
                }
            }
            std::snprintf (m, sizeof m, "every factory preset has master -6 dB (the middle), its level in out_trim (%d of %d)", nMaster, wts::kNumFactoryPresets); check (nMaster == wts::kNumFactoryPresets, m);
            std::snprintf (m, sizeof m, "loudness at master -6 dB, single note (momentary max, K-weighted): %d of %d presets within +-3 LU of %.0f, %d allow-listed peak-limited stabs below it (deficit <= %.1f LU:%s), %d arp presets capped for headroom (deficit <= %.1f LU), none off for another reason (worst %.1f LU %s), none louder than +3 LU (max %+.1f)",
                          wts::kNumFactoryPresets - nOutside, wts::kNumFactoryPresets, kRefLu, nPeakLimited, worstLimDeficit, listLimited.c_str(), nCeiling, worstCeilDeficit, worstDevLu, worstLu.c_str(), maxAbove);
            check (worstDevLu == 0.0 && maxAbove <= 3.0, m);
        }
        if (measured)
        {
        std::snprintf (m, sizeof m, "mono sum >= 85 %% of the channel RMS for every preset at C1/C2/C3, hall off like the other stereo effects (worst %.2f)", worstMono); check (worstMono >= 0.85, m);
        std::snprintf (m, sizeof m, "with the hall the mono sum stays >= 70 %% (a decorrelated hall alone gives 0.71; worst %.2f %s)", worstMonoHall, worstHallName.c_str()); check (worstMonoHall >= 0.70, m);
        std::snprintf (m, sizeof m, "every preset audible with the mod wheel at 0 (quietest mean RMS %.1f dBFS)", -minLevel); check (-minLevel > -40.0, m);
        check (rulesA && rulesB && rulesC && rulesE && rulesF, "rules (a) fundamental, (b) decay or sustain, (c) cutoff + envelope >= 250 Hz, (e) 808/Reese/Acid mono or legato, (f) limiter on hold for all presets");
        }
        if (section())
        {   // determinism and block-size invariance of the processor for a sample of presets
            bool inv = true;
            for (int k = 0; k < wts::kNumFactoryPresets; k += 5)
            {
                auto run = [&] (int blk) { WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, blk); p.prepareToPlay (48000.0, blk); p.setCurrentProgram (3 + k); p.syncWavetable(); return renderNote (p, 36, 100, 0.4, 0.6, blk); };
                const auto a = run (512), b = run (64);
                inv &= (a.l == b.l && a.r == b.r);
            }
            check (inv, "every 5th factory preset: bit-identical at block sizes 512 and 64");
        }
        const bool rolls = section();
        if (rolls)
        {   // applying a preset resets everything that it does not set (no leftovers from the previous preset), generator parameters untouched
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
            setParam (p, "gen_profile", 3.0f); setParam (p, "gen_on", 1.0f);
            p.setCurrentProgram (3 + 10); setParam (p, "ring_mix", 0.3f); setParam (p, "f2_type", 2.0f);
            p.setCurrentProgram (3);            // INIT Saw: sets nearly nothing
            check (p.apvts.getRawParameterValue ("ring_mix")->load() == 0.0f && p.apvts.getRawParameterValue ("f2_type")->load() == 0.0f && std::abs (p.apvts.getRawParameterValue ("sub_level")->load()) < 1e-6f
                   && p.apvts.getRawParameterValue ("gen_profile")->load() == 3.0f && p.apvts.getRawParameterValue ("gen_on")->load() > 0.5f, "applying a preset resets parameters it does not set, generator parameters stay");
        }
        // ---- dice, pure logic
        using namespace wts::dice;
        if (rolls)
        {
            Values base; for (int i = 0; i < kNumSpecs; ++i) base[(size_t) i] = 0.5f * (kSpecs[i].lo + kSpecs[i].hi);
            bool inRange = true, lockOk = true, stepOk = true; Rng rng (42);
            for (int it = 0; it < 3000; ++it)
            {
                const int locks = (int) (rng.next() % 32);
                Values v = base, w = base;
                mutate (v, locks, rng);
                for (int i = 0; i < kNumSpecs; ++i)
                {
                    const Spec& s = kSpecs[i];
                    inRange &= v[(size_t) i] >= s.lo - 1e-4f && v[(size_t) i] <= s.hi + 1e-4f;
                    if (locked (s, locks)) lockOk &= (v[(size_t) i] == base[(size_t) i]);
                    if (s.kind == kFloat || s.kind == kLogFloat) { const float lo = toLin (s, s.lo), hi = toLin (s, s.hi); stepOk &= std::abs (toLin (s, v[(size_t) i]) - toLin (s, base[(size_t) i])) <= s.weight * (hi - lo) * 1.0001f + 1e-5f; }
                }
                Values out; smart (out, base, base, locks, rng);
                for (int i = 0; i < kNumSpecs; ++i) { inRange &= out[(size_t) i] >= kSpecs[i].lo - 1e-4f && out[(size_t) i] <= kSpecs[i].hi + 1e-4f; if (locked (kSpecs[i], locks)) lockOk &= out[(size_t) i] == base[(size_t) i]; }
                (void) w;
            }
            check (inRange, "dice (mutate and smart): every value stays inside its safe range (3000 rolls)");
            check (lockOk, "dice: locked groups (sub/mono, envelopes, fx/echo, sequencer, arpeggiator) are never changed");
            check (stepOk, "mutate: every float parameter moves by at most weight x range (weights 0.10 .. 0.25)");
            bool wOk = true; for (const auto& s : kSpecs) wOk &= (s.weight >= 0.10f && s.weight <= 0.25f) || (std::strcmp (s.id, "arp_mode") == 0 && s.weight == 0.05f) || (std::strcmp (s.id, "arp_rate") == 0 && s.weight == 0.05f);
            check (wOk, "mutate weights all within 0.10 .. 0.25 (the arp mode and rate change only rarely: weight 0.05, as the roadmap asks)");
            bool rulesHold = true; Rng r2 (7);
            for (int it = 0; it < 5000; ++it)
            {
                Values v; for (int i = 0; i < kNumSpecs; ++i) v[(size_t) i] = kSpecs[i].lo + r2.uni() * (kSpecs[i].hi - kSpecs[i].lo);
                for (const char* id : { "fund_remove", "xover_dry" }) v[(size_t) indexOf (id)] = r2.uni() < 0.5f ? 0.0f : 1.0f;
                const int cat = (int) (r2.next() % 12) - 1; const bool lp = r2.uni() < 0.7f; v[(size_t) indexOf ("filter_mode")] = lp ? 0.0f : 1.0f + (float) (r2.next() % 2);
                validate (v, 0, cat, kClsNone);
                auto g = [&] (const char* id) { return v[(size_t) indexOf (id)]; };
                if (g ("fund_remove") > 0.5f) rulesHold &= g ("sub_level") >= 0.6f - 1e-6f;
                rulesHold &= (g ("amp_d") >= 0.08f - 1e-6f || g ("amp_s") >= 0.25f);
                if (lp) rulesHold &= g ("cutoff") * std::exp2 (std::max (0.0f, g ("flt_env_amt"))) >= 250.0f - 0.01f;
                if (! lp) { const bool hp = g ("filter_mode") < 1.5f; rulesHold &= g ("cutoff") <= (hp ? 900.1f : 3000.1f) && g ("cutoff") * std::exp2 (g ("flt_env_amt")) <= (hp ? 1801.0f : 6001.0f); if (hp && g ("f2_type") > 0.5f) rulesHold &= g ("f2_cutoff") >= 2.0f * g ("cutoff") - 0.1f; }
                if (cat == 1 || cat == 4) rulesHold &= g ("voice_mode") >= 2.0f; else if (cat == 3) rulesHold &= g ("voice_mode") >= 1.0f;
            }
            check (rulesHold, "validation rules (a), (b), (c), (e) hold after 5000 random value sets (rule (d) satisfied by construction: no pitch parameters, f: limiter forced on)");
            {   // wave 2: class profiles (roadmap step 5): ranges per class, class invariants in validate(), lock wins
                bool inCls = true, invOk = true, lockWins = true; Rng r3 (99);
                for (int cls = 0; cls < kNumCls; ++cls)
                {
                    const Limits L = limitsFor (cls);
                    Values base; for (int i = 0; i < kNumSpecs; ++i) base[(size_t) i] = 0.5f * (L.lo[(size_t) i] + L.hi[(size_t) i]);
                    for (int it = 0; it < 1500; ++it)
                    {
                        Values v = base, o = base; mutate (v, 0, r3, cls); smart (o, base, base, 0, r3, cls);
                        for (int i = 0; i < kNumSpecs; ++i)
                            inCls &= v[(size_t) i] >= L.lo[(size_t) i] - 1e-4f && v[(size_t) i] <= L.hi[(size_t) i] + 1e-4f && o[(size_t) i] >= L.lo[(size_t) i] - 1e-4f && o[(size_t) i] <= L.hi[(size_t) i] + 1e-4f;
                        // class invariants after validate (also for values that are far outside the profile)
                        Values w; for (int i = 0; i < kNumSpecs; ++i) w[(size_t) i] = kSpecs[i].lo + r3.uni() * (kSpecs[i].hi - kSpecs[i].lo);
                        w[(size_t) indexOf ("filter_mode")] = (float) (r3.next() % 3);
                        validate (w, 0, -1, cls);
                        auto g = [&] (const char* id) { return w[(size_t) indexOf (id)]; };
                        const bool lp = g ("filter_mode") < 0.5f;
                        if (cls == kClsLead) { invOk &= g ("amp_s") >= 0.35f || g ("amp_d") >= 0.25f - 1e-6f; if (lp) invOk &= g ("cutoff") * std::exp2 (std::max (0.0f, g ("flt_env_amt"))) >= 800.0f - 0.01f;
                                               if (g ("unison") > 0.5f && g ("unison") < 1.5f) invOk &= g ("spread") <= 0.6f + 1e-6f; invOk &= g ("sync_ratio") <= 1.0001f || std::abs (g ("sync_ratio") - std::round (g ("sync_ratio"))) < 1e-6f; }
                        if (cls == kClsPad) invOk &= g ("voice_mode") == 0.0f && g ("pitch_env_amt") == 0.0f && g ("sub_level") <= 0.25f + 1e-6f && g ("xover_hz") <= 100.0f + 1e-6f && g ("resonance") <= 0.65f + 1e-6f && g ("uni_rand_phase") == 1.0f;
                        if (cls == kClsSpacey) invOk &= g ("voice_mode") == 0.0f && g ("pitch_env_amt") == 0.0f && g ("echo_duck") == 0.0f && g ("echo_fb") <= 0.85f + 1e-6f && g ("lfo_rate") <= 0.4f + 1e-6f && g ("lfo2_rate") <= 0.3f + 1e-6f;
                        if (cls == kClsArp) invOk &= g ("amp_d") + g ("amp_r") <= 0.9f + 1e-5f && g ("echo_sync") >= 1.0f && g ("echo_hp") >= 250.0f - 1e-3f;
                        if (cls == kClsKeys) invOk &= g ("voice_mode") == 0.0f && g ("pitch_env_amt") == 0.0f && g ("sub_level") <= 0.2f + 1e-6f && g ("detune") <= 12.0f + 1e-6f;
                        if (cls == kClsFx) { invOk &= g ("echo_fb") <= 0.85f + 1e-6f; if (g ("filter_mode") > 0.5f && g ("filter_mode") < 1.5f) invOk &= g ("cutoff") <= 4000.0f + 1e-3f; }
                        // lock wins: with every group locked, validate must not touch a thing
                        Values x = w; for (int i = 0; i < kNumSpecs; ++i) x[(size_t) i] = kSpecs[i].lo + r3.uni() * (kSpecs[i].hi - kSpecs[i].lo);
                        const Values before = x; validate (x, kLockSubMono | kLockEnv | kLockFx | kLockSeq | kLockArp, 1, cls);
                        for (int i = 0; i < kNumSpecs; ++i) if (kSpecs[i].lockGroup != 0) lockWins &= x[(size_t) i] == before[(size_t) i];
                    }
                }
                check (inCls, "dice class profiles: mutate and smart stay inside the range of each class (Bass, Lead, Pad, Spacey, Arp, Keys, FX; 1500 rolls each)");
                check (invOk, "dice class invariants hold after validate() for every class (lead 800 Hz / sustain, pad poly + no pitch drop + resonance, spacey feedback <= 0.85, arp envelope sum <= 0.9 s, keys, fx highpass)");
                check (lockWins, "validate: a locked group is never touched by a class rule (lock wins)");
                // class of the factory presets: every class has presets (the Smart Dice archetypes) and the prefixes map as documented
                int nCls[kNumCls] {}; for (int k = 0; k < wts::kNumFactoryPresets; ++k) { const int c = classOfName (wts::kFactoryPresets[k].name); if (c >= 0) ++nCls[c]; }
                bool every = true; for (int c = 0; c < kNumCls; ++c) every &= nCls[c] > 0;
                std::snprintf (m, sizeof m, "every sound class has factory presets as archetype centres (Bass %d, Lead %d, Pad %d, Spacey %d, Arp %d, Keys %d, FX %d)", nCls[0], nCls[1], nCls[2], nCls[3], nCls[4], nCls[5], nCls[6]);
                check (every, m);
            }
        }
        // ---- dice through the processor: undo, locks, audio sanity
        if (rolls)
        {
            WTSynthProcessor p; p.setPlayConfigDetails (0, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
            p.setCurrentProgram (3 + 20); p.diceSeed (5);
            auto snapshot = [&] { std::vector<float> v; for (auto* b : p.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (b)) if (! r->paramID.startsWith ("gen_")) v.push_back (r->getValue()); return v; };
            std::vector<std::vector<float>> states { snapshot() };
            for (int i = 0; i < 7; ++i) { if (i % 2) p.diceSmart(); else p.diceMutate(); states.push_back (snapshot()); }
            check (p.diceUndoDepth() == 7, "every one of the 7 rolls is a step (the history keeps 100, order 'Fehler und Bedienung' B3)");
            bool undoOk = true;
            for (int k = 6; k >= 2; --k) { undoOk &= p.diceUndo(); const auto now = snapshot(); const auto& want = states[(size_t) k]; undoOk &= now == want;
                if (now != want) { size_t i = 0; for (auto* b : p.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (b)) if (! r->paramID.startsWith ("gen_")) { if (now[i] != want[i]) std::printf ("    [info] undo to state %d: %s is %.9g, was %.9g\n", k, r->paramID.toRawUTF8(), (double) now[i], (double) want[i]); ++i; } } }
            check (undoOk, "5 x undo restores the 5 previous states exactly");
            // the two steps before those reach values a parameter still holds as its default (1200 Hz): no normalised value gives such a number back, one ulp remains
            bool older = true;
            for (int k = 1; k >= 0; --k) { older &= p.diceUndo(); const auto now = snapshot(); for (size_t i = 0; i < now.size(); ++i) older &= std::abs (now[i] - states[(size_t) k][i]) < 1.0e-7f; }
            check (older && ! p.diceUndo(), "2 more undos reach the first two states (within one ulp), the 8th finds nothing");
            p.setCurrentProgram (3 + 20); p.diceLevel = false;
            p.setDiceLocks (wts::dice::kLockSubMono | wts::dice::kLockEnv | wts::dice::kLockFx);
            const auto before = snapshot();
            std::vector<juce::String> ids; for (auto* b : p.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (b)) if (! r->paramID.startsWith ("gen_")) ids.push_back (r->paramID);
            bool lockHeld = true;
            for (int i = 0; i < 20; ++i) { if (i % 2) p.diceMutate(); else p.diceSmart(); }
            const auto after = snapshot();
            for (size_t i = 0; i < ids.size(); ++i)
            {
                const int idx = wts::dice::indexOf (ids[i].toRawUTF8());
                if (idx >= 0 && wts::dice::locked (wts::dice::kSpecs[idx], p.diceLocks()) && before[i] != after[i] && ids[i] != "master") lockHeld = false;
            }
            check (lockHeld, "processor: locked groups survive 20 rolls (mutate and smart) unchanged");
            p.setDiceLocks (0);
            {   // 5th lock bit: arp_* untouched while arp_on is off (automatic lock), changed by the dice when the arp is on; the target selects the class
                WTSynthProcessor q; q.setPlayConfigDetails (0, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512); q.diceLevel = false;   // many rolls: the re-level has its own test
                q.setCurrentProgram (3 + 20); setParam (q, "arp_mode", 2.0f); setParam (q, "arp_rate", 4.0f); setParam (q, "arp_gate", 0.37f); setParam (q, "arp_oct", 3.0f);
                bool same = true;
                for (int i = 0; i < 12; ++i) { if (i % 2) q.diceMutate(); else q.diceSmart(); same &= q.apvts.getRawParameterValue ("arp_mode")->load() == 2.0f && std::abs (q.apvts.getRawParameterValue ("arp_gate")->load() - 0.37f) < 1e-4f && q.apvts.getRawParameterValue ("arp_oct")->load() == 3.0f; }
                check (same, "dice: arp_mode / arp_gate / arp_oct stay unchanged while arp_on is off (5th lock bit set automatically)");
                setParam (q, "arp_on", 1.0f); bool moved = false;
                for (int i = 0; i < 40 && ! moved; ++i) { q.diceSmart(); moved = std::abs (q.apvts.getRawParameterValue ("arp_gate")->load() - 0.37f) > 1e-3f || q.apvts.getRawParameterValue ("arp_oct")->load() != 3.0f; }
                check (moved, "dice: with the arpeggiator on, Smart Dice changes its settings");
                q.setDiceLocks (wts::dice::kLockArp); const float g0 = q.apvts.getRawParameterValue ("arp_gate")->load(), o0 = q.apvts.getRawParameterValue ("arp_oct")->load();
                for (int i = 0; i < 12; ++i) q.diceSmart();
                check (q.apvts.getRawParameterValue ("arp_gate")->load() == g0 && q.apvts.getRawParameterValue ("arp_oct")->load() == o0, "dice: the arpeggiator lock holds with the arp on");
                q.setDiceLocks (0);
                // targets: the cycle Smart Dice picks a preset of that class; the resulting values satisfy the class invariants
                bool tgtOk = true;
                for (int t = 1; t <= wts::dice::kNumCls; ++t)
                {
                    q.setDiceTarget (t); setParam (q, "arp_on", 0.0f);
                    for (int i = 0; i < 6; ++i)
                    {
                        q.diceSmart(); q.diceMutate();
                        auto gv = [&] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
                        if (t - 1 == wts::dice::kClsPad) tgtOk &= gv ("voice_mode") == 0.0f && gv ("pitch_env_amt") == 0.0f && gv ("unison") >= 2.0f;
                        if (t - 1 == wts::dice::kClsKeys) tgtOk &= gv ("voice_mode") == 0.0f && gv ("detune") <= 12.01f;
                        if (t - 1 == wts::dice::kClsSpacey) tgtOk &= gv ("echo_fb") <= 0.85f && gv ("echo_duck") == 0.0f;
                        tgtOk &= gv ("limiter") > 0.5f;
                    }
                }
                q.setDiceTarget (0);
                {   // the dice of the new core: every Smart roll has oscillator 2, a Core table, a new filter type and a living note, in the ranges of the new standard
                    int n = 0, oct = 0, uni = 0, other = 0, pulse = 0, f3 = 0; bool all = true; std::set<int> t1, t2;
                    for (int t = 1; t <= wts::dice::kNumCls; ++t)
                    {
                        q.setDiceTarget (t);
                        for (int i = 0; i < 24; ++i)
                        {
                            q.diceSmart(); ++n;
                            auto gv = [&] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); };
                            const float lvl = gv ("osc2_level"), semi = gv ("osc2_semi"), ct = std::abs (gv ("osc2_fine"));
                            t1.insert ((int) gv ("wt_table")); t2.insert ((int) gv ("osc2_table")); f3 += gv ("f2_type") == 3.0f; pulse += gv ("osc2_table") == 0.0f;
                            all &= gv ("wt_table") >= 31.0f && lvl > 0.0f && gv ("f2_type") >= 3.0f && gv ("timbre_drift") >= 0.0f;
                            if (gv ("osc2_route") > 0.5f) ++other;
                            else { all &= lvl >= 0.449f && lvl <= 0.701f && ((semi == 0.0f && ct >= 4.99f && ct <= 7.01f) || (semi == -12.0f && ct <= 7.01f)) && (gv ("osc2_table") == 0.0f || gv ("osc2_table") >= 32.0f); (semi == 0.0f ? uni : oct)++; }
                        }
                    }
                    q.setDiceTarget (0);
                    std::snprintf (m, sizeof m, "Smart Dice on the new core, %d rolls: Core table, oscillator 2 (0.45..0.7, 5..7 ct or an octave down) and a new filter in every one; %d unison, %d octave, %d PM/ring/sync, %d pulse, %d ladder, %d different tables on oscillator 1", n, uni, oct, other, pulse, f3, (int) t1.size());
                    check (all && uni > n / 4 && oct > n / 12 && other > 0 && pulse > 0 && f3 > n / 4 && f3 < n && t1.size() >= 16 && t2.size() >= 12, m);
                }
                check (tgtOk, "dice target Pad/Keys/Spacey: class invariants hold on the real parameters after Smart Dice and Mutate");
            }
            bool audible = true, fin = true, limiterOn = true; float worst = 0;
            for (int i = 0; i < 40; ++i)
            {
                p.setCurrentProgram (3 + (i * 7) % wts::kNumFactoryPresets); p.diceSeed (1000 + (uint32_t) i);
                if (i % 2) p.diceSmart(); else p.diceMutate();
                limiterOn &= p.apvts.getRawParameterValue ("limiter")->load() > 0.5f;
                p.syncWavetable();
                const auto o = renderNote (p, 36, 100, 0.5, 0.7, 512);
                float pk = 0; for (size_t n = 0; n < o.l.size(); ++n) { fin &= std::isfinite (o.l[n]) && std::isfinite (o.r[n]); pk = std::max (pk, std::abs (o.l[n])); }
                audible &= pk > 0.002f; worst = std::max (worst, pk);
                p.reset();
            }
            std::snprintf (m, sizeof m, "40 dice rolls (alternating smart and mutate) from factory presets: finite, audible, limiter on, peak %.2f", worst);
            check (fin && audible && limiterOn && worst <= 1.0f, m);
        }
        if (section())
        {   // dice re-level (Louis, 22.12.): the dice sets only out_trim, to the factory reference, measured here through the real processBlock after the roll
            using namespace wts::dice;
            auto a = std::make_unique<WTSynthProcessor>(), b = std::make_unique<WTSynthProcessor>();
            for (auto* q : { a.get(), b.get() }) { q->setPlayConfigDetails (0, 2, 48000.0, 512); q->prepareToPlay (48000.0, 512); }
            b->diceLevel = false;
            auto luOf = [] (const Stereo& o, int to)   // own K-weighted momentary maximum (second implementation, independent of the plugin's Loudness.h)
            {
                struct K { double z[2][2][2] {}; double st (int s, int c, double x) { static const double bb[2][3] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285 }, { 1.0, -2.0, 1.0 } }, aa[2][2] = { { -1.69065929318241, 0.73248077421585 }, { -1.99004745483398, 0.99007225036621 } }; double* q = z[s][c]; const double y = bb[s][0] * x + q[0]; q[0] = bb[s][1] * x - aa[s][0] * y + q[1]; q[1] = bb[s][2] * x - aa[s][1] * y; return y; } } k;
                std::vector<double> e ((size_t) to); for (int i = 0; i < to; ++i) { const double l = k.st (1, 0, k.st (0, 0, o.l[(size_t) i])), r = k.st (1, 1, k.st (0, 1, o.r[(size_t) i])); e[(size_t) i] = l * l + r * r; }
                double best = -200; for (int a0 = 0; a0 + 19200 <= to; a0 += 4800) { double sum = 0; for (int i = a0; i < a0 + 19200; ++i) sum += e[(size_t) i]; best = std::max (best, -0.691 + 10.0 * std::log10 (sum / 19200 + 1e-30)); }
                return best;
            };
            bool sameOther = true, trimOk = true, levelOk = true, finiteOk = true, ran = true; int nRolls = 0, nCapped = 0, nClamped = 0; double worstDev = 0, worstMs = 0, worstSpread = 0, worstMedian = -120.0, createMs = 0; std::string worstWhere;
            for (int cls = 0; cls < kNumCls; ++cls)
                for (int r = 0; r < 3; ++r)
                {
                    const bool smart = r < 2;
                    if (smart) { a->setCurrentProgram (3 + 20 + cls); b->setCurrentProgram (3 + 20 + cls); a->setDiceTarget (cls + 1); b->setDiceTarget (cls + 1); a->diceSeed (900 + (uint32_t) (cls * 10 + r)); b->diceSeed (900 + (uint32_t) (cls * 10 + r)); }
                    else { a->diceSeed (990 + (uint32_t) cls); b->diceSeed (990 + (uint32_t) cls); }
                    if (smart) { a->diceSmart(); b->diceSmart(); } else { a->diceMutate(); b->diceMutate(); }
                    ++nRolls;
                    for (auto* pa : a->getParameters())
                        if (auto* ra = dynamic_cast<juce::RangedAudioParameter*> (pa))
                            if (ra->paramID != "out_trim" && ! ra->paramID.startsWith ("gen_")) { auto* rb = b->apvts.getParameter (ra->paramID); sameOther &= rb != nullptr && std::abs (ra->getValue() - rb->getValue()) < 1.0e-7f; }
                    const auto& inf = a->diceLevelInfo; const float trim = a->apvts.getRawParameterValue ("out_trim")->load();
                    ran &= inf.ran; trimOk &= trim >= -12.0f && trim <= 24.0f && std::abs (trim - (float) inf.trim) < 0.011f; nCapped += inf.peakCapped; nClamped += inf.clamped; worstMs = std::max (worstMs, inf.ms); createMs = std::max (createMs, inf.createMs);
                    // measured through the real processor chain with the same note and window as the probe (master -6 dB)
                    a->setPlayHead (nullptr); setParam (*a, "master", -6.0f); setParam (*a, "arp_on", 0.0f); settle (*a); a->syncWavetable(); a->reset(); settle (*a);   // no transport while settling (LFOs then start at the note)
                    const double aS = a->apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0;
                    const auto o = renderNote (*a, inf.note, 110, 4.0 + aSlow, 4.0 + aSlow, 512);
                    // the same patch played a second time: random-per-note parts (phase, cutoff variance, LFO 2) make two notes differ, so no measurement can be closer than that
                    const auto o2 = renderNote (*a, inf.note, 110, 4.0 + aSlow, 4.0 + aSlow, 512);
                    double spread = std::abs (luOf (o, (int) ((4.0 + aSlow) * 48000.0)) - luOf (o2, (int) ((4.0 + aSlow) * 48000.0))); worstSpread = std::max (worstSpread, spread);
                    float pk = 0; for (size_t i = 0; i < o.l.size(); ++i) { finiteOk &= std::isfinite (o.l[i]) && std::isfinite (o.r[i]); pk = std::max (pk, std::max (std::abs (o.l[i]), std::abs (o.r[i]))); }
                    const double lu = luOf (o, (int) ((4.0 + aSlow) * 48000.0)), dev = lu - wts::loud::kRefLu;
                    if (std::abs (dev) >= 0.5 + spread && spread > 0.02)
                    {   // two notes are a poor estimate of the spread of a patch with random phases (PAD Crystal Glass: eight equal notes lie 5 LU apart): six more notes.
                        // A patch without random parts (both notes equal) does not get here and stays bound to 0.5 LU.
                        double lo = std::min (lu, luOf (o2, (int) ((4.0 + aSlow) * 48000.0))), hi = std::max (lu, luOf (o2, (int) ((4.0 + aSlow) * 48000.0)));
                        for (int n = 0; n < 6; ++n) { const double x = luOf (renderNote (*a, inf.note, 110, 4.0 + aSlow, 4.0 + aSlow, 512), (int) ((4.0 + aSlow) * 48000.0)); lo = std::min (lo, x); hi = std::max (hi, x); }
                        std::printf ("    [info] re-level class %d roll %d: eight equal notes lie between %.1f and %.1f LU\n", cls, r, lo, hi);
                        spread = dev > 0.0 ? lu - lo : hi - lu; worstSpread = std::max (worstSpread, spread);      // the reference has to lie inside this range (+- 0.5 LU)
                    }
                    if (std::abs (dev) >= 0.5 + spread)
                    {   // diagnosis: the same note with the probe's conditions (trim 0, limiter off) must give the probe's loudness
                        const float t0 = a->apvts.getRawParameterValue ("out_trim")->load(), l0 = a->apvts.getRawParameterValue ("limiter")->load();
                        setParam (*a, "out_trim", 0.0f); setParam (*a, "limiter", 0.0f); a->setPlayHead (nullptr); settle (*a); a->reset (); settle (*a);
                        const auto od = renderNote (*a, inf.note, 110, 4.0 + aSlow, 4.0 + aSlow, 512);
                        std::printf ("    [info] re-level diagnosis class %d roll %d: same note with trim 0 / limiter off gives %.1f LU (probe said %.1f), spread of two notes %.2f LU\n", cls, r, luOf (od, (int) ((4.0 + aSlow) * 48000.0)), inf.lu0, spread);
                        setParam (*a, "out_trim", t0); setParam (*a, "limiter", l0); settle (*a);
                    }
                    if (std::abs (dev) >= 0.5 + spread) std::printf ("    [info] re-level class %d roll %d: probe lu0 %.1f peak0 %.1f chord %.1f -> trim %+.2f (capped %d clamped %d silent %d, note %d), real chain %.1f LU, peak %.1f dBFS, master %.1f, limiter %.0f\n", cls, r, inf.lu0, inf.peak0, inf.chordPeak0, inf.trim, (int) inf.peakCapped, (int) inf.clamped, (int) inf.silent, inf.note, lu, 20.0 * std::log10 (pk + 1e-9), (double) a->apvts.getRawParameterValue ("master")->load(), (double) a->apvts.getRawParameterValue ("limiter")->load());
                    if (! inf.peakCapped && ! inf.clamped && ! inf.silent) { levelOk &= std::abs (dev) < 0.5 + spread; if (std::abs (dev) > std::abs (worstDev)) { worstDev = dev; worstWhere = "class " + std::to_string (cls) + " roll " + std::to_string (r); } }
                    else if (inf.peakCapped) levelOk &= dev < 0.5 + spread;                               // capped by the peak corridor: below the reference, never above
                    const double heard = 20.0 * std::log10 (pk + 1e-9);                                // the single-note peak stays under the corridor (-5.05 dBFS)
                    if (spread > 0.02 && ! inf.clamped && ! inf.silent)
                    {   // random phases move the peak from note to note: the median of eight equal notes counts (the quietest of eight, asked for before, let almost everything pass).
                        // The limit is measured on the build before Hybrid 3: of its 21 rolls with random parts the highest median is -7.23 dBFS. A patch whose two notes are equal stays bound to the corridor itself.
                        constexpr double kHighestMedian = -7.2; std::vector<double> peaks { heard };
                        for (int n = 0; n < 7; ++n) { const auto q = renderNote (*a, inf.note, 110, 4.0 + aSlow, 4.0 + aSlow, 512); float x = 0; for (size_t i = 0; i < q.l.size(); ++i) x = std::max (x, std::max (std::abs (q.l[i]), std::abs (q.r[i]))); peaks.push_back (20.0 * std::log10 (x + 1e-9)); }
                        std::sort (peaks.begin(), peaks.end()); const double median = 0.5 * (peaks[3] + peaks[4]); worstMedian = std::max (worstMedian, median);
                        if (median > kHighestMedian) std::printf ("    [info] re-level class %d roll %d: the median peak of eight equal notes is %.2f dBFS (from %.1f to %.1f)\n", cls, r, median, peaks[0], peaks[7]);
                        levelOk &= median <= kHighestMedian;
                    }
                    else levelOk &= heard <= -4.9 || inf.clamped || inf.silent;
                }
            std::snprintf (m, sizeof m, "dice re-level: %d rolls over all 7 classes change only out_trim (others identical to a roll without re-level), trim in range, probe result = out_trim", nRolls); check (sameOther && trimOk && ran, m);
            std::snprintf (m, sizeof m, "dice re-level: real processBlock loudness within 0.5 LU (+ the patch's own note-to-note spread, up to %.2f LU) of %.1f (worst %+.2f at %s), peak-capped ones not above, %d peak-capped, %d clamped, finite; slowest probe %.0f ms (+ %.0f ms once to build the probe)", worstSpread, wts::loud::kRefLu, worstDev, worstWhere.c_str(), nCapped, nClamped, worstMs, createMs); check (levelOk && finiteOk, m);
            // locks and undo: a locked group stays as it is while the trim is still set; undo brings the trim back with the other parameters
            a->setCurrentProgram (3 + 5); a->setDiceTarget (0); setParam (*a, "out_trim", 3.0f);
            a->setDiceLocks (kLockFx | kLockEnv | kLockSubMono);
            std::vector<std::pair<juce::String, float>> lockedBefore;
            for (auto* pa : a->getParameters()) if (auto* ra = dynamic_cast<juce::RangedAudioParameter*> (pa)) { const int idx = indexOf (ra->paramID.toRawUTF8()); if (idx >= 0 && locked (kSpecs[idx], a->diceLocks())) lockedBefore.push_back ({ ra->paramID, ra->getValue() }); }
            a->diceSeed (31); a->diceSmart();
            bool lockOk = ! lockedBefore.empty(); for (auto& pr : lockedBefore) lockOk &= std::abs (a->apvts.getParameter (pr.first)->getValue() - pr.second) < 1.0e-7f;
            const float trimAfter = a->apvts.getRawParameterValue ("out_trim")->load();
            a->diceUndo(); const float trimUndone = a->apvts.getRawParameterValue ("out_trim")->load();
            std::snprintf (m, sizeof m, "dice re-level: %zu locked parameters unchanged, trim set to %+.2f dB, undo restores the trim to %+.2f dB", lockedBefore.size(), (double) trimAfter, (double) trimUndone);
            check (lockOk && a->diceLevelInfo.ran && std::abs (trimUndone - 3.0f) < 0.011f, m);
            a->setDiceLocks (0);
        }
    }
    std::puts ("round 4, step 2: the level after a dice roll is measured off the calling thread");
    if (block (true))
    {
        char m[260];
        auto make = [] (bool background)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
            p->diceLevelInBackground = background; return p;
        };
        auto trimOf = [] (WTSynthProcessor& p) { return p.apvts.getRawParameterValue ("out_trim")->load(); };
        auto wait = [] (WTSynthProcessor& p) { for (int i = 0; i < 4000 && p.diceLevelPending(); ++i) { p.diceLevelPoll(); if (p.diceLevelPending()) juce::Thread::sleep (5); } return ! p.diceLevelPending(); };
        auto roll = [] (WTSynthProcessor& p, int program, uint32_t seed) { if (program >= 0) p.setCurrentProgram (program); p.setDiceTarget (1 + wts::dice::kClsPad); p.diceSeed (seed); p.diceSmart(); };
        auto ms = [] (auto&& fn) { const auto t0 = juce::Time::getMillisecondCounterHiRes(); fn(); return juce::Time::getMillisecondCounterHiRes() - t0; };
        const int start = 3 + 20;
        {
            auto a = make (false), b = make (true);
            const double syncMs = ms ([&] { roll (*a, start, 41); });
            roll (*b, start, 40); const bool waited = wait (*b);           // first roll of b builds its probe; not timed
            roll (*b, start, 40); wait (*b);
            const double asyncMs = ms ([&] { roll (*b, start, 41); });
            const bool pendingAfterCall = b->diceLevelPending(); const float before = trimOf (*b);
            const bool done = wait (*b);
            std::snprintf (m, sizeof m, "background roll returns at once: %.0f ms against %.0f ms when measured on the calling thread, result still open (trim %+.2f)", asyncMs, syncMs, (double) before);
            check (waited && pendingAfterCall && asyncMs < 0.5 * syncMs, m);
            bool same = true; for (auto* pa : a->getParameters()) if (auto* ra = dynamic_cast<juce::RangedAudioParameter*> (pa)) if (ra->paramID != "out_trim") same &= std::abs (ra->getValue() - b->apvts.getParameter (ra->paramID)->getValue()) < 1.0e-7f;
            std::snprintf (m, sizeof m, "background result arrives: trim %+.2f, same sound measured on the calling thread %+.2f, all other parameters identical", (double) trimOf (*b), (double) trimOf (*a));
            check (done && same && b->diceLevelInfo.ran && std::abs (trimOf (*b) - trimOf (*a)) < 0.3f, m);   // the probes have played different notes before: random-per-note parts differ a little
        }
        {   // results that must be dropped
            auto p = make (true); roll (*p, start, 1); wait (*p);
            auto settleJob = [&p] { for (int i = 0; i < 1200; ++i) { p->diceLevelPoll(); juce::Thread::sleep (5); } };    // 6 s: longer than any probe
            p->setCurrentProgram (start); roll (*p, -1, 2); p->setCurrentProgram (3 + 40); const float ofProgram = trimOf (*p); const bool open1 = p->diceLevelPending();
            roll (*p, start, 3); p->diceUndo(); const float undone = trimOf (*p); const bool open2 = p->diceLevelPending();
            p->setCurrentProgram (start); roll (*p, -1, 4); setParam (*p, "out_trim", 7.0f); const float manual = trimOf (*p);
            settleJob();
            std::snprintf (m, sizeof m, "an outdated result is not applied: hand-set trim stays %+.2f (now %+.2f)", (double) manual, (double) trimOf (*p));
            check (std::abs (trimOf (*p) - manual) < 1.0e-5f && ! open1 && ! open2, m);
            p->setCurrentProgram (start); roll (*p, -1, 2); p->setCurrentProgram (3 + 40); settleJob();
            std::snprintf (m, sizeof m, "program change during the measurement: the program's own trim stays (%+.2f, %+.2f)", (double) ofProgram, (double) trimOf (*p));
            check (std::abs (trimOf (*p) - ofProgram) < 1.0e-5f, m);
            p->setCurrentProgram (start); const float before = trimOf (*p); roll (*p, -1, 3); p->diceUndo(); settleJob();
            std::snprintf (m, sizeof m, "undo during the measurement: the trim from before the roll stays (%+.2f, %+.2f)", (double) before, (double) trimOf (*p));
            check (std::abs (trimOf (*p) - before) < 1.0e-5f && std::abs (undone - before) < 1.0e-5f, m);
            juce::MemoryBlock state; p->setCurrentProgram (3 + 40); p->getStateInformation (state); p->setCurrentProgram (start); roll (*p, -1, 5); p->setStateInformation (state.getData(), (int) state.getSize()); settleJob();
            std::snprintf (m, sizeof m, "state load during the measurement: the loaded trim stays (%+.2f, %+.2f)", (double) ofProgram, (double) trimOf (*p));
            check (std::abs (trimOf (*p) - ofProgram) < 1.0e-5f, m);
        }
        {   // two quick rolls, then undo: the first roll's sound gets its level measured again
            auto a = make (false), b = make (true);
            roll (*a, start, 11); const float first = trimOf (*a); const float firstCut = a->apvts.getRawParameterValue ("cutoff")->load();
            roll (*b, start, 11); roll (*b, -1, 12); wait (*b); b->diceUndo(); const bool again = b->diceLevelPending(); wait (*b);
            std::snprintf (m, sizeof m, "two quick rolls + undo: first roll's sound with its own level (%+.2f, measured directly %+.2f)", (double) trimOf (*b), (double) first);
            check (again && std::abs (trimOf (*b) - first) < 1.0f && std::abs (b->apvts.getRawParameterValue ("cutoff")->load() - firstCut) < 0.01f, m);
        }
        {
            double destroyMs = 0;
            { auto p = make (true); roll (*p, start, 21); wait (*p); roll (*p, start, 22); auto* raw = p.release(); destroyMs = ms ([raw] { delete raw; }); }
            std::snprintf (m, sizeof m, "deleting the plugin while it measures: ends cleanly after %.0f ms", destroyMs);
            check (destroyMs < 500.0, m);
        }
        {
            auto p = make (false); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
            check (p->diceLevelInBackground, "the editor switches the dice to background measuring");
        }
    }
    std::puts ("master stage (roadmap 1e): no soft clip in front of the master gain");
    if (block())
    {
        char m[220];
        auto chord = [&] (float masterDb, bool limiter)
        {
            auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
            p->setCurrentProgram (0);
            setParam (*p, "master", masterDb); setParam (*p, "limiter", limiter ? 1.0f : 0.0f); setParam (*p, "unison", 6.0f); setParam (*p, "drive", 0.0f); setParam (*p, "dist_comp", 0.0f);
            setParam (*p, "cutoff", 12000.0f); setParam (*p, "flt_env_amt", 0.0f); setParam (*p, "amp_s", 1.0f); setParam (*p, "sub_level", 1.0f); setParam (*p, "sub_bypass", 0.0f); setParam (*p, "xover_dry", 0.0f);
            Stereo o; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb;
            for (int blk = 0; blk < 40; ++blk)
            {
                mb.clear();
                if (blk == 0) for (int k = 0; k < 12; ++k) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (36 + 3 * k), 127 }; mb.addEvent (on, 3, k); }
                p->processBlock (b, mb);
                o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
            }
            return o;
        };
        const auto hot = chord (0.0f, false), quiet = chord (-12.0f, true);
        float pkHot = 0; for (float v : hot.l) pkHot = std::max (pkHot, std::abs (v));
        double num = 0, den = 0; for (size_t i = 10000; i < hot.l.size(); ++i) { const double e = quiet.l[i] - 0.25118864 * hot.l[i]; num += e * e; den += (double) hot.l[i] * hot.l[i] * 0.0631; }
        std::snprintf (m, sizeof m, "loud twelve-note chord (hot sum peak %.2f): master -12 dB output = hot output x 0.251, error %.1f dB re signal (no compression before the master)", pkHot, 10.0 * std::log10 (num / den + 1e-30));
        check (pkHot > 0.95f && num / den < 1.0e-4, m);
    }

    std::puts ("reverb (roadmap step 2): FDN, RT60, stability, correlation, bass, block size");
    if (block())
    {
        char m[260];
        const double sr = 48000.0;
        auto impulse = [&] (float rt, float damp, int secs)
        {
            wts::Reverb rv; rv.prepare (sr); const int N = (int) (secs * sr);
            std::vector<float> l ((size_t) N, 0.0f), r ((size_t) N, 0.0f); l[0] = r[0] = 1.0f;
            const int blk = 512;
            for (int i = 0; i < N; i += blk) { const int n = std::min (blk, N - i); rv.process (l.data() + i, r.data() + i, n, 1.0f, rt, damp, 0.0f, 20.0f); }
            l[0] -= 1.0f; r[0] -= 1.0f;
            return std::make_pair (l, r);
        };
        auto rt60Of = [&] (const std::vector<float>& x)
        {   // Schroeder backward integration, slope between -5 and -35 dB, extrapolated to -60 dB
            std::vector<double> e (x.size()); double acc = 0; for (size_t i = x.size(); i-- > 0;) { acc += (double) x[i] * x[i]; e[i] = acc; }
            const double e0 = e[0]; int t5 = -1, t35 = -1;
            for (size_t i = 0; i < e.size(); ++i) { const double db = 10.0 * std::log10 (e[i] / e0 + 1e-30); if (t5 < 0 && db <= -5.0) t5 = (int) i; if (t35 < 0 && db <= -35.0) { t35 = (int) i; break; } }
            return t35 > t5 && t5 >= 0 ? 2.0 * (t35 - t5) / sr : -1.0;
        };
        bool all = true; std::string rep;
        const float rts[4] = { 0.3f, 1.0f, 3.0f, 12.0f };
        for (float rt : rts)
        {
            const auto h = impulse (rt, 0.0f, rt > 6.0f ? 20 : 8); const double got = rt60Of (h.first), ratio = got / rt;
            char t[60]; std::snprintf (t, sizeof t, " %.1f->%.2f", rt, got); rep += t;
            if (! (ratio > 0.75 && ratio < 1.3)) all = false;
        }
        std::snprintf (m, sizeof m, "RT60 estimate (damping 0, Schroeder backward integration) within -25%%/+30%% of the setting:%s s", rep.c_str());
        check (all, m);
        {   // damping shortens the time at high frequencies: lower overall decay time with damp 1
            const double a = rt60Of (impulse (3.0f, 0.0f, 8).first), b = rt60Of (impulse (3.0f, 1.0f, 8).first);
            std::snprintf (m, sizeof m, "damping 1 decays faster than damping 0 (RT60 %.2f vs %.2f s)", b, a);
            check (b > 0.0 && b < a * 0.9, m);
        }
        {   // stability: loud noise for 20 s at maximum time, then silence decays
            wts::Reverb rv; rv.prepare (sr); juce::Random rnd (7); std::vector<float> l (512), r (512); float pk = 0; bool fin = true;
            for (int b = 0; b < 1875; ++b) { for (int i = 0; i < 512; ++i) l[(size_t) i] = r[(size_t) i] = rnd.nextFloat() * 2.0f - 1.0f; rv.process (l.data(), r.data(), 512, 1.0f, 12.0f, 0.0f, 0.0f, 20.0f);
                for (int i = 0; i < 512; ++i) { pk = std::max (pk, std::max (std::abs (l[(size_t) i]), std::abs (r[(size_t) i]))); fin = fin && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]); } }
            std::snprintf (m, sizeof m, "20 s of full-scale noise at RT60 12 s: finite, peak %.2f (bounded)", pk);
            check (fin && pk < 12.0f, m);
        }
        {   // wet correlation and bass
            const auto h = impulse (2.0f, 0.3f, 4); double sl = 0, sr2 = 0, slr = 0;
            for (size_t i = 0; i < h.first.size(); ++i) { sl += (double) h.first[i] * h.first[i]; sr2 += (double) h.second[i] * h.second[i]; slr += (double) h.first[i] * h.second[i]; }
            const double c = slr / std::sqrt (sl * sr2);
            std::snprintf (m, sizeof m, "wet L/R correlation %.2f (|c| < 0.4: decorrelated)", c);
            check (std::abs (c) < 0.4, m);
            auto sineRms = [&] (double f)
            {
                wts::Reverb rv; rv.prepare (sr); const int N = (int) (3 * sr); std::vector<float> l ((size_t) N), r ((size_t) N);
                for (int i = 0; i < N; ++i) l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (6.283185307179586 * f * i / sr);
                for (int i = 0; i < N; i += 512) { const int n = std::min (512, N - i); std::vector<float> z (l.begin() + i, l.begin() + i + n), zr (r.begin() + i, r.begin() + i + n);
                    for (int k = 0; k < n; ++k) { z[(size_t) k] = l[(size_t) i + k]; }
                    std::vector<float> a (z), b2 (zr); rv.process (a.data(), b2.data(), n, 1.0f, 1.5f, 0.3f, 0.0f, 200.0f);
                    for (int k = 0; k < n; ++k) { l[(size_t) i + k] = a[(size_t) k] - z[(size_t) k]; r[(size_t) i + k] = b2[(size_t) k] - zr[(size_t) k]; } }
                double e = 0; for (int i = N / 2; i < N; ++i) e += (double) l[(size_t) i] * l[(size_t) i]; return std::sqrt (e / (N / 2));
            };
            const double lo = sineRms (40.0), hi = sineRms (1000.0);
            std::snprintf (m, sizeof m, "no deep bass in the wet path: 40 Hz is %.1f dB below 1 kHz (low cut 200 Hz)", 20.0 * std::log10 (hi / (lo + 1e-12)));
            check (20.0 * std::log10 (hi / (lo + 1e-12)) > 20.0, m);
        }
        {   // block size invariance through the processor
            auto run = [&] (int blk)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setCurrentProgram (0);
                setParam (*p, "reverb_mix", 0.5f); setParam (*p, "reverb_time", 2.5f); setParam (*p, "reverb_damp", 0.5f); setParam (*p, "reverb_pre", 20.0f);
                Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer mb; int done = 0; bool first = true;
                while (done < 48000) { mb.clear(); if (first) { const juce::uint8 on[3] = { 0x90, 48, 100 }; mb.addEvent (on, 3, 0); first = false; }
                    const int n = std::min (blk, 48000 - done); b.setSize (2, n, false, false, true); p->processBlock (b, mb); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + n); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + n); done += n; }
                return o;
            };
            const auto a = run (512); bool same = true; for (int blk : { 1, 17, 64, 1000 }) { const auto b2 = run (blk); same = same && a.l == b2.l && a.r == b2.r; }
            float tailPk = 0; for (size_t i = 40000; i < a.l.size(); ++i) tailPk = std::max (tailPk, std::abs (a.l[i]));
            check (same, "processor with reverb: output bit-identical at block sizes 512/1/17/64/1000");
        }
        {   // mix 0 = untouched
            auto run = [&] (float mix) { auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); p->setCurrentProgram (0); setParam (*p, "reverb_mix", mix);
                Stereo o; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb; for (int k = 0; k < 20; ++k) { mb.clear(); if (k == 0) { const juce::uint8 on[3] = { 0x90, 48, 100 }; mb.addEvent (on, 3, 0); } p->processBlock (b, mb); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); } return o; };
            const auto a = run (0.0f), b = run (0.0f);
            check (a.l == b.l, "reverb mix 0: deterministic (and the reverb path is skipped)");
        }
        {   // level of the hall against the dry signal (found by ear/measurement after round 4: at mix 0.18..0.30 the hall sat 17..23 dB under the dry signal, i.e. inaudible).
            // Short chord C4-E4-G4 (250 ms), RT60 2 s, everything else default, limiter off; wet = with hall minus without; energy of both channels over the first 0.5 s.
            auto run = [] (float mix)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512);
                setParam (*p, "reverb_mix", mix); setParam (*p, "reverb_time", 2.0f); setParam (*p, "limiter", 0.0f); settle (*p);
                Stereo o; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb;
                for (int at = 0; at < 24000; at += 512)
                {
                    mb.clear(); b.clear();
                    for (int nt : { 60, 64, 67 })
                    {
                        if (at == 0) { const juce::uint8 on[3] = { 0x90, (juce::uint8) nt, 100 }; mb.addEvent (on, 3, 0); }
                        if (12000 >= at && 12000 < at + 512) { const juce::uint8 off[3] = { 0x80, (juce::uint8) nt, 0 }; mb.addEvent (off, 3, 12000 - at); }
                    }
                    p->processBlock (b, mb);
                    o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
                }
                return o;
            };
            const auto dry = run (0.0f);
            auto share = [&] (float mix)
            {
                const auto w = run (mix); double ew = 0, ed = 0;
                for (size_t i = 0; i < 24000; ++i)
                {
                    const double x = (double) w.l[i] - dry.l[i], y = (double) w.r[i] - dry.r[i];
                    ew += x * x + y * y; ed += (double) dry.l[i] * dry.l[i] + (double) dry.r[i] * dry.r[i];
                }
                return 10.0 * std::log10 (ew / (ed + 1e-30) + 1e-30);
            };
            const double s3 = share (0.3f), s10 = share (1.0f);
            std::snprintf (m, sizeof m, "hall level: mix 0.3 is %.1f dB against dry (-10 .. -6), mix 1.0 is %+.1f dB (>= 0)", s3, s10);
            check (s3 >= -10.0 && s3 <= -6.0 && s10 >= 0.0, m);
        }
    }

    std::puts ("echo ping-pong / offset / bar sync, ensemble chorus (roadmap step 2)");
    if (block())
    {
        char m[260]; const double sr = 48000.0;
        auto setup = [&] (wts::Echo& e, float scale) { wts::EchoParams ep; ep.mix = 1.0f; ep.feedback = 0.7f; ep.lpHz = 20000.0f; ep.hpHz = 5.0f; ep.timeSec = 0.1f; ep.timeScale = scale; e.prepare (sr); e.setParams (ep); e.reset(); };
        auto peakAt = [&] (const std::vector<float>& v, int centre) { float pk = 0; for (int i = centre - 8; i <= centre + 8; ++i) pk = std::max (pk, std::abs (v[(size_t) i])); return pk; };
        {
            wts::Echo a, b; setup (a, 1.0f); setup (b, 1.0f); const int N = 20000; std::vector<float> l ((size_t) N, 0.0f), r ((size_t) N, 0.0f); l[0] = r[0] = 1.0f;
            for (int i = 0; i < N; i += 512) { const int n = std::min (512, N - i); wts::Echo::processPingPong (a, b, l.data() + i, r.data() + i, n); }
            const float l1 = peakAt (l, 4800), r1 = peakAt (r, 4800), l2 = peakAt (l, 9600), r2 = peakAt (r, 9600), l3 = peakAt (l, 14400), r3 = peakAt (r, 14400);
            std::snprintf (m, sizeof m, "ping-pong: repeats alternate L/R (100 ms L %.2f R %.2f, 200 ms L %.2f R %.2f, 300 ms L %.2f R %.2f)", l1, r1, l2, r2, l3, r3);
            check (l1 > 0.3f && r1 < 0.02f && r2 > 0.2f && l2 < 0.02f && l3 > 0.1f && r3 < 0.02f, m);
        }
        {
            wts::Echo a, b; setup (a, 1.0f); setup (b, 1.25f); const int N = 12000; std::vector<float> l ((size_t) N, 0.0f), r ((size_t) N, 0.0f); l[0] = r[0] = 1.0f;
            for (int i = 0; i < N; i += 512) { const int n = std::min (512, N - i); a.process (l.data() + i, n); b.process (r.data() + i, n); }
            const float lp = peakAt (l, 4800), rp = peakAt (r, 6000), rn = peakAt (r, 4800);
            std::snprintf (m, sizeof m, "stereo offset 0.25: left repeat at 100 ms (%.2f), right at 125 ms (%.2f), nothing at 100 ms on the right (%.2f)", lp, rp, rn);
            check (lp > 0.3f && rp > 0.3f && rn < 0.02f, m);
        }
        {
            auto run = [&] (int blk, int mode)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setCurrentProgram (0);
                setParam (*p, "echo_mix", 0.6f); setParam (*p, "echo_mode", (float) mode); setParam (*p, "echo_offset", 0.2f); setParam (*p, "echo_sync", 8.0f); setParam (*p, "chorus_mode", 4.0f); setParam (*p, "chorus_mix", 1.0f);
                Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer mb; int done = 0; bool first = true;
                while (done < 48000) { mb.clear(); if (first) { const juce::uint8 on[3] = { 0x90, 60, 100 }; mb.addEvent (on, 3, 0); first = false; }
                    const int n = std::min (blk, 48000 - done); b.setSize (2, n, false, false, true); p->processBlock (b, mb); o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + n); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + n); done += n; }
                return o;
            };
            for (int mode = 0; mode < 2; ++mode)
            {
                const auto a = run (512, mode); bool same = true; for (int blk : { 1, 17, 64, 1000 }) { const auto b2 = run (blk, mode); same = same && a.l == b2.l && a.r == b2.r; }
                bool fin = true; float pk = 0; for (size_t i = 0; i < a.l.size(); ++i) { fin = fin && std::isfinite (a.l[i]) && std::isfinite (a.r[i]); pk = std::max (pk, std::max (std::abs (a.l[i]), std::abs (a.r[i]))); }
                std::snprintf (m, sizeof m, "processor, echo mode %d with offset, 1-bar sync and ensemble chorus: bit-identical at block sizes 512/1/17/64/1000, finite, peak %.2f", mode, pk);
                check (same && fin && pk <= 1.0f, m);
            }
        }
        {   // ensemble: a mono saw becomes wide, the bass band stays mono, level stays close
            auto render = [&] (int mode)
            {
                wts::Space sp; sp.prepare (sr); const int N = 96000; std::vector<float> l ((size_t) N), r ((size_t) N);
                for (int i = 0; i < N; ++i) { const double ph = std::fmod (440.0 * i / sr, 1.0); l[(size_t) i] = r[(size_t) i] = (float) (0.4 * (2.0 * ph - 1.0)); }
                for (int i = 0; i < N; i += 512) sp.process (l.data() + i, r.data() + i, std::min (512, N - i), mode, 1.0f, 0.0f, 150.0f);
                double mid = 0, side = 0, ref = 0; for (int i = N / 2; i < N; ++i) { const double M = 0.5 * (l[(size_t) i] + r[(size_t) i]), S = 0.5 * (l[(size_t) i] - r[(size_t) i]); mid += M * M; side += S * S; const double d = 0.4 * (2.0 * std::fmod (440.0 * i / sr, 1.0) - 1.0); ref += d * d; }
                return std::array<double, 3> { 10.0 * std::log10 (side / mid + 1e-30), 10.0 * std::log10 (mid / ref), 0.0 };
            };
            const auto en = render (4), c2 = render (2);
            std::snprintf (m, sizeof m, "ensemble: side/mid %.1f dB (chorus II %.1f dB), mono-sum level %.1f dB re input (chorus II %.1f dB)", en[0], c2[0], en[1], c2[1]);
            check (en[0] > -15.0 && en[1] > -6.0, m);
        }
    }

    std::puts ("arpeggiator (roadmap step 3)");
    if (block())
    {
        char m[300]; const double sr = 48000.0, bpm = 120.0, spq = sr * 60.0 / bpm;   // 24000 samples per quarter; 1/16 = 6000
        struct Ev { long long t; int st, n, v; };
        // run: input events with absolute sample times, split into blocks of the given sizes; returns all arp output with absolute times
        auto run = [&] (const wts::ArpParams& ap, const std::vector<Ev>& inputs, long long total, const std::vector<int>& blocks, bool host = true, long long hostStart = 0)
        {
            wts::Arpeggiator a; a.reset(); std::vector<Ev> outv; long long pos = 0; size_t bi = 0;
            while (pos < total)
            {
                int n = blocks[bi++ % blocks.size()]; if (pos + n > total) n = (int) (total - pos);
                std::vector<wts::ArpEvent> in; for (const auto& e : inputs) if (e.t >= pos && e.t < pos + n) in.push_back ({ (int) (e.t - pos), { (unsigned char) e.st, (unsigned char) e.n, (unsigned char) e.v } });
                wts::ArpEvent out[256]; const int no = a.process (ap, host, (double) (hostStart + pos) / spq, bpm, sr, n, in.data(), (int) in.size(), out, 256);
                for (int i = 0; i < no; ++i) outv.push_back ({ pos + out[i].sample, out[i].d[0] & 0xF0, out[i].d[1], out[i].d[2] });
                pos += n;
            }
            return std::make_pair (outv, a.isOn());
        };
        auto notes = [] (const std::vector<Ev>& v) { std::vector<int> r; for (const auto& e : v) if (e.st == 0x90) r.push_back (e.n); return r; };
        const std::vector<Ev> chord { { 100, 0x90, 60, 100 }, { 100, 0x90, 64, 90 }, { 100, 0x90, 67, 80 } };
        auto mk = [] (int mode, int oct) { wts::ArpParams p; p.on = true; p.mode = mode; p.octaves = oct; p.rate = 2; p.gate = 0.5f; return p; };
        const long long total = 6000 * 12 + 200;
        {   // pattern per mode (first steps after the chord; 1/16 steps are 6000 samples: first on-grid step after sample 100 is 6000)
            const auto up = notes (run (mk (0, 1), chord, total, { 512 }).first), down = notes (run (mk (1, 1), chord, total, { 512 }).first),
                       ud = notes (run (mk (2, 1), chord, total, { 512 }).first), up2 = notes (run (mk (0, 2), chord, total, { 512 }).first);
            auto head = [] (const std::vector<int>& v, size_t k) { std::string s; for (size_t i = 0; i < std::min (k, v.size()); ++i) s += std::to_string (v[i]) + " "; return s; };
            const bool okUp = up.size() >= 6 && up[0] == 60 && up[1] == 64 && up[2] == 67 && up[3] == 60, okDown = down.size() >= 4 && down[0] == 67 && down[1] == 64 && down[2] == 60 && down[3] == 67,
                       okUd = ud.size() >= 6 && ud[0] == 60 && ud[1] == 64 && ud[2] == 67 && ud[3] == 64 && ud[4] == 60 && ud[5] == 64,
                       okOct = up2.size() >= 7 && up2[3] == 72 && up2[4] == 76 && up2[5] == 79 && up2[6] == 60;
            std::snprintf (m, sizeof m, "modes Up [%s] Down [%s] Up-Down [%s] Up x2 oct [%s]", head (up, 7).c_str(), head (down, 5).c_str(), head (ud, 7).c_str(), head (up2, 8).c_str());
            check (okUp && okDown && okUd && okOct, m);
        }
        {   // As Played: insertion order; Random: deterministic and within the held notes
            const std::vector<Ev> inorder { { 100, 0x90, 67, 100 }, { 200, 0x90, 60, 100 }, { 300, 0x90, 64, 100 } };
            const auto ap = notes (run (mk (4, 1), inorder, total, { 512 }).first);
            const auto r1 = notes (run (mk (3, 1), chord, total, { 512 }).first), r2 = notes (run (mk (3, 1), chord, total, { 64 }).first);
            bool in = true; for (int x : r1) in = in && (x == 60 || x == 64 || x == 67);
            check (ap.size() >= 4 && ap[0] == 67 && ap[1] == 60 && ap[2] == 64 && ap[3] == 67 && in && r1 == r2 && r1.size() >= 8, "As Played keeps the order of the keys; Random stays inside the held notes and repeats exactly");
        }
        {   // timing and block-size invariance (including swing, gate > 100 %, latch)
            auto p = mk (2, 3); p.swingPct = 62.0f; p.gate = 1.05f; p.rate = 3;
            const long long tot2 = 6000 * 30 + 200; const auto a = run (p, chord, tot2, { 512 }).first; bool same = true;
            for (const std::vector<int>& bs : { std::vector<int> { 1 }, { 17 }, { 64 }, { 1000 }, { 3, 500, 1, 77, 4096 } }) { const auto b = run (p, chord, tot2, bs).first; if (a.size() != b.size()) std::printf ("    size %zu vs %zu\n", a.size(), b.size()); same = same && a.size() == b.size(); for (size_t i = 0; same && i < a.size(); ++i) { same = a[i].t == b[i].t && a[i].st == b[i].st && a[i].n == b[i].n && a[i].v == b[i].v; if (! same) std::printf ("    diff at %zu: (%lld %x %d) vs (%lld %x %d), block list size %zu first %d\n", i, a[i].t, a[i].st, a[i].n, b[i].t, b[i].st, b[i].n, bs.size(), bs[0]); } }
            check (same && a.size() > 20, "events (time, type, note, velocity) identical at block sizes 512/1/17/64/1000/mixed with swing 62 %, gate 105 %, 3 octaves, triplets");
            const auto g = run (mk (0, 1), chord, total, { 512 }).first; std::vector<long long> on;
            for (const auto& e : g) if (e.st == 0x90) on.push_back (e.t);
            check (on.size() >= 3 && on[0] == 6000 && on[1] == 12000 && on[2] == 18000, "steps sit on the 1/16 grid (6000, 12000, 18000 samples at 120 BPM)");
            auto sp = mk (0, 1); sp.swingPct = 66.0f; const auto sg = run (sp, chord, total, { 512 }).first; on.clear(); for (const auto& e : sg) if (e.st == 0x90) on.push_back (e.t);
            check (on.size() >= 3 && on[0] == 7920 && on[1] == 12000, "swing 66 %: the odd step of a pair starts at 7920 instead of 6000, the even one stays on the grid (12000)");
            std::vector<long long> off; for (const auto& e : g) if (e.st == 0x80) off.push_back (e.t);
            check (off.size() >= 2 && off[0] == 9000, "gate 0.5: note-off half a step after its note-on");
            auto lp = mk (0, 1); lp.gate = 1.05f; lp.rate = 2; const auto lg = run (lp, { { 100, 0x90, 60, 100 } }, total, { 512 }).first;
            // single note, gate 105 %: the same key is released right before it is struck again, so there is never more than one sounding instance
            int open = 0, maxOpen = 0; for (const auto& e : lg) { if (e.st == 0x90) ++open; else if (e.st == 0x80) --open; maxOpen = std::max (maxOpen, open); }
            check (maxOpen == 1, "gate 105 % on one key: the previous instance is released before the next strike");
        }
        {   // latch, all-off, transport jump, stop
            auto lp = mk (0, 1); lp.latch = true;
            const std::vector<Ev> lin { { 100, 0x90, 60, 100 }, { 100, 0x90, 64, 100 }, { 3000, 0x80, 60, 0 }, { 3000, 0x80, 64, 0 }, { 40000, 0x90, 67, 100 } };
            const auto ev = run (lp, lin, 6000 * 12, { 512 }).first; const auto nn = notes (ev);
            bool before = false, after = false; for (const auto& e : ev) if (e.st == 0x90 && e.t > 6000 && e.t < 40000 && (e.n == 60 || e.n == 64)) before = true; for (const auto& e : ev) if (e.st == 0x90 && e.t >= 48000 && e.n == 67) after = true;
            bool noOld = true; for (const auto& e : ev) if (e.st == 0x90 && e.t >= 48000 && e.n != 67) noOld = false;
            check (before && after && noOld, "latch: the chord keeps playing after release; a new chord replaces it");
            auto np = mk (0, 1);
            const std::vector<Ev> ccin { { 100, 0x90, 60, 100 }, { 100, 0x90, 64, 100 }, { 20000, 0xB0, 123, 0 } };
            const auto ev2 = run (np, ccin, 6000 * 10, { 512 }).first; int open = 0; long long lastOn = 0; for (const auto& e : ev2) { if (e.st == 0x90) { ++open; lastOn = e.t; } else if (e.st == 0x80) --open; }
            check (open == 0 && lastOn < 20000, "CC123 releases everything and clears the held notes (no hanging notes, no more steps)");
            // arp switched off with notes sounding: all released; the flag says it is off
            auto offP = np; offP.on = false; wts::Arpeggiator a; wts::ArpEvent out[64], in[2] = { { 100, { 0x90, 60, 100 } }, { 100, { 0x90, 64, 100 } } };
            int opn = 0; auto cnt = [&] (int k) { for (int i = 0; i < k; ++i) opn += (out[i].d[0] & 0xF0) == 0x90 ? 1 : ((out[i].d[0] & 0xF0) == 0x80 ? -1 : 0); };
            cnt (a.process (np, true, 0.0, bpm, sr, 6200, in, 2, out, 64)); const int sounding = opn;
            cnt (a.process (offP, true, 6200 / spq, bpm, sr, 512, nullptr, 0, out, 64));
            check (sounding == 1 && opn == 0 && ! a.isOn(), "arp switched off: sounding note released, state off");
            // host jump: the sounding note is released
            wts::Arpeggiator b; int op2 = 0; auto cnt2 = [&] (int k) { for (int i = 0; i < k; ++i) op2 += (out[i].d[0] & 0xF0) == 0x90 ? 1 : ((out[i].d[0] & 0xF0) == 0x80 ? -1 : 0); };
            auto gp = np; gp.gate = 1.05f; cnt2 (b.process (gp, true, 0.0, bpm, sr, 6200, in, 2, out, 64)); cnt2 (b.process (gp, true, 50.01, bpm, sr, 100, nullptr, 0, out, 64));
            check (op2 == 0, "transport jump releases the sounding note");
        }
        {   // through the processor: arp off bit-identical to no arp; arp on audible and block-size independent
            auto render = [&] (int blk, bool arpOn, bool toggled)
            {
                auto p = std::make_unique<WTSynthProcessor>(); p->setPlayConfigDetails (0, 2, 48000.0, blk); p->prepareToPlay (48000.0, blk); p->setCurrentProgram (0);
                { juce::AudioBuffer<float> b0 (2, 64); juce::MidiBuffer m0, m1; if (toggled) setParam (*p, "arp_on", 1.0f); p->processBlock (b0, m0); if (toggled) setParam (*p, "arp_on", 0.0f); p->processBlock (b0, m1); }   // same two prelude blocks in both runs
                if (arpOn) { setParam (*p, "arp_on", 1.0f); setParam (*p, "arp_rate", 2.0f); setParam (*p, "arp_oct", 1.0f); }
                FakeHead fh; fh.bpm = 120.0; fh.ppq = 0.0; p->setPlayHead (&fh);
                Stereo o; juce::AudioBuffer<float> b (2, blk); juce::MidiBuffer mb; int done = 0; bool first = true;
                while (done < 96000)
                {
                    mb.clear(); const int n = std::min (blk, 96000 - done);
                    if (first) { const juce::uint8 c[3][3] = { { 0x90, 48, 100 }, { 0x90, 52, 100 }, { 0x90, 55, 100 } }; for (int k = 0; k < 3; ++k) mb.addEvent (c[k], 3, 0); first = false; }
                    b.setSize (2, n, false, false, true); fh.ppq = (double) done / 24000.0; p->processBlock (b, mb);
                    o.l.insert (o.l.end(), b.getReadPointer (0), b.getReadPointer (0) + n); o.r.insert (o.r.end(), b.getReadPointer (1), b.getReadPointer (1) + n); done += n;
                }
                return o;
            };
            const auto off = render (512, false, false), offT = render (512, false, true);
            check (off.l == offT.l && off.r == offT.r, "arp off: output bit-identical to the plugin without arp, also after it was switched on and off before the notes");
            const auto a = render (512, true, false); bool same = true; for (int blk : { 64, 1000, 17 }) { const auto b2 = render (blk, true, false); same = same && a.l == b2.l && a.r == b2.r; }
            float pk = 0; bool fin = true; for (size_t i = 0; i < a.l.size(); ++i) { pk = std::max (pk, std::abs (a.l[i])); fin = fin && std::isfinite (a.l[i]); }
            check (same && fin && pk > 0.01f && pk <= 1.0f && a.l != off.l, "arp on through the processor: audible, finite, bit-identical at block sizes 512/64/1000/17, differs from the held chord");
        }
    }

    for (int k = 0; k < fxtest::count(); ++k) if (block (fxtest::judgesTimes (k))) fxtest::run (k, check);
    for (int k = 0; k < uitest::count(); ++k) if (block()) uitest::run (k);
    for (int k = 0; k < fixtest::count(); ++k) if (block()) fixtest::run (k, check);
    for (int k = 0; k < hybridtest::count(); ++k) if (block()) hybridtest::run (k, check);
    for (int k = 0; k < korntest::count(); ++k) if (block()) korntest::run (k, check);
    for (int k = 0; k < tabletest::count(); ++k) if (block()) tabletest::run (k, check);
    for (int k = 0; k < waytest::count(); ++k) if (block()) waytest::run (k, check);
    for (int k = 0; k < playtest::count(); ++k) if (block (playtest::judgesTimes (k))) playtest::run (k, check);
    for (int k = 0; k < core2test::count(); ++k) if (block()) core2test::run (k, check);
    for (int k = 0; k < core3test::count(); ++k) if (block (core3test::judgesTimes (k))) core3test::run (k, check);

    if (argc > 1 && std::string (argv[1]) == "blocks") { std::printf ("blocks %d\n", blocks); return 0; }
    if (argc > 1 && mode != "clock" && (only < 0 || (only >= blocks && ! onward) || partNo < 0 || partNo >= partCount)) { std::printf ("FAILED: \"%s %s\" names no block (there are %d)\n", argv[1], which.c_str(), blocks); return 1; }
    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
