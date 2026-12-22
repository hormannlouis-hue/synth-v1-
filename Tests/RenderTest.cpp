// Offline DSP tests: finite output, block-size invariance, anti-aliasing, table sanity.
#include "SynthEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <cstring>
#include "Adsr.h"
#include "Presets.h"
#include "Effects.h"
#include "DynSmooth.h"
#include "WtGen.h"
#include "Fft.h"
#include "Space.h"
#include "Effects.h"
#include <algorithm>
#include <array>
#include <random>
#include <string>
#include <vector>

namespace
{
struct Ev { int t; juce::uint8 b[3]; };

int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (! ok) ++failures;
}

// Render `total` samples; blockSizes() yields successive host block sizes.
template <typename NextBlock>
std::vector<float> render (const std::vector<Ev>& events, int total, double sr,
                           const wts::Params& params, NextBlock nextBlock)
{
    wts::SynthEngine eng; eng.setParams (params); eng.prepare (sr);
    std::vector<float> out ((size_t) total);
    juce::AudioBuffer<float> buf (2, total);
    juce::MidiBuffer midi;
    int done = 0;
    while (done < total)
    {
        const int n = juce::jmin (nextBlock(), total - done);
        buf.clear(); midi.clear();
        for (auto& e : events)
            if (e.t >= done && e.t < done + n)
                midi.addEvent (e.b, 3, e.t - done);
        eng.setParams (params);
        eng.render (buf, midi, 0, n);
        for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = buf.getSample (0, i);
        done += n;
    }
    return out;
}

// Persistent engine so state carries across blocks (this is how a host drives it).
struct Rig
{
    wts::SynthEngine e; juce::AudioBuffer<float> buf { 2, 131072 }; std::vector<float> out;
    explicit Rig (const wts::Params& p, double fs) { e.setParams (p); e.prepare (fs); }
    void block (int n, std::vector<Ev> evs = {})
    {
        juce::MidiBuffer mb; for (auto& v : evs) mb.addEvent (v.b, 3, v.t);
        e.render (buf, mb, 0, n);
        for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
    }
    void run (int n) { while (n > 0) { const int k = juce::jmin (n, 512); block (k); n -= k; } }
    double rms (size_t a, size_t b) const { double s2 = 0; for (size_t i = a; i < b; ++i) s2 += (double) out[i] * out[i]; return std::sqrt (s2 / (double) (b - a)); }
};

bool allFinite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x) || std::abs (x) > 4.0f) return false;
    return true;
}
}

int main()
{
    const double sr = 44100.0;
    wts::Params p; p.wtPos = 0.3f;

    std::puts ("block-size invariance");
    const std::vector<Ev> ev {
        { 100,  { 0x90, 60, 100 } }, { 3000, { 0x90, 72, 90 } },
        { 4000, { 0xE0, 0x00, 0x70 } }, { 6000, { 0x80, 72, 0 } },
        { 8000, { 0x90, 40, 127 } }, { 11000, { 0xB0, 123, 0 } } };
    const int total = 14000;
    const auto ref = render (ev, total, sr, p, [] { return 100000; });
    check (allFinite (ref), "finite, bounded");
    float peak = 0; for (float x : ref) peak = juce::jmax (peak, std::abs (x));
    check (peak > 0.05f, "produces sound");
    for (int bs : { 1, 17, 64, 512, 4096 })
    {
        const auto o = render (ev, total, sr, p, [bs] { return bs; });
        char m[64]; std::snprintf (m, sizeof m, "identical at block size %d", bs);
        check (o == ref, m);
    }
    {
        std::mt19937 rng (1234);
        const auto o = render (ev, total, sr, p, [&] { return 1 + (int) (rng() % 700); });
        check (o == ref, "identical at random block sizes");
    }

    std::puts ("anti-aliasing (pure saw, non-harmonic energy vs fundamental)");
    for (int note : { 21, 24, 28, 36, 69, 100, 108 })
    {
        wts::Params sp; sp.wtPos = 2.0f / 3.0f;   // exact saw frame
        sp.cutoffHz = 20000.0f;                    // do not let the filter hide images
        const int N = 32768;
        const auto o = render ({ { 0, { 0x90, (juce::uint8) note, 127 } } }, N + 8192, sr, sp, [] { return 480; });
        std::vector<float> fftData ((size_t) N * 2, 0.0f);
        std::vector<float> win ((size_t) N);
        juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
        for (int i = 0; i < N; ++i) fftData[(size_t) i] = o[(size_t) (8192 + i)];
        w.multiplyWithWindowingTable (fftData.data(), (size_t) N);
        juce::dsp::FFT fft (15);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        const double binHz = sr / N;
        std::vector<char> isNear ((size_t) N / 2, 0);
        for (int k = 1; k * f0 < sr * 0.5 + 100; ++k)
        {
            const int c = (int) std::lround (k * f0 / binHz);
            for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) isNear[(size_t) j] = 1;
        }
        double fund = 0, rest = 0;
        for (int j = 1; j < N / 2; ++j)
        {
            const double pw = (double) fftData[(size_t) j] * fftData[(size_t) j];
            if (isNear[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; }
            else rest = juce::jmax (rest, pw);
        }
        const double db = 10.0 * std::log10 (rest / fund + 1e-30);
        char m[96]; std::snprintf (m, sizeof m, "note %d (%.0f Hz): worst inharmonic bin %.1f dB (< -70)", note, f0, db);
        check (db < -70.0, m);
    }

    std::puts ("filter response");
    {
        auto bandEnergy = [&] (const std::vector<float>& o, double lo, double hi)
        {
            const int N = 16384;
            std::vector<float> d ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::hann);
            for (int i = 0; i < N; ++i) d[(size_t) i] = o[(size_t) (8192 + i)];
            w.multiplyWithWindowingTable (d.data(), (size_t) N);
            juce::dsp::FFT fft (14); fft.performFrequencyOnlyForwardTransform (d.data());
            double e = 0;
            for (int j = 1; j < N / 2; ++j) { const double f = j * sr / N; if (f >= lo && f < hi) e += (double) d[(size_t) j] * d[(size_t) j]; }
            return 10.0 * std::log10 (e + 1e-20);
        };
        std::vector<Ev> on { { 0, { 0x90, 45, 127 } } };           // A2, 110 Hz saw
        wts::Params open; open.wtPos = 2.0f / 3.0f; open.cutoffHz = 20000.0f; open.resonance = 0.0f; open.filterEnvOct = 0.0f;
        const auto ro = render (on, 30000, sr, open, [] { return 256; });
        wts::Params lp = open; lp.cutoffHz = 800.0f;
        const auto rl = render (on, 30000, sr, lp, [] { return 256; });
        wts::Params hp = open; hp.filterMode = 1; hp.cutoffHz = 3000.0f;
        const auto rh = render (on, 30000, sr, hp, [] { return 256; });
        wts::Params bp = open; bp.filterMode = 2; bp.cutoffHz = 1000.0f; bp.resonance = 0.5f;
        const auto rb = render (on, 30000, sr, bp, [] { return 256; });
        check (bandEnergy (ro, 5000, 20000) - bandEnergy (rl, 5000, 20000) > 35.0, "LP 800 Hz: >35 dB less energy above 5 kHz");
        check (bandEnergy (ro, 50, 300) - bandEnergy (rl, 50, 300) < 3.0, "LP 800 Hz: passband (50-300 Hz) preserved");
        check (bandEnergy (ro, 50, 300) - bandEnergy (rh, 50, 300) > 35.0, "HP 3 kHz: >35 dB less energy below 300 Hz");
        check (bandEnergy (rb, 700, 1400) - bandEnergy (rb, 50, 300) > 10.0 && bandEnergy (rb, 700, 1400) - bandEnergy (rb, 6000, 20000) > 10.0,
               "BP 1 kHz: band dominates both low and high");
    }

    std::puts ("filter stability fuzz (rates 8k..192k, extreme cutoff/resonance, all modes)");
    {
        std::mt19937 rng (99);
        bool ok = true; float worst = 0;
        for (double fsr : { 8000.0, 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
            for (int trial = 0; trial < 12; ++trial)
            {
                wts::Params q;
                q.wtPos = (float) (rng() % 1000) / 999.0f; q.filterMode = (int) (rng() % 3);
                q.cutoffHz = (trial % 3 == 0) ? 20.0f : (trial % 3 == 1 ? 20000.0f : 20.0f + (float) (rng() % 19980));
                q.resonance = (trial % 2) ? 1.0f : (float) (rng() % 1000) / 999.0f;
                const juce::uint8 note = (juce::uint8) (24 + rng() % 84);
                const auto o = render ({ { 0, { 0x90, note, 127 } }, { 6000, { 0x80, note, 0 } } }, 12000, fsr, q,
                                       [&] { return 1 + (int) (rng() % 512); });
                ok &= allFinite (o);
                for (float x : o) worst = juce::jmax (worst, std::abs (x));
            }
        char m[96]; std::snprintf (m, sizeof m, "all finite, peak %.3f <= 1.0 (soft clip ceiling)", worst);
        check (ok && worst <= 1.0001f, m);
    }

    std::puts ("ADSR");
    {
        const double fs = 48000.0;
        wts::EnvParams ep { 0.010f, 0.100f, 0.5f, 0.200f };
        const auto c = wts::AdsrCoefs::make (ep, fs);
        const float fc = (float) std::exp (-6.9078 / (0.003 * fs));
        wts::Adsr a; a.gateOn();
        int n = 0; while (a.getState() == wts::Adsr::Attack && n < 100000) { a.next (c, fc); ++n; }
        check (std::abs (n / fs - 0.010) < 0.0005, "attack reaches 1.0 in 10 ms (+-0.5 ms)");
        n = 0; while (a.getState() == wts::Adsr::Decay && n < 100000) { a.next (c, fc); ++n; }
        check (a.value() == 0.5f && n / fs <= 0.1005, "decay settles on sustain level");
        for (int i = 0; i < 1000; ++i) a.next (c, fc);
        check (a.value() == 0.5f, "sustain holds");
        a.gateOff(); n = 0; float last = a.value(); bool mono = true;
        while (! a.isIdle() && n < 1000000) { const float v = a.next (c, fc); mono &= (v <= last); last = v; ++n; }
        check (mono && n / fs > 0.2 && n / fs < 0.5, "release monotonic, idle after ~1.67 x release");
        // retrigger mid-release: continues from current level, no jump
        a.reset(); a.gateOn(); for (int i = 0; i < 5000; ++i) a.next (c, fc);
        a.gateOff(); for (int i = 0; i < 2000; ++i) a.next (c, fc);
        const float before = a.value(); a.gateOn(); const float after = a.next (c, fc);
        check (after >= before && after - before < 0.01f, "retrigger continues from current level (no click)");
    }

    std::puts ("engine envelopes");
    {
        wts::Params ep; ep.wtPos = 2.0f / 3.0f; ep.cutoffHz = 20000.0f; ep.filterEnvOct = 0.0f;
        ep.amp = { 0.050f, 0.1f, 1.0f, 0.100f };
        const auto o = render ({ { 0, { 0x90, 57, 127 } }, { 20000, { 0x80, 57, 0 } } }, 40000, sr, ep, [] { return 300; });
        auto rms = [&] (int a, int b) { double e = 0; for (int i = a; i < b; ++i) e += (double) o[(size_t) i] * o[(size_t) i]; return std::sqrt (e / (b - a)); };
        check (rms (0, 200) < 0.2 * rms (10000, 12000), "attack: starts quiet, then reaches full level");
        check (rms (12000, 14000) > 0.05, "sustain audible");
        check (rms (38000, 40000) < 1e-5, "after release (and filter ring-out) silent");
    }

    std::puts ("polyphony + voice stealing");
    {
        wts::Params pp; pp.wtPos = 0.0f; pp.cutoffHz = 20000.0f; pp.resonance = 0.0f; pp.filterEnvOct = 0.0f;
        pp.amp = { 0.002f, 0.1f, 1.0f, 0.3f };

        // 16 low sines held, 17th note-on at t=20000 must steal (not exceed 16 voices) without a click.
        std::vector<Ev> chord;
        for (int i = 0; i < 16; ++i) chord.push_back ({ i * 40, { 0x90, (juce::uint8) (33 + i), 100 } });
        chord.push_back ({ 20000, { 0x90, 60, 100 } });   // 17th note
        wts::SynthEngine eng; eng.setParams (pp); eng.prepare (sr);
        juce::AudioBuffer<float> buf (2, 40000); juce::MidiBuffer mb;
        for (auto& e : chord) mb.addEvent (e.b, 3, e.t);
        eng.render (buf, mb, 0, 40000);
        check (eng.activeVoices() == 16, "17 notes -> exactly 16 active voices");
        auto maxDiff = [&] (int a, int b) { float d = 0; for (int i = a + 1; i < b; ++i) d = juce::jmax (d, std::abs (buf.getSample (0, i) - buf.getSample (0, i - 1))); return d; };
        const float before = maxDiff (12000, 19900), around = maxDiff (19900, 21500);
        char m[128]; std::snprintf (m, sizeof m, "steal is click-free (max step %.4f vs %.4f before)", around, before);
        check (around < 3.0f * before, m);

        // block-size invariance with heavy stealing, overlapping releases and bend
        std::mt19937 rng (7);
        std::vector<Ev> busy;
        for (int t = 0; t < 60000; t += 150 + (int) (rng() % 500))
        {
            const juce::uint8 nt = (juce::uint8) (36 + rng() % 48);
            busy.push_back ({ t, { 0x90, nt, (juce::uint8) (30 + rng() % 97) } });
            if (rng() % 3) busy.push_back ({ t + 200 + (int) (rng() % 4000), { 0x80, nt, 0 } });
        }
        busy.push_back ({ 30000, { 0xE0, 0x00, 0x50 } });
        std::sort (busy.begin(), busy.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });
        wts::Params bp; bp.wtPos = 0.5f; bp.cutoffHz = 3000.0f; bp.resonance = 0.6f; bp.filterEnvOct = 3.0f;
        const auto bref = render (busy, 70000, sr, bp, [] { return 70000; });
        check (allFinite (bref), "busy 8-voice stream finite and bounded");
        bool same = true;
        for (int bs : { 1, 17, 480, 1000 }) same &= (render (busy, 70000, sr, bp, [bs] { return bs; }) == bref);
        std::mt19937 r2 (5);
        same &= (render (busy, 70000, sr, bp, [&] { return 1 + (int) (r2() % 900); }) == bref);
        check (same, "stealing stream identical at block sizes 1/17/480/1000/random");

        // stuck-note stress: random notes, then everything released -> all voices must retire
        wts::SynthEngine e2; e2.setParams (bp); e2.prepare (sr);
        juce::AudioBuffer<float> b2 (2, 1024); std::mt19937 r3 (11); bool fin = true;
        for (int blk = 0; blk < 400; ++blk)
        {
            juce::MidiBuffer m2;
            for (int k = 0; k < 4; ++k)
            {
                const juce::uint8 nt = (juce::uint8) (30 + r3() % 70);
                const int pos = (int) (r3() % 1024);
                if (r3() % 2) { const juce::uint8 on[3] = { 0x90, nt, 100 }; m2.addEvent (on, 3, pos); }
                else          { const juce::uint8 off[3] = { 0x80, nt, 0 }; m2.addEvent (off, 3, pos); }
            }
            const int nr = 1 + (int) (r3() % 1024);
            e2.render (b2, m2, 0, nr);
            for (int i = 0; i < nr; ++i) fin &= std::isfinite (b2.getSample (0, i)) && std::abs (b2.getSample (0, i)) <= 1.0f;
        }
        juce::MidiBuffer panic; const juce::uint8 ano[3] = { 0xB0, 123, 0 }; panic.addEvent (ano, 3, 0);
        e2.render (b2, panic, 0, 1024);
        for (int i = 0; i < 400; ++i) e2.render (b2, juce::MidiBuffer(), 0, 1024);   // ~9 s tail
        check (fin, "stress: always finite");
        check (e2.activeVoices() == 0, "stress: all voices retire after all-notes-off (no stuck notes)");
    }

    std::puts ("MIDI contract: 0-sample blocks, sustain pedal (CC64), reset controllers (CC121)");
    {
        wts::Params mp; mp.wtPos = 0.0f; mp.cutoffHz = 20000.0f; mp.resonance = 0.0f; mp.filterEnvOct = 0.0f;
        mp.amp = { 0.002f, 0.1f, 1.0f, 0.1f };

        { // 1) note-off delivered in a 0-sample block must not be dropped
            Rig r (mp, sr);
            r.block (512, { { 0, { 0x90, 69, 100 } } });
            r.block (0, { { 0, { 0x80, 69, 0 } } });          // host sends MIDI with numSamples == 0
            r.run (44100);
            check (r.e.activeVoices() == 0, "0-sample block: note-off is processed (note releases, no hanging note)");
        }
        { // 2) sustain pedal holds released notes until CC64 = 0
            Rig r (mp, sr);
            r.block (512, { { 0, { 0xB0, 64, 127 } }, { 10, { 0x90, 69, 100 } }, { 300, { 0x80, 69, 0 } } });
            r.run (44100);
            check (r.e.activeVoices() == 1 && r.rms (r.out.size() - 4410, r.out.size()) > 0.05,
                   "CC64 down: released note keeps sounding");
            r.block (512, { { 0, { 0xB0, 64, 0 } } });
            r.run (44100);
            check (r.e.activeVoices() == 0, "CC64 up: held note releases and retires");
        }
        { // 3) CC121 resets pitch bend and pedal
            auto freq = [&] (const std::vector<float>& o, size_t a, size_t b)
            {
                int c = 0; for (size_t i = a + 1; i < b; ++i) if (o[i - 1] < 0.0f && o[i] >= 0.0f) ++c;
                return (double) c / ((double) (b - a) / sr);
            };
            Rig r (mp, sr);
            r.block (512, { { 0, { 0x90, 69, 100 } }, { 0, { 0xE0, 0x7F, 0x7F } } });
            r.run (22050);
            const double fBent = freq (r.out, 11025, 22050);
            r.block (512, { { 0, { 0xB0, 121, 0 } } });
            r.run (22050);
            const double fAfter = freq (r.out, r.out.size() - 11025, r.out.size());
            char m[128]; std::snprintf (m, sizeof m, "CC121 resets pitch bend (bent %.1f Hz -> %.1f Hz, expect 440)", fBent, fAfter);
            check (fBent > 480.0 && std::abs (fAfter - 440.0) < 5.0, m);

            Rig q (mp, sr);
            q.block (512, { { 0, { 0xB0, 64, 127 } }, { 5, { 0x90, 69, 100 } }, { 100, { 0x80, 69, 0 } } });
            q.run (4410);
            q.block (512, { { 0, { 0xB0, 121, 0 } } });
            q.run (44100);
            check (q.e.activeVoices() == 0, "CC121 releases the sustain pedal (pedal-held note releases)");
        }
    }

    std::puts ("signal chain OSC -> FILTER -> VCA, resonant voice stealing");
    {
        wts::Params rp; rp.wtPos = 0.0f; rp.cutoffHz = 600.0f; rp.resonance = 0.9f;   // sine: low intrinsic steps, steal click stands out
        rp.filterEnvOct = 0.0f;
        rp.amp = { 0.002f, 0.1f, 1.0f, 0.1f };
        // 8 held voices through a resonant LP; only the oldest is loud (587 Hz = on the 600 Hz resonance, Q~22).
        // A 9th, nearly inaudible note steals it. A/B against the same stream WITHOUT the stealing note.
        // A cut is phase dependent (free at a zero crossing, full resonance amplitude at a peak),
        // so the steal time is swept over one period of the resonance and the worst case counts.
        auto stream = [&] (int stealAt) {
            std::vector<Ev> chord;
            for (int i = 0; i < 8; ++i) chord.push_back ({ i * 40, { 0x90, (juce::uint8) (74 + i), (juce::uint8) (i == 0 ? 127 : 1) } });
            if (stealAt > 0) chord.push_back ({ stealAt, { 0x90, 40, 1 } });
            auto r = std::make_unique<Rig> (rp, sr); r->block (40000, chord); return r;
        };
        auto maxStep = [] (const Rig& r, int a, int b) { float d = 0; for (int i = a + 1; i < b; ++i) d = juce::jmax (d, std::abs (r.out[(size_t) i] - r.out[(size_t) i - 1])); return d; };
        float worstSteal = 0, worstRef = 0, worstExcess = -1.0e9f;
        for (int k = 0; k < 15; ++k)
        {
            const int t = 20000 + k * 5;
            const float a = maxStep (*stream (t), t - 10, t + 1500), ref = maxStep (*stream (0), t - 10, t + 1500);
            if (a - ref > worstExcess) { worstExcess = a - ref; worstSteal = a; worstRef = ref; }
        }
        char m[200]; std::snprintf (m, sizeof m, "resonant steal is click-free (worst phase: max step %.4f with steal vs %.4f without)", worstSteal, worstRef);
        check (worstSteal < worstRef + 0.05f, m);

        for (float co : { 600.0f, 60.0f })
        {
            wts::Params q = rp; q.cutoffHz = co;
            Rig v (q, sr);
            v.block (22050, { { 0, { 0x90, 33, 127 } } });
            v.block (64, { { 0, { 0x80, 33, 0 } } });
            int n = 0; while (v.e.activeVoices() > 0 && n < 10 * 44100) { v.block (64); n += 64; }
            char t[160]; std::snprintf (t, sizeof t, "voice retires with amp release (cutoff %.0f Hz, Q~22): %.3f s after note-off (release 0.1 s)", co, n / sr);
            check (n / sr < 0.4, t);
        }
        check (wts::SynthEngine::softClip (std::nanf ("")) == 0.0f && wts::SynthEngine::softClip (INFINITY) == 0.0f
               && wts::SynthEngine::softClip (-INFINITY) == 0.0f, "softClip(NaN/+-inf) returns 0, never passes NaN on");
    }

    std::puts ("same-key retrigger velocity + stealing salvo");
    {
        wts::Params vp; vp.wtPos = 0.0f; vp.cutoffHz = 20000.0f; vp.resonance = 0.0f; vp.filterEnvOct = 0.0f;
        vp.amp = { 0.002f, 0.1f, 1.0f, 0.2f };
        const double period = sr / 55.0;                       // note 33, sine
        const int t1 = (int) std::lround (period * 5.0 + period * 0.25);   // retrigger exactly at a sine peak
        const int t2 = (int) std::lround (period * 8.0 + period * 0.25);
        struct Case { juce::uint8 v0, v1; const char* name; };
        for (Case c : { Case { 127, 13, "vel 1.0 -> 0.1" }, Case { 25, 127, "vel 0.2 -> 1.0" } })
        {
            Rig r (vp, sr);
            r.block (t2 + 2000, { { 0, { 0x90, 33, c.v0 } }, { t1, { 0x90, 33, c.v1 } } });
            // natural slope of the sine at the LOUDER of the two velocities (before / well after the retrigger)
            float steady = 0;
            for (int i = t1 - 1500; i < t1 - 5; ++i)   steady = juce::jmax (steady, std::abs (r.out[(size_t) i] - r.out[(size_t) i - 1]));
            for (int i = t1 + 1200; i < t2 + 1900; ++i) steady = juce::jmax (steady, std::abs (r.out[(size_t) i] - r.out[(size_t) i - 1]));
            float jump = 0;   for (int i = t1 - 3; i < t1 + 600; ++i)  jump   = juce::jmax (jump,   std::abs (r.out[(size_t) i] - r.out[(size_t) i - 1]));
            char m[160]; std::snprintf (m, sizeof m, "same-key retrigger %s has no 1-sample jump (max step %.5f vs steady %.5f)", c.name, jump, steady);
            check (jump < 4.0f * steady, m);
        }

        // 16 held notes, then a salvo of 20 note-ons in the same instant: the LAST 16 must sound.
        wts::Params sp = vp;
        Rig r (sp, sr);
        std::vector<Ev> ev;
        for (int i = 0; i < 16; ++i) ev.push_back ({ i, { 0x90, (juce::uint8) (40 + i), 100 } });
        r.block (4000, ev); ev.clear();
        for (int i = 0; i < 20; ++i) ev.push_back ({ 10 + i, { 0x90, (juce::uint8) (60 + i), 100 } });
        r.block (4000, ev); r.run (8000);
        std::string got, want;
        for (int n = 60; n < 80; ++n) if (r.e.isNoteSounding (n)) got += std::to_string (n) + " ";
        for (int n = 64; n < 80; ++n) want += std::to_string (n) + " ";
        check (got == want && r.e.activeVoices() == 16, ("salvo of 20 notes keeps the last 16 (sounding: " + got + "| want: " + want + ")").c_str());
    }

    std::puts ("ADSR: sustain modulation + reset");
    {
        const double fs = 44100.0;
        const float fc = (float) std::exp (-6.9078 / (0.003 * fs));
        wts::EnvParams ep { 0.002f, 0.3f, 0.2f, 0.2f };
        auto maxStep = [] (const std::vector<float>& v) { float d = 0; for (size_t i = 1; i < v.size(); ++i) d = juce::jmax (d, std::abs (v[i] - v[i - 1])); return d; };

        { // a) sustain raised 0.2 -> 0.9 while still decaying (value ~0.57): must glide up, not jump
            wts::Adsr a; a.gateOn(); auto c = wts::AdsrCoefs::make (ep, fs);
            while (a.getState() == wts::Adsr::Attack) a.next (c, fc);
            std::vector<float> v; for (int i = 0; i < 1500; ++i) v.push_back (a.next (c, fc));
            const float mid = v.back();
            ep.sustain = 0.9f; c = wts::AdsrCoefs::make (ep, fs);
            for (int i = 0; i < 20000; ++i) { if (i % 16 == 0) c = wts::AdsrCoefs::make (ep, fs); v.push_back (a.next (c, fc)); }
            char m[128]; std::snprintf (m, sizeof m, "sustain 0.2 -> 0.9 during decay (at %.2f): no jump (max step %.5f, ends %.3f)", mid, maxStep (v), v.back());
            check (maxStep (v) < 0.01f && std::abs (v.back() - 0.9f) < 0.02f, m);
            ep.sustain = 0.2f;
        }
        { // b) sustain automated like a ramp in 16-sample ticks (0.5 -> 0.9): no staircase
            wts::Adsr a; a.gateOn(); ep.sustain = 0.5f; auto c = wts::AdsrCoefs::make (ep, fs);
            for (int i = 0; i < 30000; ++i) a.next (c, fc);              // settle in sustain
            std::vector<float> v; float sus = 0.5f;
            for (int i = 0; i < 1600; ++i)
            {
                if (i % 16 == 0) { sus += 0.004f; ep.sustain = sus; c = wts::AdsrCoefs::make (ep, fs); }
                v.push_back (a.next (c, fc));
            }
            char m[128]; std::snprintf (m, sizeof m, "sustain ramp 0.5 -> 0.9 in 16-sample ticks: smooth (max step %.5f, tick step 0.004)", maxStep (v));
            check (maxStep (v) < 0.001f, m);
            ep.sustain = 0.2f;
        }
        { // c) reset() must clear the fast-release flag
            wts::Adsr a; auto c = wts::AdsrCoefs::make (ep, fs);
            a.gateOn(); for (int i = 0; i < 20000; ++i) a.next (c, fc);
            a.fastRelease(); a.reset(); a.gateOn();
            for (int i = 0; i < 40000; ++i) a.next (c, fc);
            a.gateOff(); int n = 0; while (! a.isIdle() && n < 500000) { a.next (c, fc); ++n; }
            char m[128]; std::snprintf (m, sizeof m, "reset() clears fast release: normal release %.3f s (expect ~0.33 s, fast would be 0.005 s)", n / fs);
            check (n / fs > 0.2, m);
        }
    }

    std::puts ("oscillator: Nyquist mute, phase wrap, morph clamp, level table");
    {
        // Fundamental at/above Nyquist (low sample rate, top note + full bend up): must be exactly silent
        // and must stay finite for a long time (phase must not run away: it used to grow by inc-1 per sample).
        for (double fs : { 8000.0, 22050.0 })
        {
            wts::Params op; op.wtPos = 2.0f / 3.0f; op.cutoffHz = 20000.0f;
            Rig r (op, fs);
            r.block (512, { { 0, { 0x90, 127, 127 } }, { 0, { 0xE0, 0x7F, 0x7F } } });
            const int total = fs < 10000.0 ? 2300000 : 200000;      // >1.05e6 phase units overflows (int) p at inc 1.57
            r.run (total);
            double pk = 0; bool fin = true;
            for (size_t i = 600; i < r.out.size(); ++i) { fin &= std::isfinite (r.out[i]); pk = std::max (pk, (double) std::abs (r.out[i])); }
            char m[128]; std::snprintf (m, sizeof m, "fs %.0f: note 127 + bend (fundamental >= Nyquist) is finite and silent (peak %.5f over %d samples)", fs, pk, total);
            check (fin && pk == 0.0, m);
        }

        wts::WavetableSet ws;
        bool ok = true; float worst = 0;
        const float refLo = ws.readMorph (0.3, 0.0f, 0), refHi = ws.readMorph (0.3, 1.0f, 0);
        for (float pos : { -1.0f, -5.0f, -0.0001f, 1.5f, 7.0f, std::nanf ("") })
        {
            const float v = ws.readMorph (0.3, pos, 0);
            const float want = std::isnan (pos) ? refLo : (pos < 0 ? refLo : refHi);
            ok &= std::isfinite (v) && std::abs (v - want) < 1e-6f; worst = std::max (worst, std::abs (v - want));
        }
        char m[96]; std::snprintf (m, sizeof m, "readMorph clamps pos to [0,1], NaN -> 0 (worst deviation %.6f)", worst);
        check (ok, m);

        bool strict = true; int dup = 0;
        for (int l = 1; l < wts::WavetableSet::kNumLevels; ++l)
            if (ws.maxHarmonics[(size_t) l] >= ws.maxHarmonics[(size_t) (l - 1)]) { strict = false; ++dup; }
        std::snprintf (m, sizeof m, "mip levels strictly decreasing (%d duplicate levels)", dup);
        check (strict && ws.maxHarmonics[wts::WavetableSet::kNumLevels - 1] == 1, m);
    }

    std::puts ("filter level: bandpass peak gain is normalised (priority 2, item 5a)");
    {
        auto bpPeak = [] (float res, double fs)
        {
            wts::Svf f; f.setCoefficients (1000.0, wts::resonanceToDamping (res), fs);
            double pk = 0;
            for (int i = 0; i < 40000; ++i)
            {
                const float y = f.process<wts::Svf::Bandpass> ((float) std::sin (2.0 * 3.14159265358979323846 * 1000.0 * i / fs));
                if (i > 30000) pk = std::max (pk, (double) std::abs (y));
            }
            return pk;
        };
        const double g0 = bpPeak (0.0f, 44100.0), g5 = bpPeak (0.5f, 44100.0), g1 = bpPeak (1.0f, 44100.0);
        char m[128]; std::snprintf (m, sizeof m, "BP gain at cutoff: res 0 %.2f, res 0.5 %.2f, res 1 %.2f (all within 0.8..1.2)", g0, g5, g1);
        check (g0 > 0.8 && g0 < 1.2 && g5 > 0.8 && g5 < 1.2 && g1 > 0.8 && g1 < 1.2, m);

        auto engRms = [&] (float res)
        {
            wts::Params bp; bp.filterMode = 2; bp.wtPos = 2.0f / 3.0f; bp.cutoffHz = 440.0f; bp.resonance = res; bp.filterEnvOct = 0.0f;
            const auto o = render ({ { 0, { 0x90, 69, 100 } } }, 30000, 44100.0, bp, [] { return 480; });
            double a = 0; for (size_t i = 20000; i < 30000; ++i) a += (double) o[i] * o[i];
            return std::sqrt (a / 10000.0);
        };
        const double r0 = engRms (0.0f), r1 = engRms (1.0f);
        std::snprintf (m, sizeof m, "engine BP at cutoff = f0: rms res 1 / res 0 = %.2f (<= 2)", r1 / r0);
        check (r1 / r0 <= 2.0, m);
    }

    std::puts ("parameter smoothing: filterEnvOct and pitch bend glide (priority 2, item 5c)");
    {
        // (a) filter envelope depth 0 -> 4 octaves while a note sustains: the level must not follow in one step.
        auto envRun = [&] (float octStart, float octEnd, int switchAt)
        {
            wts::Params ep; ep.wtPos = 2.0f / 3.0f; ep.filterMode = 0; ep.cutoffHz = 1000.0f; ep.resonance = 0.0f;
            ep.flt = { 0.001f, 0.01f, 1.0f, 0.1f };            // sustain 1: envelope value is 1.0 -> depth is the full offset
            Rig r (ep, 44100.0);
            ep.filterEnvOct = octStart; r.e.setParams (ep);
            r.block (4000, { { 0, { 0x90, 84, 127 } } });
            ep.filterEnvOct = octEnd;
            r.e.setParams (ep);
            r.block (switchAt - 4000 > 0 ? switchAt - 4000 : 0);
            r.block (4000);
            return r;
        };
        const int t0 = 4000;
        const auto A = envRun (0.0f, 0.0f, t0), B = envRun (4.0f, 4.0f, t0), C = envRun (0.0f, 4.0f, t0);
        auto win = [] (const Rig& r, size_t a, size_t b) { return r.rms (a, b); };
        const double rA = win (A, t0 + 16, t0 + 80), rB = win (B, t0 + 16, t0 + 80), rC = win (C, t0 + 16, t0 + 80);
        const double frac = (rC - rA) / (rB - rA);
        char m[160]; std::snprintf (m, sizeof m, "filterEnvOct 0 -> 4 glides: first 64 samples after the tick reach %.2f of the final level change (< 0.8; a step gives 1.00)", frac);
        check (frac < 0.8, m);

        // (b) pitch bend 0 -> +1 (two semitones) in a single MIDI event: the pitch must glide.
        auto bendRun = [&] (bool bend, bool bendFromStart)
        {
            wts::Params bp; bp.wtPos = 0.0f; bp.cutoffHz = 20000.0f; bp.filterEnvOct = 0.0f; bp.resonance = 0.0f;
            Rig r (bp, 44100.0);
            std::vector<Ev> ev { { 0, { 0x90, 100, 127 } } };
            if (bendFromStart) ev.push_back ({ 1, { 0xE0, 0x7F, 0x7F } });
            r.block (6000, ev);
            if (bend) r.block (400, { { 0, { 0xE0, 0x7F, 0x7F } } }); else r.block (400);
            return r;
        };
        auto freqIn = [] (const Rig& r, size_t a, size_t b)
        {
            std::vector<double> cr;
            for (size_t i = a + 1; i < b; ++i)
                if (r.out[i - 1] < 0.0f && r.out[i] >= 0.0f) cr.push_back ((double) i - 1 + (double) (-r.out[i - 1]) / (double) (r.out[i] - r.out[i - 1]));
            return cr.size() < 3 ? 0.0 : (double) (cr.size() - 1) / (cr.back() - cr.front());   // cycles / sample
        };
        const auto lo = bendRun (false, false), hi = bendRun (false, true), ch = bendRun (true, false);
        const double f0 = freqIn (lo, 6100, 6300), f1 = freqIn (hi, 6100, 6300), fw = freqIn (ch, 6016, 6096);
        const double fr = (fw - f0) / (f1 - f0);
        std::snprintf (m, sizeof m, "pitch bend glides: 80 samples after the event the pitch has moved %.2f of the way (< 0.6)", fr);
        check (fr < 0.6, m);
    }

    std::puts ("filter stepping: tick-rate sidebands during a fast filter-envelope sweep (priority 2, item 5d)");
    {
      struct Cfg { int note; float cutoff, atk; };
      for (const Cfg cfg : { Cfg { 36, 30.0f, 0.03f }, Cfg { 96, 500.0f, 0.005f } })   // slow bass sweep, fast sweep through a high sine
      {
        wts::Params fp; fp.wtPos = 0.0f; fp.filterMode = 0; fp.cutoffHz = cfg.cutoff; fp.resonance = 1.0f; fp.filterEnvOct = 4.0f;
        fp.flt = { cfg.atk, 0.5f, 1.0f, 0.2f };
        fp.amp = { 0.001f, 0.5f, 1.0f, 0.2f };
        const int N = 8192;
        const auto o = render ({ { 0, { 0x90, (juce::uint8) cfg.note, 127 } } }, N, 44100.0, fp, [] { return 480; });
        std::vector<float> d ((size_t) N * 2, 0.0f);
        juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
        for (int i = 0; i < N; ++i) d[(size_t) i] = o[(size_t) i];
        w.multiplyWithWindowingTable (d.data(), (size_t) N);
        juce::dsp::FFT fft (13); fft.performFrequencyOnlyForwardTransform (d.data());
        const double binHz = 44100.0 / N, tickHz = 44100.0 / wts::SynthEngine::kControlPeriod;
        const double f0 = 440.0 * std::pow (2.0, (cfg.note - 69) / 12.0);
        double peak = 0, side = 0;
        for (int j = 1; j < N / 2; ++j) peak = std::max (peak, (double) d[(size_t) j]);
        for (int k = 1; k * tickHz - f0 < 20000.0; ++k)                       // gain steps at the tick rate sit at k * tickHz +- f0
            for (const double fc : { k * tickHz - f0, k * tickHz + f0 })
                for (int j = (int) (fc / binHz) - 12; j <= (int) (fc / binHz) + 12; ++j)
                    if (j > 0 && j < N / 2) side = std::max (side, (double) d[(size_t) j]);
        const double db = 20.0 * std::log10 (side / peak + 1e-12);
        char m[128]; std::snprintf (m, sizeof m, "note %d: tick-rate sidebands (n * 2756 Hz +- f0) %.1f dB below the peak (< -60)", cfg.note, -db);
        check (db < -60.0, m);
      }
    }

    std::puts ("drive stage and start presets (stage 1)");
    {
        // drive 0 is bypassed; drive > 0 adds harmonics to a sine, stays finite/bounded and is block-size independent.
        auto thd = [&] (float drive)
        {
            wts::Params dp; dp.wtPos = 0.0f; dp.cutoffHz = 20000.0f; dp.filterEnvOct = 0.0f; dp.resonance = 0.0f; dp.drive = drive;
            dp.amp = { 0.001f, 0.1f, 1.0f, 0.1f };
            const int N = 16384;
            const auto o = render ({ { 0, { 0x90, 57, 127 } } }, N + 8192, 44100.0, dp, [] { return 480; });
            std::vector<float> d ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            for (int i = 0; i < N; ++i) d[(size_t) i] = o[(size_t) (8192 + i)];
            w.multiplyWithWindowingTable (d.data(), (size_t) N);
            juce::dsp::FFT fft (14); fft.performFrequencyOnlyForwardTransform (d.data());
            const double binHz = 44100.0 / N, f0 = 220.0;
            double fund = 0, harm = 0;
            for (int j = 1; j < N / 2; ++j)
            {
                const double f = j * binHz, e = (double) d[(size_t) j] * d[(size_t) j];
                if (std::abs (f - f0) < 4 * binHz) fund += e;
                else for (int k = 2; k <= 9; ++k) if (std::abs (f - k * f0) < 4 * binHz) harm += e;
            }
            return 10.0 * std::log10 (harm / fund + 1e-30);
        };
        const double t0 = thd (0.0f), t3 = thd (0.3f), t8 = thd (0.8f);
        char m[160]; std::snprintf (m, sizeof m, "drive adds harmonics monotonically (harmonics vs fundamental: 0 -> %.1f dB, 0.3 -> %.1f dB, 0.8 -> %.1f dB)", t0, t3, t8);
        check (t0 < -60.0 && t3 > t0 + 20.0 && t8 > t3, m);

        wts::Params dp; dp.drive = 0.8f; dp.wtPos = 0.667f;
        const std::vector<Ev> dev { { 0, { 0x90, 40, 127 } }, { 3000, { 0x90, 47, 120 } }, { 9000, { 0x80, 40, 0 } } };
        const auto ref = render (dev, 14000, 44100.0, dp, [] { return 480; });
        bool same = true;
        for (int bs : { 1, 17, 64, 1000 }) { const auto o = render (dev, 14000, 44100.0, dp, [bs] { return bs; }); same &= (o == ref); }
        check (same && allFinite (ref), "drive stream identical at block sizes 1/17/64/1000 and finite");
    }
    {
        // Start presets: finite, bounded, and where their energy sits (Klangziel: Sub/Bass bis ~120 Hz zuerst pruefen).
        const int N = 32768;
        for (int pi = 0; pi < wts::kNumPresets; ++pi)
        {
            const auto& pr = wts::kPresets[pi];
            wts::Params pp; pp.wtPos = pr.wtPos; pp.filterMode = (int) pr.mode; pp.cutoffHz = pr.cutoff; pp.resonance = pr.res;
            pp.filterEnvOct = pr.envAmt; pp.drive = pr.drive;
            pp.amp = { pr.amp[0], pr.amp[1], pr.amp[2], pr.amp[3] }; pp.flt = { pr.flt[0], pr.flt[1], pr.flt[2], pr.flt[3] };
            const float master = std::pow (10.0f, pr.master / 20.0f);
            const auto o = render ({ { 0, { 0x90, 33, 110 } } }, N + 4096, 44100.0, pp, [] { return 480; });   // A1 = 55 Hz
            std::vector<float> d ((size_t) N * 2, 0.0f);
            double pk = 0;
            for (int i = 0; i < N; ++i) { d[(size_t) i] = o[(size_t) i + 4096] * master; pk = std::max (pk, (double) std::abs (d[(size_t) i])); }
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (d.data());
            double eSub = 0, eBass = 0, eRest = 0;
            for (int j = 1; j < N / 2; ++j)
            {
                const double f = j * 44100.0 / N, e = (double) d[(size_t) j] * d[(size_t) j];
                (f < 60.0 ? eSub : f < 120.0 ? eBass : eRest) += e;
            }
            const double tot = eSub + eBass + eRest + 1e-30;
            char m[200];
            std::snprintf (m, sizeof m, "preset '%s' (note 33): peak %.2f (after master), energy sub %.0f%% / bass %.0f%% / above 120 Hz %.0f%%", pr.name, pk, 100 * eSub / tot, 100 * eBass / tot, 100 * eRest / tot);
            check (allFinite (o) && pk > 0.01 && pk <= 1.0, m);
            if (pi == 2) check ((eSub + eBass) / tot > 0.9, "Sub 808: more than 90% of the energy below 120 Hz at note 33");
        }
    }
    {
        // Overlapping notes (slide in the sequencer sense) and different note lengths.
        wts::Params op; op.wtPos = 0.0f; op.cutoffHz = 20000.0f; op.filterEnvOct = 0.0f; op.resonance = 0.0f;
        op.amp = { 0.002f, 0.1f, 1.0f, 0.05f };
        Rig r (op, 44100.0);
        r.block (4000, { { 0, { 0x90, 60, 100 } } });                               // A: long
        r.block (4000, { { 0, { 0x90, 67, 100 } } });                               // B overlaps A (legato)
        const int soundingBoth = r.e.activeVoices();
        r.block (4000, { { 0, { 0x80, 60, 0 } } });                                 // A ends while B still held
        r.run (6000);
        const bool bAlive = r.e.isNoteSounding (67), aGone = ! r.e.isNoteSounding (60);
        r.block (2000, { { 0, { 0x90, 72, 100 } }, { 1000, { 0x80, 72, 0 } } });    // short note on top of B
        r.run (6000);
        const bool shortGone = ! r.e.isNoteSounding (72), bStill = r.e.isNoteSounding (67);
        r.block (512, { { 0, { 0x80, 67, 0 } } }); r.run (12000);
        char m[160]; std::snprintf (m, sizeof m, "overlapping notes: %d voices while overlapped; A released, B holds; short note ends; all end after last off", soundingBoth);
        check (soundingBoth == 2 && bAlive && aGone && shortGone && bStill && r.e.activeVoices() == 0 && allFinite (r.out), m);
    }

    std::puts ("oscillator hardening: continuous mip crossfade, aliasing with bend, NaN fuzz (stage 1a/1d)");
    {
        wts::WavetableSet ws;
        // Sweep the increment finely across every mip border: the crossfaded read must not jump, the hard switch does.
        double jumpMip = 0, jumpHard = 0, prevM = 0, prevH = 0; bool first = true;
        for (double inc = 0.0004; inc < 0.45; inc *= 1.00002)
        {
            const float m = ws.readMorphMip (0.137, 0.667f, ws.mipFor (inc)), h = ws.readMorph (0.137, 0.667f, ws.levelForIncrement (inc));
            if (! first) { jumpMip = std::max (jumpMip, (double) std::abs (m - prevM)); jumpHard = std::max (jumpHard, (double) std::abs (h - prevH)); }
            prevM = m; prevH = h; first = false;
        }
        char m[160]; std::snprintf (m, sizeof m, "max read jump per 0.002%% increment step: crossfade %.5f vs hard level switch %.5f", jumpMip, jumpHard);
        check (jumpMip < 0.01 && jumpMip < jumpHard * 0.5, m);

        // Aliasing at fractional pitches (bend), saw, all around the mip thresholds.
        auto aliasDb = [&] (int note, int bendRaw)
        {
            wts::Params sp; sp.wtPos = 2.0f / 3.0f; sp.cutoffHz = 20000.0f;
            const int N = 32768;
            const auto o = render ({ { 0, { 0xE0, (juce::uint8) (bendRaw & 127), (juce::uint8) (bendRaw >> 7) } }, { 0, { 0x90, (juce::uint8) note, 127 } } }, N + 8192, sr, sp, [] { return 480; });
            std::vector<float> fd ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            for (int i = 0; i < N; ++i) fd[(size_t) i] = o[(size_t) (8192 + i)];
            w.multiplyWithWindowingTable (fd.data(), (size_t) N);
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (fd.data());
            const double f0 = 440.0 * std::pow (2.0, ((note + 2.0 * (bendRaw - 8192) / 8192.0) - 69.0) / 12.0), binHz = sr / N;
            std::vector<char> isNearBin ((size_t) N / 2, 0);
            for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) isNearBin[(size_t) j] = 1; }
            double fund = 0, rest = 0;
            for (int j = 1; j < N / 2; ++j) { const double pw = (double) fd[(size_t) j] * fd[(size_t) j]; if (isNearBin[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; } else rest = std::max (rest, pw); }
            return 10.0 * std::log10 (rest / fund + 1e-30);
        };
        double worst = -300; int worstNote = 0, worstBend = 0;
        for (int note : { 60, 84, 96, 105 })
            for (int b = 0; b <= 16; ++b)
            {
                const int raw = 8192 + (b - 8) * 1000 + (b == 16 ? 191 : 0);
                const double db = aliasDb (note, std::min (raw, 16383));
                if (db > worst) { worst = db; worstNote = note; worstBend = raw; }
            }
        std::snprintf (m, sizeof m, "saw with pitch bend (4 notes x 17 bends): worst inharmonic bin %.1f dB at note %d bend %d (< -70)", worst, worstNote, worstBend);
        check (worst < -70.0, m);

        // NaN/inf fuzz: extreme params and notes must never produce non-finite or > 1 output.
        std::mt19937 rng (77); bool fin = true; float pk = 0;
        for (int it = 0; it < 40; ++it)
        {
            wts::Params fp; fp.wtPos = std::uniform_real_distribution<float> (-0.5f, 1.5f) (rng);
            fp.cutoffHz = std::uniform_real_distribution<float> (5.0f, 30000.0f) (rng); fp.resonance = std::uniform_real_distribution<float> (0.0f, 1.0f) (rng);
            fp.filterMode = (int) (rng() % 3); fp.filterEnvOct = std::uniform_real_distribution<float> (-7.0f, 7.0f) (rng); fp.drive = std::uniform_real_distribution<float> (0.0f, 1.0f) (rng);
            std::vector<Ev> evs;
            for (int k = 0; k < 12; ++k) { evs.push_back ({ (int) (rng() % 20000), { 0x90, (juce::uint8) (rng() % 128), (juce::uint8) (1 + rng() % 127) } }); if (k % 3 == 0) evs.push_back ({ (int) (rng() % 20000), { 0xE0, (juce::uint8) (rng() % 128), (juce::uint8) (rng() % 128) } }); }
            const auto o = render (evs, 30000, it % 2 ? 44100.0 : 96000.0, fp, [] { return 333; });
            for (float x : o) { fin &= std::isfinite (x); pk = std::max (pk, std::abs (x)); }
        }
        std::snprintf (m, sizeof m, "40 random patches x random notes/bends: all finite, peak %.3f <= 1", pk);
        check (fin && pk <= 1.0f, m);
    }

    std::puts ("filter level control (stage 1b; unheard): resonance compensation, state saturation, DC blocker");
    {
        auto levels = [&] (int mode, float res, double* meanOut)
        {
            wts::Params fp; fp.wtPos = 2.0f / 3.0f; fp.cutoffHz = 220.0f; fp.resonance = res; fp.filterMode = mode; fp.filterEnvOct = 0.0f;
            fp.amp = { 0.001f, 0.3f, 1.0f, 0.2f };
            const auto o = render ({ { 0, { 0x90, 57, 127 } } }, 44100, sr, fp, [] { return 512; });
            double pk = 0, s2 = 0, sm = 0; int n = 0;
            for (size_t i = 11025; i < o.size(); ++i) { pk = std::max (pk, (double) std::abs (o[i])); s2 += (double) o[i] * o[i]; sm += o[i]; ++n; }
            if (meanOut) *meanOut = sm / n;
            return std::pair<double, double> (pk, std::sqrt (s2 / n));
        };
        char m[200];
        for (int mode : { 0, 1, 2 })
        {
            double mean0 = 0; const auto a = levels (mode, 0.0f, &mean0); const auto b = levels (mode, 1.0f, nullptr);
            std::snprintf (m, sizeof m, "single saw A3, cutoff 220 Hz, mode %d: peak res0 %.2f -> res1 %.2f, rms %.2f -> %.2f (res1 peak <= 1)", mode, a.first, b.first, a.second, b.second);
            check (b.first <= 1.0 && std::isfinite (b.first), m);
            if (mode == 0) { std::snprintf (m, sizeof m, "DC after the blocker: mean %.5f (|mean| < 0.002)", mean0); check (std::abs (mean0) < 0.002, m); }
        }
        {   // price of the compensation: broadband level of a bright saw (cutoff far above the notes) drops with resonance
            auto bright = [&] (float res)
            {
                wts::Params fp; fp.wtPos = 2.0f / 3.0f; fp.cutoffHz = 8000.0f; fp.resonance = res; fp.filterEnvOct = 0.0f; fp.amp = { 0.001f, 0.3f, 1.0f, 0.2f };
                const auto o = render ({ { 0, { 0x90, 45, 127 } } }, 44100, sr, fp, [] { return 512; });
                double s2 = 0; for (size_t i = 11025; i < o.size(); ++i) s2 += (double) o[i] * o[i];
                return std::sqrt (s2 / (double) (o.size() - 11025));
            };
            const double r0 = bright (0.0f), r5 = bright (0.5f), r1 = bright (1.0f);
            std::snprintf (m, sizeof m, "price of the compensation: saw A1, LP 8 kHz, rms res 0 %.3f / res 0.5 %.3f / res 1 %.3f (%.1f dB at res 1)", r0, r5, r1, 20.0 * std::log10 (r1 / r0));
            check (r1 > 0.1 * r0, m);
        }
        const auto lp1 = levels (0, 1.0f, nullptr);
        std::snprintf (m, sizeof m, "LP res 1: peak %.3f (hard-clip ceiling 1.0), rms %.3f; kResComp = %.2f", lp1.first, lp1.second, (double) wts::SynthEngine::kResComp);
        if (wts::SynthEngine::kResComp >= 1.0f) check (lp1.first < 0.98, m);   // only the full square-root rule is meant to avoid clipping here
        else std::printf ("  [info] %s (below the full rule 1.0 this single-voice worst case still clips: open decision after listening in FL)\n", m);
    }

    std::puts ("mono / legato / glide / unison (stage 1c; unheard)");
    {
        auto base = [] { wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.resonance = 0.0f; q.filterEnvOct = 0.0f; q.drive = 0.0f; q.amp = { 0.002f, 0.3f, 1.0f, 0.05f }; return q; };
        auto freqAt = [&] (const std::vector<float>& o, int from, int len)
        {
            int zc = 0; for (int i = from + 1; i < from + len; ++i) if (o[(size_t) i - 1] <= 0.0f && o[(size_t) i] > 0.0f) ++zc;
            return zc * sr / len;
        };
        char m[200];
        // Legato: A3 held, E4... then A4 while A3 still held; glide 0.15 s (time constant)
        {
            auto q = base(); q.voiceMode = 2; q.glideSec = 0.15f;
            const std::vector<Ev> ev { { 0, { 0x90, 57, 100 } }, { 22050, { 0x90, 69, 100 } }, { 44100, { 0x80, 69, 0 } }, { 44100, { 0x80, 57, 0 } } };
            const auto o = render (ev, 60000, sr, q, [] { return 480; });
            const double f0 = freqAt (o, 15000, 6000), fEarly = freqAt (o, 22050 + 200, 2000), fLate = freqAt (o, 22050 + 15000, 6000);
            // exponential approach, time constant 0.15 s: after ~0.4 s 12*exp(-2.7)=0.8 semitones remain (419 Hz); 5-50 ms avg ~ 59.0 semitones (247 Hz)
            std::snprintf (m, sizeof m, "legato glide (tau 0.15 s): before %.0f Hz, 5-50 ms after %.0f Hz (theory ~247), 0.35-0.5 s after %.0f Hz (theory ~419)", f0, fEarly, fLate);
            check (std::abs (f0 - 220.0) < 6 && std::abs (fEarly - 247.0) < 20 && std::abs (fLate - 419.0) < 8, m);
            // no envelope retrigger: level right after the switch equals level before it
            double r1 = 0, r2 = 0; for (int i = 20000; i < 22000; ++i) r1 += o[(size_t) i] * o[(size_t) i]; for (int i = 22100; i < 24100; ++i) r2 += o[(size_t) i] * o[(size_t) i];
            std::snprintf (m, sizeof m, "legato does not retrigger: rms before %.3f / after %.3f switch", std::sqrt (r1 / 2000), std::sqrt (r2 / 2000));
            check (std::abs (std::sqrt (r2 / 2000) / std::sqrt (r1 / 2000) - 1.0) < 0.1, m);
        }
        // Note stack: hold 57, add 64, add 69, release 69 -> back to 64, release 64 -> back to 57, release 57 -> silence
        {
            auto q = base(); q.voiceMode = 2; q.glideSec = 0.0f;
            const std::vector<Ev> ev { { 0, { 0x90, 57, 100 } }, { 8000, { 0x90, 64, 100 } }, { 16000, { 0x90, 69, 100 } }, { 24000, { 0x80, 69, 0 } },
                                       { 32000, { 0x80, 64, 0 } }, { 40000, { 0x80, 57, 0 } } };
            const auto o = render (ev, 52000, sr, q, [] { return 333; });
            const double f1 = freqAt (o, 1500, 6000), f2 = freqAt (o, 9500, 6000), f3 = freqAt (o, 17500, 6000), f4 = freqAt (o, 25500, 6000), f5 = freqAt (o, 33500, 6000);
            double tail = 0; for (int i = 48000; i < 52000; ++i) tail = std::max (tail, (double) std::abs (o[(size_t) i]));
            std::snprintf (m, sizeof m, "note stack: %.0f -> %.0f -> %.0f -> back %.0f -> back %.0f Hz (want 220 330 440 330 220), silent after last release (%.4f)", f1, f2, f3, f4, f5, tail);
            check (std::abs (f1 - 220) < 5 && std::abs (f2 - 329.6) < 7 && std::abs (f3 - 440) < 9 && std::abs (f4 - 329.6) < 7 && std::abs (f5 - 220) < 5 && tail < 0.01, m);
            // exactly one voice ever sounds
            wts::SynthEngine eng; eng.setParams (q); eng.prepare (sr); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mb;
            for (auto n : { 57, 64, 69 }) { const juce::uint8 d[3] = { 0x90, (juce::uint8) n, 100 }; mb.addEvent (d, 3, 0); }
            eng.render (b, mb, 0, 512);
            std::snprintf (m, sizeof m, "legato: three overlapping keys use exactly 1 voice (%d)", eng.activeVoices());
            check (eng.activeVoices() == 1, m);
        }
        // Mono retriggers (envelope attack restarts from sustain), legato does not
        {
            auto run2 = [&] (int mode)
            {
                auto q = base(); q.voiceMode = mode; q.amp = { 0.05f, 0.01f, 0.3f, 0.05f };
                const auto o = render ({ { 0, { 0x90, 57, 100 } }, { 20000, { 0x90, 69, 100 } } }, 24000, sr, q, [] { return 480; });
                double pk = 0; for (int i = 20000; i < 22000; ++i) pk = std::max (pk, (double) std::abs (o[(size_t) i]));
                return pk;
            };
            const double pm = run2 (1), pl = run2 (2);
            std::snprintf (m, sizeof m, "mono retriggers the attack (peak 0-45 ms after the 2nd key: mono %.3f vs legato %.3f)", pm, pl);
            check (pm > 1.15 * pl, m);
        }
        // Unison: 1/sqrt(N) keeps the level isNearBin that of one oscillator; peak stays <= 1
        {
            double rms1 = 0, rms4 = 0, pk4 = 0;
            for (int U : { 1, 2, 4 })
            {
                auto q = base(); q.wtPos = 2.0f / 3.0f; q.unison = U; q.detuneCents = 25.0f; q.cutoffHz = 6000.0f;
                const auto o = render ({ { 0, { 0x90, 45, 127 } } }, 44100, sr, q, [] { return 512; });
                double s2 = 0, pk = 0; for (size_t i = 11025; i < o.size(); ++i) { s2 += (double) o[i] * o[i]; pk = std::max (pk, (double) std::abs (o[i])); }
                const double r = std::sqrt (s2 / (double) (o.size() - 11025));
                if (U == 1) rms1 = r; if (U == 4) { rms4 = r; pk4 = pk; }
            }
            std::snprintf (m, sizeof m, "unison 4 x 25 cents vs 1 oscillator: rms ratio %.2f (0.7..1.4), peak %.2f <= 1", rms4 / rms1, pk4);
            check (rms4 / rms1 > 0.7 && rms4 / rms1 < 1.4 && pk4 <= 1.0, m);
        }
        // Block-size invariance for mono / legato / glide / unison, also with random blocks
        {
            std::vector<Ev> ev; std::mt19937 rng (5);
            for (int k = 0; k < 30; ++k) { ev.push_back ({ k * 2500 + (int) (rng() % 800), { 0x90, (juce::uint8) (40 + rng() % 40), 100 } }); ev.push_back ({ k * 2500 + 1500 + (int) (rng() % 900), { 0x80, (juce::uint8) (40 + rng() % 40), 0 } }); }
            std::sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });
            bool same = true;
            for (int mode : { 0, 1, 2 })
            {
                auto q = base(); q.wtPos = 2.0f / 3.0f; q.voiceMode = mode; q.glideSec = 0.08f; q.unison = 3; q.detuneCents = 18.0f; q.cutoffHz = 3000.0f; q.resonance = 0.4f;
                const auto ref = render (ev, 80000, sr, q, [] { return 512; });
                for (int b : { 1, 17, 64, 480, 1000, 4096 }) same &= render (ev, 80000, sr, q, [b] { return b; }) == ref;
                std::mt19937 r2 (9); same &= render (ev, 80000, sr, q, [&] { return 1 + (int) (r2() % 1500); }) == ref;
            }
            check (same, "poly/mono/legato + glide + unison: output bit-identical for block sizes 1..4096 and random blocks");
        }
    }

    std::puts ("sub oscillator and LFO (unheard)");
    {
        char m[260];
        struct Out { std::vector<float> main, sub; };
        auto renderSub = [&] (const std::vector<Ev>& events, int total, const wts::Params& params, auto nextBlock)
        {
            wts::SynthEngine eng; eng.setParams (params); eng.prepare (sr);
            Out o; o.main.assign ((size_t) total, 0.0f); o.sub.assign ((size_t) total, 0.0f);
            juce::AudioBuffer<float> buf (2, total); juce::MidiBuffer midi; std::vector<float> sb ((size_t) total);
            int done = 0;
            while (done < total)
            {
                const int n = juce::jmin (nextBlock(), total - done);
                buf.clear(); midi.clear();
                for (auto& e : events) if (e.t >= done && e.t < done + n) midi.addEvent (e.b, 3, e.t - done);
                eng.setParams (params);
                eng.render (buf, midi, 0, n, sb.data());
                for (int i = 0; i < n; ++i) { o.main[(size_t) (done + i)] = buf.getSample (0, i); o.sub[(size_t) (done + i)] = sb[(size_t) i]; }
                done += n;
            }
            return o;
        };
        auto base = [] { wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.resonance = 0.0f; q.filterEnvOct = 0.0f; q.drive = 0.0f; q.amp = { 0.002f, 0.3f, 1.0f, 0.05f }; return q; };
        auto rmsOf = [] (const std::vector<float>& v, int from, int to) { double s2 = 0; for (int i = from; i < to; ++i) s2 += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (s2 / (to - from)); };
        auto freqOf = [&] (const std::vector<float>& o, int from, int len) { int zc = 0; for (int i = from + 1; i < from + len; ++i) if (o[(size_t) i - 1] <= 0.0f && o[(size_t) i] > 0.0f) ++zc; return zc * sr / len; };
        auto same = [] (const std::vector<float>& a, const std::vector<float>& b) { return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0; };
        const std::vector<Ev> A3 = { { 0, { 0x90, 57, 127 } } };
        const int T = 44100;

        // sub off / LFO off are bit-identical to the engine without those stages
        {
            auto p0 = base(); const auto ref = renderSub (A3, T, p0, [] { return 512; });
            auto p1 = base(); p1.subWave = 1; p1.subOctDown = 2; p1.subBypass = true; p1.lfoShape = 2; p1.lfoHz = 7.0f; p1.lfoDest = 0; p1.lfoDepth = 1.0f;   // level 0, LFO destination off
            auto p2 = base(); p2.lfoDest = 1; p2.lfoDepth = 0.0f;                                                                                   // destination on, depth 0
            check (same (ref.main, renderSub (A3, T, p1, [] { return 512; }).main) && same (ref.main, renderSub (A3, T, p2, [] { return 512; }).main),
                   "sub level 0 and LFO off / depth 0: output bit-identical to the engine without them");
        }
        // pitch and level of the sub
        {
            auto p = base(); p.subLevel = 1.0f; p.subBypass = true;
            const auto o1 = renderSub (A3, T, p, [] { return 512; });
            p.subOctDown = 2; const auto o2 = renderSub (A3, T, p, [] { return 512; });
            const double f1 = freqOf (o1.sub, 11025, 22050), f2 = freqOf (o2.sub, 11025, 22050);
            std::snprintf (m, sizeof m, "sub of A3 (220 Hz): -1 oct %.1f Hz (110), -2 oct %.1f Hz (55)", f1, f2);
            check (std::abs (f1 - 110.0) < 2.0 && std::abs (f2 - 55.0) < 2.0, m);
            check (rmsOf (o1.main, 11025, T) > 1.0e-4 && rmsOf (o1.sub, 11025, T) > 1.0e-3, "bypass: main and sub are both alive");
            auto pm = base(); pm.subLevel = 0.0f; const auto ref = renderSub (A3, T, pm, [] { return 512; });
            check (same (ref.main, o1.main), "sub bypass: main output is bit-identical to the engine without sub (sub only in the separate buffer)");
            auto ph = p; ph.subLevel = 0.5f; const auto oh = renderSub (A3, T, ph, [] { return 512; });
            const double r = rmsOf (oh.sub, 11025, T) / rmsOf (o1.sub, 11025, T);
            std::snprintf (m, sizeof m, "sub level 0.5 / 1.0: rms ratio %.3f (0.5)", r);
            check (std::abs (r - 0.5) < 0.03, m);
            // mixed path vs bypass path: same signal, only the routing differs (main has DC blocker + soft clip, so a small difference is allowed)
            auto pn = p; pn.subBypass = false; pn.subOctDown = 1; const auto on = renderSub (A3, T, pn, [] { return 512; });
            double md = 0; for (int i = 0; i < T; ++i) md = std::max (md, (double) std::abs (on.main[(size_t) i] - (o1.main[(size_t) i] + o1.sub[(size_t) i])));
            std::snprintf (m, sizeof m, "sub mixed into main vs separate output: max difference %.4f (<= %.3f = 0.006 per Hz of DC-blocker corner; DC blocker only), separate buffer silent when mixed: %s", md, 0.006 * wts::DcBlocker::kDcBlockHz, rmsOf (on.sub, 0, T) == 0.0 ? "yes" : "no");
            check (md <= 0.006 * wts::DcBlocker::kDcBlockHz && rmsOf (on.sub, 0, T) == 0.0, m);   // was 0.03 at the old 5 Hz corner: the residue is the 1-pole high-pass error of the sub, proportional to the corner
        }
        // square sub: band-limited (PolyBLEP). Worst inharmonic bin (FFT) for sub fundamentals from 65 Hz up to 2 kHz
        {
            double dbAt[5]; const int notes[5] = { 48, 60, 72, 84, 108 };
            for (int ni = 0; ni < 5; ++ni)
            {
                auto p = base(); p.subLevel = 1.0f; p.subWave = 1; p.subBypass = true;
                const auto o = renderSub ({ { 0, { 0x90, (juce::uint8) notes[ni], 127 } } }, 44100, p, [] { return 512; });
                const int N = 16384; std::vector<float> fd ((size_t) N * 2, 0.0f);
                const double f0 = 440.0 * std::pow (2.0, (notes[ni] - 69) / 12.0) * 0.5;
                for (int i = 0; i < N; ++i) fd[(size_t) i] = o.sub[(size_t) (8192 + i)];
                juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
                w.multiplyWithWindowingTable (fd.data(), (size_t) N);
                juce::dsp::FFT fft (14); fft.performFrequencyOnlyForwardTransform (fd.data());
                const double binHz = sr / N; std::vector<char> isNearBin ((size_t) N / 2, 0);
                for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) isNearBin[(size_t) j] = 1; }
                double fund = 0, rest = 0;
                for (int j = 1; j < N / 2; ++j) { const double pw = (double) fd[(size_t) j] * fd[(size_t) j]; if (isNearBin[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; } else rest = std::max (rest, pw); }
                dbAt[ni] = 10.0 * std::log10 (rest / fund + 1e-30);
            }
            std::snprintf (m, sizeof m, "square sub, worst inharmonic bin vs fundamental: 131 Hz %.1f dB, 262 Hz %.1f, 523 Hz %.1f, 1047 Hz %.1f, 2093 Hz %.1f (PolyBLEP)", dbAt[0], dbAt[1], dbAt[2], dbAt[3], dbAt[4]);
            check (dbAt[0] < -60.0 && dbAt[1] < -55.0 && dbAt[2] < -45.0, m);   // sub range of a bass patch; higher fundamentals are reported, not demanded
        }
        // block-size invariance, main and sub buffer, bypass on and off, with a legato glide and unison
        {
            auto p = base(); p.subLevel = 0.8f; p.subWave = 1; p.voiceMode = 2; p.glideSec = 0.1f; p.unison = 3; p.detuneCents = 14.0f; p.lfoDest = 2; p.lfoDepth = 0.3f; p.lfoHz = 5.0f;
            const std::vector<Ev> ev = { { 0, { 0x90, 45, 110 } }, { 9000, { 0x90, 52, 100 } }, { 20000, { 0x80, 52, 0 } }, { 30000, { 0x80, 45, 0 } } };
            bool ok = true; unsigned seed = 7;
            for (bool byp : { false, true })
            {
                p.subBypass = byp;
                const auto ref = renderSub (ev, 40000, p, [] { return 512; });
                for (int bs : { 1, 17, 64, 480, 1000, 4096 })
                {
                    const auto o = renderSub (ev, 40000, p, [bs] { return bs; });
                    ok &= same (ref.main, o.main) && same (ref.sub, o.sub);
                }
                const auto o = renderSub (ev, 40000, p, [&seed] { seed = seed * 1664525u + 1013904223u; return 1 + (int) ((seed >> 8) % 700u); });
                ok &= same (ref.main, o.main) && same (ref.sub, o.sub);
            }
            check (ok, "sub (square, legato+glide, unison, LFO pitch): main and sub buffers bit-identical for block sizes 1..4096 and random blocks, bypass on and off");
        }
        // LFO: pitch (+-2 semitones at depth 1): zero-crossing frequency at the extremes of a 1 Hz sine LFO
        {
            auto p = base(); p.lfoDest = 2; p.lfoDepth = 1.0f; p.lfoHz = 1.0f; p.amp = { 0.002f, 0.3f, 1.0f, 0.05f };
            const auto o = renderSub (A3, 2 * T, p, [] { return 512; });
            const double fHi = freqOf (o.main, (int) (0.20 * T), (int) (0.10 * T)), fLo = freqOf (o.main, (int) (0.70 * T), (int) (0.10 * T));
            const double eHi = 220.0 * std::pow (2.0, 2.0 / 12.0), eLo = 220.0 * std::pow (2.0, -2.0 / 12.0);
            std::snprintf (m, sizeof m, "LFO pitch: %.0f Hz at the maximum (expected ~%.0f), %.0f Hz at the minimum (~%.0f)", fHi, eHi, fLo, eLo);
            check (std::abs (fHi - eHi) < 0.06 * eHi && std::abs (fLo - eLo) < 0.06 * eLo, m);
        }
        // LFO: cutoff (+-2 octaves at depth 1) changes the level of a bright saw, 4 Hz square LFO -> two levels
        {
            auto p = base(); p.wtPos = 0.667f; p.cutoffHz = 800.0f; p.lfoDest = 1; p.lfoDepth = 1.0f; p.lfoShape = 2; p.lfoHz = 1.0f;
            const auto o = renderSub (A3, 2 * T, p, [] { return 512; });
            const double rHi = rmsOf (o.main, (int) (0.30 * T), (int) (0.45 * T)), rLo = rmsOf (o.main, (int) (0.80 * T), (int) (0.95 * T));
            std::snprintf (m, sizeof m, "LFO cutoff (square, +-2 oct around 800 Hz): rms %.3f in the open half vs %.3f in the closed half", rHi, rLo);
            check (rHi > 1.5 * rLo, m);
        }
        // LFO: wavetable position moves the timbre (sine <-> saw region), output differs from LFO off
        {
            auto p = base(); p.wtPos = 0.5f; p.lfoDest = 3; p.lfoDepth = 1.0f; p.lfoHz = 3.0f;
            auto q = p; q.lfoDest = 0;
            check (! same (renderSub (A3, T, p, [] { return 512; }).main, renderSub (A3, T, q, [] { return 512; }).main), "LFO wavetable position changes the sound");
        }
        // block-size invariance of the LFO for every destination and shape
        {
            bool ok = true; unsigned seed = 11;
            for (int dest = 1; dest <= 3; ++dest)
                for (int shape = 0; shape <= 3; ++shape)
                {
                    auto p = base(); p.wtPos = 0.6f; p.cutoffHz = 1500.0f; p.resonance = 0.5f; p.lfoDest = dest; p.lfoShape = shape; p.lfoDepth = 0.8f; p.lfoHz = 6.5f;
                    const std::vector<Ev> ev = { { 0, { 0x90, 50, 110 } }, { 15000, { 0x90, 57, 90 } } };
                    const auto ref = renderSub (ev, 30000, p, [] { return 512; });
                    for (int bs : { 1, 17, 480, 4096 }) ok &= same (ref.main, renderSub (ev, 30000, p, [bs] { return bs; }).main);
                    ok &= same (ref.main, renderSub (ev, 30000, p, [&seed] { seed = seed * 1664525u + 1013904223u; return 1 + (int) ((seed >> 8) % 900u); }).main);
                }
            check (ok, "LFO (cutoff/pitch/wavetable x sine/triangle/square/saw): output bit-identical for block sizes 1..4096 and random blocks");
        }
        // accent filter: velocity >= 112 opens the cutoff by accentAmt * 3 octaves; velocity 100 is untouched
        {
            auto p = base(); p.wtPos = 0.667f; p.cutoffHz = 300.0f; p.resonance = 0.3f; p.filterEnvOct = 0.0f;
            auto q = p; q.accentAmt = 1.0f; auto z = p; z.accentAmt = 0.0f;
            const std::vector<Ev> acc = { { 0, { 0x90, 45, 120 } } }, normal = { { 0, { 0x90, 45, 100 } } };
            auto bright = [&] (const std::vector<float>& o) { double d2 = 0; for (int i = 4001; i < T / 2; ++i) { const double d = (double) o[(size_t) i] - o[(size_t) i - 1]; d2 += d * d; } return std::sqrt (d2 / (T / 2 - 4000)); };   // rms of the first difference: brightness
            const double rA1 = bright (renderSub (acc, T, q, [] { return 512; }).main), rA0 = bright (renderSub (acc, T, z, [] { return 512; }).main);
            std::snprintf (m, sizeof m, "accent filter: brightness (rms of first difference) of an accent note %.3f with amount 1 vs %.3f with amount 0", rA1, rA0);
            check (rA1 > 1.4 * rA0, m);
            check (same (renderSub (normal, T, q, [] { return 512; }).main, renderSub (normal, T, z, [] { return 512; }).main), "accent filter: a note below the accent velocity is bit-identical for any amount");
            auto l = q; l.voiceMode = 2; l.glideSec = 0.05f;
            const std::vector<Ev> ev = { { 0, { 0x90, 45, 100 } }, { 8000, { 0x90, 52, 120 } }, { 16000, { 0x90, 57, 100 } }, { 26000, { 0x80, 57, 0 } } };
            const auto ref = renderSub (ev, 36000, l, [] { return 512; });
            bool ok = true; for (int bs : { 1, 17, 480, 4096 }) ok &= same (ref.main, renderSub (ev, 36000, l, [bs] { return bs; }).main);
            check (ok, "accent filter (legato, accent in the middle of a held phrase): bit-identical for block sizes 1..4096");
        }
        // LFO tempo sync: Hz from the host tempo
        {
            const float a = wts::lfoHzFor (4, 1.7f, 120.0), b = wts::lfoHzFor (7, 1.7f, 140.0), c = wts::lfoHzFor (0, 1.7f, 140.0);
            std::snprintf (m, sizeof m, "LFO sync: 1/4 at 120 BPM = %.3f Hz (2), 1 bar at 140 BPM = %.3f Hz (0.583), free = %.2f Hz", a, b, c);
            check (std::abs (a - 2.0f) < 1e-5f && std::abs (b - 140.0f / 60.0f / 4.0f) < 1e-5f && c == 1.7f, m);
        }
    }

    std::puts ("effects (stage 2; unheard): distortion with 2x oversampling, echo");
    {
        char m[220];
        // latency: an impulse at drive 0 comes out latencySamples() later, for every mode (2x path is padded to the 4x latency)
        for (int mode : { 0, 1, 2 })
        {
            wts::Distortion d; d.prepare (sr);
            std::vector<float> x (2048, 0.0f); x[600] = 1.0f;
            d.process (x.data(), (int) x.size(), 0.0f, mode);
            int pk = 0; for (int i = 0; i < (int) x.size(); ++i) if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) pk])) pk = i;
            std::snprintf (m, sizeof m, "distortion mode %d latency: impulse peak %d samples late, reported %.1f (2x path alone %.1f)", mode, pk - 600, d.latencySamples(), d.latencySamples2x());
            check (std::abs ((pk - 600) - d.latencySamples()) <= 1.0f && d.latencySamples() > 0.0f, m);
        }
        // aliasing: hard clipping a 5 kHz sine at full drive; 2x oversampling must cut the inharmonic content
        auto aliasOf = [&] (int os, int mode)
        {
            const int N = 32768; wts::Distortion d; d.prepare (sr);
            std::vector<float> x ((size_t) (N + 4096));
            const double f0 = 5000.0 * 0.999;       // not exactly bin-centred on purpose
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.9 * std::sin (6.283185307179586 * f0 * (double) i / sr));
            for (size_t i = 0; i < x.size(); i += 400) d.process (x.data() + i, (int) std::min<size_t> (400, x.size() - i), 1.0f, mode, os);
            std::vector<float> fd ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            for (int i = 0; i < N; ++i) fd[(size_t) i] = x[(size_t) (4096 + i)];
            w.multiplyWithWindowingTable (fd.data(), (size_t) N);
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (fd.data());
            const double binHz = sr / N; std::vector<char> isNearBin ((size_t) N / 2, 0);
            for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) isNearBin[(size_t) j] = 1; }
            double fund = 0, rest = 0;
            for (int j = 1; j < N / 2; ++j) { const double pw = (double) fd[(size_t) j] * fd[(size_t) j]; if (isNearBin[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; } else rest = std::max (rest, pw); }
            return 10.0 * std::log10 (rest / fund + 1e-30);
        };
        for (int mode : { 0, 1, 2 })
        {
            const double a = aliasOf (2, mode), b = aliasOf (1, mode), c4 = aliasOf (4, mode);
            std::snprintf (m, sizeof m, "distortion mode %d, 5 kHz sine, drive 1: worst inharmonic bin %.1f dB with 2x oversampling, %.1f dB with 4x, %.1f dB without", mode, a, c4, b);
            check (a < b - 6.0 && std::isfinite (a) && std::isfinite (c4), m);
            if (mode == 2) { std::snprintf (m, sizeof m, "fold at 4x (%.1f dB) is at least 6 dB cleaner than at 2x (%.1f dB)", c4, a); check (c4 < a - 6.0, m); }
        }
        // Paket 1: first-order ADAA (own implementation) at 2x vs plain 2x and vs 4x (Fold); same 5 kHz sine, drive 1
        auto aliasAdaa = [&] (int mode, int aa, float bias, float fb)
        {
            const int N = 32768; wts::Distortion d; d.prepare (sr); d.setCharacter (aa, bias, fb, 0.0f);
            std::vector<float> x ((size_t) (N + 4096));
            const double f0 = 5000.0 * 0.999;
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.9 * std::sin (6.283185307179586 * f0 * (double) i / sr));
            for (size_t i = 0; i < x.size(); i += 400) d.process (x.data() + i, (int) std::min<size_t> (400, x.size() - i), 1.0f, mode, 0);
            std::vector<float> fd ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            for (int i = 0; i < N; ++i) fd[(size_t) i] = x[(size_t) (4096 + i)];
            w.multiplyWithWindowingTable (fd.data(), (size_t) N);
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (fd.data());
            const double binHz = sr / N; std::vector<char> isNearBin ((size_t) N / 2, 0);
            for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) isNearBin[(size_t) j] = 1; }
            double fund = 0, rest = 0;
            for (int j = 1; j < N / 2; ++j) { const double pw = (double) fd[(size_t) j] * fd[(size_t) j]; if (isNearBin[(size_t) j]) { if (std::abs (j * binHz - f0) < 3 * binHz) fund += pw; } else rest = std::max (rest, pw); }
            return 10.0 * std::log10 (rest / fund + 1e-30);
        };
        for (int mode : { 0, 2 })
        {
            const double plain2 = aliasOf (2, mode), adaa2 = aliasAdaa (mode, 1, 0.0f, 0.0f), os4 = aliasOf (4, mode);
            std::snprintf (m, sizeof m, "ADAA mode %d (5 kHz, drive 1): worst inharmonic bin %.1f dB with ADAA at 2x, %.1f dB plain 2x, %.1f dB plain 4x", mode, adaa2, plain2, os4);
            check (adaa2 < plain2 - 6.0 && std::isfinite (adaa2), m);
        }
        {   // bias / feedback stay finite and bounded; bias creates even harmonics without a DC offset at the output
            bool ok = true;
            for (int mode : { 0, 2 }) for (int aa : { 0, 1 })
            {
                wts::Distortion d; d.prepare (sr); d.setCharacter (aa, 1.0f, 0.8f, 1.0f); std::vector<float> x (24000);
                for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (1.5 * std::sin (0.07 * (double) i));
                d.process (x.data(), (int) x.size(), 1.0f, mode);
                for (float v : x) if (! std::isfinite (v) || std::abs (v) > 4.0f) ok = false;
            }
            check (ok, "distortion with bias 1, feedback 0.8, auto-gain 1: finite and bounded in all modes, with and without ADAA");
            wts::Distortion d; d.prepare (sr); d.setCharacter (0, 0.8f, 0.0f, 0.0f); std::vector<float> x (48000);
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (6.283185307179586 * 100.0 * (double) i / sr));
            d.process (x.data(), (int) x.size(), 0.8f, 0);
            double mean = 0, h2 = 0, h1 = 0; const int a0 = 24000, nn = 24000;
            for (int i = a0; i < a0 + nn; ++i) { mean += x[(size_t) i]; h1 += x[(size_t) i] * std::sin (6.283185307179586 * 100.0 * i / sr); h2 += x[(size_t) i] * std::sin (2 * 6.283185307179586 * 100.0 * i / sr); }
            std::snprintf (m, sizeof m, "asymmetry: 100 Hz sine, bias 0.8: 2nd harmonic %.1f dB re fundamental (symmetric would be ~ -inf), mean %.4f", 20.0 * std::log10 (std::abs (h2) / (std::abs (h1) + 1e-30) + 1e-30), mean / nn);
            check (std::abs (h2) > 0.02 * std::abs (h1) && std::abs (mean / nn) < 0.01, m);
        }
        {   // Paket 1: Cytomic dynamic smoothing vs the fixed 12 ms one-pole, on the 16-sample grid (3000 ticks/s at 48 kHz)
            const double tick = sr / 16.0; wts::DynSmooth ds; ds.setup (wts::SynthEngine::kDynBaseHz, wts::SynthEngine::kDynSens, tick);
            const double fixedCoef = 1.0 - std::exp (-16.0 / (0.012 * sr)); double fx = 0.0; ds.setState (0.0);
            double tDyn = -1, tFix = -1; const int nt = (int) (0.2 * tick);
            for (int i = 0; i < nt; ++i)
            {
                const double a = ds.next (5.0); fx += (5.0 - fx) * fixedCoef;     // 5-octave jump
                if (tDyn < 0 && a >= 4.5) tDyn = i / tick; if (tFix < 0 && fx >= 4.5) tFix = i / tick;
            }
            std::snprintf (m, sizeof m, "dynamic smoothing: 5-octave jump reaches 90 %% after %.1f ms (fixed 12 ms one-pole: %.1f ms)", tDyn * 1000.0, tFix * 1000.0);
            check (tDyn > 0 && tDyn <= 0.040, m);
            // 7-bit CC staircase over 4 octaves, 127 steps of 4.7 ms: ripple = largest deviation of the per-tick change from the ideal constant slope
            wts::DynSmooth d2; d2.setup (wts::SynthEngine::kDynBaseHz, wts::SynthEngine::kDynSens, tick); d2.setState (0.0); double f2 = 0.0, rd = 0.0, rf = 0.0, pa = 0.0, pf = 0.0;
            const int stepTicks = (int) std::lround (0.0047 * tick), total = stepTicks * 127; const double slope = 4.0 / (double) total;
            for (int i = 0; i < total; ++i)
            {
                const double in = 4.0 * (double) (i / stepTicks) / 127.0;
                const double a = d2.next (in); f2 += (in - f2) * fixedCoef;
                if (i > total / 4) { rd = std::max (rd, std::abs ((a - pa) - slope)); rf = std::max (rf, std::abs ((f2 - pf) - slope)); }
                pa = a; pf = f2;
            }
            std::snprintf (m, sizeof m, "dynamic smoothing: CC staircase ripple (per-tick change vs ideal slope) %.5f oct/tick (fixed one-pole: %.5f)", rd, rf);
            check (rd < 0.5 * rf, m);
            wts::DynSmooth d3; d3.setup (wts::SynthEngine::kDynBaseHz, wts::SynthEngine::kDynSens, tick); d3.setState (2.0); double o = 0;
            for (int i = 0; i < 6000; ++i) o = d3.next (2.0);
            check (o == 2.0, "dynamic smoothing: a constant input stays exactly constant (perfect smoothing at rest)");
        }
        // bypass at drive 0 stays finite and bounded; modes bounded at drive 1 even for hot input
        {
            bool ok = true; for (int mode : { 0, 1, 2 }) { wts::Distortion d; d.prepare (sr); std::vector<float> x (8000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (3.0 * std::sin (0.05 * (double) i)); d.process (x.data(), (int) x.size(), 1.0f, mode);
                for (float v : x) ok &= std::isfinite (v) && std::abs (v) <= 1.3f; }
            check (ok, "distortion output finite and bounded (<= 1.3) for a +-3 input at drive 1, all modes");
        }
        // block-size invariance of both effects (chunked calls must give bit-identical streams)
        {
            std::vector<float> in (30000); std::mt19937 rng (3);
            for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.6 * std::sin (0.02 * (double) i * (1.0 + 0.0001 * (double) i)) + 0.05 * (std::uniform_real_distribution<float> (-1, 1) (rng)));
            auto run = [&] (auto nextBlock)
            {
                wts::Distortion d; d.prepare (sr); wts::Echo e; e.prepare (sr);
                wts::EchoParams ep; ep.mix = 0.5f; ep.timeSec = 0.1234f; ep.feedback = 0.6f; ep.lpHz = 4000.0f; ep.hpHz = 120.0f; e.setParams (ep); e.reset(); e.setParams (ep);
                auto x = in; size_t pos = 0;
                while (pos < x.size()) { const int n = (int) std::min<size_t> ((size_t) nextBlock(), x.size() - pos); d.process (x.data() + pos, n, 0.7f, 2); e.process (x.data() + pos, n); pos += (size_t) n; }
                return x;
            };
            const auto ref = run ([] { return 512; });
            bool same = true; for (int b : { 1, 17, 64, 480, 1000, 4096 }) same &= run ([b] { return b; }) == ref;
            std::mt19937 r2 (4); same &= run ([&] { return 1 + (int) (r2() % 1500); }) == ref;
            check (same, "distortion + echo: output bit-identical for block sizes 1..4096 and random blocks");
        }
        // echo: repeat at the set time (cubic interpolation, fractional delay), decaying, stable, silent when mix = 0
        {
            wts::Echo e; e.prepare (sr);
            wts::EchoParams ep; ep.mix = 1.0f; ep.timeSec = 0.1f; ep.feedback = 0.5f; ep.lpHz = 16000.0f; ep.hpHz = 20.0f;
            e.setParams (ep); e.reset(); e.setParams (ep);
            std::vector<float> x (44100, 0.0f); x[1000] = 1.0f;
            e.process (x.data(), (int) x.size());
            auto peakNear = [&] (int c) { int best = c; for (int i = c - 40; i <= c + 40; ++i) if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) best])) best = i; return best; };
            const int p1 = peakNear (1000 + 4410), p2 = peakNear (1000 + 8820);
            std::snprintf (m, sizeof m, "echo repeats at 100 ms: first echo %d samples after the impulse (want 4410), second %d (want 8820), levels %.3f / %.3f", p1 - 1000, p2 - 1000, x[(size_t) p1], x[(size_t) p2]);
            check (std::abs (p1 - 1000 - 4410) <= 2 && std::abs (p2 - 1000 - 8820) <= 3 && std::abs (x[(size_t) p2]) < std::abs (x[(size_t) p1]) && std::abs (x[(size_t) p2]) > 0.05f * std::abs (x[(size_t) p1]), m);

            wts::Echo e2; e2.prepare (sr);
            ep.mix = 1.0f; ep.feedback = 0.95f; ep.lpHz = 500.0f; ep.hpHz = 2000.0f; ep.timeSec = 0.01f;
            e2.setParams (ep); e2.reset (); e2.setParams (ep);
            std::vector<float> y (200000, 0.0f); std::mt19937 rng (8); for (size_t i = 0; i < 20000; ++i) y[i] = std::uniform_real_distribution<float> (-1, 1) (rng);
            e2.process (y.data(), (int) y.size()); bool ok = true; float pk = 0; for (float v : y) { ok &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            std::snprintf (m, sizeof m, "echo at feedback 0.95 with extreme filters and noise input: finite, peak %.2f (< 20)", pk);
            check (ok && pk < 20.0f, m);

            wts::Echo e3; e3.prepare (sr); wts::EchoParams off; off.mix = 0.0f; e3.setParams (off); e3.reset (); e3.setParams (off);
            std::vector<float> z (5000), z0; for (size_t i = 0; i < z.size(); ++i) z[i] = (float) std::sin (0.1 * (double) i); z0 = z; e3.process (z.data(), (int) z.size());
            check (z == z0, "echo mix 0: output identical to the input (bit-exact)");
        }
    }

    std::puts ("wavetable sanity");
    {
        wts::WavetableSet ws;
        bool finite = true; float pk = 0;
        for (int f = 0; f < wts::WavetableSet::kNumFrames; ++f)
            for (int l = 0; l < wts::WavetableSet::kNumLevels; ++l)
                for (int i = 0; i < wts::WavetableSet::kFrameSize; ++i)
                {
                    const float v = ws.table (f, l)[i];
                    finite &= std::isfinite (v); pk = juce::jmax (pk, std::abs (v));
                }
        check (finite && pk <= 1.3f, "tables finite, peak <= 1.3");
        check (std::abs (ws.table (0, 0)[512] - 1.0f) < 1e-4f && std::abs (ws.table (0, 0)[0]) < 1e-4f, "sine frame exact");
        check (ws.levelForIncrement (0.0001) == 0 && ws.maxHarmonics[(size_t) ws.levelForIncrement (0.45)] == 1, "level selection range");
    }


    std::puts ("oscillator extras (Paket 2): warp, PM, sync, ring, click");
    {
        auto alias = [&] (wts::Params sp, int note, bool half)
        {
            sp.wtPos = 2.0f / 3.0f; sp.cutoffHz = 20000.0f;
            const int N = 32768;
            const auto o = render ({ { 0, { 0x90, (juce::uint8) note, 127 } } }, N + 8192, sr, sp, [] { return 480; });
            std::vector<float> fd ((size_t) N * 2, 0.0f);
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            for (int i = 0; i < N; ++i) fd[(size_t) i] = o[(size_t) (8192 + i)];
            w.multiplyWithWindowingTable (fd.data(), (size_t) N);
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (fd.data());
            const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0), binHz = sr / N;
            std::vector<char> nearB ((size_t) N / 2, 0);
            for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) for (int hh = 0; hh <= (half ? 1 : 0); ++hh) { const int c = (int) std::lround ((k - 0.5 * hh) * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) nearB[(size_t) j] = 1; }   // half: partials of a 2-cycle period (sync x1.5) sit on multiples of f0/2
            double top = 0, rest = 0;
            for (int j = 1; j < N / 2; ++j) { const double pw = (double) fd[(size_t) j] * fd[(size_t) j]; if (nearB[(size_t) j]) top = std::max (top, pw); else rest = std::max (rest, pw); }
            return 10.0 * std::log10 (rest / top + 1e-30);
        };
        struct Case { const char* name; wts::Params p; double limit; bool half = false; };
        std::vector<Case> cases;
        { wts::Params q; q.warpAmt = 1.0f; cases.push_back ({ "phase warp 1.0", q, -50.0 }); }
        { wts::Params q; q.pmDepth = 1.0f; q.pmRatio = 0; cases.push_back ({ "PM 1:1 depth 1", q, -80.0 }); }
        { wts::Params q; q.pmDepth = 0.6f; q.pmRatio = 1; cases.push_back ({ "PM 2:1 depth 0.6", q, -60.0 }); }
        { wts::Params q; q.syncRatio = 2.0f; cases.push_back ({ "hard sync x2", q, -80.0 }); }
        { wts::Params q; q.syncRatio = 1.5f; cases.push_back ({ "hard sync x1.5", q, -54.0, true }); }
        { wts::Params q; q.syncRatio = 3.0f; cases.push_back ({ "hard sync x3", q, -80.0 }); }
        { wts::Params q; q.ringMix = 1.0f; q.ringRatio = 2; cases.push_back ({ "ring mod x2", q, -80.0 }); }
        for (auto& c : cases)
        {
            double worst = -300;
            std::string per;
            for (int note : { 36, 48, 60, 72, 84 }) { const double a = alias (c.p, note, c.half); if (note <= 60) worst = std::max (worst, a); per += " " + std::to_string ((int) std::lround (a)); }
            std::printf ("  [info] %s per note 36/48/60/72/84 (dB):%s\n", c.name, per.c_str());
            char m[160]; std::snprintf (m, sizeof m, "%s: worst inharmonic bin %.1f dB re strongest partial, notes 36..60 (< %.0f; C5 and above: info line)", c.name, worst, c.limit);
            check (worst < c.limit, m);
        }
        {   // 2x oversampling is a real switch: with it off the old (worse) numbers come back, with it on the extras are cleaner; extras off: osc_os changes nothing
            wts::Params w; w.warpAmt = 1.0f; wts::Params wOff = w; wOff.oscOs = false;
            const double on = alias (w, 60, false), offv = alias (wOff, 60, false);
            char m[160]; std::snprintf (m, sizeof m, "oscillator 2x oversampling: warp 1.0 at C4 %.1f dB on vs %.1f dB off (at least 5 dB better)", on, offv);
            check (on < offv - 5.0, m);
            wts::Params n1; wts::Params n0 = n1; n0.oscOs = false;
            const std::vector<Ev> e0 { { 0, { 0x90, 55, 100 } } };
            check (render (e0, 6000, sr, n1, [] { return 480; }) == render (e0, 6000, sr, n0, [] { return 480; }), "extras off: osc_os on/off is bit-identical");
        }
        wts::Params base; wts::Params off = base;                      // defaults of every extra: bit-identical to the plain oscillator
        const std::vector<Ev> e1 { { 0, { 0x90, 50, 100 } } };
        check (render (e1, 4000, sr, off, [] { return 512; }) == render (e1, 4000, sr, base, [] { return 512; }), "extras at their defaults: unchanged output");
        // block invariance with everything on (unison too), random blocks
        wts::Params all; all.unison = 5; all.detuneCents = 20.0f; all.warpAmt = 0.5f; all.pmDepth = 0.4f; all.pmRatio = 2; all.syncRatio = 1.7f; all.ringMix = 0.5f; all.ringRatio = 1;
        all.clickLevel = 0.5f; all.clickMs = 15.0f; all.clickPink = true;
        const std::vector<Ev> e2 { { 10, { 0x90, 45, 110 } }, { 2500, { 0x90, 52, 100 } }, { 6000, { 0x80, 45, 0 } } };
        const auto r0 = render (e2, 9000, sr, all, [] { return 100000; });
        bool same = allFinite (r0);
        for (int bs : { 1, 17, 64, 512 }) same &= (render (e2, 9000, sr, all, [bs] { return bs; }) == r0);
        { std::mt19937 rg (77); same &= (render (e2, 9000, sr, all, [&] { return 1 + (int) (rg() % 600); }) == r0); }
        check (same, "all extras on with unison 5: finite and bit-identical at block sizes 1/17/64/512/random");
        // click: only the first clickMs differ, afterwards the output is unchanged
        wts::Params ck; ck.clickLevel = 1.0f; ck.clickMs = 10.0f; wts::Params nc;
        const auto a = render (e1, 8000, sr, ck, [] { return 512; }), b = render (e1, 8000, sr, nc, [] { return 512; });
        double dEarly = 0, dLate = 0;
        for (int i = 0; i < 400; ++i) dEarly += std::abs (a[(size_t) i] - b[(size_t) i]);
        for (int i = 600; i < 8000; ++i) dLate = std::max (dLate, (double) std::abs (a[(size_t) i] - b[(size_t) i]));   // max: only the DC blocker's tail of the burst may remain
        char m[128]; std::snprintf (m, sizeof m, "noise click: differs within the burst (%.2f), after 10 ms only the DC-blocker tail remains (max %.5f, < 0.002)", dEarly, dLate);
        check (dEarly > 0.5 && dLate < 0.002, m);
    }

    std::puts ("unison character (Paket 2)");
    {
        const std::vector<Ev> e1 { { 0, { 0x90, 40, 110 } } };
        wts::Params base; base.unison = 5; base.detuneCents = 20.0f; wts::Params same = base;
        check (render (e1, 6000, sr, base, [] { return 512; }) == render (e1, 6000, sr, same, [] { return 512; }), "unison character at defaults: unchanged");
        wts::Params ch = base; ch.uniShape = 0.7f; ch.uniRandPhase = true; ch.uniWtSpread = 0.6f; ch.driftCents = 4.0f; ch.varAmt = 1.0f;
        const auto r0 = render (e1, 12000, sr, ch, [] { return 100000; });
        bool same2 = allFinite (r0);
        for (int bs : { 1, 17, 64, 512 }) same2 &= (render (e1, 12000, sr, ch, [bs] { return bs; }) == r0);
        { std::mt19937 rg (5); same2 &= (render (e1, 12000, sr, ch, [&] { return 1 + (int) (rg() % 600); }) == r0); }
        check (same2, "unison character all on: finite, bit-identical at block sizes 1/17/64/512/random");
        // two notes of the same pitch must differ in start phase / drift when random phase is on, and be reproducible per run
        const std::vector<Ev> e2 { { 0, { 0x90, 40, 110 } }, { 9000, { 0x80, 40, 0 } }, { 9500, { 0x90, 40, 110 } } };
        wts::Params rp = base; rp.uniRandPhase = true; rp.amp.release = 0.01f;
        const auto o = render (e2, 20000, sr, rp, [] { return 512; });
        double d = 0; for (int i = 0; i < 4000; ++i) d += std::abs (o[(size_t) (200 + i)] - o[(size_t) (9700 + i)]);
        check (d > 1.0, "random start phase: the same note played twice does not start identically");
        // drift: spectrum of the unison stays inside the detune window plus drift; level stays steady
        wts::Params dr = base; dr.driftCents = 6.0f; dr.detuneCents = 0.0f; Rig rg (dr, sr); rg.block (512, { { 0, { 0x90, 40, 110 } } }); rg.run (44100 * 2);
        double lo = 1e9, hi2 = 0; for (size_t i = 20000; i + 4410 < rg.out.size(); i += 4410) { const double r = rg.rms (i, i + 4410); lo = std::min (lo, r); hi2 = std::max (hi2, r); }
        char m[128]; std::snprintf (m, sizeof m, "pitch drift 6 ct on 5 unison voices: level over time within %.2f dB", 20.0 * std::log10 (hi2 / lo));
        check (20.0 * std::log10 (hi2 / lo) < 6.0, m);
    }

    std::puts ("second filter (Paket 2)");
    {
        // slope: gain of a sine at 4x the cutoff, res 0
        auto gainDb = [&] (wts::Filter2::Type t, double hz, double res, double fx, double drive = 0.0)
        {
            wts::Filter2 f; f.setCoefficients (hz, res, drive, 48000.0); double ph = 0, a = 0;
            for (int n = 0; n < 96000; ++n) { const double x = 0.02 * std::sin (ph); ph += 6.283185307179586 * fx / 48000.0; const float y = f.process (t, (float) x); if (n > 80000) a = std::max (a, (double) std::abs (y)); }
            return 20.0 * std::log10 (a / 0.02 + 1e-12);
        };
        const double l4 = gainDb (wts::Filter2::Ladder, 1000, 0.0, 4000), s4 = gainDb (wts::Filter2::SallenKey, 1000, 0.0, 4000);
        char m[160]; std::snprintf (m, sizeof m, "gain at 4x cutoff: ladder %.1f dB (two octaves above: about -48 dB for 24 dB/oct, -24 dB for 12 dB/oct), Sallen-Key %.1f dB", l4, s4);
        check (l4 < -40.0 && l4 > -58.0 && s4 < -18.0 && s4 > -30.0, m);
        const double lr0 = gainDb (wts::Filter2::Ladder, 1000, 0.0, 120), lr9 = gainDb (wts::Filter2::Ladder, 1000, 0.9, 120), sr0 = gainDb (wts::Filter2::SallenKey, 1000, 0.0, 120), sr9 = gainDb (wts::Filter2::SallenKey, 1000, 0.9, 120);
        std::snprintf (m, sizeof m, "passband level with resonance 0.9 vs 0: ladder %+.1f dB (loses level), Sallen-Key %+.1f dB (keeps it)", lr9 - lr0, sr9 - sr0);
        check (lr9 - lr0 < -6.0 && std::abs (sr9 - sr0) < 2.0, m);
        // bounded and finite at extremes, noise input, all cutoffs
        bool ok = true; std::mt19937 rg (9);
        for (auto t : { wts::Filter2::Ladder, wts::Filter2::SallenKey })
            for (double hz : { 20.0, 500.0, 5000.0, 20000.0 }) for (double res : { 0.0, 0.7, 1.0 }) for (double dr : { 0.0, 1.0 })
            {
                wts::Filter2 f; f.setCoefficients (hz, res, dr, 48000.0);
                for (int n = 0; n < 20000; ++n) { const float y = f.process (t, ((float) (rg() % 20001) / 10000.0f - 1.0f)); ok &= std::isfinite (y) && std::abs (y) < 3.0f; }
            }
        check (ok, "both filters finite and bounded (< 3) with noise input at all cutoffs, resonances 0..1 and drive 0..1");
        // through the engine: bounded, block invariant, accent memory raises brightness for repeated accents
        wts::Params fp; fp.f2Type = 1; fp.f2Hz = 400.0f; fp.f2Res = 0.8f; fp.f2Drive = 0.5f; fp.f2EnvOct = 2.0f; fp.f2Key = 0.5f; fp.unison = 3; fp.stereoSpread = 0.6f; fp.detuneCents = 15.0f;
        const std::vector<Ev> e1 { { 0, { 0x90, 40, 110 } }, { 3000, { 0x80, 40, 0 } }, { 5000, { 0x90, 52, 90 } } };
        const auto r0 = render (e1, 12000, sr, fp, [] { return 100000; });
        bool inv = allFinite (r0);
        for (int bs : { 1, 17, 64, 512 }) inv &= (render (e1, 12000, sr, fp, [bs] { return bs; }) == r0);
        { std::mt19937 q (3); inv &= (render (e1, 12000, sr, fp, [&] { return 1 + (int) (q() % 600); }) == r0); }
        check (inv, "filter 2 in the voice (ladder, unison 3, stereo): finite and bit-identical at block sizes 1/17/64/512/random");
        fp.f2Type = 2; check (allFinite (render (e1, 12000, sr, fp, [] { return 512; })), "filter 2 Sallen-Key in the voice: finite");
        wts::Params am; am.f2Type = 1; am.f2Hz = 150.0f; am.f2Res = 0.2f; am.f2AccMem = 1.0f; am.cutoffHz = 20000.0f; am.amp.release = 0.02f; am.amp.sustain = 1.0f;
        auto energy = [&] (float amt, int notes)
        {
            wts::Params q = am; q.f2AccMem = amt;
            std::vector<Ev> ev; for (int i = 0; i < notes; ++i) { ev.push_back ({ i * 5000, { 0x90, 52, 120 } }); ev.push_back ({ i * 5000 + 4000, { 0x80, 52, 0 } }); }
            const auto o = render (ev, notes * 5000, sr, q, [] { return 512; });
            double s2 = 0; for (size_t i = (size_t) (notes - 1) * 5000 + 1; i < (size_t) (notes - 1) * 5000 + 4000; ++i) { const double d = (double) o[i] - o[i - 1]; s2 += d * d; }   // first difference: weights the upper partials (brightness)
            return 10.0 * std::log10 (s2 / 4000.0 + 1e-20);
        };
        const double e0 = energy (0.0f, 4), e0s = energy (0.0f, 1), e1b = energy (1.0f, 4), e1s = energy (1.0f, 1);
        std::snprintf (m, sizeof m, "accent memory: 4th accent in a row %.1f dB brighter/louder than the 1st (without memory: %.1f dB)", e1b - e1s, e0 - e0s);
        check (e1b - e1s > 1.0 && std::abs (e0 - e0s) < 0.3, m);
    }

    std::puts ("wavetable generator (Paket 2)");
    {
        using namespace wts::wtgen;
        bool det = true, fin = true, rmsOk = true, noDc = true, gainOk = true;
        double tableGainOf = 1.0;
        double worstJump = 0.0, worstRmsSpread = 0.0, worstHigh = -300.0;
        int worstJumpIdx = -1;
        for (int ti = 0; ti < kNumTables; ++ti)
        {
            std::vector<float> a, b; generate (ti, kDefaultSeed, a); generate (ti, kDefaultSeed, b);
            det &= (a == b);
            {   // statistics on what the oscillator really reads: level 0 of the built set (one sigma), not on the raw generator frames
                wts::WavetableSet w0 (false); w0.buildFromFrames (a.data(), kFrames);
                tableGainOf = w0.tableGain;    // Teil E: one gain per table (+-6 dB) sits on top of the frames; the 0.98 guard is checked on the gain-free frame
                for (int f = 0; f < kFrames; ++f) std::copy (w0.table (f, 0), w0.table (f, 0) + kFrameLen, a.begin() + (long) f * kFrameLen);
            }
            double rmin = 1e9, rmax = 0;
            gainOk &= tableGainOf >= 0.5 - 1e-6 && tableGainOf <= 2.0 + 1e-6;
            for (int f = 0; f < kFrames; ++f)
            {
                double s2 = 0, dc = 0, pk = 0;
                for (int n = 0; n < kFrameLen; ++n) { const double v = a[(size_t) f * kFrameLen + (size_t) n]; fin &= std::isfinite (v); s2 += v * v; dc += v; pk = std::max (pk, std::abs (v)); }
                const double rms = std::sqrt (s2 / kFrameLen);
                rmin = std::min (rmin, rms); rmax = std::max (rmax, rms);
                noDc &= std::abs (dc / kFrameLen) < 1e-5; rmsOk &= pk / tableGainOf <= 0.9801;
                if (f > 0)    // neighbouring frames: relative change (should be a gentle sweep)
                {
                    double d2 = 0; for (int n = 0; n < kFrameLen; ++n) { const double d = a[(size_t) f * kFrameLen + (size_t) n] - a[(size_t) (f - 1) * kFrameLen + (size_t) n]; d2 += d * d; }
                    const double j = std::sqrt (d2 / kFrameLen) / std::max (rms, 1e-9);
                    if (j > worstJump) { worstJump = j; worstJumpIdx = ti; }
                }
                // spectrum above harmonic 1023 cannot exist (frame length); check energy >= 900th harmonic stays tiny (sigma window)
                std::vector<std::complex<double>> sp ((size_t) kFrameLen);
                for (int n = 0; n < kFrameLen; ++n) sp[(size_t) n] = { (double) a[(size_t) f * kFrameLen + (size_t) n], 0.0 };
                wts::fft (sp, false);
                double hi = 0, all = 0; for (int h = 1; h < 1024; ++h) { const double m = std::norm (sp[(size_t) h]); all += m; if (h > 900) hi += m; }
                worstHigh = std::max (worstHigh, all > 0 ? 10.0 * std::log10 (hi / all + 1e-30) : -300.0);
            }
            worstRmsSpread = std::max (worstRmsSpread, 20.0 * std::log10 (rmax / std::max (rmin, 1e-9)));
        }
        char m[200];
        check (det, "generator is deterministic (same index and seed, identical frames)");
        check (fin && noDc, "all frames finite and DC-free");
        check (rmsOk, "peak <= 0.98 in every frame (before the per-table gain)");
        check (gainOk, "per-table gain within +-6 dB (Teil E)");
        std::snprintf (m, sizeof m, "frame RMS spread within a table <= 9 dB (worst %.2f dB; the 0.98 peak guard lowers peaky frames: bright tilt, narrow pulses)", worstRmsSpread);
        check (worstRmsSpread <= 9.0, m);
        std::printf ("  [info] largest neighbour-frame change %.2f x RMS (table %d), energy above harmonic 900: %.1f dB\n", worstJump, worstJumpIdx, worstHigh);
        std::vector<float> seedA, seedB; generate (20, kDefaultSeed, seedA); generate (20, kDefaultSeed + 1, seedB);
        check (seedA != seedB, "a different seed gives a different morph table");

        // mip build: all levels finite, level 0 close to the base frame, higher levels band-limited, fundamental-free copy has no partial 1
        wts::WavetableSet ws (false);
        std::vector<float> fr; generate (14, kDefaultSeed, fr);
        ws.buildFromFrames (fr.data(), kFrames);
        check (ws.numFrames == kFrames, "generated set has 32 frames");
        double e0 = 0, ref = 0; bool mipFin = true, bandOk = true;
        for (int n = 0; n < kFrameLen; ++n) { const double d = ws.table (10, 0)[n] - fr[(size_t) 10 * kFrameLen + (size_t) n]; e0 += d * d; ref += (double) fr[(size_t) 10 * kFrameLen + (size_t) n] * fr[(size_t) 10 * kFrameLen + (size_t) n]; }
        for (int f = 0; f < kFrames; ++f)
            for (int l = 0; l < wts::WavetableSet::kNumLevels; ++l)
            {
                std::vector<std::complex<double>> sp ((size_t) kFrameLen);
                for (int n = 0; n < kFrameLen; ++n) { const float v = ws.table (f, l)[n]; mipFin &= std::isfinite (v); sp[(size_t) n] = { (double) v, 0.0 }; }
                if (f != 12) continue;
                wts::fft (sp, false);
                const int H = ws.maxHarmonics[(size_t) l]; double inb = 0, out = 0;
                for (int h = 1; h < 1024; ++h) { const double mm = std::norm (sp[(size_t) h]); (h <= H ? inb : out) += mm; }
                bandOk &= (out <= inb * 1e-9 + 1e-20);
            }
        std::snprintf (m, sizeof m, "mip level 0 reproduces the base frame (error %.1f dB re frame)", 10.0 * std::log10 (e0 / ref + 1e-30));
        check (e0 / ref < 1e-3, m);
        check (mipFin, "all mip levels finite");
        check (bandOk, "every mip level contains no harmonics above its limit");
        {   // Lanczos sigma exactly once (Neon review 1.A.3): generated level 0 = frame * sinc(h/1025); classic saw/square level 0 carry the same window
            auto harm = [] (const float* x) { std::vector<std::complex<double>> a ((size_t) kFrameLen); for (int n = 0; n < kFrameLen; ++n) a[(size_t) n] = { (double) x[n], 0.0 }; wts::fft (a, false); return a; };
            auto sinc = [] (double h, double d) { const double x = h / d; return std::sin (3.14159265358979323846 * x) / (3.14159265358979323846 * x); };
            int ti = 0; std::vector<float> fb;
            for (; ti < kNumTables; ++ti) { generate (ti, kDefaultSeed, fb); const auto a = harm (fb.data() + 16 * kFrameLen); double hi = 0; for (int h = 700; h < 1000; ++h) hi += std::abs (a[(size_t) h]); if (hi > 1e-3 * std::abs (a[1])) break; }
            wts::WavetableSet gs (false); gs.buildFromFrames (fb.data(), kFrames);
            const auto af = harm (fb.data() + 16 * kFrameLen), at = harm (gs.table (16, 0));
            double worst = 0; for (int h : { 100, 300, 500, 700, 900 }) worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (at[(size_t) h]) / std::abs (af[(size_t) h]) / sinc (h, 1024.0))));
            std::snprintf (m, sizeof m, "generated table %d: level 0 = frame x sinc(h/1024) once (worst deviation %.3f dB)", ti, worst);
            check (worst < 0.05, m);
            wts::WavetableSet cl (true); const auto sw = harm (cl.table (2, 0)); double wc = 0;
            for (int h : { 100, 300, 500, 700, 900 }) wc = std::max (wc, std::abs (20.0 * std::log10 (std::abs (sw[(size_t) h]) / std::abs (sw[1]) * h / sinc (h, 1025.0))));
            std::snprintf (m, sizeof m, "classic saw level 0 = 1/h x sinc(h/1025) (worst deviation %.3f dB)", wc);
            check (wc < 0.05, m);
            float pk = 0; for (int n = 0; n < kFrameLen; ++n) pk = std::max (pk, std::abs (cl.table (2, 0)[n]));
            check (pk < 0.9, "classic saw has no Gibbs overshoot above the ramp height after the sigma");
        }
        // fundamental removal copy
        std::vector<std::complex<double>> sp ((size_t) kFrameLen);
        for (int n = 0; n < kFrameLen; ++n) sp[(size_t) n] = { (double) ws.table (12, 0, true)[n], 0.0 };
        wts::fft (sp, false);
        check (std::abs (sp[1]) < 1e-3 && std::abs (sp[2]) > 1e-2, "no-fundamental copy has partial 1 removed (partial 2 intact)");
    }

    std::puts ("modulation matrix (Paket 3)");
    {
        char m[200];
        auto slotP = [] (int src, int dst, float depth, int via = 0) { wts::Params q; q.wtPos = 0.5f; q.cutoffHz = 2500.0f; q.amp.sustain = 1.0f; q.amp.release = 0.05f; q.unison = 3; q.detuneCents = 12.0f; q.stereoSpread = 0.5f;
                                                                          q.subLevel = 0.3f; q.warpAmt = 0.2f; q.pmDepth = 0.2f; q.pmRatio = 0; q.f2Type = 1; q.f2Hz = 2000.0f; q.clickLevel = 0.2f;
                                                                          q.slots[0] = { src, dst, via, depth }; return q; };
        const std::vector<Ev> evs { { 0, { 0x90, 40, 70 } }, { 1500, { 0xB0, 1, 100 } }, { 3000, { 0x90, 55, 120 } }, { 6000, { 0x80, 40, 0 } }, { 8000, { 0x80, 55, 0 } }, { 9000, { 0x90, 64, 30 } } };
        const int T = 14000;
        // neutral: a routed slot with depth 0, or an unused source/target pair, changes nothing (bit-identical)
        const auto base = render (evs, T, sr, slotP (0, 0, 0.0f), [] { return 512; });
        bool neutral = (render (evs, T, sr, slotP (3, 7, 0.0f), [] { return 512; }) == base) && (render (evs, T, sr, slotP (0, 7, 1.0f), [] { return 512; }) == base) && (render (evs, T, sr, slotP (3, 0, 1.0f), [] { return 512; }) == base);
        check (neutral, "slot with depth 0 / source off / target off: output bit-identical to the unmodulated render");
        static const char* tn[] { "", "pitch", "wt position", "warp/pm", "unison detune", "sub level", "click level", "cutoff", "resonance", "pre-drive", "dist drive", "echo send", "lfo1 rate" };
        static const char* sn[] { "", "filter env", "mod env", "lfo 1", "lfo 2", "velocity", "key", "random", "mod wheel", "grit", "motion" };
        for (int dst = 1; dst <= 9; ++dst)
        {
            bool inv = true, fin = true, differs = false;
            for (int src = 1; src <= 10; ++src)
            {
                auto q = slotP (src, dst, 0.8f); q.lfo1Retrig = (src % 2 == 0); q.macroGrit = 0.7f; q.macroMotion = 0.6f; q.lfo2Hz = 3.0f; q.lfoHz = 5.0f; q.menvDecayMs = 150.0f; q.filterEnvOct = 2.0f;
                const auto r0 = render (evs, T, sr, q, [] { return 100000; });
                fin &= allFinite (r0);
                differs |= (r0 != base);
                for (int bs : { 1, 17, 64, 512 }) inv &= (render (evs, T, sr, q, [bs] { return bs; }) == r0);
                std::mt19937 rr (7 + src + dst * 31); inv &= (render (evs, T, sr, q, [&] { return 1 + (int) (rr() % 600); }) == r0);
            }
            std::snprintf (m, sizeof m, "target %s with all 10 sources: finite, bounded, bit-identical at block sizes 1/17/64/512/random%s", tn[dst], differs ? "" : " [NO EFFECT]");
            check (inv && fin && differs, m);
        }
        // direction checks
        auto zc = [&] (const std::vector<float>& o, size_t a, size_t b) { int c = 0; for (size_t i = a + 1; i < b; ++i) c += (o[i - 1] < 0.0f && o[i] >= 0.0f); return c * sr / (double) (b - a); };
        auto bright = [&] (const std::vector<float>& o, size_t a, size_t b) { double d2 = 0, s2 = 1e-20; for (size_t i = a + 1; i < b; ++i) { const double d = (double) o[i] - o[i - 1]; d2 += d * d; s2 += (double) o[i] * o[i]; } return 10.0 * std::log10 (d2 / s2 + 1e-20); };
        {   // mod envelope -> pitch: sine at C3 (130.8 Hz), +12 semitones at the start, falling back to the note
            wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.amp.sustain = 1.0f; q.modEnvPitch = 12.0f; q.menvAttackMs = 0.5f; q.menvDecayMs = 300.0f;
            const auto o = render ({ { 0, { 0x90, 48, 100 } } }, 30000, sr, q, [] { return 512; });
            const double f0 = zc (o, 300, 1500), f1 = zc (o, 24000, 30000);
            std::snprintf (m, sizeof m, "mod env > pitch +12 st: %.0f Hz early, %.0f Hz late (note 130.8 Hz)", f0, f1);
            check (f0 > 160.0 && std::abs (f1 - 130.8) < 8.0, m);   // zero-crossing count over 1200 samples: resolution about +-37 Hz
        }
        {   // velocity > cutoff, key > cutoff, mod wheel (CC1) > cutoff via a slot
            wts::Params q; q.wtPos = 0.667f; q.cutoffHz = 700.0f; q.amp.sustain = 1.0f; q.filterEnvOct = 0.0f; q.modVelCut = 3.0f;
            const auto lo = render ({ { 0, { 0x90, 48, 20 } } }, 9000, sr, q, [] { return 512; }), hi = render ({ { 0, { 0x90, 48, 127 } } }, 9000, sr, q, [] { return 512; });
            std::snprintf (m, sizeof m, "velocity > cutoff +3 oct: brightness %.1f dB (v20) vs %.1f dB (v127)", bright (lo, 3000, 9000), bright (hi, 3000, 9000));
            check (bright (hi, 3000, 9000) > bright (lo, 3000, 9000) + 3.0, m);
            wts::Params k = q; k.modVelCut = 0.0f; k.modKeyCut = 3.0f;
            const auto kl = render ({ { 0, { 0x90, 24, 100 } } }, 9000, sr, k, [] { return 512; }), kh = render ({ { 0, { 0x90, 72, 100 } } }, 9000, sr, k, [] { return 512; });
            wts::Params k0 = k; k0.modKeyCut = 0.0f;
            const auto kl0 = render ({ { 0, { 0x90, 24, 100 } } }, 9000, sr, k0, [] { return 512; }), kh0 = render ({ { 0, { 0x90, 72, 100 } } }, 9000, sr, k0, [] { return 512; });
            std::snprintf (m, sizeof m, "key > cutoff +3 oct: low key %+.1f dB, high key %+.1f dB brightness change", bright (kl, 3000, 9000) - bright (kl0, 3000, 9000), bright (kh, 3000, 9000) - bright (kh0, 3000, 9000));
            check (bright (kh, 3000, 9000) - bright (kh0, 3000, 9000) > bright (kl, 3000, 9000) - bright (kl0, 3000, 9000) + 1.0, m);
            wts::Params w = q; w.modVelCut = 0.0f; w.slots[0] = { 8, 7, 0, 0.75f };
            const auto w0 = render ({ { 0, { 0x90, 48, 100 } } }, 9000, sr, w, [] { return 512; }), w1 = render ({ { 0, { 0x90, 48, 100 } }, { 100, { 0xB0, 1, 127 } } }, 9000, sr, w, [] { return 512; });
            std::snprintf (m, sizeof m, "mod wheel (CC1) > cutoff: brightness %.1f dB (wheel 0) vs %.1f dB (wheel 127)", bright (w0, 3000, 9000), bright (w1, 3000, 9000));
            check (bright (w1, 3000, 9000) > bright (w0, 3000, 9000) + 3.0, m);
            std::vector<Ev> wev { { 0, { 0x90, 48, 100 } }, { 50, { 0xB0, 1, 127 } } };
            wts::Params wq = w; bool ok = true; const auto wr = render (wev, 9000, sr, wq, [] { return 100000; });
            for (int bs : { 1, 17, 64, 512 }) ok &= (render (wev, 9000, sr, wq, [bs] { return bs; }) == wr);
            check (ok, "mod wheel automation mid-note: bit-identical at block sizes 1/17/64/512");
        }
        {   // LFO 1 retrigger: two notes at different times start their LFO at the same phase (identical modulation shape) only with retrigger
            wts::Params q; q.wtPos = 0.667f; q.cutoffHz = 600.0f; q.amp.sustain = 1.0f; q.lfoHz = 4.0f; q.lfoShape = 0; q.modLfo1Cut = 3.0f; q.lfo1Retrig = true; q.amp.release = 0.01f;
            const auto a = render ({ { 0, { 0x90, 48, 100 } }, { 8000, { 0x80, 48, 0 } }, { 9100, { 0x90, 48, 100 } } }, 20000, sr, q, [] { return 512; });
            double d = 0; for (int i = 2000; i < 6000; ++i) d = std::max (d, (double) std::abs (a[(size_t) i] - a[(size_t) (i + 9100)]));
            q.lfo1Retrig = false;
            const auto b = render ({ { 0, { 0x90, 48, 100 } }, { 8000, { 0x80, 48, 0 } }, { 9100, { 0x90, 48, 100 } } }, 20000, sr, q, [] { return 512; });
            double d2 = 0; for (int i = 2000; i < 6000; ++i) d2 = std::max (d2, (double) std::abs (b[(size_t) i] - b[(size_t) (i + 9100)]));
            std::snprintf (m, sizeof m, "LFO 1 key retrigger: repeated note identical to the first (max diff %.4f) with retrigger, %.4f free-running", d, d2);
            check (d < 0.02 && d2 > 0.05, m);
        }
        {   // random per note: different notes of the same pitch get different values; LFO 2 moves
            wts::Params q = slotP (7, 7, 1.0f); q.cutoffHz = 700.0f; q.unison = 1;
            std::vector<Ev> e2; for (int i = 0; i < 4; ++i) { e2.push_back ({ i * 3000, { 0x90, 48, 100 } }); e2.push_back ({ i * 3000 + 2500, { 0x80, 48, 0 } }); }
            const auto r = render (e2, 12000, sr, q, [] { return 512; });
            double br[4]; for (int i = 0; i < 4; ++i) br[i] = bright (r, (size_t) (i * 3000 + 1000), (size_t) (i * 3000 + 2500));
            const double spread = *std::max_element (br, br + 4) - *std::min_element (br, br + 4);
            std::snprintf (m, sizeof m, "random per note > cutoff: brightness differs between four equal notes (spread %.1f dB)", spread);
            check (spread > 2.0, m);
            auto q2 = slotP (4, 7, 1.0f); q2.lfo2Hz = 6.0f; q2.cutoffHz = 700.0f; q2.unison = 1;
            const auto l2 = render ({ { 0, { 0x90, 48, 100 } } }, 40000, sr, q2, [] { return 512; });
            double mn = 1e9, mx = -1e9; for (int i = 0; i < 6; ++i) { const double b = bright (l2, (size_t) (3000 + i * 6000), (size_t) (8000 + i * 6000)); mn = std::min (mn, b); mx = std::max (mx, b); }
            std::snprintf (m, sizeof m, "LFO 2 (smooth random) > cutoff: brightness varies over time (%.1f dB range)", mx - mn);
            check (mx - mn > 2.0, m);
        }
        {   // global targets: engine hands per-sample buffers to the effects; they must be block-size independent and respond to the slot
            auto run = [&] (int bs, int dst, int src, float depth, std::vector<float>& d, std::vector<float>& em, std::vector<float>& ef)
            {
                wts::SynthEngine eng; auto q = slotP (src, dst, depth); q.macroGrit = 0.8f; q.lfo2Hz = 5.0f; eng.setParams (q); eng.prepare (sr);
                const int total = 9000; juce::AudioBuffer<float> buf (2, total); juce::MidiBuffer mb; std::vector<float> a ((size_t) total), b ((size_t) total), c ((size_t) total);
                int done = 0;
                while (done < total)
                {
                    const int n = std::min (bs, total - done); buf.clear(); mb.clear();
                    for (auto& e : evs) if (e.t >= done && e.t < done + n) mb.addEvent (e.b, 3, e.t - done);
                    wts::SynthEngine::FxModOut fx { a.data() + done, b.data() + done, c.data() + done, false };
                    eng.setParams (q); eng.render (buf, mb, 0, n, nullptr, nullptr, &fx); done += n;
                }
                d = a; em = b; ef = c;
            };
            bool ok = true, resp = true;
            for (int src : { 3, 4, 5, 9 })
            {
                std::vector<float> d0, m0, f0, d1, m1, f1;
                run (512, 10, src, 0.6f, d0, m0, f0);
                for (int bs : { 1, 17, 100 }) { run (bs, 10, src, 0.6f, d1, m1, f1); ok &= (d0 == d1) && (m0 == m1) && (f0 == f1); }
                float mxv = 0; for (float x : d0) mxv = std::max (mxv, std::abs (x)); resp &= mxv > 0.01f;
                run (512, 11, src, 0.6f, d0, m0, f0);
                for (int bs : { 1, 17, 100 }) { run (bs, 11, src, 0.6f, d1, m1, f1); ok &= (d0 == d1) && (m0 == m1) && (f0 == f1); }
                float mxm = 0, mxf = 0; for (size_t i = 0; i < m0.size(); ++i) { mxm = std::max (mxm, std::abs (m0[i])); mxf = std::max (mxf, std::abs (f0[i])); } resp &= mxm > 0.01f && std::abs (mxf - 0.5f * mxm) < 0.3f * mxm + 1e-6f;
            }
            check (ok, "distortion-drive / echo-send targets: per-sample engine buffers bit-identical at block sizes 1/17/100/512");
            check (resp, "distortion-drive / echo-send targets respond (non-zero buffers; feedback = half the send modulation)");
        }
        {   // LFO 1 rate target: block invariance + the rate really changes
            auto q = slotP (8, 12, 1.0f); q.lfoDest = 1; q.lfoDepth = 1.0f; q.lfoHz = 2.0f;
            const std::vector<Ev> we { { 0, { 0x90, 48, 100 } }, { 40, { 0xB0, 1, 127 } } };
            const auto r0 = render (we, 30000, sr, q, [] { return 100000; }); bool ok = allFinite (r0);
            for (int bs : { 1, 17, 64, 512 }) ok &= (render (we, 30000, sr, q, [bs] { return bs; }) == r0);
            auto q0 = q; q0.slots[0] = {};
            check (ok && render (we, 30000, sr, q0, [] { return 512; }) != r0, "LFO 1 rate target (mod wheel): finite, bit-identical at block sizes 1/17/64/512, changes the output");
        }
        {   // stress: every slot random, extreme values, stolen voices, mono: finite and bounded
            std::mt19937 rg (99); bool fin = true;
            for (int it = 0; it < 24; ++it)
            {
                wts::Params q; q.unison = 1 + (int) (rg() % 7); q.stereoSpread = (rg() % 2) ? 0.7f : 0.0f; q.voiceMode = (int) (rg() % 3); q.glideSec = 0.03f; q.f2Type = (int) (rg() % 3); q.subLevel = 0.5f; q.resonance = 0.9f;
                q.macroGrit = 1.0f; q.macroMotion = 1.0f; q.lfo2Hz = 20.0f; q.lfoHz = 20.0f; q.lfo1Retrig = rg() % 2; q.menvAttackMs = 0.5f; q.menvDecayMs = 5.0f; q.modVelCut = 4.0f; q.modKeyCut = -4.0f; q.modEnvPitch = 24.0f; q.modLfo1Cut = 4.0f;
                for (auto& sl : q.slots) sl = { (int) (rg() % 11), (int) (rg() % 13), (int) (rg() % 11), (float) ((int) (rg() % 21) - 10) / 10.0f };
                std::vector<Ev> e3; for (int i = 0; i < 14; ++i) e3.push_back ({ i * 400, { 0x90, (juce::uint8) (24 + rg() % 70), (juce::uint8) (1 + rg() % 127) } });
                e3.push_back ({ 3000, { 0xB0, 1, 127 } });
                fin &= allFinite (render (e3, 9000, sr, q, [] { return 480; }));
            }
            check (fin, "24 random full matrix patches (extreme depths, unison, mono/legato, voice stealing): finite and bounded");
        }
    }

    std::puts ("engine polyphony and controllers (roadmap step 1a)");
    {
        char m[200];
        auto goertzel = [] (const std::vector<float>& x, int from, int n, double f, double fs)
        {
            double c = 2.0 * std::cos (2.0 * 3.14159265358979 * f / fs), s1 = 0, s2 = 0;
            for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * i / n), s0 = w * x[(size_t) (from + i)] + c * s1 - s2; s2 = s1; s1 = s0; }
            return s1 * s1 + s2 * s2 - c * s1 * s2;
        };
        auto hz = [] (int n) { return 440.0 * std::pow (2.0, (n - 69) / 12.0); };
        wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 12000.0f; q.unison = 1; q.amp.attack = 0.002f; q.amp.sustain = 1.0f; q.amp.release = 4.0f;
        {   // 16 voices: sixteen held notes all sound
            wts::SynthEngine eng; eng.setParams (q); eng.prepare (sr);
            juce::AudioBuffer<float> b (2, 2048); juce::MidiBuffer mb;
            for (int k = 0; k < 16; ++k) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (24 + 3 * k), 100 }; mb.addEvent (on, 3, k); }
            eng.render (b, mb, 0, 2048);
            std::snprintf (m, sizeof m, "sixteen simultaneous notes occupy sixteen voices (%d active)", eng.activeVoices());
            check (eng.activeVoices() == 16, m);
        }
        {   // 17th note steals the quietest RELEASING voice, not the oldest held one
            std::vector<Ev> ev;
            for (int k = 0; k < 16; ++k) ev.push_back ({ k, { 0x90, (juce::uint8) (48 + 3 * k), 100 } });
            ev.push_back ({ 6000, { 0x80, 72, 0 } });                       // note 48 (k = 8) released, release time 4 s: still sounding quietly
            ev.push_back ({ 9000, { 0x90, 110, 100 } });                    // 17th note
            const auto o = render (ev, 40000, sr, q, [] { return 512; });
            const double eOld = goertzel (o, 30000, 8000, hz (48), sr), eRel = goertzel (o, 30000, 8000, hz (72), sr);
            std::snprintf (m, sizeof m, "17th note: oldest held note 48 keeps sounding (%.0f dB re stolen releasing note 72)", 10.0 * std::log10 (eOld / (eRel + 1e-30)));
            check (eOld > 100.0 * eRel, m);
        }
        {   // accent memory per voice: a second, unaccented chord note is bit-identical whether or not an accented note sounds beside it
            auto qa = q; qa.f2Type = 1; qa.f2Hz = 600.0f; qa.f2AccMem = 1.0f; qa.f2Res = 0.3f; qa.accentAmt = 0.0f;
            const auto both = render ({ { 0, { 0x90, 40, 127 } }, { 3000, { 0x90, 52, 30 } } }, 12000, sr, qa, [] { return 512; });
            const auto first = render ({ { 0, { 0x90, 40, 127 } } }, 12000, sr, qa, [] { return 512; });
            const auto second = render ({ { 3000, { 0x90, 52, 30 } } }, 12000, sr, qa, [] { return 512; });
            double worst = 0; for (size_t i = 0; i < both.size(); ++i) worst = std::max (worst, (double) std::abs (both[i] - first[i] - second[i]));
            std::snprintf (m, sizeof m, "accent memory is per voice: chord = sum of its notes rendered alone (worst difference %.2e)", worst);
            check (worst < 1.0e-4, m);
        }
        {   // key tracking beyond C5: C7 opens the filter further than C6 (formerly both clamped at +1)
            auto qk = q; qk.wtPos = 0.667f; qk.cutoffHz = 700.0f;
            auto ratio = [&] (int note)
            {
                auto q1 = qk; q1.modKeyCut = 1.0f;
                const std::vector<Ev> e { { 0, { 0x90, (juce::uint8) note, 110 } } };
                const auto a = render (e, 8000, sr, q1, [] { return 512; }), b = render (e, 8000, sr, qk, [] { return 512; });
                double sa = 0, sb = 0; for (int i = 3000; i < 8000; ++i) { sa += (double) a[(size_t) i] * a[(size_t) i]; sb += (double) b[(size_t) i] * b[(size_t) i]; }
                return 10.0 * std::log10 (sa / (sb + 1e-30));
            };
            const double r84 = ratio (84), r96 = ratio (96);
            std::snprintf (m, sizeof m, "key tracking not clamped at C5: gain from key->cutoff C6 %.2f dB, C7 %.2f dB (C7 > C6)", r84, r96);
            check (r96 > r84 + 0.05, m);
        }
        {   // pitch-bend range +-2 / +-7 / +-12: full bend up shifts the pitch by the range
            for (int rg = 0; rg < 3; ++rg)
            {
                auto qb = q; qb.bendRange = rg; qb.amp.release = 0.1f;
                const std::vector<Ev> e { { 0, { 0xE0, 0x7F, 0x7F } }, { 1, { 0x90, 57, 100 } } };
                const auto o = render (e, 30000, sr, qb, [] { return 512; });
                const double semis[3] = { 2.0, 7.0, 12.0 }; const double f = hz (57) * std::pow (2.0, semis[rg] / 12.0 * 8191.0 / 8192.0);
                const double on = goertzel (o, 20000, 8000, f, sr), off = goertzel (o, 20000, 8000, f * 1.10, sr);
                std::snprintf (m, sizeof m, "bend range +-%g st: full bend up lands on %.1f Hz (%.0f dB above 10 %% off)", semis[rg], f, 10.0 * std::log10 (on / (off + 1e-30)));
                check (on > 30.0 * off, m);
            }
        }
    }

    std::puts ("engine roadmap step 1b-1d: new targets, aftertouch, curves");
    {
        char m[220];
        wts::Params q0; q0.wtPos = 0.667f; q0.cutoffHz = 3000.0f; q0.unison = 3; q0.detuneCents = 12.0f; q0.stereoSpread = 0.5f; q0.amp.sustain = 1.0f; q0.amp.release = 0.05f;
        q0.f2Type = 1; q0.f2Hz = 2000.0f; q0.warpAmt = 0.2f; q0.pmDepth = 0.2f; q0.syncRatio = 1.0f;
        const std::vector<Ev> we { { 0, { 0x90, 48, 100 } }, { 40, { 0xB0, 1, 127 } }, { 2500, { 0x90, 55, 100 } } };
        auto withSlot = [&] (int src, int dst, float depth) { auto q = q0; q.slots[0] = { src, dst, 0, depth }; return q; };
        static const char* tn[] { "sync ratio", "filter 2 cutoff", "filter 2 resonance", "warp only", "pm only", "amp", "pan" };
        const auto base = render (we, 9000, sr, q0, [] { return 512; });
        for (int t = 13; t <= 19; ++t)
        {
            const auto q = withSlot (8, t, t == 13 ? 0.3f : 0.8f);
            const auto r0 = render (we, 9000, sr, q, [] { return 100000; }); bool ok = allFinite (r0);
            for (int bs : { 1, 17, 64, 512 }) ok &= (render (we, 9000, sr, q, [bs] { return bs; }) == r0);
            std::snprintf (m, sizeof m, "target %s: finite, bit-identical at block sizes 1/17/64/512%s", tn[t - 13], t == 19 ? " (pan acts on the right channel only: left differs by the balance)" : "");
            check (ok, m);
            std::snprintf (m, sizeof m, "target %s responds (output differs from the unrouted render)", tn[t - 13]);
            check (r0 != base || t == 19, m);
        }
        {   // aftertouch source
            const std::vector<Ev> at { { 0, { 0x90, 48, 100 } }, { 40, { 0xD0, 127, 0 } } };
            const std::vector<Ev> at0 { { 0, { 0x90, 48, 100 } } };
            const auto a = render (at, 6000, sr, withSlot (11, 18, -0.8f), [] { return 512; }), b = render (at0, 6000, sr, withSlot (11, 18, -0.8f), [] { return 512; });
            double ea = 0, eb = 0; for (int i = 3000; i < 6000; ++i) { ea += (double) a[(size_t) i] * a[(size_t) i]; eb += (double) b[(size_t) i] * b[(size_t) i]; }
            std::snprintf (m, sizeof m, "aftertouch (channel pressure) as a source: amp target -0.8 lowers the level (%.1f dB)", 10.0 * std::log10 (ea / (eb + 1e-30)));
            check (ea < 0.2 * eb, m);
        }
        {   // re-routing a slot: the old route fades out instead of jumping (block RMS of 16 samples, consecutive ratio)
            auto qa = q0; qa.wtPos = 0.0f; qa.cutoffHz = 12000.0f; qa.f2Type = 0; qa.warpAmt = 0; qa.pmDepth = 0; qa.unison = 1; qa.stereoSpread = 0; qa.slots[0] = { 8, 18, 0, -0.5f };
            auto qb = qa; qb.slots[0] = { 0, 0, 0, 0.0f };
            wts::SynthEngine eng; eng.setParams (qa); eng.prepare (sr);
            juce::AudioBuffer<float> b (2, 12000); juce::MidiBuffer mb; const juce::uint8 on[3] = { 0x90, 60, 100 }, cc[3] = { 0xB0, 1, 127 };
            mb.addEvent (on, 3, 0); mb.addEvent (cc, 3, 10);
            eng.render (b, mb, 0, 6000);
            eng.setParams (qb); mb.clear(); eng.render (b, mb, 6000, 6000);
            double worst = 0, prev = 0;
            for (int blk = 6000 / 16; blk < 12000 / 16 - 13; ++blk)   // sliding peak over 200 samples (more than one period): an amplitude envelope, no phase ripple
            {
                double e = 0; for (int i = 0; i < 200; ++i) e = std::max (e, (double) std::abs (b.getSample (0, blk * 16 + i)));
                if (prev > 0.0 && blk * 16 < 6000 + 2500) worst = std::max (worst, std::max (e / prev, prev / std::max (e, 1e-30)));
                prev = e;
            }
            std::snprintf (m, sizeof m, "slot re-routed to off while the wheel is up: level fades (worst peak-envelope step %.2f per 16 samples, an instant removal gives 2)", worst);
            check (worst < 1.3, m);
        }
        {   // Adsr: S-curve attack vs analog
            wts::EnvParams ep; ep.attack = 0.1f; ep.sustain = 1.0f; const auto c = wts::AdsrCoefs::make (ep, sr);
            wts::Adsr a1, a2; a1.gateOn (false); a2.gateOn (true);
            const int half = (int) (0.05 * sr); float v1 = 0, v2 = 0, f2 = 0; bool reached = false;
            for (int i = 0; i < (int) (0.1 * sr) + 2; ++i) { v1 = a1.next (c, 0.95f); v2 = a2.next (c, 0.95f); if (i == half) f2 = v2; if (a2.getState() != wts::Adsr::Attack) reached = true; }
            std::snprintf (m, sizeof m, "S-curve attack: 0.50 at half time (%.3f), analog is convex (%.3f), S reaches the top at the attack time", f2, v1);
            check (std::abs (f2 - 0.5f) < 0.02f && reached, m);
            wts::Adsr a3; a3.gateOn (false); for (int i = 0; i < (int) (0.03 * sr); ++i) a3.next (c, 0.95f);
            const float before = a3.value(); a3.gateOn (true); const float after = a3.next (c, 0.95f);
            std::snprintf (m, sizeof m, "retrigger with the S-curve continues from the current level (%.4f -> %.4f)", before, after);
            check (std::abs (after - before) < 0.01f, m);
        }
        {   // velocity sensitivity of the amplitude
            auto rms = [&] (int vel, float amt)
            {
                auto q = q0; q.unison = 1; q.stereoSpread = 0; q.f2Type = 0; q.velAmp = amt; const auto o = render ({ { 0, { 0x90, 48, (juce::uint8) vel } } }, 8000, sr, q, [] { return 512; });
                double e = 0; for (int i = 4000; i < 8000; ++i) e += (double) o[(size_t) i] * o[(size_t) i]; return 10.0 * std::log10 (e / 4000.0 + 1e-30);
            };
            const double d0 = rms (120, 0.0f) - rms (20, 0.0f), d1 = rms (120, 1.0f) - rms (20, 1.0f);
            std::snprintf (m, sizeof m, "velocity > amp: 0 %% gives equal levels (%.2f dB), 100 %% the linear spread (%.1f dB)", d0, d1);
            check (std::abs (d0) < 0.05 && d1 > 12.0, m);
        }
        {   // LFO 2 per voice: a chord note equals the same note played alone (own phase), the global LFO 2 does not
            for (int pv = 0; pv < 2; ++pv)
            {
                auto q = q0; q.unison = 1; q.stereoSpread = 0; q.f2Type = 0; q.lfo2Hz = 3.0f; q.lfo2Voice = pv == 1; q.slots[0] = { 4, 18, 0, 0.8f };
                const auto both = render ({ { 0, { 0x90, 40, 100 } }, { 2608, { 0x90, 52, 100 } } }, 9000, sr, q, [] { return 512; });
                const auto first = render ({ { 0, { 0x90, 40, 100 } } }, 9000, sr, q, [] { return 512; });
                const auto solo = render ({ { 5216, { 0x90, 52, 100 } } }, 9000, sr, q, [] { return 512; });   // the same note, started at a different global LFO phase
                double worst = 0; for (size_t i = 0; i + 5216 < solo.size(); ++i) worst = std::max (worst, (double) std::abs (both[i + 2608] - first[i + 2608] - solo[i + 5216]));
                std::snprintf (m, sizeof m, "LFO 2 %s: a note behaves the same whatever the global LFO phase at its start (worst difference %.1e)", pv ? "per voice" : "global (expected NOT to)", worst);
                check (pv ? worst < 1.0e-4 : worst > 1.0e-3, m);
            }
        }
        {   // side mono corner: 0 = off lets low-frequency side energy through, 150 Hz removes it
            auto sideLow = [&] (float hz)
            {
                auto q = q0; q.unison = 3; q.stereoSpread = 0.8f; q.f2Type = 0; q.wtPos = 0.0f; q.cutoffHz = 12000.0f; q.sideMonoHz = hz;
                wts::SynthEngine eng; eng.setParams (q); eng.prepare (sr);
                juce::AudioBuffer<float> b (2, 12000); juce::MidiBuffer mb; const juce::uint8 on[3] = { 0x90, 36, 100 }; mb.addEvent (on, 3, 0);
                eng.render (b, mb, 0, 12000);
                double es = 0, em = 0; for (int i = 6000; i < 12000; ++i) { const double l = b.getSample (0, i), r = b.getSample (1, i); es += 0.25 * (l - r) * (l - r); em += 0.25 * (l + r) * (l + r); }
                return 10.0 * std::log10 (es / (em + 1e-30) + 1e-30);
            };
            const double off = sideLow (0.0f), on = sideLow (150.0f);
            std::snprintf (m, sizeof m, "side_mono_hz: C2 side/mid %.1f dB with the corner off, %.1f dB at 150 Hz", off, on);
            check (off > on + 6.0, m);
        }
    }

    std::puts ("round 4, step 2: engine fixes");
    {
        char m[220];
        using St = std::array<std::vector<float>, 2>;
        auto stereo = [&] (const std::vector<Ev>& evs, int total, const wts::Params& q, int bs)
        {
            wts::SynthEngine eng; eng.setParams (q); eng.prepare (sr);
            St o { std::vector<float> ((size_t) total), std::vector<float> ((size_t) total) };
            for (int done = 0; done < total; done += bs)
            {
                const int n = std::min (bs, total - done);
                juce::AudioBuffer<float> b (2, n); b.clear(); juce::MidiBuffer mb;
                for (auto& e : evs) if (e.t >= done && e.t < done + n) mb.addEvent (e.b, 3, e.t - done);
                eng.setParams (q); eng.render (b, mb, 0, n);
                for (int c = 0; c < 2; ++c) std::copy (b.getReadPointer (c), b.getReadPointer (c) + n, o[(size_t) c].begin() + done);
            }
            return o;
        };
        // amp and pan routes move inside the 16-sample tick: the gain against the unmodulated render has no steps
        {
            wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.amp.sustain = 1.0f; q.filterEnvOct = 0.0f; q.lfoShape = 2; q.lfoHz = 10.0f; q.sideMonoHz = 0.0f;   // square LFO 1 as the fast source; side high-pass off so that the output ratio is the pure gain
            const std::vector<Ev> on { { 0, { 0x90, 84, 100 } } };
            const int T = 24000;
            const auto base = stereo (on, T, q, 512);
            float pk = 0.0f; for (float x : base[0]) pk = std::max (pk, std::abs (x));
            for (int dst : { 18, 19 })
            {
                auto r = q; r.slots[0] = { 3, dst, 0, 0.8f };
                const auto o = stereo (on, T, r, 512);
                double worst = 0.0, lo = 1.0e9, hi = -1.0e9;
                for (int c = 0; c < 2; ++c)
                    for (int i = 4001; i < T; ++i)
                    {
                        const float a = base[(size_t) c][(size_t) i - 1], b = base[(size_t) c][(size_t) i];
                        if (std::abs (a) < 0.3f * pk || std::abs (b) < 0.3f * pk) continue;
                        const double g0 = o[(size_t) c][(size_t) i - 1] / (double) a, g1 = o[(size_t) c][(size_t) i] / (double) b;
                        worst = std::max (worst, std::abs (g1 - g0)); lo = std::min (lo, g1); hi = std::max (hi, g1);
                    }
                std::snprintf (m, sizeof m, "%s route: gain moves %.2f..%.2f, largest step from one sample to the next %.3f (< 0.03: ramped, not stepped)", dst == 18 ? "amp" : "pan", lo, hi, worst);
                check (hi - lo > 0.5 && worst < 0.03, m);
                bool inv = true; for (int bs : { 1, 17, 64 }) inv &= stereo (on, T, r, bs) == o;
                std::snprintf (m, sizeof m, "%s route: bit-identical at block sizes 1/17/64/512", dst == 18 ? "amp" : "pan");
                check (inv, m);
            }
        }
        // switching the chorus / disperser on while a tone runs does not click (the stage is faded in); switching point swept over a period of the tone
        {
            auto run = [&] (int onAt, int offAt, int mode, float disp, int bs, int total)
            {
                wts::Space sp; sp.prepare (48000.0);
                std::vector<float> l ((size_t) total), r ((size_t) total);
                for (int i = 0; i < total; ++i) l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (6.283185307179586 * 220.0 * i / 48000.0);
                int done = 0;
                while (done < total)
                {
                    int n = std::min (bs, total - done);
                    if (done < onAt) n = std::min (n, onAt - done); else if (done < offAt) n = std::min (n, offAt - done);
                    const bool on = done >= onAt && done < offAt;
                    sp.process (l.data() + done, r.data() + done, n, on ? mode : 0, 0.7f, on ? disp : 0.0f, 150.0f);
                    done += n;
                }
                return l;
            };
            const double dryStep = 0.5 * 6.283185307179586 * 220.0 / 48000.0;
            double worstOn = 0.0, worstOff = 0.0;
            for (int cfg = 0; cfg < 3; ++cfg)
            {
                const int mode = cfg == 0 ? 1 : (cfg == 1 ? 4 : 0); const float disp = cfg == 2 ? 1.0f : 0.0f;
                for (int ph = 0; ph < 218; ph += 9)
                {
                    const auto o = run (4800 + ph, 1 << 30, mode, disp, 64, 9600);
                    for (int i = 4800 + ph; i < 4800 + ph + 1200; ++i) worstOn = std::max (worstOn, (double) std::abs (o[(size_t) i] - o[(size_t) i - 1]));
                    const auto x = run (0, 4800 + ph, mode, disp, 64, 9600);
                    for (int i = 4800 + ph; i < 4800 + ph + 480; ++i) worstOff = std::max (worstOff, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1]));
                }
            }
            std::snprintf (m, sizeof m, "space stage switched on: largest step %.3f (tone alone %.3f, < 2x)", worstOn, dryStep);
            check (worstOn < 2.0 * dryStep, m);
            std::snprintf (m, sizeof m, "space stage switched off: largest step %.3f (tone alone %.3f, < 2x)", worstOff, dryStep);
            check (worstOff < 2.0 * dryStep, m);
            bool inv = true; const auto ref = run (4801, 7003, 1, 0.5f, 4096, 9600), back = run (4801, 5400, 1, 0.5f, 4096, 9600);
            for (int bs : { 1, 17, 64, 512 }) inv &= run (4801, 7003, 1, 0.5f, bs, 9600) == ref && run (4801, 5400, 1, 0.5f, bs, 9600) == back;
            check (inv, "space fade in/out (also when switched off during the fade-in): bit-identical at block sizes 1/17/64/512/4096");
            wts::Space a, b; a.prepare (48000.0); b.prepare (48000.0);
            std::vector<float> x (2000, 0.3f), y = x, z = x;
            a.process (x.data(), nullptr, 2000, 1, 0.7f, 0.0f, 150.0f);
            b.process (y.data(), nullptr, 500, 0, 0.7f, 0.0f, 150.0f); b.reset(); std::copy (z.begin(), z.end(), y.begin()); b.process (y.data(), nullptr, 2000, 1, 0.7f, 0.0f, 150.0f);
            check (x == y, "space reset(): a history with the stage off leaves no fade behind");
        }
        // polyphonic aftertouch (0xA0) belongs to its key; channel pressure (0xD0) to all voices
        {
            wts::Params q; q.wtPos = 0.5f; q.cutoffHz = 3000.0f; q.amp.sustain = 1.0f; q.filterEnvOct = 0.0f; q.slots[0] = { 11, 18, 0, 0.8f };
            const int T = 12000;
            const Ev a { 0, { 0x90, 48, 100 } }, b { 100, { 0x90, 55, 100 } }, onB { 3001, { 0xA0, 55, 127 } };
            const auto fix = [] { return 512; };
            const auto both = render ({ a, b, onB }, T, sr, q, fix), soloA = render ({ a }, T, sr, q, fix), soloB = render ({ b, onB }, T, sr, q, fix), plain = render ({ a, b }, T, sr, q, fix);
            double worst = 0.0, moved = 0.0; for (int k = 0; k < T; ++k) { worst = std::max (worst, (double) std::abs (both[(size_t) k] - soloA[(size_t) k] - soloB[(size_t) k])); moved = std::max (moved, (double) std::abs (both[(size_t) k] - plain[(size_t) k])); }
            std::snprintf (m, sizeof m, "poly aftertouch on one key of a chord changes only that voice (difference to the sum of the single notes %.1e, effect %.2f)", worst, moved);
            check (worst < 1.0e-4 && moved > 0.02, m);
            check (render ({ a, { 3001, { 0xA0, 60, 127 } } }, T, sr, q, fix) == soloA, "poly aftertouch for a key that is not sounding changes nothing");
            check (render ({ a, b, { 3001, { 0xD0, 127, 0 } } }, T, sr, q, fix) != plain, "channel pressure still acts");
            bool inv = true; for (int bs : { 1, 17, 64 }) inv &= render ({ a, b, onB }, T, sr, q, [bs] { return bs; }) == both;
            check (inv, "poly aftertouch in the middle of a block: bit-identical at block sizes 1/17/64/512");
            const auto again = render ({ a, { 2000, { 0xA0, 48, 127 } }, { 3000, { 0x80, 48, 0 } }, { 7000, { 0x90, 48, 100 } } }, T, sr, q, fix);
            const auto fresh = render ({ a, { 3000, { 0x80, 48, 0 } }, { 7000, { 0x90, 48, 100 } } }, T, sr, q, fix);
            double tailDiff = 0.0; for (int k = 10000; k < T; ++k) tailDiff = std::max (tailDiff, (double) std::abs (again[(size_t) k] - fresh[(size_t) k]));
            std::snprintf (m, sizeof m, "a new note starts without the pressure of the old one (difference %.1e)", tailDiff);
            check (tailDiff < 2.0e-2, m);
        }
        // global targets (drive, echo, space, LFO 1 rate) from per-note sources: a new quiet note must not take over the effect of the held loud one
        {
            auto driveMod = [&] (const std::vector<Ev>& evs, int total, int bs)
            {
                wts::Params q; q.wtPos = 0.5f; q.amp.sustain = 1.0f; q.slots[0] = { 5, 10, 0, 1.0f };      // velocity -> distortion drive
                wts::SynthEngine eng; eng.setParams (q); eng.prepare (sr);
                std::vector<float> d ((size_t) total), e ((size_t) total), f ((size_t) total);
                for (int done = 0; done < total; done += bs)
                {
                    const int n = std::min (bs, total - done); juce::AudioBuffer<float> b (2, n); b.clear(); juce::MidiBuffer mb;
                    for (auto& ev2 : evs) if (ev2.t >= done && ev2.t < done + n) mb.addEvent (ev2.b, 3, ev2.t - done);
                    wts::SynthEngine::FxModOut fx { d.data() + done, e.data() + done, f.data() + done, false };
                    eng.setParams (q); eng.render (b, mb, 0, n, nullptr, nullptr, &fx);
                }
                return d;
            };
            const Ev loud { 0, { 0x90, 48, 127 } }, quiet { 4000, { 0x90, 55, 13 } };
            const auto one = driveMod ({ loud }, 12000, 512), two = driveMod ({ loud, quiet }, 12000, 512);
            const float before = two[3900];
            float low = 2.0f; for (int k = 4000; k < 12000; ++k) low = std::min (low, two[(size_t) k]);
            std::snprintf (m, sizeof m, "velocity -> drive: %.2f with the loud note alone, lowest %.2f after a quiet note joins (>= 0.85 x)", before, low);
            check (before > 0.95f && low >= 0.85f * before && low < before, m);
            check (std::abs (one[11000] - 1.0f) < 1.0e-6f, "with one voice the global target is that voice's value");
            float step = 0.0f; for (int k = 3000; k < 12000; ++k) step = std::max (step, std::abs (two[(size_t) k] - two[(size_t) k - 1]));
            std::snprintf (m, sizeof m, "no jump when the second note starts (largest step of the modulation %.3f)", step);
            check (step < 0.02f, m);
            check (driveMod ({ loud, quiet }, 12000, 1) == two && driveMod ({ loud, quiet }, 12000, 17) == two, "global path: bit-identical at block sizes 1/17/512");
        }
        // drive modulation from the matrix (macro at full): the added drive must not raise the level by more than about 6 dB; without modulation nothing changes
        {
            auto run = [&] (float amp, float drive, float mod, int mode, float comp, bool withBuf)
            {
                wts::Distortion d; d.prepare (48000.0); d.setCharacter (0, 0.0f, 0.0f, comp);
                const int n = 24000; std::vector<float> x ((size_t) n), mb ((size_t) n, mod);
                for (int k = 0; k < n; ++k) x[(size_t) k] = amp * (float) std::sin (6.283185307179586 * 220.0 * k / 48000.0);
                for (int done = 0; done < n; done += 512) d.process (x.data() + done, std::min (512, n - done), drive, mode, 0, withBuf ? mb.data() + done : nullptr);
                return x;
            };
            auto level = [] (const std::vector<float>& x) { double e = 0; for (size_t k = 12000; k < x.size(); ++k) e += (double) x[k] * x[k]; return 10.0 * std::log10 (e / (double) (x.size() - 12000) + 1e-30); };
            double worstRise = -100.0, lowestRise = 100.0; bool same = true;
            for (int mode : { 0, 1, 2 })
                for (float amp : { 0.01f, 0.05f, 0.25f, 0.8f })
                    for (float drive : { 0.0f, 0.3f })
                        for (float comp : { 0.0f, 0.75f })
                        {
                            const double rise = level (run (amp, drive, 0.8f, mode, comp, true)) - level (run (amp, drive, 0.0f, mode, comp, false));
                            worstRise = std::max (worstRise, rise); if (mode != 2) lowestRise = std::min (lowestRise, rise);
                            same &= run (amp, drive, 0.0f, mode, comp, true) == run (amp, drive, 0.0f, mode, comp, false);
                        }
            std::snprintf (m, sizeof m, "matrix drive +0.8: level rises at most %.1f dB (<= 6.5) over all modes, levels, base drive, auto-gain", worstRise);
            check (worstRise <= 6.5, m);
            std::printf ("    [info] smallest rise (soft/hard) %.1f dB: hot signals that already saturate gain little or lose\n", lowestRise);
            check (same, "matrix drive at 0: bit-identical to no modulation buffer");
            check (run (0.05f, 0.5f, -0.3f, 0, 0.0f, true) != run (0.05f, 0.5f, 0.0f, 0, 0.0f, true) && level (run (0.05f, 0.5f, -0.3f, 0, 0.0f, true)) < level (run (0.05f, 0.5f, 0.0f, 0, 0.0f, true)) - 2.0, "negative drive modulation is not guarded (it still lowers the level)");
        }
    }


    std::puts ("round 4, M04: LFO delay / fade-in / one-shot / start phase / unipolar");
    {
        char m[256];
        wts::Params base; base.wtPos = 0.667f; base.cutoffHz = 20000.0f; base.amp.sustain = 1.0f; base.lfoHz = 4.0f;
        const int T = 88200, at300 = (int) (0.3 * sr);
        const std::vector<Ev> one { { 0, { 0x90, 69, 100 } } };
        auto go = [&] (const wts::Params& q, int bs, const std::vector<Ev>& evs) { return render (evs, T, sr, q, [bs] { return bs; }); };
        // gain of q against the same patch without the route (the matrix "amp" target multiplies the voice behind the filter)
        const auto ref = go (base, 512, one);
        auto gain = [&] (const std::vector<float>& o, double tSec) { const size_t a = (size_t) (tSec * sr) - 220; double x = 0, y = 0; for (size_t i = a; i < a + 441; ++i) { x += (double) o[i] * o[i]; y += (double) ref[i] * ref[i]; } return std::sqrt (x / y); };
        auto amp = [&] (int src) { wts::Params q = base; q.slots[0] = { src, 18, 0, 0.5f }; return q; };
        auto same = [] (const std::vector<float>& a, const std::vector<float>& b, int from, int to) { for (int i = from; i < to; ++i) if (a[(size_t) i] != b[(size_t) i]) return false; return true; };
        auto maxDiff = [] (const std::vector<float>& a, const std::vector<float>& b, int from, int to) { float d = 0; for (int i = from; i < to; ++i) d = std::max (d, std::abs (a[(size_t) i] - b[(size_t) i])); return d; };

        for (int src : { 3, 4 })
        {
            wts::Params full = amp (src); full.lfo2Hz = 4.0f;
            wts::Params del = full; (src == 3 ? del.lfo1DelayMs : del.lfo2DelayMs) = 300.0f;
            const auto a = go (full, 512, one), b = go (del, 512, one);
            const float after = maxDiff (b, a, at300 + 8820, T - 1);       // the 10 Hz DC blocker behind the voice sum still remembers the first 300 ms
            std::snprintf (m, sizeof m, "LFO %d delay 300 ms: bit-identical to no route before, like the undelayed LFO afterwards (difference %.1e)", src == 3 ? 1 : 2, after);
            check (same (b, ref, 0, at300 - 20) && after < 1.0e-5f && maxDiff (a, ref, 0, at300) > 0.05f, m);
        }
        {
            wts::Params full = amp (3); full.lfoShape = 2;                        // square: +-0.5 gain change, constant within a half cycle
            wts::Params fade = full; fade.lfo1DelayMs = 300.0f; fade.lfo1FadeMs = 1000.0f;
            const auto o = go (fade, 512, one), f = go (full, 512, one);
            auto share = [&] (double t) { return (gain (o, t) - 1.0) / (gain (f, t) - 1.0); };
            const double a = share (0.56), b = share (0.81), c = share (1.06), d = share (1.56);   // fade 25 % / 50 % / 75 % / done
            std::snprintf (m, sizeof m, "LFO 1 fade-in 1 s: depth %.2f / %.2f / %.2f / %.2f at 25, 50, 75 %% and after (smoothstep 0.16, 0.50, 0.84, 1)", a, b, c, d);
            check (std::abs (a - 0.156) < 0.06 && std::abs (b - 0.5) < 0.06 && std::abs (c - 0.844) < 0.06 && std::abs (d - 1.0) < 0.02, m);
        }
        {
            wts::Params q = amp (3); q.lfoShape = 3; q.lfo1Oneshot = true; q.lfoHz = 2.0f;   // falling saw, one cycle of 0.5 s
            const auto o = go (q, 512, one);
            wts::Params u = q; u.lfo1Uni = true; const auto ou = go (u, 512, one);
            std::snprintf (m, sizeof m, "one-shot saw: gain %.2f at the start, holds %.2f / %.2f after the cycle (1.5 -> 0.5); unipolar %.2f -> %.2f (1.5 -> 1)", gain (o, 0.02), gain (o, 0.8), gain (o, 1.7), gain (ou, 0.02), gain (ou, 1.7));
            check (std::abs (gain (o, 0.02) - 1.47) < 0.05 && std::abs (gain (o, 0.8) - 0.5) < 0.02 && std::abs (gain (o, 1.7) - 0.5) < 0.02 && std::abs (gain (ou, 0.02) - 1.48) < 0.05 && std::abs (gain (ou, 1.7) - 1.0) < 0.02, m);
        }
        {
            wts::Params q = amp (3); q.lfo1Retrig = true; q.lfoHz = 0.5f; wts::Params ph = q; ph.lfo1Phase = 0.25f;
            const auto a = go (q, 512, one), b = go (ph, 512, one);
            std::snprintf (m, sizeof m, "start phase: sine at 0 starts at gain %.2f, phase 0.25 at %.2f (1 and 1.5)", gain (a, 0.02), gain (b, 0.02));
            check (std::abs (gain (a, 0.02) - 1.03) < 0.05 && std::abs (gain (b, 0.02) - 1.5) < 0.03, m);
        }
        {
            wts::Params q = amp (3); q.lfoShape = 2; q.lfo1Uni = true; const auto o = go (q, 512, one);
            double lo = 9, hi = 0; for (double t = 0.05; t < 1.9; t += 0.0125) { lo = std::min (lo, gain (o, t)); hi = std::max (hi, gain (o, t)); }
            std::snprintf (m, sizeof m, "unipolar square: gain stays between %.2f and %.2f (1 .. 1.5)", lo, hi);
            check (lo > 0.97 && std::abs (hi - 1.5) < 0.03, m);
        }
        // the LFO destination block (global) also waits: cutoff, pitch, wave
        for (int dest : { 1, 2, 3 })
        {
            wts::Params plain = base; plain.cutoffHz = 900.0f; plain.wtPos = 0.5f;
            wts::Params full = plain; full.lfoDest = dest; full.lfoDepth = 0.8f;
            wts::Params del = full; del.lfo1DelayMs = 300.0f;
            const auto a = go (plain, 512, one), b = go (full, 512, one), c = go (del, 512, one);
            const float before = maxDiff (c, a, 0, at300 - 20), after = maxDiff (c, a, at300 + 200, T - 1), was = maxDiff (b, a, 0, at300 - 20);
            std::snprintf (m, sizeof m, "LFO destination %d with delay: difference to no LFO %.1e before (undelayed %.2f), %.2f after", dest, before, was, after);
            check (before < 2.0e-3f && was > 0.05f && after > 0.05f, m);
            wts::Params rt = del; rt.lfo1Retrig = true; rt.lfo1Phase = 0.25f;
            check (go (rt, 512, one) == go (rt, 17, one) && allFinite (go (rt, 512, one)), "  destination block with delay, retrigger and phase: finite, block-size independent");
        }
        {   // everything on, with a same-key retrigger, a stolen-voice salvo and legato
            wts::Params q = amp (3); q.slots[1] = { 4, 7, 0, 0.4f }; q.slots[2] = { 3, 1, 3, 0.1f };
            q.lfo1DelayMs = 50.0f; q.lfo1FadeMs = 200.0f; q.lfo2DelayMs = 30.0f; q.lfo2FadeMs = 100.0f; q.lfo1Oneshot = true; q.lfo1Uni = true; q.lfo1Phase = 0.3f; q.lfo2Voice = true; q.lfoDest = 2; q.lfoDepth = 0.3f;
            std::vector<Ev> evs { { 0, { 0x90, 60, 100 } }, { 9000, { 0x90, 60, 90 } } };
            for (int k = 0; k < 20; ++k) evs.push_back ({ 15000 + 10 * k, { 0x90, (juce::uint8) (40 + k), 80 } });
            const auto a = go (q, 512, evs);
            check (allFinite (a) && go (q, 1, evs) == a && go (q, 17, evs) == a && go (q, 64, evs) == a, "M04 with retrigger and voice stealing: finite, bit-identical at blocks 1/17/64/512");
        }
        {   // retrigger of a sounding voice: the depth goes back smoothly; legato does not restart it
            wts::Params q = amp (3); q.lfoShape = 2; q.lfoHz = 0.05f; q.lfo1FadeMs = 100.0f;     // square stays at +1 for the whole render
            wts::Params qs = q, bs0 = base; qs.wtPos = bs0.wtPos = 0.0f;           // sine: the sample-wise gain ratio is clean
            const std::vector<Ev> re { { 0, { 0x90, 69, 100 } }, { 22050, { 0x90, 69, 100 } } };
            const auto o = go (qs, 512, re), oref = go (bs0, 512, re);
            float pkRef = 0; for (int i = 15000; i < 21000; ++i) pkRef = std::max (pkRef, std::abs (oref[(size_t) i]));
            float worst = 0, low = 9; double prev = -1; int prevAt = -9;
            for (int i = 21000; i < 30000; ++i) if (std::abs (oref[(size_t) i]) > 0.5f * pkRef) { const double g = o[(size_t) i] / oref[(size_t) i]; if (prev >= 0) worst = std::max (worst, (float) (std::abs (g - prev) / (i - prevAt))); prev = g; prevAt = i; low = std::min (low, (float) g); }
            std::snprintf (m, sizeof m, "retrigger restarts the fade without a step (gain falls to %.2f, at most %.4f per sample)", low, worst);
            check (low < 1.1f && worst < 0.005f, m);
            q.voiceMode = 2; base.voiceMode = 2;
            const std::vector<Ev> leg { { 0, { 0x90, 69, 100 } }, { 22050, { 0x90, 72, 100 } } };
            const auto l = go (q, 512, leg), lr = go (base, 512, leg);
            double x = 0, y = 0; for (int i = 22100; i < 23000; ++i) { x += (double) l[(size_t) i] * l[(size_t) i]; y += (double) lr[(size_t) i] * lr[(size_t) i]; }
            std::snprintf (m, sizeof m, "legato note: the LFO keeps its full depth (gain %.2f, no restart)", std::sqrt (x / y));
            check (std::abs (std::sqrt (x / y) - 1.5) < 0.05, m);
            base.voiceMode = 0;
        }
    }


    std::puts ("round 4, M05: mono note priority, glide modes, fingered and poly glide");
    {
        char m[256];
        wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.amp.sustain = 1.0f; q.amp.release = 0.05f; q.glideSec = 0.2f;
        const int T = 44100;
        auto go = [&] (const wts::Params& x, const std::vector<Ev>& e, int bs = 512) { return render (e, T, sr, x, [bs] { return bs; }); };
        // pitch (MIDI note) from the positive-going zero crossings of a sine around time t
        auto noteAt = [&] (const std::vector<float>& o, double t)
        {
            std::vector<double> z; const int c = (int) (t * sr);
            for (int i = std::max (1, c - 700); i < std::min ((int) o.size(), c + 700); ++i) if (o[(size_t) i - 1] < 0.0f && o[(size_t) i] >= 0.0f) z.push_back (i - 1 + (double) -o[(size_t) i - 1] / (o[(size_t) i] - o[(size_t) i - 1]));
            if (z.size() < 3) return 0.0;
            size_t k = 0; while (k + 2 < z.size() && 0.5 * (z[k] + z[k + 1]) < c - 0.5 * (z[k + 1] - z[k])) ++k;
            return 69.0 + 12.0 * std::log2 (sr / (z[k + 1] - z[k]) / 440.0);
        };
        const Ev on48 { 0, { 0x90, 48, 100 } }, off48 { 4410, { 0x80, 48, 0 } };
        auto on = [] (int t, int n) { return Ev { t, { 0x90, (juce::uint8) n, 100 } }; };

        // priority: which key sounds
        auto sounding = [&] (int prio, int first, int second)
        {
            wts::Params x = q; x.voiceMode = 2; x.monoPrio = prio; Rig r (x, sr);
            r.block (512, { { 0, { 0x90, (juce::uint8) first, 100 } } }); r.block (512, { { 0, { 0x90, (juce::uint8) second, 100 } } });
            const int both = r.e.isNoteSounding (first) ? first : second;
            r.block (512, { { 0, { 0x80, (juce::uint8) both, 0 } } });
            return std::pair<int, int> (both, r.e.isNoteSounding (first) ? first : second);
        };
        using P2 = std::pair<int, int>;
        check (sounding (0, 60, 72) == P2 (72, 60) && sounding (0, 72, 60) == P2 (60, 72), "last-note priority: the newest key sounds, release returns to the held one");
        check (sounding (1, 60, 72) == P2 (60, 72) && sounding (1, 72, 60) == P2 (60, 72), "lowest-note priority: the lower key sounds in both orders, then the other");
        check (sounding (2, 60, 72) == P2 (72, 60) && sounding (2, 72, 60) == P2 (72, 60), "highest-note priority: the higher key sounds in both orders, then the other");

        // glide modes, legato from 48 to 72 (two octaves) with glide 0.2 s
        {
            wts::Params x = q; x.voiceMode = 2;
            const std::vector<Ev> e { on48, on (4410, 72) };
            const auto et = go (x, e); x.glideMode = 1; const auto rt = go (x, e); const auto rt1 = go (x, { on48, on (4410, 60) }); x.glideMode = 2; const auto ln = go (x, e); const auto ln1 = go (x, { on48, on (4410, 60) });
            std::snprintf (m, sizeof m, "constant time: %.1f after 0.2 s (exponential, 63.2)", noteAt (et, 0.3));
            check (std::abs (noteAt (et, 0.3) - 63.2) < 0.6, m);
            std::snprintf (m, sizeof m, "constant rate: 2 octaves %.1f / %.1f / %.1f at 0.1 / 0.3 / 0.45 s (54, 66, 72), 1 octave %.1f at 0.25 s (60)", noteAt (rt, 0.2), noteAt (rt, 0.4), noteAt (rt, 0.55), noteAt (rt1, 0.35));
            check (std::abs (noteAt (rt, 0.2) - 54) < 0.6 && std::abs (noteAt (rt, 0.4) - 66) < 0.6 && std::abs (noteAt (rt, 0.55) - 72) < 0.1 && std::abs (noteAt (rt1, 0.35) - 60) < 0.1, m);
            std::snprintf (m, sizeof m, "linear: 2 octaves %.1f at 0.1 s (60) and %.1f at 0.25 s (72), 1 octave %.1f at 0.1 s (54)", noteAt (ln, 0.2), noteAt (ln, 0.35), noteAt (ln1, 0.2));
            check (std::abs (noteAt (ln, 0.2) - 60) < 0.7 && std::abs (noteAt (ln, 0.35) - 72) < 0.1 && std::abs (noteAt (ln1, 0.2) - 54) < 0.6, m);
        }
        // fingered glide: only while another key is held (mono and legato); a release tail does not count
        for (int mode : { 1, 2 })
        {
            wts::Params x = q; x.voiceMode = mode; x.amp.release = 1.0f;
            wts::Params f = x; f.glideFingered = true;
            const std::vector<Ev> apart { on48, off48, on (8820, 72) }, tied { on48, on (8820, 72) };
            std::snprintf (m, sizeof m, "%s fingered: separate notes start at %.1f (72; always-glide %.1f), tied notes glide from %.1f", mode == 1 ? "mono" : "legato",
                           noteAt (go (f, apart), 0.23), noteAt (go (x, apart), 0.23), noteAt (go (f, tied), 0.23));
            check (std::abs (noteAt (go (f, apart), 0.23) - 72) < 0.3 && noteAt (go (x, apart), 0.23) < 60 && noteAt (go (f, tied), 0.23) < 60, m);
        }
        // poly glide: from the last played note
        {
            wts::Params x = q; x.polyGlide = true; x.glideMode = 2;
            const std::vector<Ev> apart { on48, off48, on (22050, 72) };
            wts::Params plain = q, f = x; f.glideFingered = true;
            std::snprintf (m, sizeof m, "poly glide: the next note passes %.1f at 0.1 s of its glide (60); off %.1f, fingered with no key held %.1f (72)", noteAt (go (x, apart), 0.6), noteAt (go (plain, apart), 0.6), noteAt (go (f, apart), 0.6));
            check (std::abs (noteAt (go (x, apart), 0.6) - 60) < 0.7 && std::abs (noteAt (go (plain, apart), 0.6) - 72) < 0.1 && std::abs (noteAt (go (f, apart), 0.6) - 72) < 0.1, m);
            check (go (x, { on48 }) == go (plain, { on48 }), "poly glide: the first note does not glide");
        }
        {   // block sizes: all modes, stealing (poly glide), priority changes in mono
            std::vector<Ev> salvo { on48 }; for (int k = 0; k < 24; ++k) salvo.push_back (on (3000 + 37 * k, 40 + k)); for (int k = 0; k < 8; ++k) salvo.push_back ({ 9000 + 301 * k, { 0x80, (juce::uint8) (63 - k), 0 } });
            bool same = true;
            for (int mode : { 0, 1, 2 })
                for (int gm : { 1, 2 })
                {
                    wts::Params x = q; x.voiceMode = mode; x.glideMode = gm; x.polyGlide = true; x.glideFingered = gm == 2; x.monoPrio = gm; x.amp.release = 0.3f;
                    const auto a = go (x, salvo);
                    same = same && allFinite (a) && go (x, salvo, 1) == a && go (x, salvo, 17) == a && go (x, salvo, 64) == a;
                }
            check (same, "M05 with stealing and key releases: finite, bit-identical at blocks 1/17/64/512 in poly, mono and legato");
        }
    }


    std::puts ("round 4, M03: noise layer in front of the filter, click before the filter");
    {
        char m[256];
        wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.resonance = 0.0f; q.filterEnvOct = 0.0f; q.amp.sustain = 1.0f;
        const int T = 44100; const std::vector<Ev> one { { 0, { 0x90, 69, 100 } } };
        auto go = [&] (const wts::Params& x, int bs = 512) { return render (one, T, sr, x, [bs] { return bs; }); };
        const auto plain = go (q);
        auto minus = [&] (const std::vector<float>& a) { std::vector<float> d ((size_t) T); for (int i = 0; i < T; ++i) d[(size_t) i] = a[(size_t) i] - plain[(size_t) i]; return d; };
        auto rms = [] (const std::vector<float>& v, int a, int b) { double e = 0; for (int i = a; i < b; ++i) e += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (e / (b - a)); };
        auto tilt = [&] (const std::vector<float>& v) { double hi = 0, all = 0; for (int i = 4411; i < T; ++i) { const double d = v[(size_t) i] - v[(size_t) i - 1]; hi += d * d; all += (double) v[(size_t) i] * v[(size_t) i]; } return hi / all; };   // 2 for white noise
        wts::Params n = q; n.noiseLevel = 0.5f; const auto white = minus (go (n));
        wts::Params k = n; k.noiseColor = 1.0f; const auto pink = minus (go (k));
        wts::Params h = n; h.noiseHp = 4000.0f; const auto high = minus (go (h));
        std::snprintf (m, sizeof m, "noise: white rms %.4f, pink %.4f (same level within 2 dB), difference energy %.2f / %.2f (white / pink)", rms (white, 4410, T), rms (pink, 4410, T), tilt (white), tilt (pink));
        check (rms (white, 4410, T) > 0.02 && std::abs (20 * std::log10 (rms (pink, 4410, T) / rms (white, 4410, T))) < 2.0 && tilt (white) > 1.6 && tilt (pink) < 0.6, m);       // white noise would be 2 without the 20 kHz filter in the path
        std::snprintf (m, sizeof m, "noise high-pass 4 kHz: rms %.4f (%.1f dB), brighter (%.2f)", rms (high, 4410, T), 20 * std::log10 (rms (high, 4410, T) / rms (white, 4410, T)), tilt (high));
        check (rms (high, 4410, T) < 0.95 * rms (white, 4410, T) && tilt (high) > tilt (white), m);
        {
            wts::Params a = n, c = q; a.cutoffHz = c.cutoffHz = 400.0f;
            const auto x = go (a), y = go (c); std::vector<float> d ((size_t) T); for (int i = 0; i < T; ++i) d[(size_t) i] = x[(size_t) i] - y[(size_t) i];
            std::snprintf (m, sizeof m, "the noise goes through filter 1 (cutoff 400 Hz: %.1f dB against the open filter)", 20 * std::log10 (rms (d, 4410, T) / rms (white, 4410, T)));
            check (rms (d, 4410, T) < 0.3 * rms (white, 4410, T), m);
        }
        {   // the other position: behind the filters the low-pass does not take the noise away
            wts::Params a = n, c = q; a.cutoffHz = c.cutoffHz = 400.0f; a.noisePost = true;
            const auto x = go (a), y = go (c); std::vector<float> d ((size_t) T); for (int i = 0; i < T; ++i) d[(size_t) i] = x[(size_t) i] - y[(size_t) i];
            std::snprintf (m, sizeof m, "noise behind the filter: at cutoff 400 Hz it stays at %.1f dB against the open filter, still white (%.2f)", 20 * std::log10 (rms (d, 4410, T) / rms (white, 4410, T)), tilt (d));
            check (std::abs (20 * std::log10 (rms (d, 4410, T) / rms (white, 4410, T))) < 1.0 && tilt (d) > 1.6, m);
            a.noiseColor = 0.4f; a.noiseHp = 300.0f; a.unison = 3; a.detuneCents = 10.0f; a.stereoSpread = 0.7f;
            std::vector<Ev> evs { { 0, { 0x90, 60, 100 } }, { 9000, { 0x90, 60, 90 } } };
            for (int k2 = 0; k2 < 20; ++k2) evs.push_back ({ 15000 + 10 * k2, { 0x90, (juce::uint8) (40 + k2), 80 } });
            const auto z = render (evs, T, sr, a, [] { return 512; });
            check (allFinite (z) && render (evs, T, sr, a, [] { return 1; }) == z && render (evs, T, sr, a, [] { return 17; }) == z && render (evs, T, sr, a, [] { return 64; }) == z,
                   "noise behind the filters with stereo unison and stealing: bit-identical at blocks 1/17/64/512");
        }
        {
            wts::Params c = q; c.clickLevel = 0.8f; c.clickMs = 15.0f; wts::Params pre = c; pre.clickPre = true;
            wts::Params cf = c, pf = pre, qf = q; cf.cutoffHz = pf.cutoffHz = qf.cutoffHz = 400.0f;
            const auto q4 = go (qf), post4 = go (cf), pre4 = go (pf);
            auto burst = [&] (const std::vector<float>& a, const std::vector<float>& b) { double e = 0; for (int i = 0; i < 1500; ++i) e += (double) (a[(size_t) i] - b[(size_t) i]) * (a[(size_t) i] - b[(size_t) i]); return std::sqrt (e / 1500); };
            const double openPost = burst (go (c), plain), openPre = burst (go (pre), plain), lpPost = burst (post4, q4), lpPre = burst (pre4, q4);
            std::snprintf (m, sizeof m, "click before the filter: open filter %.1f dB against after (amp attack 5 ms), at 400 Hz cutoff %.1f dB", 20 * std::log10 (openPre / openPost), 20 * std::log10 (lpPre / lpPost));
            check (openPre > 0.2 * openPost && openPre < 1.5 * openPost && lpPre < 0.4 * lpPost, m);
        }
        {
            wts::Params a = q; a.noiseLevel = 0.7f; a.noiseColor = 0.4f; a.noiseHp = 300.0f; a.clickLevel = 0.5f; a.clickPre = true; a.unison = 3; a.detuneCents = 10.0f; a.stereoSpread = 0.7f;
            std::vector<Ev> evs { { 0, { 0x90, 60, 100 } }, { 9000, { 0x90, 60, 90 } } };
            for (int k2 = 0; k2 < 20; ++k2) evs.push_back ({ 15000 + 10 * k2, { 0x90, (juce::uint8) (40 + k2), 80 } });
            const auto x = render (evs, T, sr, a, [] { return 512; });
            check (allFinite (x) && render (evs, T, sr, a, [] { return 1; }) == x && render (evs, T, sr, a, [] { return 17; }) == x && render (evs, T, sr, a, [] { return 64; }) == x && go (a) == go (a),
                   "noise and pre-filter click with stereo unison and stealing: deterministic, bit-identical at blocks 1/17/64/512");
        }
    }


    std::puts ("round 4, M02: aliasing of the per-voice saturation, ladder compensation");
    {
        char m[256];
        const int N = 32768;
        auto worstAlias = [&] (int note, float amt, bool adaa, bool unity)
        {
            wts::Params sp; sp.wtPos = 2.0f / 3.0f; sp.cutoffHz = 20000.0f; sp.resonance = 0.0f; sp.filterEnvOct = 0.0f; sp.amp.sustain = 1.0f; sp.preSat = amt; sp.preSatAdaa = adaa; (void) unity;
            const auto o = render ({ { 0, { 0x90, (juce::uint8) note, 127 } } }, N + 8192, sr, sp, [] { return 480; });
            std::vector<float> d ((size_t) N * 2, 0.0f);
            for (int i = 0; i < N; ++i) d[(size_t) i] = o[(size_t) (8192 + i)];
            juce::dsp::WindowingFunction<float> w ((size_t) N, juce::dsp::WindowingFunction<float>::blackmanHarris);
            w.multiplyWithWindowingTable (d.data(), (size_t) N);
            juce::dsp::FFT fft (15); fft.performFrequencyOnlyForwardTransform (d.data());
            const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0), binHz = sr / N;
            std::vector<char> nearH ((size_t) N / 2, 0);
            for (int k = 1; k * f0 < sr * 0.5 + 100; ++k) { const int c = (int) std::lround (k * f0 / binHz); for (int j = c - 6; j <= c + 6; ++j) if (j >= 0 && j < N / 2) nearH[(size_t) j] = 1; }
            double top = 0, worst = 0;
            for (int j = 12; j < N / 2; ++j) { top = std::max (top, (double) d[(size_t) j]); if (! nearH[(size_t) j]) worst = std::max (worst, (double) d[(size_t) j]); }
            return 20.0 * std::log10 (worst / top);
        };
        for (float amt : { 0.5f, 1.0f })
        {
            std::printf ("    [info] pre_sat %.1f, saw, filter open, worst inharmonic bin re strongest partial at C4/C5/C6/C7:\n      plain %6.1f %6.1f %6.1f %6.1f dB\n      ADAA  %6.1f %6.1f %6.1f %6.1f dB\n", amt,
                         worstAlias (60, amt, false, false), worstAlias (72, amt, false, false), worstAlias (84, amt, false, false), worstAlias (96, amt, false, false),
                         worstAlias (60, amt, true, false), worstAlias (72, amt, true, false), worstAlias (84, amt, true, false), worstAlias (96, amt, true, false));
        }
        std::printf ("    [info] without pre_sat: %6.1f %6.1f %6.1f %6.1f dB\n", worstAlias (60, 0.0f, true, false), worstAlias (72, 0.0f, true, false), worstAlias (84, 0.0f, true, false), worstAlias (96, 0.0f, true, false));
        check (worstAlias (72, 1.0f, true, false) <= -50.0, "pre_sat 1.0 with ADAA: worst inharmonic bin at C5 is at most -50 dB");

        // level of one partial (Goertzel), 0.5 .. 1 s of a held note
        auto partial = [&] (const wts::Params& x, int note, double hz, float vel)
        {
            const auto o = render ({ { 0, { 0x90, (juce::uint8) note, (juce::uint8) vel } } }, 88200, sr, x, [] { return 480; });
            double re = 0, im = 0, sw = 0;
            for (int i = 22050; i < 88200; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * (i - 22050) / 66150.0), ph = 6.283185307179586 * hz * i / sr; re += w * o[(size_t) i] * std::cos (ph); im += w * o[(size_t) i] * std::sin (ph); sw += w; }
            return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / sw + 1e-30);
        };
        {
            wts::Params a; a.wtPos = 2.0f / 3.0f; a.cutoffHz = 20000.0f; a.resonance = 0.0f; a.filterEnvOct = 0.0f; a.amp.sustain = 1.0f; a.preSat = 1.0f;
            wts::Params b = a; b.preSatAdaa = false;
            const double f0 = 440.0 * std::pow (2.0, (72 - 69) / 12.0);
            std::printf ("    [info] ADAA also averages neighbouring samples: partial at %.1f kHz is %.1f dB below the plain saturation (%.1f kHz: %.1f dB)\n",
                         19 * f0 / 1000.0, partial (b, 72, 19 * f0, 127) - partial (a, 72, 19 * f0, 127), f0 / 1000.0, partial (b, 72, f0, 127) - partial (a, 72, f0, 127));
        }
        // ladder: passband level (fundamental of a low saw, far below the cutoff) against resonance 0, at normal voice level
        std::printf ("    [info] ladder passband (65 Hz saw, cutoff 2 kHz) against resonance 0, in dB:\n      comp     res 0.3   0.5   0.7   0.9\n");
        double loss75 = 0.0, loss0 = 0.0;
        for (float comp : { 0.0f, 0.5f, 0.75f, 1.0f })
        {
            wts::Params a; a.wtPos = 2.0f / 3.0f; a.cutoffHz = 20000.0f; a.resonance = 0.0f; a.filterEnvOct = 0.0f; a.amp.sustain = 1.0f; a.f2Type = 1; a.f2Hz = 2000.0f; a.f2Res = 0.0f; a.f2Comp = comp;
            const double ref = partial (a, 36, 65.406, 100);
            double d[4]; int k = 0; for (float res : { 0.3f, 0.5f, 0.7f, 0.9f }) { a.f2Res = res; d[k++] = partial (a, 36, 65.406, 100) - ref; }
            std::printf ("      %4.2f    %6.1f %5.1f %5.1f %5.1f\n", comp, d[0], d[1], d[2], d[3]);
            if (comp == 0.75f) loss75 = std::min (d[0], std::min (d[1], d[2]));
            if (comp == 0.0f) loss0 = d[1];
        }
        {   // the same small-signal (linear, no saturation): (1 + comp k) / (1 + k)
            std::printf ("    [info] the same at very low level (linear):\n");
            for (float comp : { 0.0f, 0.5f, 0.75f })
            {
                double d[4]; int k = 0;
                auto level = [&] (double res) { wts::Filter2 f; f.setCoefficients (2000.0, res, 0.0, sr, comp); double re = 0, im = 0; for (int i = 0; i < 88200; ++i) { const double ph = 6.283185307179586 * 65.406 * i / sr; const double y = f.process (wts::Filter2::Ladder, (float) (0.01 * std::sin (ph))); if (i >= 22050) { re += y * std::cos (ph); im += y * std::sin (ph); } } return 10.0 * std::log10 (re * re + im * im + 1e-30); };
                const double ref = level (0.0); for (double res : { 0.3, 0.5, 0.7, 0.9 }) d[k++] = level (res) - ref;
                std::printf ("      %4.2f    %6.1f %5.1f %5.1f %5.1f\n", comp, d[0], d[1], d[2], d[3]);
            }
        }
        std::snprintf (m, sizeof m, "ladder comp 0.75 keeps the passband within 2 dB up to resonance 0.7 (worst %.1f dB; without comp %.1f dB at 0.5)", loss75, loss0);
        check (loss75 >= -2.0 && loss0 < -6.0, m);
        for (float comp : { 0.0f, 0.75f, 1.0f })
        {
            wts::Filter2 f, g; f.setCoefficients (1000.0, 1.0, 0.0, sr, comp);
            float pk = 0.0f, late = 0.0f; std::mt19937 rng (7);
            for (int i = 0; i < 88200; ++i) { const float x = i < 4410 ? 0.3f * ((float) rng() / (float) rng.max() - 0.5f) : 0.0f; const float y = f.process (wts::Filter2::Ladder, x); pk = std::max (pk, std::abs (y)); if (i > 66150) late = std::max (late, std::abs (y)); }
            (void) g;
            float loud = 0.0f; wts::Filter2 h; h.setCoefficients (1000.0, 1.0, 1.0, sr, comp);
            for (int i = 0; i < 44100; ++i) loud = std::max (loud, std::abs (h.process (wts::Filter2::Ladder, i % 200 < 100 ? 1.0f : -1.0f)));
            std::snprintf (m, sizeof m, "ladder comp %.2f at full resonance: self-oscillation %.2f without input, at most %.2f with a full-scale square and drive", comp, late, loud);
            check (late > 0.02f && late < 1.0f && loud < 1.2f && std::isfinite (pk), m);       // the self-oscillation of this ladder is small (about 0.04), with or without comp
        }
    }


    std::puts ("round 4, M01: free-running drift and extra voice variance");
    {
        char m[256];
        // frequency of a sine in windows of 0.25 s (interpolated zero crossings), as cents around 440 Hz
        auto centsTrack = [&] (const std::vector<float>& o, int from)
        {
            std::vector<double> c; double first = -1.0, last = 0.0; int n = 0; int w = from + 11025;
            for (int i = from + 1; i < (int) o.size(); ++i)
            {
                if (o[(size_t) (i - 1)] <= 0.0f && o[(size_t) i] > 0.0f)
                {
                    const double t = i - 1 + (double) -o[(size_t) (i - 1)] / ((double) o[(size_t) i] - o[(size_t) (i - 1)]);
                    if (first < 0.0) first = t; else { ++n; last = t; }
                }
                if (i >= w) { if (n > 10) c.push_back (1200.0 * std::log2 (n * sr / (last - first) / 440.0)); first = -1.0; n = 0; w += 11025; }
            }
            return c;
        };
        auto stats = [] (const std::vector<double>& c, double& rmsC, double& pk) { double e = 0; pk = 0; for (double x : c) { e += x * x; pk = std::max (pk, std::abs (x)); } rmsC = std::sqrt (e / (double) c.size()); };
        wts::Params q; q.wtPos = 0.0f; q.cutoffHz = 20000.0f; q.resonance = 0.0f; q.filterEnvOct = 0.0f; q.amp.sustain = 1.0f; q.driftCents = 6.0f;
        const std::vector<Ev> one { { 0, { 0x90, 69, 100 } } };
        const int longT = (int) (sr * 120.0);
        double rOld, pOld, rNew, pNew;
        stats (centsTrack (render (one, longT, sr, q, [] { return 512; }), 4410), rOld, pOld);
        wts::Params f = q; f.driftMode = 1;
        const auto track = centsTrack (render (one, longT, sr, f, [] { return 512; }), 4410);
        stats (track, rNew, pNew);
        std::snprintf (m, sizeof m, "drift 6 ct, 120 s: per note rms %.2f ct / peak %.2f ct; free running rms %.2f ct / peak %.2f ct", rOld, pOld, rNew, pNew);
        check (rNew > 2.0 && rNew < 4.2 && pNew <= 6.1 && pNew > 4.0, m);
        double cov = 0.0, var = 0.0, mean = 0.0; for (double x : track) mean += x / (double) track.size();
        for (size_t i = 0; i < track.size(); ++i) { var += (track[i] - mean) * (track[i] - mean); if (i > 0) cov += (track[i] - mean) * (track[i - 1] - mean); }
        std::snprintf (m, sizeof m, "free drift is slow: correlation of successive 0.25-s windows %.2f, mean %.2f ct", cov / var, mean);
        check (cov / var > 0.65 && std::abs (mean) < 1.0, m);
        {   // the walk depends on time and voice only, not on the notes played before
            wts::Params a = f; a.amp.release = 0.01f;
            const int T = 441000, at = 220500;
            const auto x = render ({ { 0, { 0x90, 69, 100 } }, { 22050, { 0x80, 69, 0 } }, { at, { 0x90, 69, 100 } } }, T, sr, a, [] { return 512; });
            const auto y = render ({ { at, { 0x90, 69, 100 } } }, T, sr, a, [] { return 512; });
            double d = 0.0; for (int i = at + 8820; i < T; ++i) d = std::max (d, (double) std::abs (x[(size_t) i] - y[(size_t) i]));
            const auto cx = centsTrack (x, at + 8820);
            double pp = 0.0; for (double v : cx) pp = std::max (pp, std::abs (v - cx.front()));
            std::snprintf (m, sizeof m, "free drift runs on across notes: with or without an earlier note the same (diff %.1e), and it moves (%.2f ct over 5 s)", d, pp);
            check (d < 1.0e-3 && pp > 0.3, m);
        }
        {   // two voices wander independently: the second note sits on voice 1 once the first one is gone
            wts::Params a = f; a.amp.release = 0.01f;
            const auto b = centsTrack (render ({ { 0, { 0x90, 50, 100 } }, { 0, { 0x90, 69, 100 } }, { 100, { 0x80, 50, 0 } } }, longT, sr, a, [] { return 512; }), 4410);
            double ma = 0, mb = 0, ab = 0, aa = 0, bb = 0; const size_t n = std::min (track.size(), b.size());
            for (size_t i = 0; i < n; ++i) { ma += track[i] / (double) n; mb += b[i] / (double) n; }
            for (size_t i = 0; i < n; ++i) { ab += (track[i] - ma) * (b[i] - mb); aa += (track[i] - ma) * (track[i] - ma); bb += (b[i] - mb) * (b[i] - mb); }
            const double r = ab / std::sqrt (aa * bb);
            std::snprintf (m, sizeof m, "free drift of voice 0 and voice 1 is unrelated (correlation %.2f over 120 s)", r);
            check (std::abs (r) < 0.3, m);
        }
        {   // voice variance: 24 notes one after the other
            const int gap = 44100, T = gap * 24;
            wts::Params a = q; a.driftCents = 0.0f; a.voiceVar = 1.0f; a.amp.decay = 1.0f; a.amp.sustain = 0.0f; a.amp.release = 0.005f;
            wts::Params b = a; b.voiceVar = 0.0f;
            std::vector<Ev> ev; for (int k = 0; k < 24; ++k) { ev.push_back ({ k * gap, { 0x90, 69, 100 } }); ev.push_back ({ k * gap + 40000, { 0x80, 69, 0 } }); }
            const auto x = render (ev, T, sr, a, [] { return 512; }), y = render (ev, T, sr, b, [] { return 512; });
            auto rmsAt = [] (const std::vector<float>& o, int from, int n) { double e = 0; for (int i = from; i < from + n; ++i) e += (double) o[(size_t) i] * o[(size_t) i]; return std::sqrt (e / n); };
            double cLo = 1e9, cHi = -1e9, dLo = 1e9, dHi = -1e9;
            for (int k = 0; k < 24; ++k)
            {
                const std::vector<float> seg (x.begin() + k * gap, x.begin() + k * gap + 15436);
                const auto c = centsTrack (seg, 2205); const double cc = c.empty() ? 0.0 : c.front();
                const double fall = 20.0 * std::log10 (rmsAt (x, k * gap + 22050, 2205) / rmsAt (x, k * gap + 4410, 2205));   // -> -24 dB at decay 1 s
                cLo = std::min (cLo, cc); cHi = std::max (cHi, cc); dLo = std::min (dLo, fall); dHi = std::max (dHi, fall);
            }
            const double plainFall = 20.0 * std::log10 (rmsAt (y, 22050, 2205) / rmsAt (y, 4410, 2205));
            std::snprintf (m, sizeof m, "voice variance, 24 notes: pitch %.2f .. %.2f ct, level fall in 0.4 s %.1f .. %.1f dB (without: %.1f dB)", cLo, cHi, dLo, dHi, plainFall);
            check (cLo >= -3.05 && cHi <= 3.05 && cHi - cLo > 3.0 && dLo >= plainFall * 1.11 && dHi <= plainFall * 0.90 && dHi - dLo > 2.0, m);
        }
        {   // pan: mono voice placed left or right by at most 0.12
            double lo = 1e9, hi = -1e9;
            wts::Params a = q; a.driftCents = 0.0f; a.voiceVar = 1.0f; a.amp.release = 0.001f;
            for (int k = 0; k < 16; ++k)
            {
                wts::SynthEngine e; e.prepare (sr); e.setParams (a); e.reset();
                juce::AudioBuffer<float> b (2, 22050); b.clear(); juce::MidiBuffer md;
                for (int n = 0; n <= k; ++n) { const juce::uint8 on[3] = { 0x90, (juce::uint8) (60 + n), 100 }; md.addEvent (on, 3, 0); const juce::uint8 off[3] = { 0x80, (juce::uint8) (60 + n), 0 }; if (n < k) md.addEvent (off, 3, 0); }
                e.render (b, md, 0, 22050);
                const double db = 20.0 * std::log10 (b.getRMSLevel (0, 4410, 17640) / b.getRMSLevel (1, 4410, 17640));
                lo = std::min (lo, db); hi = std::max (hi, db);
            }
            std::snprintf (m, sizeof m, "voice variance pans single notes: left/right %.2f .. %.2f dB", lo, hi);
            check (hi - lo > 0.5 && lo > -3.0 && hi < 3.0, m);
        }
        {
            wts::Params a = q; a.wtPos = 0.5f; a.driftMode = 1; a.voiceVar = 1.0f; a.unison = 5; a.detuneCents = 12.0f; a.stereoSpread = 0.8f; a.f2Type = 1; a.f2Hz = 3000.0f; a.amp.decay = 0.3f; a.amp.sustain = 0.4f;
            std::vector<Ev> evs { { 0, { 0x90, 60, 100 } }, { 9000, { 0x90, 64, 90 } } };
            for (int k = 0; k < 20; ++k) evs.push_back ({ 15000 + 10 * k, { 0x90, (juce::uint8) (40 + k), 80 } });
            const int T = 44100;
            const auto x = render (evs, T, sr, a, [] { return 512; });
            check (allFinite (x) && render (evs, T, sr, a, [] { return 1; }) == x && render (evs, T, sr, a, [] { return 17; }) == x && render (evs, T, sr, a, [] { return 64; }) == x && render (evs, T, sr, a, [] { return 512; }) == x,
                   "free drift and voice variance with unison, filter 2 and stealing: deterministic, bit-identical at blocks 1/17/64/512");
        }
    }


    std::puts ("round 4: new settings are neutral while their amount is zero");
    {
        wts::Params q; q.wtPos = 0.6f; q.cutoffHz = 2500.0f; q.resonance = 0.3f; q.unison = 3; q.detuneCents = 10.0f; q.stereoSpread = 0.6f; q.clickLevel = 0.0f; q.driftCents = 0.0f; q.varAmt = 0.5f;
        const std::vector<Ev> ev { { 0, { 0x90, 60, 100 } }, { 3000, { 0x90, 64, 120 } }, { 12000, { 0x80, 60, 0 } } };
        const int T = 33075;
        auto go = [&] (const wts::Params& x) { return render (ev, T, sr, x, [] { return 512; }); };
        const auto plain = go (q);
        auto same = [&] (const char* what, const std::function<void (wts::Params&)>& change) { wts::Params x = q; change (x); check (go (x) == plain, what); };
        same ("M03: noise colour and high-pass without level", [] (wts::Params& x) { x.noiseColor = 1.0f; x.noiseHp = 4000.0f; });
        same ("M03: click before the filter without a click", [] (wts::Params& x) { x.clickPre = true; });
        same ("noise behind the filters without noise", [] (wts::Params& x) { x.noisePost = true; });
        same ("M02: ladder compensation without filter 2", [] (wts::Params& x) { x.f2Comp = 0.75f; });
        same ("M01: free drift mode without drift", [] (wts::Params& x) { x.driftMode = 1; });
        same ("M04: start phase with a free-running LFO, LFO delays without a routing", [] (wts::Params& x) { x.lfo1Phase = 0.25f; x.lfo2DelayMs = 500.0f; x.lfo2FadeMs = 500.0f; });
        same ("M05: note priority and glide modes in poly mode", [] (wts::Params& x) { x.monoPrio = 2; x.glideMode = 1; x.glideFingered = true; x.glideSec = 0.2f; });
    }

    std::printf (failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
