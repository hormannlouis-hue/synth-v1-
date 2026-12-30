#include "PluginProcessor.h"
#include <chrono>
#include "FactoryPresets.h"
#include "Presets.h"
#include "PluginEditor.h"
#include "Hall2Mix.h"
#include "Effects.h"
#include "WtGen.h"
#include "MidiExport.h"

// Stepped bipolar parameters round-trip through the step grid and can come back as +-1e-7 instead of exactly 0 (platform dependent); a neutral setting must stay neutral.
static inline float snapZero (float v) noexcept { return std::abs (v) < 1.0e-4f ? 0.0f : v; }

// Drawn data, in this order: curve 1 {x2..x15, y1..y16, b1..b15}, curve 2, steps v1..v32 (the first point sits at 0, the last one at 1)
juce::String WTSynthProcessor::moveDataId (int k)
{
    if (k >= 2 * kCurveData) return "st_v" + juce::String (k - 2 * kCurveData + 1);
    const juce::String c (k < kCurveData ? "c1_" : "c2_"); const int i = k % kCurveData;
    if (i < wts::kCurvePoints - 2) return c + "x" + juce::String (i + 2);
    if (i < 2 * wts::kCurvePoints - 2) return c + "y" + juce::String (i - (wts::kCurvePoints - 2) + 1);
    return c + "b" + juce::String (i - (2 * wts::kCurvePoints - 2) + 1);
}
static juce::String moveDataName (int k)
{
    const auto id = WTSynthProcessor::moveDataId (k);
    if (id.startsWith ("st_v")) return "Step " + id.substring (4);
    return "Curve " + id.substring (1, 2) + (id[3] == 'x' ? " Position " : id[3] == 'y' ? " Height " : " Bend ") + id.substring (4);
}
static float moveDataDefault (int k)            // an even up and down (three points); further points continue in a zigzag
{
    if (k >= 2 * WTSynthProcessor::kCurveData) return 0.0f;
    const int i = k % WTSynthProcessor::kCurveData;
    if (i < wts::kCurvePoints - 2) return i == 0 ? 0.5f : 0.5f + 0.5f * (float) i / (float) (wts::kCurvePoints - 2);
    if (i < 2 * wts::kCurvePoints - 2) return ((i - (wts::kCurvePoints - 2)) & 1) != 0 ? 1.0f : -1.0f;
    return 0.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout WTSynthProcessor::createLayout()
{
    using namespace juce;
    struct Kept      // WT Synth FX has the effects alone
    {
        AudioProcessorValueTreeState::ParameterLayout all;
        void add (std::unique_ptr<RangedAudioParameter> p) { if (! wts::kFxEdition || wts::belongsToFx (p->paramID)) all.add (std::move (p)); }
    } layout;
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Master",
                NormalisableRange<float> (-48.0f, 6.0f, 0.01f, 2.5f), -6.0f,
                AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "wt_pos", 1 }, "WT Position",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.667f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "filter_mode", 1 }, "Filter Mode",
                StringArray { "Lowpass", "Highpass", "Bandpass" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "cutoff", 1 }, "Cutoff",
                NormalisableRange<float> (20.0f, 20000.0f, 0.01f, 0.3f), 12000.0f,
                AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "resonance", 1 }, "Resonance",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.2f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "flt_env_amt", 1 }, "Filter Env Amount",
                NormalisableRange<float> (-7.0f, 7.0f, 0.01f), 3.0f, AudioParameterFloatAttributes().withLabel ("oct")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive",
                NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));

    // Melody generator (off by default: without it the plugin behaves exactly as before)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gen_on", 1 }, "Melody On", false));
    {
        StringArray names; for (int i = 0; i < wts::numProfiles(); ++i) names.add (String::fromUTF8 (wts::profileName (i)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_profile", 1 }, "Melody Profile", names, 0));
    }
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gen_build", 1 }, "Buildup", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_rs", 1 }, "Melody Seed A", 0, 99999, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_ts", 1 }, "Melody Seed B", 0, 99999, 1));

    // Effects (stage 2): distortion mode (amount is the `drive` parameter) and echo
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "drive_mode", 1 }, "Distortion Mode", StringArray { "Soft", "Hard", "Fold" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_mix", 1 }, "Echo Mix", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "echo_sync", 1 }, "Echo Sync",
                StringArray { "Free", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "3/4", "1 Bar" }, 3));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_time", 1 }, "Echo Time",
                NormalisableRange<float> (10.0f, 1500.0f, 0.1f, 0.5f), 300.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_fb", 1 }, "Echo Feedback", NormalisableRange<float> (0.0f, 0.95f, 0.0001f), 0.35f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_lp", 1 }, "Echo Low-pass",
                NormalisableRange<float> (500.0f, 16000.0f, 1.0f, 0.4f), 5000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_hp", 1 }, "Echo High-pass",
                NormalisableRange<float> (20.0f, 2000.0f, 1.0f, 0.4f), 100.0f, AudioParameterFloatAttributes().withLabel ("Hz")));

    // Voices (stage 1c)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice_mode", 1 }, "Voice Mode", StringArray { "Poly", "Mono", "Legato" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "glide", 1 }, "Glide",
                NormalisableRange<float> (0.0f, 2.0f, 0.001f, 0.4f), 0.0f, AudioParameterFloatAttributes().withLabel ("s")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "unison", 1 }, "Unison", StringArray { "1", "2", "3", "4", "5", "6", "7" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "detune", 1 }, "Unison Detune",
                NormalisableRange<float> (0.0f, 100.0f, 0.01f), 12.0f, AudioParameterFloatAttributes().withLabel ("ct")));

    // Sub oscillator and LFO (stage 1+: sub first, then LFO)
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sub_level", 1 }, "Sub Level", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_wave", 1 }, "Sub Wave", StringArray { "Sinus", "Rechteck" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_oct", 1 }, "Sub Octave", StringArray { "-1", "-2", "0" }, 0));   // "0" appended later: sub at the played pitch (808)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sub_bypass", 1 }, "Sub Distortion Routing", StringArray { "Verzerrt", "Sauber" }, 0));   // Sauber = sub bypasses the distortion
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_dest", 1 }, "LFO Destination", StringArray { "Aus", "Cutoff", "Pitch", "Welle" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_shape", 1 }, "LFO Shape", StringArray { "Sinus", "Dreieck", "Rechteck", String::fromUTF8 ("S\xc3\xa4ge") }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo_rate", 1 }, "LFO Rate",
                NormalisableRange<float> (0.01f, 20.0f, 0.001f, 0.4f), 2.0f, AudioParameterFloatAttributes().withLabel ("Hz")));   // roadmap 1d: down to 0.01 Hz (was 0.05)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo_sync", 1 }, "LFO Sync",
                StringArray { "Frei", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1 Takt", "2 Takte", "4 Takte", "8 Takte" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo_depth", 1 }, "LFO Depth", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));

    // Added later (only appended): stereo unison width, pitch envelope (808 drop), tone low-pass in front of the distortion
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "spread", 1 }, "Unison Stereo Spread", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch_env_amt", 1 }, "Pitch Envelope Amount",
                NormalisableRange<float> (0.0f, 36.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withLabel ("st")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch_env_ms", 1 }, "Pitch Envelope Time",
                NormalisableRange<float> (5.0f, 500.0f, 0.1f, 0.4f), 60.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone (before distortion)",
                NormalisableRange<float> (200.0f, 20000.0f, 1.0f, 0.3f), 20000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "accent", 1 }, "Accent Filter", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f));
    StringArray srcNames, dstNames;          // matrix sources and targets, filled below
    auto addSlots = [&] (int from, int to)
    {
        for (int k = from; k <= to; ++k)
        {
            const String n (k);
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "m" + n + "_src", 1 }, "Mod " + n + " Source", srcNames, 0));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "m" + n + "_dst", 1 }, "Mod " + n + " Target", dstNames, 0));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "m" + n + "_amt", 1 }, "Mod " + n + " Amount", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "m" + n + "_via", 1 }, "Mod " + n + " Via", srcNames, 0));
        }
    };
    auto timeRange = [] { return NormalisableRange<float> (0.0005f, 10.0f, 0.0001f, 0.3f); };
    auto addEnv = [&] (const char* pre, const char* name, float a, float d, float s, float r)
    {
        const String id (pre), nm (name);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_a", 1 }, nm + " Attack",  timeRange(), a, AudioParameterFloatAttributes().withLabel ("s")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_d", 1 }, nm + " Decay",   timeRange(), d, AudioParameterFloatAttributes().withLabel ("s")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_s", 1 }, nm + " Sustain", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), s));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_r", 1 }, nm + " Release", timeRange(), r, AudioParameterFloatAttributes().withLabel ("s")));
    };
    addEnv ("amp", "Amp",    0.005f, 0.3f, 0.7f, 0.2f);
    addEnv ("flt", "Filter", 0.001f, 0.4f, 0.2f, 0.3f);
    // Melody generator, round 2 (appended): key, scale, note length, number source, reading, start digit, automatic build-up
    {
        StringArray roots { "Auto", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_root", 1 }, "Melody Key", roots, 0));
        StringArray sc { "Auto" }; for (int i = 0; i < wts::numScales(); ++i) sc.add (String::fromUTF8 (wts::scaleName (i)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_scale", 1 }, "Melody Scale", sc, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gen_len", 1 }, "Melody Note Length", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));   // 0 = profile default
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_source", 1 }, "Melody Source",
                    StringArray { "Formel", String::fromUTF8 ("\xcf\x80"), "e", String::fromUTF8 ("\xe2\x88\x9a" "2"), "Fibonacci", "Primzahlen" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_reading", 1 }, "Melody Reading", StringArray { "Ton", "Schritte" }, 0));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "gen_offset", 1 }, "Melody Start Digit", 0, 9999, 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gen_auto", 1 }, "Buildup Automatic", false));
        // Sound-Plan Paket 1 (appended; IDs never renamed). All new switches/knobs are listening decisions, see docs/Hoer-Checkliste.md.
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "xover_hz", 1 }, "Distortion Crossover (LR4)", NormalisableRange<float> (60.0f, 300.0f, 1.0f, 0.6f), 150.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "xover_dry", 1 }, "Bass Band Dry (past distortion)", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sub_phase", 1 }, "Sub Phase", NormalisableRange<float> (0.0f, 360.0f, 1.0f), 0.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "fund_remove", 1 }, "Remove Fundamental", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dist_aa", 1 }, "Distortion Antialiasing", StringArray { "Oversampling", "ADAA" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "dist_bias", 1 }, "Distortion Asymmetry", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "dist_fb", 1 }, "Distortion Feedback", NormalisableRange<float> (0.0f, 0.8f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "dist_comp", 1 }, "Distortion Auto-Gain", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_duck", 1 }, "Echo Duck (dB)", NormalisableRange<float> (0.0f, 12.0f, 0.1f), 0.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "limiter", 1 }, "Output Limiter (-0.3 dB)", true));
        {   // Paket 2 oscillator extras (appended; defaults = off)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc_warp", 1 }, "Phase Warp", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pm_depth", 1 }, "PM Depth", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "pm_ratio", 1 }, "PM Ratio", StringArray { "1:1", "2:1", "3:2" }, 0));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sync_ratio", 1 }, "Hard Sync Ratio", NormalisableRange<float> (1.0f, 4.0f, 0.001f), 1.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ring_mix", 1 }, "Ring Mod", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "ring_ratio", 1 }, "Ring Ratio", StringArray { "0.5", "1.5", "2", "3" }, 1));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "click_level", 1 }, "Noise Click", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "click_ms", 1 }, "Click Time (ms)", NormalisableRange<float> (5.0f, 25.0f, 0.1f), 12.0f));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "click_color", 1 }, "Click Colour", StringArray { "White", "Pink" }, 0));
        }
        {   // Paket 2 unison character (appended; defaults = off)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "uni_shape", 1 }, "Unison Shape", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { "uni_rand_phase", 1 }, "Unison Random Phase", false));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "uni_wt_spread", 1 }, "Unison WT Spread", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drift_cents", 1 }, "Pitch Drift (ct)", NormalisableRange<float> (0.0f, 6.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "var_amt", 1 }, "Voice Variance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        }
        {   // Paket 2 second filter (appended; Off = no change to the sound)
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "f2_type", 1 }, "Filter 2", StringArray { "Off", "Ladder 4-pole", "Sallen-Key 2-pole", "Ladder v2", "Sallen-Key v2" }, 0));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_cutoff", 1 }, "Filter 2 Cutoff", NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.3f), 1200.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_res", 1 }, "Filter 2 Resonance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.3f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_drive", 1 }, "Filter 2 Drive", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_env", 1 }, "Filter 2 Env (oct)", NormalisableRange<float> (-4.0f, 4.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_key", 1 }, "Filter 2 Key Track", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2_accmem", 1 }, "Accent Memory", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        }
        {   // Paket 2 space stage (appended; off = bit-identical to before)
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "chorus_mode", 1 }, "Chorus", StringArray { "Off", "I", "II", "I+II", "Ensemble" }, 0));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "chorus_mix", 1 }, "Chorus Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "disp_amt", 1 }, "Stereo Disperser", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        }
        {   // Paket 3 modulation matrix (appended; neutral = bit-identical)
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mod_vel_cut", 1 }, "Velocity > Cutoff", NormalisableRange<float> (-4.0f, 4.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mod_key_cut", 1 }, "Key > Cutoff", NormalisableRange<float> (-4.0f, 4.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mod_env_pitch", 1 }, "Mod Env > Pitch", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mod_lfo1_cut", 1 }, "LFO 1 > Cutoff", NormalisableRange<float> (-4.0f, 4.0f, 0.01f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "menv_a", 1 }, "Mod Env Attack", NormalisableRange<float> (0.5f, 2000.0f, 0.1f, 0.35f), 2.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "menv_d", 1 }, "Mod Env Decay", NormalisableRange<float> (5.0f, 5000.0f, 0.1f, 0.35f), 200.0f));
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lfo1_retrig", 1 }, "LFO 1 Key Retrigger", false));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo2_rate", 1 }, "LFO 2 Rate", NormalisableRange<float> (0.05f, 20.0f, 0.01f, 0.4f), 1.0f));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo2_shape", 1 }, "LFO 2 Shape", StringArray { "Smooth Random", "Sample & Hold" }, 0));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "macro_grit", 1 }, "Macro Grit", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "macro_motion", 1 }, "Macro Motion", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
            srcNames = { "Off", "Filter Env", "Mod Env", "LFO 1", "LFO 2", "Velocity", "Key", "Random", "Mod Wheel", "Grit", "Motion", "Aftertouch", "LFO 3", "Env 3", "Env 4", "Curve 1", "Curve 2", "Steps" };
            dstNames = { "Off", "Pitch", "WT Position", "Warp/PM", "Unison Detune", "Sub Level", "Click Level", "Cutoff", "Resonance", "Pre-Drive", "Dist Drive", "Echo Send", "LFO 1 Rate", "Sync Ratio", "Filter 2 Cutoff", "Filter 2 Resonance", "Warp", "PM", "Amp", "Pan", "Echo Time", "Space Mix", "Osc 2 Level", "Osc 2 Pitch", "Osc 2 Position", "Osc 2 Pulse Width", "Width", "Osc 3 Level", "Osc 3 Pitch", "Osc 3 Position", "PM Depths", "Timbre Drift", "Reverb Time",
                         "Osc 1 Level", "Sample Level", "Sample Pitch", "Sample Position", "Sample Tempo", "Sample Tone/Breath", "Sample Formant", "Sample Formant Key", "Sample Pitch Movement", "Sample Width", "Sample Stretch", "Sample Even/Odd", "Sample Tilt", "Sample A>B" };
            for (int t = dstNames.size(); t < wts::kModTargetList; ++t)          // targets in the effects, then spare entries: this list has its final length now
            {
                String name = "(frei " + String (t) + ")";
                for (int k = 0; k < wts::kNumFxMod; ++k) if (wts::kFxModTarget[k] == t) name = String::fromUTF8 (wts::kFxModNames[k]);
                for (int k = 0; k < wts::kNumHyMod; ++k) if (wts::kHyModTarget[k] == t) name = wts::kHyModNames[k];
                for (int k = 0; k < wts::kNumKoMod; ++k) if (wts::kKoModTarget[k] == t) name = wts::kKoModNames[k];
                if (t == wts::kFmDepthTarget) name = wts::kFmDepthName;
                for (int k = 0; k < (int) std::size (wts::kPlModTarget); ++k) if (wts::kPlModTarget[k] == t) name = wts::kPlModNames[k];
                for (int k = 0; k < wts::kNumC5Mod; ++k) if (wts::kC5ModTarget[k] == t) name = wts::kC5ModNames[k];
                for (int k = 0; k < wts::kNumC6Mod; ++k) if (wts::kC6ModTarget[k] == t) name = wts::kC6ModNames[k];
                dstNames.add (name);
            }
            addSlots (1, 8);                                  // slots 9..16 are appended at the end of the list
        }
        {   // wavetable choice: 0 = classic (sine, triangle, saw, square), 1.. = tables of the own generator (Source/WtGen.cpp)
            StringArray names { "Classic" };
            for (int i = 0; i < wts::wtgen::kNumTables; ++i) names.add (wts::wtgen::tableName (i));
            for (int i = 0; i < wts::wtgen::kNumCore; ++i) names.add ("Core " + String (wts::wtgen::coreName (i)));      // bank Core, appended
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "wt_table", 1 }, "Wavetable", names, 0));
        }
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "bend_range", 1 }, "Pitch Bend Range", StringArray { "+-2 st", "+-7 st", "+-12 st" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "attack_curve", 1 }, "Envelope Attack Curve", StringArray { "Analog", "S-Curve" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vel_amp", 1 }, "Velocity > Amp", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lfo2_voice", 1 }, "LFO 2 Per Voice", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "side_mono_hz", 1 }, "Side Mono Below (Hz, 0 = off)", NormalisableRange<float> (0.0f, 400.0f, 1.0f), 150.0f));   // roadmap 1c: decoupled from xover_hz   // roadmap step 1a, appended
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverb_mix", 1 }, "Reverb Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));   // roadmap step 2, appended
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverb_time", 1 }, "Reverb Time RT60 (s)", NormalisableRange<float> (0.3f, 12.0f, 0.01f, 0.4f), 2.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverb_damp", 1 }, "Reverb Damping", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverb_pre", 1 }, "Reverb Pre-Delay (ms)", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 15.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverb_low", 1 }, "Reverb Low Cut (Hz)", NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.4f), 200.0f));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "echo_mode", 1 }, "Echo Mode", StringArray { "Stereo", "Ping-Pong" }, 0));   // roadmap step 2, appended
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "echo_offset", 1 }, "Echo Stereo Offset", NormalisableRange<float> (0.0f, 0.5f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "arp_on", 1 }, "Arp On", false));   // roadmap step 3, appended
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "arp_mode", 1 }, "Arp Mode", StringArray { "Up", "Down", "Up-Down", "Random", "As Played" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "arp_rate", 1 }, "Arp Rate", StringArray { "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "1/2" }, 2));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "arp_gate", 1 }, "Arp Gate", NormalisableRange<float> (0.05f, 1.05f, 0.001f), 0.6f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "arp_swing", 1 }, "Arp Swing (%)", NormalisableRange<float> (50.0f, 75.0f, 0.1f), 50.0f));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "arp_oct", 1 }, "Arp Octaves", StringArray { "1", "2", "3", "4" }, 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "arp_latch", 1 }, "Arp Latch", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "osc_os", 1 }, "Osc 2x Oversampling", true));   // Neon follow-up, appended: A/B switch for the oscillator extras
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out_trim", 1 }, "Output Trim (dB)", NormalisableRange<float> (-12.0f, 24.0f, 0.01f), 0.0f));   // fixed gain behind the master, set by the preset (level matching), not part of the control path
        // Round 4 (M04), appended: LFO onset, one-shot, start phase, polarity, LFO 2 tempo sync. All neutral by default
        auto lfoMs = [&layout] (const char* id, const char* name) { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 4000.0f, 0.1f, 0.4f), 0.0f)); };
        lfoMs ("lfo1_delay", "LFO 1 Delay (ms)"); lfoMs ("lfo1_fade", "LFO 1 Fade-in (ms)"); lfoMs ("lfo2_delay", "LFO 2 Delay (ms)"); lfoMs ("lfo2_fade", "LFO 2 Fade-in (ms)");
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lfo1_oneshot", 1 }, "LFO 1 One-Shot", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo1_phase", 1 }, "LFO 1 Start Phase", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lfo1_uni", 1 }, "LFO 1 Unipolar", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo2_sync", 1 }, "LFO 2 Sync",
                    StringArray { "Frei", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1 Takt", "2 Takte", "4 Takte", "8 Takte" }, 0));
        // Round 4 (M05), appended: mono note priority and glide modes
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mono_prio", 1 }, "Mono Note Priority", StringArray { "Zuletzt", "Tiefste", String::fromUTF8 ("H\xc3\xb6" "chste") }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "glide_mode", 1 }, "Glide Mode", StringArray { "Gleiche Zeit", "Gleiches Tempo", "Linear" }, 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "glide_fingered", 1 }, "Glide Fingered", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "poly_glide", 1 }, "Poly Glide", false));
        // Round 4 (M03), appended: noise layer in front of filter 1, click before or after the filters
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "noise_level", 1 }, "Noise Level", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "noise_color", 1 }, "Noise Color", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "noise_hp", 1 }, "Noise High-Pass (Hz)", NormalisableRange<float> (20.0f, 8000.0f, 1.0f, 0.3f), 20.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "click_pre_flt", 1 }, "Click Before Filter", false));
        // Round 4 (M02), appended: ladder passband compensation and per-voice saturation in front of filter 1
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ladder_comp", 1 }, "Ladder Compensation", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pre_sat", 1 }, "Voice Saturation", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        // Round 4 (M01), appended: free-running drift and extra voice variance
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "drift_mode", 1 }, "Drift Mode", StringArray { "Per Note", "Free Running" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "voice_var", 1 }, "Voice Variance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "noise_post", 1 }, "Noise After Filter", false));
        // core rebuild (docs/Messung-Kern.md): appended, neutral by default. The ids are repeated in PluginProcessor.h (kCoreIds), which caches, resets and dices them.
        auto unit = [&] (const char* id, const char* name, float def) { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def)); };
        unit ("svf_res_comp", "Filter Resonance Compensation", 0.5f);
        unit ("osc2_level", "Osc 2 Level", 0.0f);
        {
            StringArray names { "Pulse", "Classic" };        // Pulse = two offset reads of the classic saw (osc2_pw), then the same tables as oscillator 1
            for (int i = 0; i < wts::wtgen::kNumTables; ++i) names.add (wts::wtgen::tableName (i));
            for (int i = 0; i < wts::wtgen::kNumCore; ++i) names.add ("Core " + String (wts::wtgen::coreName (i)));      // bank Core, appended
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "osc2_table", 1 }, "Osc 2 Table", names, 0));
        }
        unit ("osc2_pos", "Osc 2 Position", 0.667f);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "osc2_semi", 1 }, "Osc 2 Semitones", -24, 24, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc2_fine", 1 }, "Osc 2 Fine (ct)", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
        unit ("osc2_phase", "Osc 2 Phase", 0.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc2_pw", 1 }, "Osc 2 Pulse Width", NormalisableRange<float> (0.05f, 0.95f, 0.001f), 0.5f));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "osc2_route", 1 }, "Osc 2 Route", StringArray { "Mix", "PM on Osc 1", "Ring", "Sync" }, 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "flt_env_fine", 1 }, "Filter Env Fine", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "flt_attack_curve", 1 }, "Filter Attack Curve", StringArray { "As Amp", "Analog", "S-Curve" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "env_decay_shape", 1 }, "Env Decay Shape", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "phase_mode", 1 }, "Osc Phase Mode", StringArray { "Classic", "Reset", "Random", "Free Run" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "phase_angle", 1 }, "Osc Phase Angle", NormalisableRange<float> (0.0f, 360.0f, 0.1f), 0.0f));
        unit ("timbre_drift", "Timbre Drift", 0.0f);
        unit ("timbre_rate", "Timbre Drift Rate", 0.5f);
        // engine 3 (docs/Messung-Motor-3.md), appended, neutral by default (with one oscillator 2 its detune and spread do nothing)
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "osc2_unison", 1 }, "Osc 2 Unison", 1, wts::SynthEngine::kMaxUnison2, 1));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc2_detune", 1 }, "Osc 2 Unison Detune (ct)", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 12.0f));
        unit ("osc2_spread", "Osc 2 Unison Spread", 0.5f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc2_pan", 1 }, "Osc 2 Pan", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f));
        unit ("voice_width", "Width", 0.0f);
        unit ("voice_spread", "Voice Pan Spread", 0.0f);
        unit ("osc3_level", "Osc 3 Level", 0.0f);
        {
            StringArray names { "Noise", "Classic" };        // the same order as osc2_table from index 1 on
            for (int i = 0; i < wts::wtgen::kNumTables; ++i) names.add (wts::wtgen::tableName (i));
            for (int i = 0; i < wts::wtgen::kNumCore; ++i) names.add ("Core " + String (wts::wtgen::coreName (i)));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "osc3_table", 1 }, "Osc 3 Table", names, 1));
        }
        unit ("osc3_pos", "Osc 3 Position", 0.0f);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "osc3_semi", 1 }, "Osc 3 Semitones", -24, 48, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "osc3_fine", 1 }, "Osc 3 Fine (ct)", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "osc3_route", 1 }, "Osc 3 Route", StringArray { "Mix", "PM on Osc 1", "PM on Osc 2" }, 0));
        unit ("pm_env_amt", "PM Env Amount", 0.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pm_env_a", 1 }, "PM Env Attack (ms)", NormalisableRange<float> (0.0f, 2000.0f, 0.1f, 0.3f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pm_env_d", 1 }, "PM Env Decay (ms)", NormalisableRange<float> (5.0f, 10000.0f, 0.1f, 0.3f), 600.0f));
        // movement (docs/Messung-Motor-3.md, section 3): nothing of it is heard without a matrix slot
        const StringArray syncs { "Free", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars" }, modes { "Running", "Per Note", "Per Note Once" };
        auto choice = [&] (const String& id, const String& name, const StringArray& names, int def) { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, names, def)); };
        auto rate = [&] (const String& id, const String& name, float def) { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.01f, 20.0f, 0.001f, 0.4f), def, AudioParameterFloatAttributes().withLabel ("Hz"))); };
        choice ("lfo3_shape", "LFO 3 Shape", { "Sine", "Triangle", "Square", "Saw Down", "Saw Up", "Smooth Random", "Sample & Hold" }, 0);
        rate ("lfo3_rate", "LFO 3 Rate", 2.0f);
        choice ("lfo3_sync", "LFO 3 Sync", syncs, 0); choice ("lfo3_mode", "LFO 3 Mode", modes, 0);
        unit ("lfo3_phase", "LFO 3 Phase", 0.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo3_fade", 1 }, "LFO 3 Fade-in (ms)", NormalisableRange<float> (0.0f, 4000.0f, 1.0f, 0.4f), 0.0f));
        addEnv ("env3", "Env 3", 0.01f, 0.5f, 0.0f, 0.3f);
        addEnv ("env4", "Env 4", 0.5f, 1.0f, 1.0f, 1.0f);
        for (int c = 1; c <= 2; ++c)
        {
            const String id ("curve" + String (c)), nm ("Curve " + String (c));
            choice (id + "_sync", nm + " Sync", syncs, 7); rate (id + "_rate", nm + " Rate", 0.5f); choice (id + "_mode", nm + " Mode", modes, 0);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "_loop", 1 }, nm + " Loop Start", NormalisableRange<float> (0.0f, 0.9f, 0.001f), 0.0f));
            layout.add (std::make_unique<AudioParameterInt> (ParameterID { id + "_n", 1 }, nm + " Points", 2, wts::kCurvePoints, 3));
        }
        choice ("step_rate", "Steps Rate", { "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "1/2", "1 Bar" }, 2);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "step_n", 1 }, "Steps Length", 1, wts::kMaxSteps, 16));
        unit ("step_smooth", "Steps Glide", 0.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "step_swing", 1 }, "Steps Swing (%)", NormalisableRange<float> (50.0f, 75.0f, 0.1f), 50.0f));
        choice ("step_mode", "Steps Mode", modes, 0);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "step_follow", 1 }, "Steps Follow Melody", false));
        addSlots (9, wts::kOldModSlots);                      // 17 to 24 stand in the table of Hybrid 4
        // the drawing itself: points of the curves and heights of the steps (order: moveDataId). Not offered for automation: 122 entries would bury the list of the host.
        const auto drawn = AudioParameterFloatAttributes().withAutomatable (false);
        for (int k = 0; k < kNumMoveData; ++k)
        {
            const bool position = k < 2 * kCurveData && k % kCurveData < wts::kCurvePoints - 2;
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { moveDataId (k), 1 }, moveDataName (k), position ? NormalisableRange<float> (0.0f, 1.0f, 0.001f) : NormalisableRange<float> (-1.0f, 1.0f, 0.001f), moveDataDefault (k), drawn));
        }
        // second engine (docs/Messung-Motor-2.md): a recording as a source beside oscillator 1. Level 0 = off
        unit ("osc1_level", "Osc 1 Level", 1.0f);
        auto range = [&] (const char* id, const char* name, float lo, float hi, float step, float def, float centre = 0.0f)
        {
            NormalisableRange<float> r (lo, hi, step); if (centre != 0.0f) r.setSkewForCentre (centre);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def));
        };
        unit ("spc_level", "Sample Level", 0.0f);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { "spc_semi", 1 }, "Sample Semitones", -36, 36, 0));
        range ("spc_fine", "Sample Fine (ct)", -100.0f, 100.0f, 0.1f, 0.0f);
        unit ("spc_pos", "Sample Position", 0.0f);
        range ("spc_tempo", "Sample Tempo", 0.0f, 4.0f, 0.001f, 1.0f, 1.0f);
        unit ("spc_tone", "Sample Tone/Breath", 0.5f);
        range ("spc_formant", "Sample Formant (st)", -12.0f, 12.0f, 0.01f, 0.0f);
        unit ("spc_track", "Sample Formant Key", 0.0f);
        unit ("spc_nature", "Sample Pitch Movement", 1.0f);
        unit ("spc_width", "Sample Width", 0.0f);
        range ("spc_stretch", "Sample Stretch", 0.85f, 1.3f, 0.001f, 1.0f, 1.0f);
        range ("spc_evenodd", "Sample Even/Odd", -1.0f, 1.0f, 0.001f, 0.0f);
        range ("spc_tilt", "Sample Tilt (dB/oct)", -6.0f, 6.0f, 0.01f, 0.0f);
        unit ("spc_morph", "Sample A>B", 0.0f);
        choice ("spc_route", "Sample Route", { "Vor dem Filter", "Nach dem Filter" }, 0);
        choice ("spc_model", "Sample Model", { "Automatisch", "Harmonisch", "Frei" }, 0);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "spc_saving", 1 }, "Sample Saving Mode", false));
    }
    auto fromTable = [&layout] (const wts::FxParamDef& d)
    {
        const ParameterID id { d.id, 1 }; const auto* def = &d;
        if (d.kind == wts::FxKind::toggle) layout.add (std::make_unique<AudioParameterBool> (id, d.name, d.def > 0.5f));
        else if (d.kind == wts::FxKind::choice)
        {
            StringArray names; for (int k = 0; k < d.listLength; ++k) names.add (k < d.numNames ? String::fromUTF8 (d.names[k]) : "(frei " + String (k) + ")");
            layout.add (std::make_unique<AudioParameterChoice> (id, d.name, names, (int) d.def));
        }
        else if (d.kind == wts::FxKind::whole) layout.add (std::make_unique<AudioParameterFloat> (id, d.name, NormalisableRange<float> (d.lo, d.hi, 1.0f), d.def, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })));
        else layout.add (std::make_unique<AudioParameterFloat> (id, d.name, NormalisableRange<float> (d.lo, d.hi, [def] (float, float, float n) { return wts::fxFromNorm (*def, n); }, [def] (float, float, float v) { return wts::fxToNorm (*def, v); }), d.def,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { const float a = std::abs (v); return a >= 100.0f ? String (roundToInt (v)) : String (v, a >= 10.0f ? 1 : 2); })));
    };
    auto drawnTable = [&layout] (const wts::FxParamDef& d)      // the drawn path: 50 entries that would only bury the list of the host
    {
        const ParameterID id { d.id, 1 };
        if (d.kind == wts::FxKind::toggle) layout.add (std::make_unique<AudioParameterBool> (id, d.name, d.def > 0.5f, AudioParameterBoolAttributes().withAutomatable (false)));
        else layout.add (std::make_unique<AudioParameterFloat> (id, d.name, NormalisableRange<float> (d.lo, d.hi, d.kind == wts::FxKind::whole ? 1.0f : 0.001f), d.def, AudioParameterFloatAttributes().withAutomatable (false)));
    };
    for (const auto& d : wts::kFxParams) fromTable (d);         // the effect section, appended in one go (Source/FxParams.h)
    for (const auto& d : wts::kHyParams)                        // Hybrid 1, likewise (Source/HybridParams.h). These stand behind the effect section: it cannot grow any more without moving them
    {
        if (d.names != nullptr || d.kind != wts::FxKind::choice) { fromTable (d); continue; }
        StringArray names { "Aus", "Classic" };                 // o1_tbl_b: the list of wt_table behind "Aus"
        for (int i = 0; i < wts::wtgen::kNumTables; ++i) names.add (wts::wtgen::tableName (i));
        for (int i = 0; i < wts::wtgen::kNumCore; ++i) names.add ("Core " + String (wts::wtgen::coreName (i)));
        for (int i = 0, n = names.size(); i < wts::kTableSpare; ++i) names.add ("(frei " + String (n + i) + ")");
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { d.id, 1 }, d.name, names, 0));
    }
    for (const auto& d : wts::kKoParams) fromTable (d);         // Hybrid 2 (Source/KornParams.h)
    for (const auto& d : wts::kWaParams) fromTable (d);         // Hybrid 3 (Source/WayParams.h)
    for (int k = 0; k < wts::kNumPlParams; ++k)                 // Hybrid 4 (Source/PlayParams.h)
    {
        const auto& d = wts::kPlParams[k];
        if (d.kind == wts::FxKind::choice && d.names == nullptr) layout.add (std::make_unique<AudioParameterChoice> (ParameterID { d.id, 1 }, d.name, dstNames, 0));      // the targets of the matrix
        else if (wts::plDrawn (k)) drawnTable (d);
        else fromTable (d);
    }
    for (const auto& d : wts::kC5Params) fromTable (d);         // Hybrid 5a (Source/CoreParams2.h)
    for (const auto& d : wts::kC6Params) fromTable (d);         // Hybrid 5b (Source/CoreParams3.h)
    if constexpr (wts::kFxEdition)                              // the key, for the chord hall and "Eigener Raum". Without "Auto": there is no melody that could tell it
    {
        StringArray sc; for (int i = 0; i < wts::numScales(); ++i) sc.add (String::fromUTF8 (wts::scaleName (i)));
        layout.all.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_root", 1 }, "Key", StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" }, 0));
        for (int n = sc.size(); n < 48; ++n) sc.add ("(frei " + String (n) + ")");
        layout.all.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen_scale", 1 }, "Scale", sc, 0));
    }
    for (const auto& d : wts::kPzParams) fromTable (d);         // corners of "Pol/Nullstelle" (Source/MorphParams.h): the last of all, in both plugins
    return std::move (layout.all);
}

#if ! WTSYNTH_FX
juce::AudioProcessor::BusesProperties WTSynthProcessor::buses() { return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true); }
#endif
WTSynthProcessor::WTSynthProcessor()
    : AudioProcessor (buses()),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto raw = [this] (const juce::String& id) { auto* p = apvts.getRawParameterValue (id); return p != nullptr ? p : &absent; };
    for (int k = 0; k < kNumCoreParams; ++k) pCore[k] = raw (kCoreIds[k]);
    for (int k = 0; k < wts::kNumFxValues; ++k) pFx[k] = raw (wts::fxDef (k).id);
    for (int k = 0; k < wts::kNumHyParams; ++k) pHybrid[k] = raw (wts::kHyParams[k].id);
    for (int k = 0; k < wts::kNumKoParams; ++k) pKorn[k] = raw (wts::kKoParams[k].id);
    for (int k = 0; k < wts::kNumPlParams; ++k) pPlay[k] = raw (wts::kPlParams[k].id);
    for (int k = 0; k < wts::kNumC5Params; ++k) pCore2[k] = raw (wts::kC5Params[k].id);
    for (int k = 0; k < wts::kNumC6Params; ++k) pCore3[k] = raw (wts::kC6Params[k].id);
    for (int k = 0; k < wts::kNumPzParams; ++k) pMorph[k] = raw (wts::kPzParams[k].id);
    for (int k = 0; k < kNumMoveData; ++k) pMove[k] = raw (moveDataId (k));
    watchGestures();
    pMaster = raw ("master");
    pWtPos  = raw ("wt_pos");
    pMode   = raw ("filter_mode");
    pCutoff = raw ("cutoff");
    pRes    = raw ("resonance");
    pEnvAmt = raw ("flt_env_amt");
    pDrive  = raw ("drive");
    pVoiceMode = raw ("voice_mode"); pGlide = raw ("glide");
    pUnison = raw ("unison"); pDetune = raw ("detune");
    pSpread = raw ("spread"); pPitchAmt = raw ("pitch_env_amt");
    pPitchMs = raw ("pitch_env_ms"); pTone = raw ("tone");
    pDriveMode = raw ("drive_mode"); pEchoMix = raw ("echo_mix");
    pEchoSync = raw ("echo_sync"); pEchoTime = raw ("echo_time");
    pEchoFb = raw ("echo_fb"); pEchoLp = raw ("echo_lp"); pEchoHp = raw ("echo_hp");
    pSubLevel = raw ("sub_level"); pSubWave = raw ("sub_wave");
    pSubOct = raw ("sub_oct"); pSubBypass = raw ("sub_bypass");
    pLfoDest = raw ("lfo_dest"); pLfoShape = raw ("lfo_shape"); pLfoRate = raw ("lfo_rate");
    pLfoSync = raw ("lfo_sync"); pLfoDepth = raw ("lfo_depth");
    pAccent = raw ("accent");
    pGenOn = raw ("gen_on"); pGenProf = raw ("gen_profile");
    pGenRoot = raw ("gen_root"); pGenScale = raw ("gen_scale"); pGenLen = raw ("gen_len");
    pGenSource = raw ("gen_source"); pGenReading = raw ("gen_reading"); pGenOffset = raw ("gen_offset");
    pGenAuto = raw ("gen_auto");
    pXoverHz = raw ("xover_hz"); pXoverDry = raw ("xover_dry"); pSubPhase = raw ("sub_phase");
    pFundRem = raw ("fund_remove"); pDistAa = raw ("dist_aa"); pDistBias = raw ("dist_bias");
    pDistFb = raw ("dist_fb"); pDistComp = raw ("dist_comp"); pEchoDuck = raw ("echo_duck"); pOscOs = raw ("osc_os"); pOutTrim = raw ("out_trim");
    pLfo1Delay = raw ("lfo1_delay"); pLfo1Fade = raw ("lfo1_fade"); pLfo2Delay = raw ("lfo2_delay"); pLfo2Fade = raw ("lfo2_fade");
    pDriftMode = raw ("drift_mode"); pVoiceVar = raw ("voice_var");
    pLadderComp = raw ("ladder_comp"); pPreSat = raw ("pre_sat");
    pNoiseLevel = raw ("noise_level"); pNoiseColor = raw ("noise_color"); pNoiseHp = raw ("noise_hp"); pClickPre = raw ("click_pre_flt"); pNoisePost = raw ("noise_post");
    pMonoPrio = raw ("mono_prio"); pGlideMode = raw ("glide_mode"); pGlideFingered = raw ("glide_fingered"); pPolyGlide = raw ("poly_glide");
    pLfo1Oneshot = raw ("lfo1_oneshot"); pLfo1Phase = raw ("lfo1_phase"); pLfo1Uni = raw ("lfo1_uni"); pLfo2Sync = raw ("lfo2_sync");
    pLimiter = raw ("limiter"); pWtTable = raw ("wt_table"); pBendRange = raw ("bend_range"); pSideMono = raw ("side_mono_hz"); pAttackCurve = raw ("attack_curve"); pVelAmp = raw ("vel_amp"); pLfo2Voice = raw ("lfo2_voice");
    pWarp = raw ("osc_warp"); pPmDepth = raw ("pm_depth"); pPmRatio = raw ("pm_ratio");
    pSync = raw ("sync_ratio"); pRing = raw ("ring_mix"); pRingRatio = raw ("ring_ratio");
    pClick = raw ("click_level"); pClickMs = raw ("click_ms"); pClickCol = raw ("click_color");
    pUniShape = raw ("uni_shape"); pUniRand = raw ("uni_rand_phase"); pUniWt = raw ("uni_wt_spread");
    pDrift = raw ("drift_cents"); pVar = raw ("var_amt");
    pF2Type = raw ("f2_type"); pF2Hz = raw ("f2_cutoff"); pF2Res = raw ("f2_res"); pF2Drive = raw ("f2_drive");
    pF2Env = raw ("f2_env"); pF2Key = raw ("f2_key"); pF2Acc = raw ("f2_accmem");
    pArpOn = raw ("arp_on"); pArpMode = raw ("arp_mode"); pArpRate = raw ("arp_rate"); pArpGate = raw ("arp_gate"); pArpSwing = raw ("arp_swing"); pArpOct = raw ("arp_oct"); pArpLatch = raw ("arp_latch");
    pEchoMode = raw ("echo_mode"); pEchoOff = raw ("echo_offset"); pRevMix = raw ("reverb_mix"); pRevTime = raw ("reverb_time"); pRevDamp = raw ("reverb_damp"); pRevPre = raw ("reverb_pre"); pRevLow = raw ("reverb_low");
    pChorusMode = raw ("chorus_mode"); pChorusMix = raw ("chorus_mix"); pDisp = raw ("disp_amt");
    pModVelCut = raw ("mod_vel_cut"); pModKeyCut = raw ("mod_key_cut"); pModEnvPitch = raw ("mod_env_pitch"); pModLfo1Cut = raw ("mod_lfo1_cut");
    pMenvA = raw ("menv_a"); pMenvD = raw ("menv_d"); pLfo1Retrig = raw ("lfo1_retrig");
    pLfo2Rate = raw ("lfo2_rate"); pLfo2Shape = raw ("lfo2_shape"); pMacroGrit = raw ("macro_grit"); pMacroMotion = raw ("macro_motion");
    for (int k = 0; k < wts::kNumModSlots; ++k)
    {
        const juce::String n (k + 1);
        pSlot[k][0] = raw ("m" + n + "_src"); pSlot[k][1] = raw ("m" + n + "_dst");
        pSlot[k][2] = raw ("m" + n + "_amt"); pSlot[k][3] = raw ("m" + n + "_via");
    }
    pGenBuild = raw ("gen_build"); pGenRs = raw ("gen_rs"); pGenTs = raw ("gen_ts");
    if constexpr (! wts::kFxEdition) regenerateIfNeeded();
    startTimerHz (10);
    const char* sfx[4] = { "_a", "_d", "_s", "_r" };
    for (int i = 0; i < 4; ++i)
    {
        pAmp[i] = raw (juce::String ("amp") + sfx[i]);
        pFlt[i] = raw (juce::String ("flt") + sfx[i]);
    }
}

bool WTSynthProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet(), one = juce::AudioChannelSet::mono(), two = juce::AudioChannelSet::stereo();
    if constexpr (wts::kFxEdition) return (in == two && out == two) || (in == one && (out == one || out == two));
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet().isDisabled();
}

// Some hundred values in every block: four at a time take half the instructions
static void fetch (std::atomic<float>* const* from, float* to, int count) noexcept
{
    int k = 0;
    for (; k + 4 <= count; k += 4)
    {
        const float a = from[k]->load (std::memory_order_relaxed), b = from[k + 1]->load (std::memory_order_relaxed);
        const float c = from[k + 2]->load (std::memory_order_relaxed), d = from[k + 3]->load (std::memory_order_relaxed);
        to[k] = a; to[k + 1] = b; to[k + 2] = c; to[k + 3] = d;
    }
    for (; k < count; ++k) to[k] = from[k]->load (std::memory_order_relaxed);
}
#if ! WTSYNTH_FX
wts::Params WTSynthProcessor::readParams() const noexcept
{
    wts::Params p;
    p.wtPos        = pWtPos->load();
    p.filterMode   = (int) pMode->load();
    p.cutoffHz     = pCutoff->load();
    p.resonance    = pRes->load();
    p.filterEnvOct = pEnvAmt->load();
    p.drive        = 0.0f;                         // the distortion lives behind the engine now (oversampled, see Effects.h)
    p.voiceMode    = (int) pVoiceMode->load(); p.glideSec = pGlide->load();
    p.unison       = 1 + (int) pUnison->load(); p.detuneCents = pDetune->load();
    p.subLevel = pSubLevel->load(); p.subWave = (int) pSubWave->load(); p.subOctDown = (int) pSubOct->load() < 2 ? 1 + (int) pSubOct->load() : 0; p.subBypass = pSubBypass->load() > 0.5f;
    p.stereoSpread = pSpread->load(); p.pitchEnvSemis = pPitchAmt->load(); p.pitchEnvMs = pPitchMs->load();
    p.lfoDest = (int) pLfoDest->load(); p.lfoShape = (int) pLfoShape->load(); p.lfoDepth = pLfoDepth->load();
    p.accentAmt = pAccent->load();
    p.xoverHz = pXoverHz->load(); p.subPhase = pSubPhase->load() / 360.0f; p.fundRemove = pFundRem->load() > 0.5f;
    p.warpAmt = pWarp->load(); p.pmDepth = pPmDepth->load(); p.pmRatio = (int) pPmRatio->load(); p.syncRatio = pSync->load();
    p.oscOs = pOscOs->load() > 0.5f; p.ringMix = pRing->load(); p.ringRatio = (int) pRingRatio->load(); p.clickLevel = pClick->load(); p.clickMs = pClickMs->load(); p.clickPink = pClickCol->load() > 0.5f; p.bendRange = (int) pBendRange->load(); p.sideMonoHz = pSideMono->load(); p.attackCurve = (int) pAttackCurve->load(); p.velAmp = pVelAmp->load(); p.lfo2Voice = pLfo2Voice->load() > 0.5f;
    p.uniShape = pUniShape->load(); p.uniRandPhase = pUniRand->load() > 0.5f; p.uniWtSpread = pUniWt->load(); p.driftCents = pDrift->load(); p.varAmt = pVar->load();
    p.f2Type = (int) pF2Type->load(); p.f2Hz = pF2Hz->load(); p.f2Res = pF2Res->load(); p.f2Drive = pF2Drive->load(); p.f2EnvOct = pF2Env->load(); p.f2Key = pF2Key->load(); p.f2AccMem = pF2Acc->load();
    p.modVelCut = snapZero (pModVelCut->load()); p.modKeyCut = snapZero (pModKeyCut->load()); p.modEnvPitch = snapZero (pModEnvPitch->load()); p.modLfo1Cut = snapZero (pModLfo1Cut->load());
    p.menvAttackMs = pMenvA->load(); p.menvDecayMs = pMenvD->load(); p.lfo1Retrig = pLfo1Retrig->load() > 0.5f;
    p.lfo1DelayMs = pLfo1Delay->load(); p.lfo1FadeMs = pLfo1Fade->load(); p.lfo2DelayMs = pLfo2Delay->load(); p.lfo2FadeMs = pLfo2Fade->load();
    p.driftMode = (int) pDriftMode->load(); p.voiceVar = pVoiceVar->load();
    p.svfResComp = pCore[cSvfResComp]->load();
    p.osc2Level = pCore[cOsc2Level]->load(); p.osc2Pulse = (int) pCore[cOsc2Table]->load() == 0 && (ownMask.load() & 2) == 0; p.osc2Pos = pCore[cOsc2Pos]->load();
    p.osc2Semi = pCore[cOsc2Semi]->load(); p.osc2Fine = pCore[cOsc2Fine]->load(); p.osc2Phase = pCore[cOsc2Phase]->load(); p.osc2Pw = pCore[cOsc2Pw]->load(); p.osc2Route = (int) pCore[cOsc2Route]->load();
    p.fltEnvStep = pCore[cFltEnvFine]->load() > 0.5f ? 2 : 16; p.fltAttackCurve = (int) pCore[cFltAttackCurve]->load(); p.envDecayShape = pCore[cEnvDecayShape]->load();
    p.phaseMode = (int) pCore[cPhaseMode]->load(); p.phaseAngle = pCore[cPhaseAngle]->load() / 360.0f;
    p.timbreDrift = pCore[cTimbreDrift]->load(); p.timbreRate = pCore[cTimbreRate]->load();
    p.osc3Level = pCore[cOsc3Level]->load(); p.osc3Noise = (int) pCore[cOsc3Table]->load() == 0 && (ownMask.load() & 4) == 0; p.osc3Pos = pCore[cOsc3Pos]->load(); p.osc3Semi = pCore[cOsc3Semi]->load(); p.osc3Fine = pCore[cOsc3Fine]->load(); p.osc3Route = (int) pCore[cOsc3Route]->load();
    p.pmEnvAmt = pCore[cPmEnvAmt]->load(); p.pmEnvAttackMs = pCore[cPmEnvA]->load(); p.pmEnvDecayMs = pCore[cPmEnvD]->load();
    p.osc2Unison = (int) pCore[cOsc2Unison]->load(); p.osc2Detune = pCore[cOsc2Detune]->load(); p.osc2Spread = pCore[cOsc2Spread]->load(); p.osc2Pan = pCore[cOsc2Pan]->load();
    p.voiceWidth = pCore[cVoiceWidth]->load(); p.voiceSpread = pCore[cVoiceSpread]->load();
    {
        using S = wts::SpectralParams; auto& q = p.spc; p.osc1Level = pCore[cOsc1Level]->load();
        q.v[S::level] = pCore[cSpcLevel]->load(); q.v[S::semi] = pCore[cSpcSemi]->load() + 0.01f * pCore[cSpcFine]->load();
        for (int k = S::pos; k < S::kNumValues; ++k) q.v[k] = pCore[cSpcPos + k - S::pos]->load();           // the same order in both lists
        q.v[S::evenOdd] = snapZero (q.v[S::evenOdd]); q.v[S::tilt] = snapZero (q.v[S::tilt]); q.v[S::formant] = snapZero (q.v[S::formant]);
        if (std::abs (q.v[S::stretch] - 1.0f) < 1.0e-4f) q.v[S::stretch] = 1.0f;
        q.post = pCore[cSpcRoute]->load() > 0.5f; q.mode = (int) pCore[cSpcModel]->load(); q.saving = pCore[cSpcSaving]->load() > 0.5f;
    }
    p.f2Comp = pLadderComp->load(); p.preSat = pPreSat->load();
    p.noiseLevel = pNoiseLevel->load(); p.noiseColor = pNoiseColor->load(); p.noiseHp = pNoiseHp->load(); p.clickPre = pClickPre->load() > 0.5f; p.noisePost = pNoisePost->load() > 0.5f;
    p.monoPrio = (int) pMonoPrio->load(); p.glideMode = (int) pGlideMode->load(); p.glideFingered = pGlideFingered->load() > 0.5f; p.polyGlide = pPolyGlide->load() > 0.5f;
    p.lfo1Oneshot = pLfo1Oneshot->load() > 0.5f; p.lfo1Phase = pLfo1Phase->load(); p.lfo1Uni = pLfo1Uni->load() > 0.5f;
    p.lfo2Hz = wts::lfoHzFor ((int) pLfo2Sync->load(), pLfo2Rate->load(), hostBpm); p.lfo2Shape = (int) pLfo2Shape->load(); p.macroGrit = pMacroGrit->load(); p.macroMotion = pMacroMotion->load();
    for (int k = 0; k < wts::kNumModSlots; ++k)
        p.slots[k] = { (int) pSlot[k][0]->load(), (int) pSlot[k][1]->load(), (int) pSlot[k][3]->load(), snapZero (pSlot[k][2]->load()) };
    fetch (pPlay, p.pl.data(), wts::plPathN); fetch (pPlay + wts::plPathEnd + 1, p.pl.data() + wts::plPathEnd + 1, wts::kNumPlParams - wts::plPathEnd - 1);      // without the drawing: that is syncMoves()
    for (int k = wts::kOldModSlots; k < wts::kNumModSlots; ++k) { p.slots[k].bend = snapZero (p.pl[wts::plSlot (k, wts::slCrv)]); p.slots[k].map = p.pl.pick (wts::plSlot (k, wts::slMap), wts::kNumSlotMaps); }
    fetch (pHybrid, p.hy.data(), wts::kNumHyParams); fetch (pCore2, p.c5.data(), wts::kNumC5Params); fetch (pCore3, p.c6.data(), wts::kNumC6Params); fetch (pMorph, p.pz.data(), wts::kNumPzParams);
    for (auto& v : p.pz) v = wts::pzQuantised (v);
    fetch (pKorn, p.ko.data(), wts::kNumKoParams);
    fetch (pFx + wts::kNumFxParams, p.wa.data(), wts::kNumWaParams);
    readMovement (p);
    p.lfoHz = wts::lfoHzFor ((int) pLfoSync->load(), pLfoRate->load(), hostBpm);
    p.amp = { pAmp[0]->load(), pAmp[1]->load(), pAmp[2]->load(), pAmp[3]->load() };
    p.flt = { pFlt[0]->load(), pFlt[1]->load(), pFlt[2]->load(), pFlt[3]->load() };
    p.amp.hold = p.pl[wts::plAmpHold]; p.flt.hold = p.pl[wts::plFltHold]; p.amp.relShape = p.pl[wts::plAmpRel]; p.flt.relShape = p.pl[wts::plFltRel];
    if (const float slow = envTimes (hostBpm); slow != 1.0f) for (auto* e : { &p.amp, &p.flt, &p.env3, &p.env4 }) { e->attack *= slow; e->hold *= slow; e->decay *= slow; e->release *= slow; }
    return p;
}

void WTSynthProcessor::readCurve (int c, wts::CurveShape& s) const noexcept
{
    s.n = (int) pCore[c == 0 ? cCurve1N : cCurve2N]->load(); const auto* d = pMove + c * kCurveData; constexpr int nx = wts::kCurvePoints - 2;
    for (int i = 0; i < nx; ++i) s.x[1 + i] = d[i]->load();
    for (int i = 0; i < wts::kCurvePoints; ++i) s.y[i] = d[nx + i]->load();
    for (int i = 0; i < wts::kCurvePoints - 1; ++i) s.bend[i] = d[nx + wts::kCurvePoints + i]->load();
}
float WTSynthProcessor::envTimes (double bpm) const noexcept      // factor on all times of the four envelopes; "follow the tempo": as written at 120 BPM
{
    const float rate = pPlay[wts::plEnvRate]->load(); return (pPlay[wts::plEnvTempo]->load() > 0.5f ? (float) (120.0 / juce::jlimit (20.0, 999.0, bpm)) : 1.0f) / std::max (0.05f, rate);
}
void WTSynthProcessor::readMovement (wts::Params& p) const noexcept
{
    auto sync = [this] (CoreParam c) { const int i = (int) pCore[c]->load(); return i > 0 && i < wts::kNumLfoSyncs ? wts::kLfoBeats[i] : 0.0f; };
    p.moverClock[0] = { (int) pCore[cLfo3Mode]->load(), sync (cLfo3Sync), pCore[cLfo3Rate]->load() };
    p.lfo3Shape = (int) pCore[cLfo3Shape]->load(); p.lfo3Phase = pCore[cLfo3Phase]->load(); p.lfo3FadeMs = pCore[cLfo3Fade]->load();
    for (int j = 0; j <= wts::kNumNewLfos; ++j)      // LFO 4 to 6 and the drawn path: rate, sync, mode stand in the same order
    {
        const int at = j < wts::kNumNewLfos ? wts::plLfo4 + 6 * j + 1 : wts::plPathRate, beat = p.pl.pick (at + 1, wts::kNumLfoSyncs);
        p.newClock[j] = { p.pl.pick (at + 2, 3), wts::kLfoBeats[beat], p.pl[(size_t) at] };
    }
    p.env3 = { pCore[cEnv3A]->load(), pCore[cEnv3D]->load(), pCore[cEnv3S]->load(), pCore[cEnv3R]->load() };
    p.env4 = { pCore[cEnv4A]->load(), pCore[cEnv4D]->load(), pCore[cEnv4S]->load(), pCore[cEnv4R]->load() };
    for (int c = 0; c < 2; ++c)
    {
        const int at = c == 0 ? cCurve1Sync : cCurve2Sync;                    // sync, rate, mode, loop, points
        p.moverClock[1 + c] = { (int) pCore[at + 2]->load(), sync ((CoreParam) at), pCore[at + 1]->load() }; p.curveLoop[c] = pCore[at + 3]->load();
        readCurve (c, p.curve[c]);
    }
    const int rate = std::max (0, std::min (wts::kNumStepRates - 1, (int) pCore[cStepRate]->load()));
    p.moverClock[3] = { (int) pCore[cStepMode]->load(), wts::kStepBeats[rate], 1.0f };
    p.steps.glide = pCore[cStepSmooth]->load(); p.steps.swingPct = pCore[cStepSwing]->load();
    const int fn = pCore[cStepFollow]->load() > 0.5f ? followN.load() : 0;    // 0 = own steps
    p.steps.n = fn > 0 ? fn : (int) pCore[cStepN]->load();
    for (int i = 0; i < wts::kMaxSteps; ++i) p.steps.v[i] = fn > 0 ? followV[i].load() : pMove[2 * kCurveData + i]->load();
}

// "Follow the melody": pitches of the melody page as steps, but with a shifted length (13 against 16), so the pattern wanders against the melody. Not the audio thread.
void WTSynthProcessor::updateFollow()
{
    if (pCore[cStepFollow]->load() < 0.5f) { followN.store (0); return; }
    const auto gs = currentGenSettings();
    if (! followValid || ! (gs == followSettings)) { followPattern = wts::makePattern (gs); followSettings = gs; followValid = true; }
    const auto& pat = followPattern; const int len = std::max (1, pat.len), n = wts::offsetLength ((int) pCore[cStepN]->load(), len);
    int held = 0; for (int i = len - 1; i >= 0; --i) if (pat.steps[i].on) { held = pat.steps[i].pitch; break; }        // a rest holds the tone before it, also across the loop
    int tone[wts::kMaxSteps], lo = 1000, hi = -1000;
    for (int i = 0; i < n; ++i) { const auto& st = pat.steps[i % len]; if (st.on) held = st.pitch; tone[i] = held; lo = std::min (lo, held); hi = std::max (hi, held); }
    for (int i = 0; i < n; ++i) followV[i].store (hi > lo ? 2.0f * (float) (tone[i] - lo) / (float) (hi - lo) - 1.0f : 0.0f);        // the lowest tone played is -1, the highest +1
    followN.store (n);
}

wts::GenSettings WTSynthProcessor::currentGenSettings() const
{
    wts::GenSettings g;
    g.profile = (int) pGenProf->load(); g.rs = (int) pGenRs->load(); g.ts = (int) pGenTs->load();
    g.root = (int) pGenRoot->load() - 1; g.scale = (int) pGenScale->load() - 1;
    g.hold = pGenLen->load(); g.source = (int) pGenSource->load(); g.reading = (int) pGenReading->load(); g.offset = (int) pGenOffset->load();
    return g;
}

juce::File WTSynthProcessor::writeMidiExport() const
{
    const auto gs = shownMelody();
    const auto pat = wts::makePattern (gs);
    const bool autoB = pGenAuto->load() > 0.5f;
    const juce::String name = juce::String (wts::profileName (gs.profile)) + "_" + juce::String (gs.rs) + "_" + juce::String (gs.ts);
    const auto bytes = wts::exportMidiFile (pat, pGenBuild->load(), autoB, autoB ? 6 : 2, pat.bpmHint, ("WT Synth " + name).toStdString());
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("WTSynthDev");
    dir.createDirectory();
    auto f = dir.getChildFile ("WTSynth_" + name.replaceCharacters (" /\\:", "____") + ".mid");
    if (! f.replaceWithData (bytes.data(), bytes.size())) return {};
    return f;
}

// The slices one after the other, where they lie in the sound. The loop becomes 1, 2, 4 .. 64 beats, whichever is nearest at the tempo of the host: dropped into a pattern it fits the grid.
juce::File WTSynthProcessor::writeSliceExport() const
{
    const int src = (int) pKorn[wts::koSrc]->load() == wts::ksB ? 1 : 0, n = (int) pKorn[wts::koSlices]->load(); const auto raw = rawSound (src); if (raw == nullptr) return {};
    std::vector<float> cuts; if (n > 0 && n < (int) std::size (wts::kSlicesOf)) for (int k = 0; k < wts::kSlicesOf[n]; ++k) cuts.push_back ((float) k / (float) wts::kSlicesOf[n]); else cuts = sliceCuts (src);
    if (cuts.empty()) return {};
    const double bpm = juce::jlimit (20.0, 400.0, (double) hostBpm.load()), beats = std::exp2 (juce::jlimit (0.0, 6.0, (double) std::round (std::log2 (juce::jmax (0.01, raw->zones[raw->zones.size() / 2].seconds * bpm / 60.0)))));
    const auto bytes = wts::sliceMidiFile (cuts, beats, bpm, wts::kFirstSliceNote); auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("WTSynthDev"); dir.createDirectory();
    auto f = dir.getChildFile ("WTSynth_Scheiben.mid"); return f.replaceWithData (bytes.data(), bytes.size()) ? f : juce::File();
}

// index as in the choice "Wavetable": 0 classic, 1..30 generated, then the bank Core
static constexpr int kNumAllTables = 1 + wts::wtgen::kNumTables + wts::wtgen::kNumCore;
int WTSynthProcessor::numListTables() { return kNumAllTables - 1; }
void WTSynthProcessor::buildListTable (int index, wts::WavetableSet& set)      // message thread, index >= 1
{
    std::vector<float> frames;
    if (index <= wts::wtgen::kNumTables) { wts::wtgen::generate (index - 1, wts::wtgen::kDefaultSeed, frames); set.buildFromFrames (frames.data(), wts::wtgen::kFrames); }
    else { const int n = wts::wtgen::generateCore (index - 1 - wts::wtgen::kNumTables, frames); set.buildFromFrames (frames.data(), n, true); }
}

void WTSynthProcessor::buildInto (const Built& b, wts::WavetableSet& set) { if (b.own != nullptr) wts::own::build (*b.own, set); else if (b.index == 0) set.buildClassic(); else buildListTable (b.index, set); }

// The levels of an own table (64 frames, a third of a second) come from a thread of their own. false: not there yet, the oscillator goes on with what it has. now: waits for them. `set` stays empty for tables of the list.
bool WTSynthProcessor::setReady (int osc, const Built& b, bool now, std::shared_ptr<wts::WavetableSet>& set)
{
    auto& awaited = setAwaited[(size_t) osc]; awaited = false; if (b.own == nullptr) { setMaker.drop (osc); return true; }
    const auto key = std::to_string ((size_t) b.own.get());      // the job holds the table: no other one can lie at this address meanwhile
    setMaker.ask (osc, key, [own = b.own] (std::string&) { auto s = std::make_shared<wts::WavetableSet> (false); wts::own::build (*own, *s); return s; });
    auto d = setMaker.fetch (osc, key, now); awaited = ! d.here; set = std::move (d.table); return d.here;
}

void WTSynthProcessor::selectWavetable (int index, bool atOnce)
{
    const Built now = wanted (0, std::max (0, std::min (index, kNumAllTables - 1)));
    if (now == wtBuilt) { setMaker.drop (0); setAwaited[0] = false; return; }
    std::shared_ptr<wts::WavetableSet> set; if (! setReady (0, now, atOnce, set)) return;
    engine.waitUntilUnread (0);
    auto& spare = engine.spareWavetables();                 // the set the audio thread is NOT reading
    if (set != nullptr) spare = std::move (*set); else buildInto (now, spare);
    engine.publishSpareWavetables();
    wtBuilt = now;
    uiTableVersion.fetch_add (1, std::memory_order_release);
}

// Oscillator 1 between two tables: `b` as in o1_tbl_b (0 = off). Both are rebuilt over the same phases; the ordinary set stays what it is.
void WTSynthProcessor::selectTablePair (int b)
{
    if (b < 0 || b > kNumAllTables) b = 0;                               // a spare entry
    if (b == pairBuiltB && (b == 0 || wtBuilt == pairBuiltA)) return;
    if (b == 0) engine.dropPair();
    else
    {
        wts::WavetableSet second (b == 1); if (b != 1 && b - 1 != wtBuilt.index) buildListTable (b - 1, second);
        engine.buildPair (engine.activeWavetables(), b - 1 == wtBuilt.index ? engine.activeWavetables() : second);
    }
    pairBuiltA = wtBuilt; pairBuiltB = b; uiTableVersion.fetch_add (1, std::memory_order_release);
}

void WTSynthProcessor::copyDisplayTable (std::vector<float>& points, int& frames, int osc, float morph) const
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex);      // no table is rebuilt meanwhile; the audio thread only reads
    const auto* pair = osc == 0 ? engine.activePair() : nullptr; const auto& set = pair != nullptr ? pair->a : (osc == 0 ? engine.activeWavetables() : engine.activeWavetables2());
    frames = set.numFrames; points.resize ((size_t) (frames * kDisplayPoints));
    for (int f = 0; f < frames; ++f)
        for (int i = 0; i < kDisplayPoints; ++i)
        {
            const double at = (double) i / (double) (kDisplayPoints - 1) * 0.9999; float& p = points[(size_t) (f * kDisplayPoints + i)];
            p = wts::WavetableSet::read (set.table (f, 0), at); if (pair != nullptr) p += morph * (wts::WavetableSet::read (pair->b.table (f, 0), at) - p);
        }
}

// Oscillator 2: 0 = pulse and 1 = classic both read the shared classic set (no memory of its own), 2.. = generated tables, built only while the oscillator is in use
void WTSynthProcessor::selectWavetable2 (int index, bool inUse, bool atOnce)
{
    index = std::max (0, std::min (index - 1, kNumAllTables - 1));      // now as in selectWavetable: 0 = classic
    const Built now = wanted (1, index);
    if (now == wt2Built || (! inUse && now.index != 0)) { setMaker.drop (1); setAwaited[1] = false; return; }
    std::shared_ptr<wts::WavetableSet> set; if (! setReady (1, now, atOnce, set)) return;
    if (now.index == 0) engine.useClassicWavetables2();
    else
    {
        engine.waitUntilUnread (1);
        if (set != nullptr) engine.spareWavetables2() = std::move (*set); else buildInto (now, engine.spareWavetables2());
        engine.publishSpareWavetables2();
    }
    wt2Built = now; uiTableVersion.fetch_add (1, std::memory_order_release);
}

void WTSynthProcessor::selectWavetable3 (int index, bool inUse, bool atOnce)
{
    index = std::max (0, std::min (index - 1, kNumAllTables - 1));      // noise needs no table: the classic set stays
    const Built now = wanted (2, index);
    if (now == wt3Built || (! inUse && now.index != 0)) { setMaker.drop (2); setAwaited[2] = false; return; }
    std::shared_ptr<wts::WavetableSet> set; if (! setReady (2, now, atOnce, set)) return;
    if (now.index == 0) engine.useClassicWavetables3();
    else
    {
        engine.waitUntilUnread (2);
        if (set != nullptr) engine.spareWavetables3() = std::move (*set); else buildInto (now, engine.spareWavetables3());
        engine.publishSpareWavetables3();
    }
    wt3Built = now;
}

void WTSynthProcessor::syncWavetable (bool wait, bool setsNow)      // setsNow: tables that are known already lie in the engine afterwards (a loaded project)
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex);           // the timer of the message thread and a host thread (prepareToPlay, state) may get here together; never the audio thread
    const bool now = wait || setsNow || isNonRealtime(); serveTables (wait || isNonRealtime()); selectWavetable ((int) (pWtTable->load() + 0.5f), now); selectTablePair ((int) (pHybrid[wts::hO1TblB]->load() + 0.5f));
    bool used = pCore[cOsc2Level]->load() > 0.0f;                             // audible by its own level or by a matrix route to it
    for (auto& sl : pSlot) used = used || (int) sl[1]->load() == 22;
    const auto wa = [this] (wts::WaP k) { return pFx[k]->load(); }; bool moves = wa (wts::wF1Fm) > 0.0f; for (auto& sl : pSlot) moves = moves || (int) sl[1]->load() == wts::kFmDepthTarget;      // or by what it does to filter 1
    used = used || (moves && (int) wa (wts::wF1FmSrc) == wts::fsOsc2);
    selectWavetable2 ((int) (pCore[cOsc2Table]->load() + 0.5f), used, now);
    bool used3 = pCore[cOsc3Level]->load() > 0.0f; for (auto& sl : pSlot) used3 = used3 || (int) sl[1]->load() == 27;
    used3 = used3 || (moves && (int) wa (wts::wF1FmSrc) == wts::fsOsc3);
    selectWavetable3 ((int) (pCore[cOsc3Table]->load() + 0.5f), used3, now);
    ownMask.store ((wtBuilt.own != nullptr ? 1 : 0) | (wt2Built.own != nullptr ? 2 : 0) | (wt3Built.own != nullptr ? 4 : 0));
    syncSounds (wait);
    updateFollow(); if constexpr (! wts::kFxEdition) syncMoves();
}
// Hybrid 4: the own line, measured, and the own tables as shapes for LFO 4 to 6. Under buildMutex, a few hundredths of a millisecond; only what is chosen is made.
void WTSynthProcessor::syncMoves()
{
    using namespace wts; auto v = [this] (int k) { return pPlay[k]->load(); }; moves::Drawing d; d.n = juce::jlimit (2, kPathPoints, (int) v (plPathN)); d.closed = v (plPathClosed) > 0.5f;
    for (int k = 0; k < kPathPoints; ++k) { d.x[k] = v (plPathX + k); d.y[k] = v (plPathY + k); d.b[k] = v (plPathB + k); }
    own::OwnTablePtr wanted[kNumLfoTables]; for (int j = 0; j < kNumNewLfos; ++j) { const int own = (int) v (plLfo4 + 6 * j) - nlOwn1; if (own >= 0 && own < kNumLfoTables) wanted[own] = places[(size_t) own].table; }
    moves::PointMods points;
    for (int c = 0; c < 2; ++c) for (int at = 0; at < kCurvePoints; ++at) for (int a = 0; a < 3; ++a)
        if (const auto& b = play.points[(size_t) c][(size_t) at]; b.bound (a) && points.n < moves::kMaxPointMods) points.m[points.n++] = { (uint8_t) c, (uint8_t) at, (uint8_t) a, (uint8_t) b.src[(size_t) a], b.depthOf (a) };
    const int root = juce::jlimit (0, 11, (int) v (plTuningRoot)); bool same = engine.moveSet() != nullptr && d == lineBuilt && play.scale == scaleBuilt && (root == scaleRoot || play.scale.empty()); for (int k = 0; k < kNumLfoTables; ++k) same = same && wanted[k] == lfoBuilt[k]; same = same && engine.moveSet()->points == points; if (same) return;
    auto s = std::make_shared<moves::Set>(); s->path = moves::Path::of (pfOwn, d);
    if (! play.scale.empty()) s->tuning = std::make_shared<const std::array<float, 128>> (tuning::keys (play.scale, root)); scaleBuilt = play.scale; scaleRoot = root;
    for (int k = 0; k < kNumLfoTables; ++k) if (wanted[k] != nullptr) { if (wanted[k] == lfoBuilt[k] && engine.moveSet() != nullptr) s->own[k] = engine.moveSet()->own[k]; else { std::vector<float> frames; own::toFrames (*wanted[k], frames); s->own[k] = moves::Pictures::of (frames, WavetableSet::kFrameSize); } }
    s->points = points; lineBuilt = d; for (int k = 0; k < kNumLfoTables; ++k) lfoBuilt[k] = wanted[k]; engine.setMoves (std::move (s));
}
#else
wts::Params WTSynthProcessor::readParams() const noexcept { return {}; }
void WTSynthProcessor::readCurve (int, wts::CurveShape&) const noexcept {}
float WTSynthProcessor::envTimes (double) const noexcept { return 1.0f; }
void WTSynthProcessor::readMovement (wts::Params&) const noexcept {}
void WTSynthProcessor::updateFollow() {}
wts::GenSettings WTSynthProcessor::currentGenSettings() const { return {}; }
juce::File WTSynthProcessor::writeMidiExport() const { return {}; }
juce::File WTSynthProcessor::writeSliceExport() const { return {}; }
void WTSynthProcessor::selectWavetable (int, bool) {}
void WTSynthProcessor::copyDisplayTable (std::vector<float>&, int& frames, int, float) const { frames = 0; }
void WTSynthProcessor::selectWavetable2 (int, bool, bool) {}
void WTSynthProcessor::selectWavetable3 (int, bool, bool) {}
void WTSynthProcessor::syncWavetable (bool wait, bool) { const std::lock_guard<std::recursive_mutex> only (buildMutex); syncSounds (wait); }
void WTSynthProcessor::syncMoves() {}
#endif

// ------------------------------------------------ second engine: sounds of the two slots
void WTSynthProcessor::syncSounds (bool wait)          // under buildMutex
{
    bool changed = false;
    for (size_t k = 0; k < 2; ++k)
        if (slots[k].sound != slotsBuilt[k])
        {
#if ! WTSYNTH_FX
            engine.setSound ((int) k, slots[k].sound.get());
#endif
            slotsBuilt[k] = slots[k].sound; (k == 0 ? bodyTables.a : bodyTables.b) = wts::modalTableOf (slots[k].sound.get()); changed = true;
        }
    if (changed) fx.setBody (bodyTables);                              // the body reverb rings with the partials of the same two sounds
#if ! WTSYNTH_FX
    serveKorn (wait || isNonRealtime());
#else
    juce::ignoreUnused (wait);
#endif
}
#if ! WTSYNTH_FX
// ------------------------------------------------ source "Körner": the sounds themselves
bool WTSynthProcessor::kornWanted() const noexcept
{
    bool on = pKorn[wts::koLevel]->load() > 0.0f || uiWantsRaw.load(); for (auto& sl : pSlot) on = on || (int) sl[1]->load() == wts::kKoModTarget[wts::kmoLevel];
    return on;
}
void WTSynthProcessor::serveKorn (bool now)
{
    const bool wanted = kornWanted() || isNonRealtime();          // a mixdown: the level may still be automated from zero
    for (size_t k = 0; k < 2; ++k)
    {
        engine.tidyRaw ((int) k); const wts::RawStore::Job job { slots[k].sound, slots[k].takes }; const bool same = rawGiven[k] == job;
        if (same && cutsGiven[k] == slots[k].cuts) continue;      // the engine has it
        wts::RawStore::Raw r; if (! wanted && ! same) { if (engine.raw ((int) k) != nullptr) engine.setRaw ((int) k, nullptr, {}); rawMaker.serve ((int) k, {}, false, r); rawGiven[k] = {}; cutsGiven[k].clear(); continue; }
        if (! rawMaker.serve ((int) k, job, now, r)) { if (engine.raw ((int) k) != nullptr) engine.setRaw ((int) k, nullptr, {}); rawGiven[k] = {}; cutsGiven[k].clear(); continue; }      // rather nothing for a moment than the sound of before
        engine.setRaw ((int) k, r, slots[k].cuts); rawGiven[k] = job; cutsGiven[k] = slots[k].cuts;
    }
}
std::shared_ptr<const wts::korn::RawSound> WTSynthProcessor::rawSound (int slot) const
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); const auto* r = engine.raw (slot); return r != nullptr ? r->sound : nullptr;
}
std::vector<float> WTSynthProcessor::sliceCuts (int slot) const
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex); if (! slots[(size_t) slot].cuts.empty()) return slots[(size_t) slot].cuts;
    const auto r = rawSound (slot); return r != nullptr ? r->zones[r->zones.size() / 2].strikes : std::vector<float>();
}
static std::vector<float> tidyCuts (std::vector<float> c)      // sorted, the first one at the beginning, none closer than a five-hundredth of the length
{
    c.erase (std::remove_if (c.begin(), c.end(), [] (float v) { return ! (v >= 0.0f && v < 1.0f); }), c.end()); std::sort (c.begin(), c.end());
    std::vector<float> out; for (float v : c) if (out.empty() || (v - out.back() >= 0.002f && (int) out.size() < wts::korn::kMaxStrikes)) out.push_back (v);
    return out;
}
void WTSynthProcessor::setSliceCuts (int slot, std::vector<float> cuts)
{
    const Edit step (*this); const std::lock_guard<std::recursive_mutex> only (buildMutex); auto next = slots; next[(size_t) slot].cuts = tidyCuts (std::move (cuts)); setSlots (next);
}
void WTSynthProcessor::setKeepOriginals (bool on) { keepOriginals = on; updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
// A project keeps kMaxRecordings: the oldest one that no slot plays goes (undo can still bring it back). buildMutex is held.
void WTSynthProcessor::makeRoomForRecording()
{
    while ((int) own.size() >= kMaxRecordings)
    {
        size_t k = 0; while (k < own.size() && (own[k].key == slots[0].key || own[k].key == slots[1].key)) ++k;
        own.erase (own.begin() + (long) std::min (k, own.size() - 1));
    }
}
#else
bool WTSynthProcessor::kornWanted() const noexcept { return false; }
void WTSynthProcessor::serveKorn (bool) {}
std::shared_ptr<const wts::korn::RawSound> WTSynthProcessor::rawSound (int) const { return {}; }
std::vector<float> WTSynthProcessor::sliceCuts (int) const { return {}; }
void WTSynthProcessor::setSliceCuts (int, std::vector<float>) {}
void WTSynthProcessor::setKeepOriginals (bool) {}
void WTSynthProcessor::makeRoomForRecording() {}
#endif
void WTSynthProcessor::setSlots (const std::array<SoundSlot, 2>& s) { const std::lock_guard<std::recursive_mutex> only (buildMutex); slots = s;
#if ! WTSYNTH_FX
    for (auto& a : slots)      // undo can bring back a recording that had to make room: the project needs it again
        if (a.sound != nullptr && a.key.startsWith ("own:") && std::none_of (own.begin(), own.end(), [&] (const Recording& r) { return r.key == a.key; })) { makeRoomForRecording(); own.push_back ({ a.key, a.name, wts::packSound (*a.sound), a.sound, a.oldAttack, a.takes }); }
#endif
    syncSounds (false);
}
WTSynthProcessor::SoundSlot WTSynthProcessor::slotFor (const juce::String& key, const juce::String& name)
{
    SoundSlot r; r.key = key; r.name = name; if (key.isEmpty()) return r;
    const std::lock_guard<std::recursive_mutex> only (buildMutex);
#if ! WTSYNTH_FX
    if (key.startsWith ("own:")) { for (auto& o : own) if (o.key == key) { r.name = o.name; r.sound = o.sound; r.oldAttack = o.oldAttack; r.takes = o.takes; } return r; }
#endif
    wts::LibraryEntry e; if (lib->find (key, e)) { r.name = e.name; r.sound = lib->load (key); }
    if (r.name.isEmpty()) r.name = key;
    return r;
}
void WTSynthProcessor::chooseSound (int slot, const juce::String& key)
{
    const Edit step (*this);
    const std::lock_guard<std::recursive_mutex> only (buildMutex);
    auto next = slots; next[(size_t) slot] = slotFor (key); setSlots (next); markReplaced(); soundTrouble = next[(size_t) slot].missing();
    soundMessage = soundTrouble ? juce::String (juce::CharPointer_UTF8 ("Dieser Klang ist nicht da: Die Klangbibliothek fehlt oder ist besch\xc3\xa4" "digt.")) : juce::String();
}
#if ! WTSYNTH_FX
void WTSynthProcessor::pickSound (int slot, const juce::String& key)
{
    const Edit step (*this); markReplaced();
    if (pCore[cSpcLevel]->load() < 0.001f) applyStart (0);
    chooseSound (slot, key);
}
void WTSynthProcessor::rollPair()
{
    const auto all = lib->entries(); if (all.size() < 2) { soundTrouble = true; soundMessage = juce::String (juce::CharPointer_UTF8 ("Daf\xc3\xbcr braucht es die Klangbibliothek.")); return; }
    const Edit step (*this); juce::Random rng; const auto& a = all[(size_t) rng.nextInt ((int) all.size())]; const auto* b = &a;
    for (int k = 0; k < 40 && (b->id == a.id || (k < 20 && b->category == a.category)); ++k) b = &all[(size_t) rng.nextInt ((int) all.size())];      // rather from two categories
    pickSound (0, a.id); chooseSound (1, b->id); const float m = pCore[cSpcMorph]->load();
    if (m < 0.2f || m > 0.8f) if (auto* prm = apvts.getParameter ("spc_morph")) { prm->beginChangeGesture(); prm->setValueNotifyingHost (0.5f); prm->endChangeGesture(); }
    soundTrouble = false; soundMessage = a.name + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x94 ")) + b->name;
}
void WTSynthProcessor::addRecording (int slot, const juce::String& name, wts::SoundPtr s, wts::OriginalsPtr takes)
{
    if (s == nullptr) return;
    const Edit step (*this);
    const std::lock_guard<std::recursive_mutex> only (buildMutex);
    Recording r; r.key = "own:" + juce::Uuid().toString().substring (0, 12); r.name = name; r.packed = wts::packSound (*s); r.sound = std::move (s);
    makeRoomForRecording();
    bool tooMuch = false;
    if (takes != nullptr && keepOriginals) { size_t all = (size_t) takes->packed.length(); for (auto& o : own) if (o.takes != nullptr) all += (size_t) o.takes->packed.length(); tooMuch = all > (size_t) kMaxPacked; if (! tooMuch) r.takes = std::move (takes); }
    own.push_back (r); chooseSound (slot, r.key);
    if (tooMuch) soundMessage = juce::String (juce::CharPointer_UTF8 ("Die Originale im Projekt sind zusammen schon 12 MB gro\xc3\x9f. K\xc3\xb6rner, Band und Scheiben nehmen hier den Nachbau."));
}
void WTSynthProcessor::loadRecording (const juce::Array<juce::File>& files, int slot) { soundMessage = {}; soundTrouble = false; loader.start (files, slot); }
void WTSynthProcessor::soundPoll()
{
    wts::SoundLoader::Result r; if (! loader.poll (r)) return;
    auto de = [] (const char* t) { return juce::String (juce::CharPointer_UTF8 (t)); };
    if (r.cancelled) { soundTrouble = false; soundMessage = "Abgebrochen."; return; }
    if (! r.ok) { soundTrouble = true; soundMessage = r.error; return; }
    const Edit step (*this);          // the recording and, if nothing of it would be heard, the start around it
    addRecording (r.slot, r.name, r.sound, r.takes); const auto noRoom = soundMessage;
    const bool silent = pCore[cSpcLevel]->load() < 0.001f; if (silent) applyStart (0);          // nothing of it would be heard yet: begin as close to the recording as possible
    soundTrouble = r.poorFit; soundMessage = r.note;
    if (r.note.isEmpty())
    {
        soundMessage = de ("Fertig: ") + juce::String (r.seconds, 1).replaceCharacter ('.', ',') + " s";
        if (r.cutFront + r.cutBack > 0.05) soundMessage << de (", Stille davor und danach abgeschnitten");
        soundMessage << ". " << (silent ? de ("Klang steht auf Nat\xc3\xbcrlich, \"Zur\xc3\xbc" "ck\" holt den alten Klang.") : juce::String());
    }
    if (noRoom.isNotEmpty()) { soundTrouble = true; soundMessage = noRoom; }
}
const char* WTSynthProcessor::startName (int k) { static const char* const n[kNumStarts] = { "Nat\xc3\xbcrlich", "Bass", "Lead", "Fl\xc3\xa4" "che", "Glas", "Hauch" }; return n[juce::jlimit (0, kNumStarts - 1, k)]; }
void WTSynthProcessor::applyStart (int which)
{
    dropPointBindings();
    struct V { const char* id; float v; };
    static const std::vector<V> base { { "osc1_level", 0.0f }, { "spc_level", 1.0f }, { "cutoff", 20000.0f }, { "resonance", 0.0f }, { "flt_env_amt", 0.0f }, { "amp_a", 0.001f }, { "amp_d", 1.0f }, { "amp_s", 1.0f }, { "amp_r", 0.25f } };
    static const std::vector<V> own6[kNumStarts] = {
        {},
        { { "voice_mode", 2 }, { "glide", 0.03f }, { "spc_nature", 0.4f }, { "spc_tilt", -1.5f }, { "sub_level", 0.35f }, { "sub_bypass", 1 }, { "cutoff", 1400.0f }, { "flt_env_amt", 1.6f }, { "flt_d", 0.35f }, { "flt_s", 0.25f }, { "amp_s", 0.85f }, { "amp_r", 0.12f }, { "out_trim", 2.0f } },
        // plain on purpose: hardly any width, the pitch movement of the recording, a vibrato that only comes in on held notes
        { { "voice_mode", 2 }, { "glide", 0.045f }, { "glide_fingered", 1 }, { "spc_width", 0.12f }, { "lfo_rate", 5.2f }, { "lfo1_retrig", 1 }, { "lfo1_delay", 600.0f }, { "lfo1_fade", 900.0f }, { "m1_src", 3 }, { "m1_dst", 35 }, { "m1_amt", 0.018f }, { "reverb_mix", 0.10f }, { "reverb_time", 1.6f }, { "amp_a", 0.008f } },
        { { "amp_a", 0.6f }, { "amp_r", 1.6f }, { "spc_tempo", 0.5f }, { "spc_width", 0.8f }, { "spc_nature", 0.7f }, { "spc_tilt", -0.8f }, { "lfo2_rate", 0.12f }, { "m1_src", 4 }, { "m1_dst", 36 }, { "m1_amt", 0.15f }, { "reverb_mix", 0.22f }, { "reverb_time", 3.2f } },
        { { "spc_stretch", 1.06f }, { "spc_evenodd", -0.35f }, { "spc_tilt", 1.0f }, { "spc_tone", 0.4f }, { "spc_width", 0.5f }, { "spc_tempo", 0.6f }, { "amp_d", 2.6f }, { "amp_s", 0.0f }, { "amp_r", 1.4f }, { "out_trim", 9.0f }, { "reverb_mix", 0.18f }, { "reverb_time", 2.8f } },
        { { "spc_tone", 0.85f }, { "spc_width", 0.6f }, { "spc_formant", 1.5f }, { "spc_tempo", 0.6f }, { "amp_a", 0.09f }, { "amp_r", 0.8f }, { "reverb_mix", 0.16f }, { "reverb_time", 2.4f } } };
    const Edit step (*this); markReplaced(); which = juce::jlimit (0, kNumStarts - 1, which);
    for (auto* q : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (q))
        {
            if (staysOnPresetChange (prm->paramID) || prm->paramID == "master" || prm->paramID == "limiter") continue;
            float n = prm->getDefaultValue();
            for (auto* l : { &base, &own6[which] }) for (auto& v : *l) if (prm->paramID == v.id) n = prm->convertTo0to1 (v.v);
            if (std::abs (prm->getValue() - n) > 1.0e-7f) { prm->beginChangeGesture(); prm->setValueNotifyingHost (n); prm->endChangeGesture(); }
        }
    diceCategory = which == 1 ? 1 : 10; diceClass = which == 1 ? wts::dice::kClsBass : which == 2 ? wts::dice::kClsLead : wts::dice::kClsPad;
}

void WTSynthProcessor::regenerateIfNeeded (bool wait)
{
    const std::lock_guard<std::recursive_mutex> only (buildMutex);
    syncWavetable (wait);
    const auto gs = currentGenSettings(), shown = shownMelody();      // the window shows the melody of the place that is chosen, the audio thread also keeps that of the knobs
    if (! genValid || ! (shown == genSettings)) displayPattern = wts::makePattern (shown);                           // allocates: message thread only
    genSettings = shown; if (genValid && gs == knobSettings) return;
    knobSettings = gs; genValid = true; patternExchange.writeSlot() = gs == shown ? displayPattern : wts::makePattern (gs);
    patternExchange.publish();
}
#else
void WTSynthProcessor::pickSound (int slot, const juce::String& key) { chooseSound (slot, key); }
void WTSynthProcessor::rollPair() {}
void WTSynthProcessor::addRecording (int, const juce::String&, wts::SoundPtr, wts::OriginalsPtr) {}
void WTSynthProcessor::loadRecording (const juce::Array<juce::File>&, int) {}
void WTSynthProcessor::soundPoll() {}
const char* WTSynthProcessor::startName (int k) { static const char* const n[kNumStarts] = { "Nat\xc3\xbcrlich", "Bass", "Lead", "Fl\xc3\xa4" "che", "Glas", "Hauch" }; return n[juce::jlimit (0, kNumStarts - 1, k)]; }
void WTSynthProcessor::applyStart (int) {}
void WTSynthProcessor::regenerateIfNeeded (bool) {}
#endif

void WTSynthProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    uiPeakL.store (0.0f, std::memory_order_relaxed);
    uiPeakR.store (0.0f, std::memory_order_relaxed);
    uiLimiterGr.store (0.0f, std::memory_order_relaxed);
#if WTSYNTH_FX
    juce::ignoreUnused (samplesPerBlock);
    { const std::lock_guard<std::mutex> lock (fxMemory); fx.prepare (sr, pXoverHz->load()); fxReady = true; } mono.prepare (sr); roomBuilder.forget(); serveEffects (wts::RoomBuilder::When::now);
    setLatencySamples (fx.latencySamples()); prepareInput (sr);
#else
    syncWavetable();
    subBuf.assign ((size_t) std::max (samplesPerBlock, 16384), 0.0f);
    melodyL.assign (subBuf.size(), 0.0f); melodyR.assign (subBuf.size(), 0.0f); nextPpq = -1.0e9;
    gateBuf.assign (subBuf.size(), 0.0f); for (auto& b : fxModBuf) b.assign (subBuf.size(), 0.0f);
    modDriveBuf.assign (subBuf.size(), 0.0f); modMixBuf.assign (subBuf.size(), 0.0f); modFbBuf.assign (subBuf.size(), 0.0f); modTimeBuf.assign (subBuf.size(), 0.0f); modSpaceBuf.assign (subBuf.size(), 0.0f); modRevBuf.assign (subBuf.size(), 0.0f); for (auto& w : wayBuf) for (auto& c : w) c.assign (subBuf.size(), 0.0f);
    seqMidi.ensureSize (8192); arpMidi.ensureSize (32768); scaleMidi.ensureSize (32768); arp.reset(); playScale.reset();          // no allocation in processBlock
    { const std::lock_guard<std::mutex> lock (fxMemory); fx.prepare (sr, pXoverHz->load()); fxReady = true; } mono.prepare (sr); roomBuilder.forget(); serveEffects (wts::RoomBuilder::When::now);
    setLatencySamples (fx.latencySamples());                    // the oversampling filter of the distortion; the same in every order of the effects
    sequencer.reset();
    engine.setParams (readParams());   // before prepare(): smoothers start at the real values, no first-note sweep
    engine.prepare (sr);
    masterGain.reset (sr, 0.02); trimGain.reset (sr, 0.02);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f)); trimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutTrim->load()));
#endif
}

// The values of the older effects; the bass band and the clean sub depend on what the caller has
void WTSynthProcessor::readClassic (wts::FxClassic& c) const noexcept
{
    c.drive = pDrive->load(); c.driveMode = (int) pDriveMode->load(); c.tone = pTone->load(); c.aa = (int) pDistAa->load(); c.bias = pDistBias->load(); c.fb = pDistFb->load(); c.comp = pDistComp->load();
    c.xoverHz = pXoverHz->load();
    c.echo.mix = pEchoMix->load(); c.echo.feedback = pEchoFb->load(); c.echo.lpHz = pEchoLp->load(); c.echo.hpHz = pEchoHp->load(); c.echo.timeSec = echoTimeSeconds(); c.echoSynced = pEchoSync->load() > 0.5f;
    c.pingPong = pEchoMode->load() > 0.5f; c.echoOffset = pEchoOff->load(); c.duckDb = pEchoDuck->load();
    c.chorusMode = (int) pChorusMode->load(); c.chorusMix = pChorusMix->load(); c.disp = pDisp->load();
    c.revMix = pRevMix->load(); c.revTime = pRevTime->load(); c.revDamp = pRevDamp->load(); c.revPre = pRevPre->load(); c.revLow = pRevLow->load();
}

#if ! WTSYNTH_FX      // WT Synth FX: Source/ProcessorInput.cpp
void WTSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();            // never trust samplesPerBlock
    buffer.clear();                                   // all channels, whole block

    bool playing = false, havePpq = false; double ppq = 0.0, bpm = 120.0, barLen = 4.0, barStart = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying(); bpm = pos->getBpm().orFallback (120.0);
            if (auto q = pos->getPpqPosition()) { havePpq = true; ppq = *q; }
            if (auto t = pos->getTimeSignature()) if (t->numerator > 0 && t->denominator > 0) barLen = 4.0 * t->numerator / t->denominator;
            if (auto q = pos->getPpqPositionOfLastBarStart()) barStart = *q;
        }
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    bpm = bpm > 1.0 ? bpm : 120.0;
    hostBpm = bpm; hostBar.store (barLen, std::memory_order_relaxed);
    engine.setParams (readParams());
    if (playing && ! wasPlaying) engine.lfoRestart();            // LFO starts its cycle with the transport
    const bool jump = playing && havePpq && jumped (ppq, bpm, n), cut = (wasPlaying && ! playing) || (wasPlaying && jump) || cutKept;
    if (playing != wasPlaying || jump) engine.clearEchoes (false);      // stop or jump: answers of the melody echo that are still to come would be out of place
    nextPpq = havePpq && playing ? ppq + (double) n * bpm / (60.0 * sr) : -1.0e9;
    wasPlaying = playing;
    const bool genOn = pGenOn->load() > 0.5f;
    bool seqPlaying = playing && havePpq; double seqPpq = ppq;
    const double dPpq = (double) n * bpm / (60.0 * sr);
    if (seqPlaying) ownPpq = ppq + dPpq;                                  // the own clock follows the host while it plays ...
    else if (genOn) { seqPlaying = true; seqPpq = ownPpq; ownPpq += dPpq; }   // ... and keeps running at the host tempo when it stops
    else ownPpq = 0.0;
    engine.setTransport (seqPlaying, seqPpq, bpm);
    uiRunning.store (genOn && seqPlaying); uiPpq.store (seqPpq + dPpq);
    const bool autoB = pGenAuto->load() > 0.5f;
    uiBuild.store (autoB ? wts::Sequencer::autoBuildAt (seqPpq + dPpq, sequencer.currentLen()) : pGenBuild->load());
    const juce::MidiBuffer* liveMidi = playInScale (midi);
    if (pArpOn->load() > 0.5f || arp.isOn())      // arpeggiator: turns the incoming notes into arp notes (before the melody sequencer adds its own events; arp off = untouched)
    {
        wts::ArpParams ap; ap.on = pArpOn->load() > 0.5f; ap.latch = pArpLatch->load() > 0.5f; ap.mode = (int) pArpMode->load(); ap.rate = (int) pArpRate->load();
        ap.octaves = 1 + (int) pArpOct->load(); ap.gate = pArpGate->load(); ap.swingPct = pArpSwing->load();
        wts::ArpPattern drawn; if (const int which = (int) pPlay[wts::plArpPat]->load(); which > wts::kNumArpWorks) { drawn = arpOwn[(size_t) std::min (which - wts::kNumArpWorks, wts::kNumArpOwn) - 1].get(); if (drawn.sounds (wts::ArpPattern::kMost)) ap.pattern = &drawn; } else if (which > 0) ap.pattern = &wts::kArpWorks[(size_t) which - 1];
        ap.length = (int) pPlay[wts::plArpLen]->load(); ap.shift = (int) pPlay[wts::plArpShift]->load(); ap.chance = pPlay[wts::plArpProb]->load(); ap.waits = pPlay[wts::plArpPmode]->load() > 0.5f;
        wts::ArpEvent ain[128], aout[2048]; int nin = 0;
        arpMidi.clear();
        for (const auto meta : *liveMidi)
        {
            const auto* d = meta.data; const int st = meta.numBytes > 0 ? (d[0] & 0xF0) : 0;
            const bool note = (st == 0x90 || st == 0x80) && meta.numBytes >= 3, cc = st == 0xB0 && meta.numBytes >= 3 && (d[1] == 120 || d[1] == 123);
            if ((note || cc) && nin < 128) ain[nin++] = { meta.samplePosition, { d[0], d[1], d[2] } };
            if (! (note && ap.on)) arpMidi.addEvent (d, meta.numBytes, meta.samplePosition);
        }
        const int na = arp.process (ap, playing && havePpq, ppq, bpm, sr, n, ain, nin, aout, (int) std::size (aout)); uiArpStep.store (ap.on ? arp.step() : -1, std::memory_order_relaxed);
        for (int i = 0; i < na; ++i) arpMidi.addEvent (aout[i].d, 3, aout[i].sample);
        liveMidi = &arpMidi;
    }
    if (genOn || sequencerActive)
    {
        // host transport -> sequencer events -> merged into the MIDI stream (scratch buffer, preallocated)
        wts::SeqEvent ev[128];
        const int ne = sequencer.process (patternExchange, genOn, seqPlaying, true, seqPpq, bpm, sr, n,
                                          pGenBuild->load(), ev, 128, autoB, { melodyPlaces.get(), (int) pPlay[wts::plGenMem]->load(), playing && havePpq ? barStart : 0.0, barLen }); uiMelodyPlace.store (sequencer.playingPlace(), std::memory_order_relaxed);
        sequencerActive = genOn || ne > 0;
        if (ne > 0)
        {
            seqMidi.clear(); seqMidi.addEvents (*liveMidi, 0, -1, 0);
            for (int i = 0; i < ne; ++i)
                seqMidi.addEvent (juce::MidiMessage (ev[i].data[0], ev[i].data[1], ev[i].data[2]), ev[i].sample);
            liveMidi = &seqMidi;
        }
    }
    setMelodyEcho();
    const bool haveSub = n <= (int) subBuf.size();      // (hosts with blocks > 16384: the sub is mixed into the main path instead)
    float* fxMod[wts::kNumFxMod]; for (int t = 0; t < wts::kNumFxMod; ++t) fxMod[t] = fxModBuf[t].data();
    wts::SynthEngine::WayOut wayOut; for (int w = 0; w < 2; ++w) { wayOut.l[w] = wayBuf[w][0].data(); wayOut.r[w] = wayBuf[w][1].data(); }
    wts::SynthEngine::FxModOut fxm { modDriveBuf.data(), modMixBuf.data(), modFbBuf.data(), false, modTimeBuf.data(), modSpaceBuf.data(), modRevBuf.data(), fxMod, melodyL.data(), melodyR.data(), chordEvents, (int) std::size (chordEvents), 0, noteStarts, (int) std::size (noteStarts), 0, noteOffs, (int) std::size (noteOffs), 0 }; fxm.ways = &wayOut;
    engine.render (buffer, *liveMidi, 0, n, haveSub ? subBuf.data() : nullptr, haveSub ? gateBuf.data() : nullptr, haveSub ? &fxm : nullptr);   // also consumes MIDI of 0-sample blocks
    if (n <= 0) { cutKept = cut || fxm.offEvents > 0; return; }              // a block without samples: the effects hear of the stop with the next one
    cutKept = false;
    { float sums[wts::kAllModTargets]; engine.readMoves (sums); for (int t = 0; t < wts::kAllModTargets; ++t) uiMoves[t].store (sums[t], std::memory_order_relaxed); }
    { float more[wts::SynthEngine::kNumMore]; engine.readMore (more); for (size_t i = 0; i < uiMore.size(); ++i) uiMore[i].store (more[i], std::memory_order_relaxed); }
    { float src[wts::kNumModSources]; engine.readSources (src); for (int s = 0; s < wts::kNumModSources; ++s) uiSources[s].store (src[s], std::memory_order_relaxed); }
    { float pm[wts::moves::kMaxPointMods]; engine.readPointMods (pm); for (int k = 0; k < wts::moves::kMaxPointMods; ++k) uiPointMods[k].store (pm[k], std::memory_order_relaxed); }
    uiSounding.store (engine.activeVoices() > 0, std::memory_order_relaxed);
    uiSoundSec.store ((float) engine.soundSeconds(), std::memory_order_relaxed);
    if (uiWantsRaw.load (std::memory_order_relaxed))
        for (int slot = 0; slot < 2; ++slot)
        {
            float kp[24], kl[24]; const int kn = engine.kornPlaces (slot, kp, kl, 24);
            for (int i = 0; i < kn; ++i) { kornSnap.pos[slot][i].store (kp[i], std::memory_order_relaxed); kornSnap.lvl[slot][i].store (kl[i], std::memory_order_relaxed); }
            kornSnap.count[slot].store (kn, std::memory_order_release);
        }
    {   // effect chain (Source/FxChain.h), then the result goes to the other channels. No soft clip in front of the master gain (roadmap 1e): one safety limiter behind it.
        const int loads = fxLoads.load();
        float v[wts::kNumFxValues]; for (int k = 0; k < wts::kNumFxValues; ++k) v[k] = pFx[k]->load (std::memory_order_relaxed);
        wts::FxBlock b; b.l = buffer.getWritePointer (0); b.r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr; b.n = n; b.v = v; b.bpm = hostBpm; b.ppq = ppq; b.rolling = playing && havePpq;
        b.songOn = seqPlaying; b.song = seqPpq; b.bar = barLen; b.barStart = b.rolling ? barStart : 0.0; b.cut = cut; b.starts = noteStarts; b.startEvents = fxm.startEvents; b.offs = noteOffs; b.offEvents = fxm.offEvents;
        if (haveSub)
        {
            b.gate = gateBuf.data(); b.drive = modDriveBuf.data(); b.echoMix = modMixBuf.data(); b.echoFb = modFbBuf.data(); b.echoTime = modTimeBuf.data(); b.space = modSpaceBuf.data(); b.revTime = modRevBuf.data();
            b.melodyL = melodyL.data(); b.melodyR = melodyR.data(); b.chord = chordEvents; b.chordEvents = fxm.chordEvents;
            for (int w = 0; w < 2; ++w) if (wayOut.used[w]) { b.wayL[w] = wayOut.l[w]; b.wayR[w] = wayOut.r[w]; }
            b.echoModUsed = fxm.echoUsed; for (int t = 0; t < wts::kNumFxMod; ++t) b.mod[t] = t < wts::kNumOldFxMod || fxm.moreUsed ? fxMod[t] : nullptr;
            for (int k = 0; k < wts::kNumModSlots; ++k) if (pSlot[k][0]->load() > 0.5f && pSlot[k][2]->load() != 0.0f) for (int t = 0; t < wts::kNumFxMod; ++t) if ((int) pSlot[k][1]->load() == wts::kFxModTarget[t]) b.modUsed |= 1u << t;
        }
        wts::CurveShape drawn; if ((int) v[wts::pDriveExt] == 7) { readCurve (1, drawn); b.drawn = &drawn; }
        wts::FxClassic c;
        readClassic (c); c.dryBass = haveSub && pXoverDry->load() > 0.5f; c.cleanSub = haveSub && pSubBypass->load() > 0.5f ? subBuf.data() : nullptr;
        std::atomic_thread_fence (std::memory_order_acquire); fx.process (b, c, fxLoads.load() == loads ? loads : loads | 1);      // changed while reading: not all values belong together
        if (b.r != nullptr) for (int ch = 2; ch < buffer.getNumChannels(); ++ch) juce::FloatVectorOperations::copy (buffer.getWritePointer (ch), b.l, n);
    }

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (pMaster->load(), -48.0f));
    masterGain.applyGain (buffer, n);
    trimGain.setTargetValue (juce::Decibels::decibelsToGain (pOutTrim->load())); trimGain.applyGain (buffer, n);   // fixed preset level trim, behind the master
    float maxGrRatio = 1.0f;
    if (pLimiter->load() > 0.5f)       // safety ceiling -0.3 dB (sample peak; the bench reports the true peak): linear below 0.8 * ceiling, smooth knee above
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            float* d = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float in = d[i];
                const float out = kLimiterCeil * wts::SynthEngine::softClip (in * (1.0f / kLimiterCeil));
                d[i] = out;
                const float ai = std::abs (in), ao = std::abs (out);
                if (ai > 0.8f * kLimiterCeil && ao > 1.0e-6f && ai > ao)
                {
                    const float r = ai / ao;
                    if (r > maxGrRatio) maxGrRatio = r;
                }
            }
        }
    else    // limiter off: no shaping, only a guard so that NaN/inf never reach the host
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            float* d = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i) if (! std::isfinite (d[i])) d[i] = 0.0f;
        }
    if (buffer.getNumChannels() > 0 && ! isNonRealtime()) uiAudition.add (buffer.getWritePointer (0), buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0), n, sr);      // never in a render
    if (buffer.getNumChannels() > 1) mono.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, isNonRealtime());
    if (buffer.getNumChannels() > 0) uiSpectrum.push (buffer.getReadPointer (0), buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0), n);
    float pkL = 0.0f, pkR = 0.0f;
    if (buffer.getNumChannels() > 0 && n > 0)
    {
        const float* l = buffer.getReadPointer (0);
        for (int i = 0; i < n; ++i) { const float a = std::abs (l[i]); if (a > pkL) pkL = a; }
        if (buffer.getNumChannels() > 1)
        {
            const float* r = buffer.getReadPointer (1);
            for (int i = 0; i < n; ++i) { const float a = std::abs (r[i]); if (a > pkR) pkR = a; }
        }
        else pkR = pkL;
    }
    const float grDb = maxGrRatio > 1.001f ? 20.0f * std::log10 (maxGrRatio) : 0.0f;
    pushAtomicMax (uiPeakL, pkL);
    pushAtomicMax (uiPeakR, pkR);
    pushAtomicMax (uiLimiterGr, grDb);
}
#endif

juce::AudioProcessorEditor* WTSynthProcessor::createEditor()
{
    return new WTSynthEditor (*this);
}

// Has the song position moved to another place? The way back at the end of a loop does not count: there the music goes on, and so do its echoes.
bool WTSynthProcessor::jumped (double ppq, double bpm, int n) const noexcept
{
    if (nextPpq < -1.0e8) return false;
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const double tol = std::max (0.02, 1.5 * (double) n * bpm / (60.0 * sr)), d = ppq - nextPpq;
    if (std::abs (d) < 0.02) return false;
    if (d > 0.0) return true;
    // hosts tell the loop only sometimes. A loop goes back by whole bars, from the end of a bar to the beginning of one (bar: four beats, or three)
    for (double bar : { 4.0, 3.0 }) if (std::abs (d / bar - std::round (d / bar)) * bar < tol && std::abs (ppq / bar - std::round (ppq / bar)) * bar < tol) return false;
    return true;
}
#if ! WTSYNTH_FX
// Notes, scale and time of the melody echo for this block (the notes themselves: MelodyEcho.h, their sound: the engine)
const juce::MidiBuffer* WTSynthProcessor::playInScale (const juce::MidiBuffer& midi) noexcept      // "In der Tonleiter spielen": in front of the arpeggiator. It follows the keys always, so that switching it with keys held leaves nothing behind
{
    const bool on = pPlay[wts::plPlayScale]->load() > 0.5f, change = on || playScale.busy(); if (midi.isEmpty()) return &midi; int root = 0; unsigned scale = 0;
    if (on)      // the key and scale of the melody page; where they stand on "Auto", those of the melody
    {
        root = (int) pGenRoot->load() - 1; int which = (int) pGenScale->load() - 1; if (const auto* g = root < 0 || which < 0 ? sequencer.pattern (patternExchange, { melodyPlaces.get(), (int) pPlay[wts::plGenMem]->load() }) : nullptr; g != nullptr && g->valid) { if (root < 0) root = g->root % 12; if (which < 0) which = g->scaleIdx; }
        root = std::max (0, root); if (which >= 0 && which < wts::numScales()) scale = (unsigned) wts::scaleMask (which);
    }
    if (change) scaleMidi.clear();
    for (const auto meta : midi)
    {
        if (meta.numBytes < 3) { if (change) scaleMidi.addEvent (meta.data, meta.numBytes, meta.samplePosition); continue; }
        unsigned char d[3] { meta.data[0], meta.data[1], meta.data[2] }; if (change && (d[0] & 0xF0) == 0x90 && d[2] > 0) if (const int old = playScale.leaves (d[1], on, root, scale); old >= 0) { const unsigned char off[3] { (unsigned char) (0x80 | (d[0] & 15)), (unsigned char) old, 0 }; scaleMidi.addEvent (off, 3, meta.samplePosition); }
        const bool passes = playScale.take (d, on, root, scale); if (change && passes) { if (meta.numBytes == 3) scaleMidi.addEvent (d, 3, meta.samplePosition); else scaleMidi.addEvent (meta.data, meta.numBytes, meta.samplePosition); }
    }
    return change ? &scaleMidi : &midi;
}
void WTSynthProcessor::setMelodyEcho() noexcept
{
    auto val = [this] (int k) { return pFx[k]->load (std::memory_order_relaxed); };
    wts::MelodyEchoParams p; if (val (wts::pMeMix) > 0.0f) { for (int k = 0; k < wts::kFxSlots; ++k) if ((int) val (wts::slotAt (k)) == wts::fxMelody) { p.on = val (wts::onAt (k)) > 0.5f; break; } if ((int) val (wts::pSendSlot) == wts::fxMelody) p.on = true; }
    if (p.on)
    {
        p.mode = (int) val (wts::pMeMode); p.oct = (int) val (wts::pMeOct); p.fb = val (wts::pMeFb); p.spread = val (wts::pMeSpread); p.bassHz = val (wts::pBassHz); p.voices = pCore[cSpcSaving]->load() > 0.5f ? 4 : 8;
        const int sync = (int) val (wts::pMeSync); const double beats = sync > 0 && sync < wts::kNumEchoSyncs ? (double) wts::kEchoBeats[sync] : 0.0;
        const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
        p.step = sr * (beats > 0.0 ? beats * 60.0 / hostBpm : (double) pEchoTime->load() * 0.001);
        if (const auto* g = sequencer.pattern (patternExchange, { melodyPlaces.get(), (int) pPlay[wts::plGenMem]->load() }); g != nullptr && g->valid)
        {
            p.root = g->root % 12; if (g->scaleIdx >= 0 && g->scaleIdx < wts::numScales()) p.scale = wts::scaleMask (g->scaleIdx);
            if (p.mode == 2) { p.seqLen = std::min (128, g->len); for (int k = 0; k < p.seqLen; ++k) p.seq[k] = (int8_t) (g->steps[k].on ? juce::jlimit (0, 127, g->steps[k].pitch) : -1); }
        }
    }
    engine.setMelodyEcho (p);
}
#else
void WTSynthProcessor::setMelodyEcho() noexcept {}
#endif
float WTSynthProcessor::echoTimeSeconds() const noexcept
{
    const int sync = (int) pEchoSync->load();
    const float beats = (sync > 0 && sync < wts::kNumEchoSyncs) ? wts::kEchoBeats[sync] : 0.0f;
    const float s = beats > 0.0f ? beats * 60.0f / (float) hostBpm.load() : pEchoTime->load() * 0.001f;
    return std::min (s, (float) (wts::Echo::kMaxSeconds - 0.1));
}

void WTSynthProcessor::serveEffects (wts::RoomBuilder::When when)
{
    float v[wts::kNumFxValues]; fetch (pFx, v, wts::kNumFxValues);
    { const std::lock_guard<std::mutex> lock (fxMemory); if (! fxReady) return; fx.provide (v); }
    roomBuilder.clean();
    bool plugged = v[wts::pSendSrc] > 0.5f && wts::fxSendModule ((int) v[wts::pSendSlot]) == wts::fxRoom; for (int k = 0; k < wts::kFxSlots; ++k) plugged = plugged || (int) v[wts::slotAt (k)] == wts::fxRoom;
    if (plugged) roomBuilder.ask (roomRequest (v), when);
}
void WTSynthProcessor::setNonRealtime (bool offline) noexcept      // a mixdown must not begin without its room
{
    AudioProcessor::setNonRealtime (offline); if (offline) try { serveEffects (wts::RoomBuilder::When::now); if constexpr (! wts::kFxEdition) { const std::lock_guard<std::recursive_mutex> only (buildMutex); serveKorn (true); regenerateIfNeeded (true); } } catch (...) {}
}

// ------------------------------------------------ "Eigener Raum"
wts::RoomRequest WTSynthProcessor::roomRequest (const float* v)
{
    wts::RoomRequest q; const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0; q.rate = sr;
    const auto r = room();
    if (r.key == "own") { q.take[0] = r.take[0]; q.take[1] = r.take[1]; }
    else if (r.sound != nullptr) { q.sound = r.sound; q.hz = roomHz (r.noise); }
    q.seconds = v[wts::pCvLen]; q.tone = v[wts::pCvTone]; q.tune = v[wts::pCvTune]; q.reverse = v[wts::pCvRev] > 0.5f; q.front = v[wts::xFront] > 0.5f;
    if (const int sync = (int) v[wts::pCvSync]; sync >= 1 && sync <= 4)
    {   // the whole way from a note to the end of its room is the chosen note value: wet lead-in and pre-delay count
        const double bar = hostBar.load(), beats = sync == 1 ? 1.0 : sync == 2 ? 2.0 : sync == 3 ? bar : 2.0 * bar; double sec = beats * 60.0 / std::max (20.0, hostBpm.load());
        while (sec > wts::RoomTake::kMostSeconds) sec *= 0.5;
        const int n = std::max (512, (int) std::lround (sec * sr) - wts::roomLatency (sr) - (int) std::lround (0.001 * v[wts::pCvPre] * sr));
        const std::lock_guard<std::mutex> only (roomLock); if (std::abs (n - roomBeatSamples) > (int) (0.0005 * sr)) roomBeatSamples = n; q.samples = roomBeatSamples;      // a wobbling host tempo builds nothing new
    }
    return q;
}
// Tones play the root of the melody generator (-5 .. +6 semitones round middle C), noises middle C
float WTSynthProcessor::roomHz (bool noise)
{
    constexpr float kC4 = 261.62557f; if (noise) return kC4;
    if constexpr (wts::kFxEdition) { const int key = (int) pGenRoot->load(); return kC4 * std::exp2 ((float) (key <= 6 ? key : key - 12) / 12.0f); }
    const auto gs = currentGenSettings(); int pc = gs.root;
    if (pc < 0) { const std::lock_guard<std::mutex> only (roomLock); if (roomRoot < 0 || ! (gs == roomRootFor)) { roomRootFor = gs; roomRoot = wts::makePattern (gs).root % 12; } pc = roomRoot; }
    return kC4 * std::exp2 ((float) (pc <= 6 ? pc : pc - 12) / 12.0f);
}
WTSynthProcessor::Room WTSynthProcessor::roomFor (const juce::String& key) const      // the recordings stay, whatever is chosen
{
    Room r = room(); r.key = key; r.sound = nullptr; r.noise = false; wts::LibraryEntry e;
    if (key.isNotEmpty() && key != "own" && lib->find (key, e)) { r.sound = lib->load (key); r.noise = e.category == "Geraeusch" || e.category == "Maschine" || e.category == "Material" || e.category == "Fell" || (r.sound != nullptr && ! r.sound->zones.empty() && ! r.sound->zones.front().hasHarm()); }
    return r;
}
void WTSynthProcessor::setRoom (const Room& r) { const std::lock_guard<std::mutex> only (roomLock); rm = r; }
void WTSynthProcessor::chooseRoomSound (const juce::String& key)
{
    const Edit step (*this); markReplaced(); const auto r = roomFor (key); setRoom (r); roomTrouble = r.missing();
    roomMessage = roomTrouble ? juce::String (juce::CharPointer_UTF8 ("Dieser Klang ist nicht da: Die Klangbibliothek fehlt oder ist besch\xc3\xa4" "digt.")) : juce::String();
    serveEffects (wts::RoomBuilder::When::later);
}
void WTSynthProcessor::setRoomTake (int side, const juce::String& name, wts::RoomTakePtr take)
{
    side = juce::jlimit (0, 1, side); const Edit step (*this); markReplaced(); auto r = room(); r.take[side] = take; r.takeName[side] = take != nullptr ? name : juce::String();
    const bool any = r.take[0] != nullptr || r.take[1] != nullptr;
    if (take != nullptr || r.key == "own") { r.key = any ? "own" : ""; r.sound = nullptr; }
    setRoom (r);
    if (take != nullptr && r.key == "own")
    {   // the knob "Länge" starts at the reverberation time that was found
        const double s = r.take[0] != nullptr && r.take[1] != nullptr ? std::sqrt (r.take[0]->seconds * r.take[1]->seconds) : (r.take[0] != nullptr ? r.take[0] : r.take[1])->seconds;
        setPlain ("conv_len", (float) juce::jlimit (0.2, 6.0, s));
    }
    serveEffects (wts::RoomBuilder::When::later);
}
void WTSynthProcessor::loadRoomFile (const juce::File& f, int side) { roomMessage = {}; roomTrouble = false; roomLoader.start (f, juce::jlimit (0, 1, side)); }
void WTSynthProcessor::roomPoll()
{
    wts::RoomLoader::Result r; if (! roomLoader.poll (r)) return;
    if (r.take == nullptr) { roomTrouble = true; roomMessage = r.error; return; }
    setRoomTake (r.side, r.name, r.take); roomTrouble = false; roomMessage = juce::String (juce::CharPointer_UTF8 ("Geladen: ")) + r.name;
}
void WTSynthProcessor::waitForRoom()
{
    wts::RoomLoader::Result r;
    while (roomLoader.wait (r)) { if (r.take == nullptr) { roomTrouble = true; roomMessage = r.error; } else { setRoomTake (r.side, r.name, r.take); roomTrouble = false; } }
    serveEffects (wts::RoomBuilder::When::now);
}

double WTSynthProcessor::getTailLengthSeconds() const
{
    // -60 dB after `release`, ~1.7x of it to reach the retire threshold, plus margin for filter ring-out.
    double tail = (double) (pAmp[3]->load() * envTimes (hostBpm)) * 1.7 + 0.5;
    const float mix = pEchoMix->load(), fb = std::min (pEchoFb->load(), 0.95f);
    if (mix > 0.001f)    // echo repeats until they fall below -60 dB: time * ln(0.001)/ln(fb), counted up to 12 s on top of release and reverb
    {
        const double repeats = fb > 0.01f ? std::min (30.0, std::log (0.001) / std::log ((double) fb)) : 1.0;
        tail += std::min (12.0, (double) echoTimeSeconds() * (repeats + 1.0));
    }
    // the room: RT60 counts down to -60 dB only, a hall above 7 s is heard for longer than 1.2 x RT60 (measured: 13.3 s at 10 s, 15.9 s at 12 s)
    const double rt = pRevTime->load(); double room = pRevMix->load() > 0.0f ? (rt > 7.0 ? 8.4 + 1.5 * (rt - 7.0) : rt * 1.2) : 0.0;
    float v[wts::kNumFxValues]; fetch (pFx, v, wts::kNumFxValues);
    // the matrix can make a round of the spiral longer than its knobs say: as far as it could reach
    float reach[2] {}; for (auto& sl : pSlot) for (int k = 0; k < 2; ++k) if ((int) sl[1]->load() == (k == 0 ? (int) wts::ctShTime : (int) wts::ctShBlur) && sl[0]->load() > 0.5f) reach[k] += std::abs (sl[2]->load());
    if (reach[0] > 0.0f) v[wts::xShTime] = wts::ShiftLoop::together (v[wts::xShTime], reach[0]);
    v[wts::xShBlur] = std::min (1.0f, v[wts::xShBlur] + reach[1]);
    room = std::max (room, (double) wts::FxChain::tailSeconds (v, pRevMix->load(), pRevTime->load(), (double) echoTimeSeconds(), fb));
    // Release, echo and reverb overlap, they do not simply add up. A long echo alone can outlast that sum (12 s is not enough then).
    const double alone = mix > 0.001f ? 0.5 + wts::FxChain::echoRing ((double) echoTimeSeconds(), fb, pEchoHp->load()) : 0.0;
    double all = std::max (tail + room, alone);
    if (alone > 12.0 && room > 8.0) all = std::max (all, alone + 0.25 * room);      // a long echo runs on into a long room
    // "Press" lifts what is quiet: behind a room or an echo a strong one lets it be heard for longer (measured: up to 1.16 times)
    bool press = v[wts::pSendSrc] > 0.5f && v[wts::pSendLvl] > 0.0f && wts::fxSendModule ((int) v[wts::pSendSlot]) == wts::fxPress;
    for (int k = 0; k < wts::kFxSlots; ++k) press |= (int) v[wts::slotAt (k)] == wts::fxPress && v[wts::onAt (k)] > 0.5f;
    if (press && (room > 0.0 || mix > 0.001f)) all *= 1.0 + 0.5 * std::max (0.0, (double) v[wts::pPrDepth] - 0.5);
    return all;
}

int WTSynthProcessor::getNumPrograms() { return wts::kFxEdition ? 1 : kLegacyPrograms + wts::kNumFactoryPresets; }

const juce::String WTSynthProcessor::getProgramName (int i)
{
    if constexpr (wts::kFxEdition) return i == 0 ? "Standard" : juce::String();      // sounds of its own are the effect templates in the window
    if (i >= 0 && i < kLegacyPrograms) return juce::String (wts::kPresets[i].name);
    if (i >= kLegacyPrograms && i < kLegacyPrograms + wts::kNumFactoryPresets) return juce::String (wts::kFactoryPresets[i - kLegacyPrograms].name);
    return juce::String();
}

void WTSynthProcessor::setCurrentProgram (int i)
{
    if (wts::kFxEdition || i < 0 || i >= getNumPrograms()) return;
    std::unique_ptr<Mute> fromHost; if (editDepth == 0) fromHost = std::make_unique<Mute> (*this);      // the host's preset menu is no step of this window
    invalidateRelevel();
    currentProgram = i; userShown.store (false);
    diceCategory = programCategory (i);
    diceClass = wts::dice::classOfName (getProgramName (i).toRawUTF8());
    if (auto named = play; ! (named.macroNames == decltype (named.macroNames) {})) { named.macroNames = {}; setPlay (named); }      // the names belonged to the sound before
    if (i >= kLegacyPrograms) { applyFactory (i - kLegacyPrograms); return; }
    setSlots ({});
    bool newer = false; for (int k = 0; k < wts::kNumFxValues; ++k) if (auto* q = ! wts::fxOfChain (k) ? nullptr : apvts.getParameter (wts::fxDef (k).id)) newer = newer || (! staysOnPresetChange (q->paramID) && std::abs (q->getValue() - q->getDefaultValue()) > 1.0e-6f);
    const FxLoad whole (*this, newer);
    const auto& p = wts::kPresets[i];
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();                                   // host sees one clean gesture per parameter
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            prm->endChangeGesture();
        }
    };
    set ("master", p.master); set ("wt_pos", p.wtPos); set ("filter_mode", p.mode); set ("cutoff", p.cutoff);
    set ("resonance", p.res); set ("flt_env_amt", p.envAmt); set ("drive", p.drive);
    set ("lfo_dest", 0.0f);                                                          // presets start without LFO
    for (const char* id : { "arp_on", "arp_mode", "arp_rate", "arp_gate", "arp_swing", "arp_oct", "arp_latch" })      // like the factory presets: a program change brings the arpeggiator back to its default (off)
        if (auto* prm = apvts.getParameter (id)) set (id, prm->convertFrom0to1 (prm->getDefaultValue()));
    set ("voice_mode", (float) p.voiceMode); set ("glide", p.glide);
    set ("sub_level", p.subLevel); set ("sub_wave", (float) p.subWave); set ("sub_oct", (float) p.subOct); set ("sub_bypass", (float) p.subBypass);
    set ("spread", p.spread); set ("pitch_env_amt", p.pitchAmt); set ("pitch_env_ms", p.pitchMs); set ("tone", p.tone);
    set ("drive_mode", (float) p.distMode); set ("unison", (float) p.unison); set ("detune", p.detune);
    set ("echo_mix", p.echoMix); set ("echo_sync", (float) p.echoSync); set ("echo_fb", p.echoFb); set ("echo_lp", p.echoLp); set ("echo_hp", p.echoHp);
    // Paket 1 character params: back to neutral, then the per-preset values (listening decisions, all unheard)
    set ("xover_hz", 150.0f); set ("xover_dry", 0.0f); set ("sub_phase", 0.0f); set ("fund_remove", 0.0f); set ("dist_aa", 0.0f);
    set ("wt_table", 0.0f); set ("bend_range", 0.0f); set ("side_mono_hz", 150.0f); set ("attack_curve", 0.0f); set ("vel_amp", 1.0f); set ("lfo2_voice", 0.0f);
    set ("osc_warp", 0.0f); set ("pm_depth", 0.0f); set ("pm_ratio", 0.0f); set ("sync_ratio", 1.0f); set ("ring_mix", 0.0f); set ("ring_ratio", 1.0f);
    set ("uni_shape", 0.0f); set ("uni_rand_phase", 0.0f); set ("uni_wt_spread", 0.0f); set ("drift_cents", 0.0f); set ("var_amt", 0.0f);
    set ("f2_type", 0.0f); set ("f2_cutoff", 1200.0f); set ("f2_res", 0.3f); set ("f2_drive", 0.0f); set ("f2_env", 0.0f); set ("f2_key", 0.0f); set ("f2_accmem", 0.0f);
    set ("echo_mode", 0.0f); set ("echo_offset", 0.0f); set ("reverb_mix", 0.0f); set ("reverb_time", 2.0f); set ("reverb_damp", 0.4f); set ("reverb_pre", 15.0f); set ("reverb_low", 200.0f);
    set ("chorus_mode", 0.0f); set ("chorus_mix", 0.5f); set ("disp_amt", 0.0f);
    set ("mod_vel_cut", 0.0f); set ("mod_key_cut", 0.0f); set ("mod_env_pitch", 0.0f); set ("mod_lfo1_cut", 0.0f); set ("menv_a", 2.0f); set ("menv_d", 200.0f);
    for (const char* id : { "lfo1_delay", "lfo1_fade", "lfo2_delay", "lfo2_fade", "lfo1_oneshot", "lfo1_phase", "lfo1_uni", "lfo2_sync" }) set (id, 0.0f);   // M04: neutral
    for (const char* id : { "mono_prio", "glide_mode", "glide_fingered", "poly_glide" }) set (id, 0.0f);   // M05: neutral
    set ("noise_level", 0.0f); set ("noise_color", 0.0f); set ("noise_hp", 20.0f); set ("click_pre_flt", 0.0f); set ("noise_post", 0.0f);   // M03: neutral
    set ("ladder_comp", 0.0f); set ("pre_sat", 0.0f);   // M02: neutral
    set ("drift_mode", 0.0f); set ("voice_var", 0.0f);   // M01: neutral
    for (const char* id : kCoreIds) if (auto* prm = apvts.getParameter (id)) set (id, prm->convertFrom0to1 (prm->getDefaultValue()));   // core rebuild: neutral
    for (const auto& d : wts::kFxParams) if (! staysOnPresetChange (d.id)) set (d.id, d.def);                          // effect section: the old chain
    for (const auto& d : wts::kHyParams) set (d.id, d.def);
    for (const auto& d : wts::kKoParams) set (d.id, d.def);
    for (const auto& d : wts::kWaParams) set (d.id, d.def);
    for (const auto& d : wts::kPlParams) if (! staysOnPresetChange (d.id)) set (d.id, d.def);
    for (const auto& d : wts::kC5Params) set (d.id, d.def);
    for (const auto& d : wts::kC6Params) set (d.id, d.def);
    for (const auto& d : wts::kPzParams) set (d.id, d.def);
    for (int k = 0; k < kNumMoveData; ++k) { const auto id = moveDataId (k); if (auto* prm = apvts.getParameter (id)) set (id.toRawUTF8(), prm->convertFrom0to1 (prm->getDefaultValue())); }
    set ("lfo1_retrig", 0.0f); set ("lfo2_rate", 1.0f); set ("lfo2_shape", 0.0f); set ("macro_grit", 0.0f); set ("macro_motion", 0.0f);
    for (int k = 1; k <= wts::kNumModSlots; ++k) { const juce::String n (k); for (const char* sf : { "_src", "_dst", "_amt", "_via" }) set (("m" + n + sf).toRawUTF8(), 0.0f); }
    set ("click_level", 0.0f); set ("click_ms", 12.0f); set ("click_color", 0.0f);
    set ("dist_bias", 0.0f); set ("dist_fb", 0.0f); set ("dist_comp", 0.0f); set ("echo_duck", 0.0f); set ("out_trim", 0.0f);
    if (i == 0) { set ("xover_dry", 1.0f); set ("dist_comp", 0.75f); set ("fund_remove", 1.0f); }                                  // Fat Saw: bass band stays dry past the distortion
    if (i == 2) { set ("dist_bias", 0.5f); set ("dist_comp", 0.75f); }                                  // 808: sub runs through the soft clip (2nd/3rd harmonic), level kept by auto-gain
    if (i == 1) { set ("echo_duck", 8.0f); set ("echo_hp", 250.0f); }                                   // Echo Bass: feedback HP >= 250 Hz, wet ducked 8 dB while a key is held
    const char* sfx[4] = { "_a", "_d", "_s", "_r" };
    for (int k = 0; k < 4; ++k)
    {
        set ((juce::String ("amp") + sfx[k]).toRawUTF8(), p.amp[k]);
        set ((juce::String ("flt") + sfx[k]).toRawUTF8(), p.flt[k]);
    }
}

void WTSynthProcessor::reset()
{
    uiPeakL.store (0.0f, std::memory_order_relaxed);
    uiPeakR.store (0.0f, std::memory_order_relaxed);
    uiLimiterGr.store (0.0f, std::memory_order_relaxed);
#if WTSYNTH_FX
    resetInput();
#else
    sequencer.reset(); arp.reset(); playScale.reset(); ownPpq = 0.0; engine.reset(); uiAudition.reset();
#endif
    fx.reset(); mono.reset(); wasPlaying = false;
}

// State format. Version 1: APVTS parameters only. Version 2: plus the "wtsVersion" property and a reserved child tree "Extra"
// (generator state etc. can go there later without breaking old sessions). Missing parameters in older states simply keep their
// defaults; unknown future versions are loaded as far as their parameters match.
static constexpr int kStateVersion = 2;

void WTSynthProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = makeState().createXml())
        copyXmlToBinary (*xml, dest);
}

juce::ValueTree WTSynthProcessor::makeState()
{
    auto state = apvts.copyState();
    state.setProperty ("wtsVersion", kStateVersion, nullptr);
    // JUCE only stores parameters that differ from their default: write every parameter explicitly so that restoring never depends on the
    // current value of an absent one (pluginval "Plugin state restoration").
    for (auto* prm : getParameters())
        if (auto* pid = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! state.getChildWithProperty ("id", pid->paramID).isValid())
            {
                juce::ValueTree c ("PARAM");
                c.setProperty ("id", pid->paramID, nullptr);
                c.setProperty ("value", pid->convertFrom0to1 (pid->getValue()), nullptr);
                state.appendChild (c, nullptr);
            }
    {   // reserved Extra tree: view state of the generator page (the generator parameters themselves are APVTS parameters)
        auto extra = state.getOrCreateChildWithName ("Extra", nullptr);
        auto gen = extra.getOrCreateChildWithName ("Generator", nullptr);
        gen.setProperty ("v", 1, nullptr); gen.setProperty ("page", uiPage.load(), nullptr); gen.setProperty ("view", uiView.load(), nullptr);
        extra.getOrCreateChildWithName ("Dice", nullptr).setProperty ("locks", diceLockMask.load(), nullptr);
        extra.getOrCreateChildWithName ("Dice", nullptr).setProperty ("target", diceTargetCls.load(), nullptr);
        const std::lock_guard<std::recursive_mutex> only (buildMutex);
        if (auto old = extra.getChildWithName ("Spectral"); old.isValid()) extra.removeChild (old, nullptr);
        if constexpr (! wts::kFxEdition) { serveTables (true); writeTables (extra); writePlay (extra); }      // a table that is just being made belongs to the project
        if (auto old = extra.getChildWithName ("Room"); old.isValid()) extra.removeChild (old, nullptr);
        if (const auto rr = room(); rr.key.isNotEmpty() || rr.take[0] != nullptr || rr.take[1] != nullptr)      // "Eigener Raum": the sound by its id, recordings whole
        {
            juce::ValueTree t ("Room"); t.setProperty ("v", 1, nullptr); t.setProperty ("key", rr.key, nullptr);
            for (int k = 0; k < 2; ++k) if (rr.take[k] != nullptr) { juce::ValueTree c ("Take"); c.setProperty ("side", k, nullptr); c.setProperty ("name", rr.takeName[k], nullptr); c.setProperty ("data", wts::packRoomTake (*rr.take[k]), nullptr); t.appendChild (c, nullptr); }
            extra.appendChild (t, nullptr);
        }
#if ! WTSYNTH_FX
        if (! own.empty() || ! slots[0].empty() || ! slots[1].empty() || ! keepOriginals)          // second engine: the sounds of the slots, own recordings with their whole model
        {
            juce::ValueTree sp ("Spectral"); sp.setProperty ("v", 1, nullptr); if (! keepOriginals) sp.setProperty ("orig", 0, nullptr);
            for (int k = 0; k < 2; ++k) { juce::ValueTree t ("Slot"); t.setProperty ("key", slots[(size_t) k].key, nullptr); t.setProperty ("name", slots[(size_t) k].name, nullptr); if (! slots[(size_t) k].cuts.empty()) { juce::StringArray c; for (float v : slots[(size_t) k].cuts) c.add (juce::String ((double) v, 12)); t.setProperty ("cuts", c.joinIntoString (" "), nullptr); } sp.appendChild (t, nullptr); }
            for (auto& r : own) { juce::ValueTree t ("Recording"); t.setProperty ("key", r.key, nullptr); t.setProperty ("name", r.name, nullptr); t.setProperty ("data", r.packed, nullptr); if (! r.oldAttack) t.setProperty ("an", kAnalysisVersion, nullptr); if (r.takes != nullptr && keepOriginals) t.setProperty ("orig", r.takes->packed, nullptr); sp.appendChild (t, nullptr); }
            extra.appendChild (sp, nullptr);
        }
#else
        if (! slots[0].empty() || ! slots[1].empty())
        {
            juce::ValueTree sp ("Spectral"); sp.setProperty ("v", 1, nullptr);
            for (int k = 0; k < 2; ++k) { juce::ValueTree t ("Slot"); t.setProperty ("key", slots[(size_t) k].key, nullptr); t.setProperty ("name", slots[(size_t) k].name, nullptr); sp.appendChild (t, nullptr); }
            extra.appendChild (sp, nullptr);
        }
#endif
    }
    return state;
}

void WTSynthProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid()) return;
    const int version = (int) tree.getProperty ("wtsVersion", 1);        // no property = written before versioning (v1)
    // v1 -> v2: nothing to convert, new parameters take their defaults. Future migrations go here, keyed on `version`.
    (void) version;
    // timbre_drift became about four times stronger together with the new parameter timbre_rate: a state without timbre_rate is converted, so it sounds about as it did
    if (auto td = tree.getChildWithProperty ("id", "timbre_drift"); td.isValid() && ! tree.getChildWithProperty ("id", "timbre_rate").isValid())
        td.setProperty ("value", std::pow (0.235 * juce::jlimit (0.0, 1.0, (double) td.getProperty ("value", 0.0)), 1.0 / 0.7), nullptr);
    mono.on.store (false); invalidateRelevel();
    ++historyEpoch;                        // a loaded project: nothing of before can be taken back
    // replaceState leaves parameters that are absent from the saved tree at their *current* value (JUCE only writes non-default parameters),
    // so a state saved at the default would not restore it (pluginval "Plugin state restoration"): reset those to their defaults after it.
    auto wanted = [&tree] (juce::RangedAudioParameter& q)
    {
        const auto c = tree.getChildWithProperty ("id", q.paramID);
        if (! c.isValid()) return q.getDefaultValue();
        const float v = (float) (double) c.getProperty ("value", (double) q.convertFrom0to1 (q.getDefaultValue()));
        return std::isfinite (v) ? q.convertTo0to1 (v) : q.getDefaultValue();
    };
    bool newer = false; for (int k = 0; k < wts::kNumFxValues; ++k) if (auto* q = ! wts::fxOfChain (k) ? nullptr : apvts.getParameter (wts::fxDef (k).id)) newer = newer || std::abs (q->getValue() - wanted (*q)) > 1.0e-6f;
    const FxLoad whole (*this, newer);                                 // a state that is loaded while music plays
    apvts.replaceState (tree);
    // replaceState only notifies parameters whose *tree* value changed; a host-side value that rounds to the same stored value (e.g. a bool
    // set to 0.47 stores 0) is not touched. Set every parameter explicitly from the saved tree (or its default if absent).
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const float target = wanted (*rp);
            if (rp->getValue() != target) rp->setValueNotifyingHost (target);
        }
    {   // second engine: whatever is not in the state is not loaded; a damaged recording leaves its slot empty and says so
        const std::lock_guard<std::recursive_mutex> only (buildMutex);
        const auto extra = tree.getChildWithName ("Extra"); std::array<SoundSlot, 2> next;
#if ! WTSYNTH_FX
        own = readRecordings (extra);
        keepOriginals = (int) extra.getChildWithName ("Spectral").getProperty ("orig", 1) != 0;
#endif
        readSlots (extra, next, {});
        setSlots (next);
    }
    readRoom (tree.getChildWithName ("Extra"));
    if constexpr (! wts::kFxEdition) { readTables (tree.getChildWithName ("Extra")); readPlay (tree.getChildWithName ("Extra")); syncWavetable (false, true); }
    const auto gen = tree.getChildWithName ("Extra").getChildWithName ("Generator");
    if (gen.isValid()) { uiPage.store (juce::jlimit (0, kLastPage, (int) gen.getProperty ("page", 0))); uiView.store ((int) gen.getProperty ("view", 0) != 0 ? 1 : 0); }
    diceLockMask.store (((int) tree.getChildWithName ("Extra").getChildWithName ("Dice").getProperty ("locks", 0)) & 31);
    setDiceTarget ((int) tree.getChildWithName ("Extra").getChildWithName ("Dice").getProperty ("target", 0));
}

std::vector<WTSynthProcessor::Recording> WTSynthProcessor::readRecordings (const juce::ValueTree& extra) const
{
    std::vector<Recording> all;
#if WTSYNTH_FX
    juce::ignoreUnused (extra);
#else
    for (const auto& t : extra.getChildWithName ("Spectral")) if (t.hasType ("Recording") && (int) all.size() < kMaxRecordings)
    {
        Recording r; r.key = t["key"].toString().substring (0, 80); r.name = t["name"].toString().substring (0, 80); r.packed = t["data"].toString(); r.oldAttack = (int) t.getProperty ("an", 1) < 2;
        if (r.key.startsWith ("own:") && r.packed.length() <= kMaxPacked) r.sound = wts::unpackSound (r.packed);
        if (const auto o = t["orig"].toString(); r.sound != nullptr && o.isNotEmpty() && o.length() <= kMaxPacked) r.takes = wts::unpackOriginals (o, r.sound->zones.size());
        if (r.sound != nullptr) all.push_back (std::move (r));
    }
#endif
    return all;
}

// The two slots of a state. extraRecordings: recordings that are not (or not yet) in the project; setSlots takes them in.
void WTSynthProcessor::readSlots (const juce::ValueTree& extra, std::array<SoundSlot, 2>& next, const std::vector<Recording>& extraRecordings)
{
    int slot = 0;
    for (const auto& t : extra.getChildWithName ("Spectral")) if (t.hasType ("Slot") && slot < 2)
    {
        auto& s = next[(size_t) slot++]; s = slotFor (t["key"].toString().substring (0, 80), t["name"].toString().substring (0, 80));
        if (s.missing()) for (const auto& r : extraRecordings) if (r.key == s.key) { s.name = r.name; s.sound = r.sound; s.oldAttack = r.oldAttack; s.takes = r.takes; }
#if ! WTSYNTH_FX
        std::vector<float> c; for (const auto& v : juce::StringArray::fromTokens (t["cuts"].toString().substring (0, 2000), " ", {})) if (v.isNotEmpty()) c.push_back (v.getFloatValue()); s.cuts = tidyCuts (std::move (c));
#endif
    }
}

void WTSynthProcessor::readRoom (const juce::ValueTree& extra)      // "Eigener Raum": not in the state = none
{
    const auto t = extra.getChildWithName ("Room"); Room r;
    for (const auto& c : t) if (c.hasType ("Take")) { const int k = juce::jlimit (0, 1, (int) c.getProperty ("side", 0)); r.take[k] = wts::unpackRoomTake (c["data"].toString()); r.takeName[k] = r.take[k] != nullptr ? c["name"].toString().substring (0, 80) : juce::String(); }
    setRoom (r); setRoom (roomFor (t["key"].toString().substring (0, 80)));
}

// What a host gets when it puts a new instance on a track: the start sound of the new core (preset "INIT Kern"). The parameter defaults stay as they are, because old projects
// and the factory presets rely on them; a project that is loaded overwrites every parameter.
void WTSynthProcessor::loadStartSound()
{
    if constexpr (wts::kFxEdition) return;           // every effect stands at zero: the sound goes through as it is
    for (int i = 0; i < getNumPrograms(); ++i) if (getProgramName (i) == kStartProgram) { setCurrentProgram (i); return; }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { auto* p = new WTSynthProcessor(); p->loadStartSound(); return p; }


// ------------------------------------------------------------------------------------------------ Paket 4: factory presets and sound dice
int WTSynthProcessor::programCategory (int program) const
{
    static const int legacy[kLegacyPrograms] = { 2, 5, 1 };       // Fat Saw Bass (Saw/Dirty), Echo Bass (Echo/Dub), Sub 808 (808/Sub)
    if (program >= 0 && program < kLegacyPrograms) return legacy[program];
    if (program >= kLegacyPrograms && program < kLegacyPrograms + wts::kNumFactoryPresets) return wts::kFactoryPresets[program - kLegacyPrograms].category;
    return -1;
}

void WTSynthProcessor::applyFactory (int index)
{
#if WTSYNTH_FX
    juce::ignoreUnused (index);
#else
    const auto& fp = wts::kFactoryPresets[index];
    dropPointBindings();
    setPresetTable (fp.table); setSlots ({ slotFor (fp.soundA), slotFor (fp.soundB) });                        // own recordings stay in the project (page "Aufnahme"), whatever preset is chosen
    juce::Array<juce::RangedAudioParameter*> prms; std::vector<float> norm;
    for (auto* base : getParameters())
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (! staysOnPresetChange (prm->paramID)) { prms.add (prm); norm.push_back (prm->getDefaultValue()); }     // everything but the generator goes back to its default
    for (int k = 0; k < fp.count; ++k)
        for (int j = 0; j < prms.size(); ++j)
            if (prms[j]->paramID == fp.params[k].id) { norm[(size_t) j] = prms[j]->convertTo0to1 (fp.params[k].v); break; }
    // "Werk-Presets mit Hall 2": the same reverb time, as loud as before. Presets that choose their reverb themselves stay as they are.
    if (pFx[wts::pHall2Presets]->load() > 0.5f)
        if (const float mix = wts::hall2MixFor (index); mix > 0.0f)
            for (int j = 0; j < prms.size(); ++j)
            {
                if (prms[j]->paramID == "reverb_mix") norm[(size_t) j] = prms[j]->convertTo0to1 (mix);
                if (prms[j]->paramID == "rev_engine") norm[(size_t) j] = 1.0f;
            }
    bool newer = false; for (int j = 0; j < prms.size(); ++j) if (std::abs (prms[j]->getValue() - norm[(size_t) j]) > 1.0e-6f) for (int k = 0; k < wts::kNumFxValues; ++k) newer = newer || (wts::fxOfChain (k) && prms[j]->paramID == wts::fxDef (k).id);
    const FxLoad whole (*this, newer);                                 // between presets with the older effects only, everything stays as it was
    if (fp.room != nullptr) setRoom (roomFor (fp.room));
    for (int j = 0; j < prms.size(); ++j)
        if (std::abs (prms[j]->getValue() - norm[(size_t) j]) > 1.0e-6f)
        {
            prms[j]->beginChangeGesture(); prms[j]->setValueNotifyingHost (norm[(size_t) j]); prms[j]->endChangeGesture();
        }
#endif
}

// Puts a module on a place of the effect chain. Every module exists once: if it stands somewhere else already, the two places change their contents.
void WTSynthProcessor::plugEffect (int place, int module)
{
    if (place < 0 || place >= wts::kFxSlots) return;
    const Edit step (*this);
    for (int k = 0; k < wts::kFxSlots; ++k) if (k != place && module != wts::fxOff && (int) pFx[wts::slotAt (k)]->load() == module) { swapEffects (k, place); return; }
    setPlain (wts::fxDef (wts::slotAt (place)).id, (float) module); if (module != wts::fxOff) setPlain (wts::fxDef (wts::onAt (place)).id, 1.0f);
}
// Picked by hand in the editor: an effect whose amount still stands at zero gets a starting value, so that it is heard at once. Nothing else changes, and one that is set stays as it is.
void WTSynthProcessor::pickEffect (int place, int module)
{
    const Edit step (*this); markReplaced(); const FxLoad whole (*this, true); bool there = false; for (int k = 0; k < wts::kFxSlots; ++k) there |= (int) pFx[wts::slotAt (k)]->load() == module; plugEffect (place, module); if (there) return;
    auto v = [&] (const char* id) { auto* prm = apvts.getRawParameterValue (id); return prm != nullptr ? prm->load() : 0.0f; };
    auto start = [&] (const char* id, float x) { if (std::abs (v (id)) < 1.0e-4f) setPlain (id, x); };
    switch (module)
    {
        case wts::fxDrive: start ("drive", 0.3f); break;
        case wts::fxEcho:
            if (v ("echo_engine") > 6.5f && v ("echo_engine") < 7.5f && v ("echo_mix") < 1.0e-4f) { setPlain ("echo_mix", 0.7f); setPlain ("echo_sync", 3.0f); setPlain ("echo_fb", 0.62f); }
            start ("echo_mix", 0.25f); break;
        case wts::fxSpace: if (v ("chorus_ext") < 0.5f && v ("disp_amt") < 1.0e-4f) start ("chorus_mode", 1.0f); break;
        case wts::fxHall: start ("reverb_mix", 0.3f); break;
        case wts::fxMultiDrive: start ("mbd_on", 1.0f); start ("mbd_mix", 0.5f); break;
        case wts::fxCrush: start ("crush_mix", 0.5f); if (v ("crush_bits") > 15.9f && v ("crush_rate") > 47000.0f) { setPlain ("crush_bits", 7.0f); setPlain ("crush_rate", 12000.0f); } break;
        case wts::fxPhaser: start ("phaser_mix", 0.5f); break;
        case wts::fxFlanger: start ("flang_mix", 0.6f); break;
        case wts::fxRotor: start ("rotor_mix", 0.8f); break;
        case wts::fxShifter: start ("fshift_mix", 0.35f); if (std::abs (v ("fshift_hz")) < 0.01f) start ("fshift_fine", 1.5f); break;
        case wts::fxTremolo: start ("trem_depth", 0.5f); break;
        case wts::fxComp: if (v ("comp_mix") < 1.0e-4f && std::abs (v ("comp_thresh") + 16.0f) < 0.01f) setPlain ("comp_thresh", -30.0f); start ("comp_mix", 0.7f); break;
        case wts::fxPress: start ("mbc_depth", 0.4f); break;
        case wts::fxTransient: start ("trans_on", 1.0f); if (std::abs (v ("trans_sus")) < 0.01f) start ("trans_att", 60.0f); break;
        case wts::fxEq: start ("eq_on", 1.0f); break;
        case wts::fxFilter: if (v ("ffx_mix") < 1.0e-4f && std::abs (v ("ffx_hz") - 1000.0f) < 1.0f) setPlain ("ffx_hz", 700.0f); start ("ffx_mix", 1.0f); break;
        case wts::fxTool: if (std::abs (v ("util_width") - 100.0f) < 0.01f) setPlain ("util_width", 160.0f); break;
        case wts::fxDrive2: start ("zr2_type", 1.0f); start ("zr2_mix", 1.0f); break;
        case wts::fxEq2: start ("eqb_on", 1.0f); break;
        case wts::fxBody: start ("body_mix", 0.5f); break;
        case wts::fxChord: start ("chord_mix", 0.5f); break;
        case wts::fxMelody: start ("mecho_mix", 0.4f); break;
        // the values of the listening examples in docs/Effekte-2-Plan.md, for the kind that is chosen
        case wts::fxSpectral:
            if (v ("specfx_mix") > 1.0e-4f) break;
            if (const int mode = (int) v ("specfx_mode"); mode == 1) { setPlain ("specfx_mix", 0.9f); setPlain ("specfx_time", 3.5f); setPlain ("specfx_tilt", 0.6f); setPlain ("specfx_amt", 0.3f); }
            else if (mode == 2) { setPlain ("specfx_mix", 1.0f); setPlain ("specfx_sync", 2.0f); setPlain ("specfx_steps", 8.0f); setPlain ("specfx_pattern", 2.0f); setPlain ("specfx_fb", 0.55f); }
            else { setPlain ("specfx_mix", 0.8f); setPlain ("specfx_amt", 0.35f); setPlain ("specfx_time", 1.6f); }
            break;
        case wts::fxRoom:
            if (const auto r = room(); r.key.isEmpty())
            {
                const bool own = r.take[0] != nullptr || r.take[1] != nullptr; setRoom (roomFor (own ? "own" : kRoomStartSound)); if (! own) setPlain ("conv_len", 3.5f);
            }
            start ("conv_mix", 0.8f); break;
        case wts::fxGranular:
            if (v ("gran_mix") > 1.0e-4f) break;
            setPlain ("gran_mix", 1.0f); setPlain ("gran_fb", v ("gran_sync") > 0.5f ? 0.25f : 0.3f); setPlain ("gran_spray", v ("gran_sync") > 0.5f ? 0.12f : 0.5f);
            setPlain ("gran_size", v ("gran_sync") > 0.5f ? 90.0f : 240.0f); setPlain ("gran_dens", 18.0f); setPlain ("gran_rev", v ("gran_sync") > 0.5f ? 0.25f : 0.45f); setPlain ("gran_oct", v ("gran_sync") > 0.5f ? 0.35f : 0.45f); break;
        default: break;
    }
}
void WTSynthProcessor::swapEffects (int a, int b)
{
    if (a == b || a < 0 || b < 0 || a >= wts::kFxSlots || b >= wts::kFxSlots) return;
    const Edit step (*this);
    for (auto* at : { &wts::slotAt, &wts::onAt, &wts::wayAt, &wts::bandAt, &wts::thruAt }) { const float x = pFx[at (a)]->load(), y = pFx[at (b)]->load(); setPlain (wts::fxDef (at (a)).id, y); setPlain (wts::fxDef (at (b)).id, x); }      // a module keeps its way, its band and "Original mitgeben" wherever it goes
}
void WTSynthProcessor::setPlain (const char* id, float plain)
{
    auto* q = apvts.getParameter (id); if (q == nullptr) return;
    const float n = q->convertTo0to1 (plain); if (std::abs (q->getValue() - n) < 1.0e-7f) return;
    q->beginChangeGesture(); q->setValueNotifyingHost (n); q->endChangeGesture();
}

// Effect templates: everything on the effect page goes back to its default, then the values of the template. The sound stays, its output
// level too. One step of undo. The sounds of a template (for the body) are taken only where no sound is loaded at all.
void WTSynthProcessor::loadEffects (const wts::FxSet& given)
{
    const wts::FxSet s = wts::kFxEdition ? wts::fxSetForInput (given) : given;
    const Edit step (*this); markReplaced(); std::vector<std::pair<juce::RangedAudioParameter*, float>> set;
    for (auto* base : getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (base)) if (wts::isEffectParam (q->paramID)) set.push_back ({ q, q->getDefaultValue() });
    for (auto& [id, v] : s.values) for (auto& [q, n] : set) if (q->paramID == id) n = juce::jlimit (0.0f, 1.0f, q->convertTo0to1 (juce::jlimit (q->getNormalisableRange().start, q->getNormalisableRange().end, v)));
    if (s.soundA.isNotEmpty() && (wts::kFxEdition || (slots[0].empty() && slots[1].empty()))) setSlots ({ slotFor (s.soundA), slotFor (s.soundB) });
    const FxLoad whole (*this, true);
    if (s.room.isNotEmpty())
    {
        auto next = room(); if (s.room == "own") for (int k = 0; k < 2; ++k) { next.take[k] = wts::unpackRoomTake (s.roomTake[k]); next.takeName[k] = next.take[k] != nullptr ? s.roomName[k] : juce::String(); }
        setRoom (next); setRoom (roomFor (s.room));
    }
    for (auto& [q, n] : set) if (std::abs (q->getValue() - n) > 1.0e-6f) { q->beginChangeGesture(); q->setValueNotifyingHost (n); q->endChangeGesture(); }
}
wts::FxSet WTSynthProcessor::currentEffects() const
{
    wts::FxSet s; bool body = false; for (int k = 0; k < wts::kFxSlots; ++k) body |= (int) pFx[wts::slotAt (k)]->load() == wts::fxBody; body |= wts::fxSendModule ((int) pFx[wts::pSendSlot]->load()) == wts::fxBody;
    for (auto* base : getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (base)) if (wts::isEffectParam (q->paramID)) s.values.push_back ({ q->paramID, q->convertFrom0to1 (q->getValue()) });
    if (body && ! slots[0].key.startsWith ("own:") && ! slots[1].key.startsWith ("own:")) { s.soundA = slots[0].key; s.soundB = slots[1].key; }
    bool space = wts::fxSendModule ((int) pFx[wts::pSendSlot]->load()) == wts::fxRoom; for (int k = 0; k < wts::kFxSlots; ++k) space |= (int) pFx[wts::slotAt (k)]->load() == wts::fxRoom;
    if (space) { const auto r = room(); s.room = r.key; if (r.key == "own") for (int k = 0; k < 2; ++k) if (r.take[k] != nullptr) { s.roomTake[k] = wts::packRoomTake (*r.take[k]); s.roomName[k] = r.takeName[k]; } }
    return s;
}

void WTSynthProcessor::readDiceValues (wts::dice::Values& v) const
{
    for (int i = 0; i < wts::dice::kNumSpecs; ++i)
        if (auto* prm = apvts.getParameter (wts::dice::kSpecs[i].id)) v[(size_t) i] = prm->convertFrom0to1 (prm->getValue());
}

void WTSynthProcessor::writeDiceValues (const wts::dice::Values& v, const wts::dice::Values*)
{
    auto put = [] (juce::RangedAudioParameter& prm, float plain)
    {
        const float n = prm.convertTo0to1 (plain);
        if (std::abs (prm.getValue() - n) > 1.0e-7f) { prm.beginChangeGesture(); prm.setValueNotifyingHost (n); prm.endChangeGesture(); }
    };
    for (int i = 0; i < wts::dice::kNumSpecs; ++i)
        if (auto* prm = apvts.getParameter (wts::dice::kSpecs[i].id))
        {
            const auto& sp = wts::dice::kSpecs[i];
            put (*prm, sp.kind == wts::dice::kChoice || sp.kind == wts::dice::kBool ? std::round (v[(size_t) i]) : v[(size_t) i]);
        }
    if (auto* lim = apvts.getParameter ("limiter")) put (*lim, 1.0f);                                    // rule (f): output limiter on
}

#if ! WTSYNTH_FX
void WTSynthProcessor::diceMutate()
{
    const Edit step (*this); markReplaced(); touch (outTrimIndex);      // the level belongs to the roll, also when it is set later
    wts::dice::Values v; readDiceValues (v);
    wts::dice::Rng rng (diceRngCounter++);
    const int cls = diceTargetCls.load() > 0 ? diceTargetCls.load() - 1 : diceClass;
    wts::dice::mutate (v, effectiveDiceLocks(), rng, cls);
    wts::dice::validate (v, effectiveDiceLocks(), diceCategory, cls);
    writeDiceValues (v, nullptr);
    if (diceLevel) diceRelevel (diceCategory, cls);
}

void WTSynthProcessor::diceSmart()
{
    const Edit step (*this); markReplaced(); touch (outTrimIndex);
    wts::dice::Rng rng (diceRngCounter++);
    // archetype first: weighted choice of a sound class (Bass 30, Lead 20, Pad 18, Arp 12, Keys 10, Spacey 7, FX 3 per cent) unless the target is set,
    // then one of the factory presets of that class as the centre of the distributions (the listening pairs "alt"/"neu" are comparison copies, never a centre)
    using namespace wts::dice;
    static const int classes[] = { kClsBass, kClsLead, kClsPad, kClsArp, kClsKeys, kClsSpacey, kClsFx }; static const int w[] = { 30, 20, 18, 12, 10, 7, 3 };
    int cls = classes[0];
    if (diceTargetCls.load() > 0) cls = diceTargetCls.load() - 1;
    else { int pick = rng.below (100); for (int k = 0; k < 7; ++k) { if (pick < w[k]) { cls = classes[k]; break; } pick -= w[k]; } }
    std::vector<int> pool; wts::LibraryEntry known;
    for (int i = 0; i < wts::kNumFactoryPresets; ++i) if (wts::kFactoryPresets[i].category != wts::kArchiveCategory && classOfName (wts::kFactoryPresets[i].name) == cls && ! isListeningCopy (wts::kFactoryPresets[i].name)
        && (wts::kFactoryPresets[i].soundA == nullptr || lib->find (wts::kFactoryPresets[i].soundA, known))) pool.push_back (i);      // without the library file its presets are no model
    if (pool.empty()) for (int i = 0; i < wts::kNumFactoryPresets; ++i) pool.push_back (i);
    const auto& fp = wts::kFactoryPresets[pool[(size_t) rng.below ((int) pool.size())]];
    const int cat = fp.category; setPresetTable (fp.table); setSlots ({ slotFor (fp.soundA), slotFor (fp.soundB) });
    wts::dice::Values centre, cur, out; readDiceValues (cur);
    for (int i = 0; i < wts::dice::kNumSpecs; ++i)
    {
        auto* prm = apvts.getParameter (wts::dice::kSpecs[i].id);
        centre[(size_t) i] = prm != nullptr ? prm->convertFrom0to1 (prm->getDefaultValue()) : 0.0f;
        for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, wts::dice::kSpecs[i].id) == 0) centre[(size_t) i] = fp.params[k].v;
    }
    for (int i = 0; i < kNumSpecs; ++i) if (std::strncmp (kSpecs[i].id, "arp_", 4) == 0) centre[(size_t) i] = cur[(size_t) i];   // the dice keeps the arpeggiator around what is set now
    smart (out, cur, centre, effectiveDiceLocks(), rng, cls);
    diceCategory = cat; diceClass = cls; diceArchetype = (int) (&fp - wts::kFactoryPresets);
    validate (out, effectiveDiceLocks(), cat, cls);
    // level of the archetype preset (the dice itself does not re-level), and 2..3 matrix routes from a table of musical pairs (the wheel only ever opens)
    auto put = [this] (const char* id, float plain)
    {
        if (auto* prm = apvts.getParameter (id)) { const float n = prm->convertTo0to1 (plain); if (std::abs (prm->getValue() - n) > 1.0e-7f) { prm->beginChangeGesture(); prm->setValueNotifyingHost (n); prm->endChangeGesture(); } }
    };
    bool newer = false;
    if ((effectiveDiceLocks() & wts::dice::kLockFx) == 0)
        for (int j = 0; j < wts::kNumFxValues; ++j)
            if (const auto& d = wts::fxDef (j); wts::fxOfChain (j) && ! staysOnPresetChange (d.id)) { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; newer = newer || std::abs (pFx[j]->load() - v) > 1.0e-4f * (1.0f + std::abs (v)); }
    {
    const FxLoad whole (*this, newer);
    if ((effectiveDiceLocks() & wts::dice::kLockFx) == 0 && fp.room != nullptr) setRoom (roomFor (fp.room));      // the room belongs to the effects of the archetype
    writeDiceValues (out, nullptr);
    if ((effectiveDiceLocks() & wts::dice::kLockFx) == 0)   // reverb and echo mode are not in the dice vector: they come from the archetype, so a bass roll is dry even after a pad
        for (const char* id : { "reverb_mix", "reverb_time", "reverb_damp", "reverb_pre", "reverb_low", "echo_mode", "echo_offset" })
            if (auto* prm = apvts.getParameter (id))
            {
                float v = prm->convertFrom0to1 (prm->getDefaultValue());
                for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, id) == 0) v = fp.params[k].v;
                put (id, v);
            }
    for (const char* id : { "lfo1_delay", "lfo1_fade", "lfo2_delay", "lfo2_fade", "lfo1_oneshot", "lfo1_phase", "lfo1_uni", "lfo2_sync", "noise_level", "noise_color", "noise_hp", "click_pre_flt", "noise_post", "ladder_comp", "pre_sat", "drift_mode", "voice_var" })   // M04, M03, M02, M01: like the reverb, taken from the archetype
        if (auto* prm = apvts.getParameter (id))
        {
            float v = prm->convertFrom0to1 (prm->getDefaultValue());
            for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, id) == 0) v = fp.params[k].v;
            put (id, v);
        }
    for (const char* id : kCoreIds)   // core rebuild: what is not in the dice vector is taken from the archetype as well
        if (auto* prm = wts::dice::indexOf (id) < 0 ? apvts.getParameter (id) : nullptr)
        {
            float v = prm->convertFrom0to1 (prm->getDefaultValue());
            for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, id) == 0) v = fp.params[k].v;
            put (id, v);
        }
    for (const auto& d : wts::kHyParams)      // shapers, drive per note, filter kinds and ways: from the archetype
        { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (int j = wts::kFirstVoiceWa; j < wts::kEndWa; ++j)      // filter FM and uni_low: they belong to the voice
        { const auto& d = wts::fxDef (j); float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (const auto& d : wts::kC5Params)      // oscillators that modulate each other, the way back from filter 1, Y and set of the filters: from the archetype too
        { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (const auto& d : wts::kPzParams)      // corners of "Pol/Nullstelle": from the archetype too
        { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (int j = 0; j < wts::kFirstFxC6; ++j)      // the unison and the reading of the tables likewise; the last three go with the effects
        { const auto& d = wts::kC6Params[j]; float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (const auto& d : wts::kKoParams)      // grains and own tables likewise
        { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (int j = wts::plSlots; j < wts::kNumPlParams; ++j)      // movement and play of Hybrid 4 likewise. The arpeggiator stays as it is set now, and so do the key, the scale and the melody
        if (const auto& d = wts::kPlParams[j]; ! staysOnPresetChange (d.id) && std::strncmp (d.id, "arp_", 4) != 0) { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    if ((effectiveDiceLocks() & wts::dice::kLockFx) == 0)          // effect chain and its modules: from the archetype
        for (int j = 0; j < wts::kNumFxValues; ++j)
            if (const auto& d = wts::fxDef (j); wts::fxOfChain (j) && ! staysOnPresetChange (d.id)) { float v = d.def; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, d.id) == 0) v = fp.params[k].v; put (d.id, v); }
    for (int m = 0; m < kNumMoveData; ++m)      // drawn curves and steps belong to the archetype
    {
        const auto id = moveDataId (m); auto* prm = apvts.getParameter (id);
        float v = prm->convertFrom0to1 (prm->getDefaultValue());
        for (int k = 0; k < fp.count; ++k) if (id == fp.params[k].id) v = fp.params[k].v;
        put (id.toRawUTF8(), v);
    }
    {   // an archetype without the new ladder has no make-up for its bass loss yet
        bool ladder2 = false; for (int k = 0; k < fp.count; ++k) ladder2 |= std::strcmp (fp.params[k].id, "f2_type") == 0 && fp.params[k].v > 2.5f;
        if (! ladder2 && out[(size_t) indexOf ("f2_type")] == 3.0f) put ("ladder_comp", 0.5f);
    }
    if ((effectiveDiceLocks() & wts::dice::kLockSubMono) == 0)
        for (const char* id : { "mono_prio", "glide_mode", "glide_fingered", "poly_glide" })   // M05: from the archetype, under the sub/mono lock
            if (auto* prm = apvts.getParameter (id))
            {
                float v = prm->convertFrom0to1 (prm->getDefaultValue());
                for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, id) == 0) v = fp.params[k].v;
                put (id, v);
            }
    for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, "master") == 0) put ("master", fp.params[k].v);
    { float trim = 0.0f; for (int k = 0; k < fp.count; ++k) if (std::strcmp (fp.params[k].id, "out_trim") == 0) trim = fp.params[k].v; put ("out_trim", trim); }   // start from the trim of the archetype; the re-level below replaces it
    // 2..4 matrix routes from the table of musical pairs of the class {source, target, depth, via} (the wheel only ever opens: Mod Wheel as "via" or source)
    // (target 7 = cutoff goes to filter 2 while that one does the filtering; 24 = position of oscillator 2, 2 = of oscillator 1)
    static const float rBass[][4]   = { { 4, 7, 0.3f, 0 }, { 9, 10, 0.3f, 0 }, { 10, 2, 0.3f, 0 }, { 8, 7, 0.4f, 0 }, { 5, 7, 0.25f, 0 }, { 10, 24, 0.4f, 0 } };
    static const float rLead[][4]   = { { 3, 1, 0.015f, 8 }, { 8, 7, 0.4f, 0 }, { 5, 7, 0.3f, 0 }, { 9, 3, 0.3f, 0 }, { 10, 11, 0.25f, 0 }, { 2, 24, 0.5f, 0 } };
    static const float rPad[][4]    = { { 3, 2, 0.3f, 0 }, { 4, 7, 0.3f, 0 }, { 6, 2, 0.25f, 0 }, { 10, 7, 0.3f, 0 }, { 8, 7, 0.4f, 0 }, { 4, 24, 0.5f, 0 } };
    static const float rSpacey[][4] = { { 4, 7, 0.3f, 0 }, { 4, 2, 0.3f, 0 }, { 3, 8, 0.15f, 0 }, { 2, 17, 0.3f, 0 }, { 10, 11, 0.3f, 0 }, { 4, 24, 0.6f, 0 } };
    static const float rArp[][4]    = { { 5, 7, 0.3f, 0 }, { 6, 7, 0.25f, 0 }, { 8, 7, 0.4f, 0 }, { 10, 7, 0.3f, 0 }, { 9, 10, 0.3f, 0 }, { 6, 24, 0.5f, 0 } };
    static const float rKeys[][4]   = { { 2, 17, 0.3f, 0 }, { 5, 7, 0.3f, 0 }, { 5, 17, 0.3f, 0 }, { 6, 7, 0.25f, 0 }, { 8, 7, 0.3f, 0 }, { 5, 24, 0.4f, 0 } };
    static const float rFx[][4]     = { { 2, 1, 0.5f, 0 }, { 3, 12, 0.3f, 0 }, { 4, 7, 0.3f, 0 }, { 10, 11, 0.3f, 0 }, { 2, 17, 0.4f, 0 }, { 4, 24, 0.7f, 0 } };
    const bool filter2 = out[(size_t) indexOf ("filter_mode")] < 0.5f && out[(size_t) indexOf ("f2_cutoff")] < out[(size_t) indexOf ("cutoff")];
    const float (*routes)[4] = cls == kClsLead ? rLead : cls == kClsPad ? rPad : cls == kClsSpacey ? rSpacey : cls == kClsArp ? rArp : cls == kClsKeys ? rKeys : cls == kClsFx ? rFx : rBass;
    const int nr = 2 + rng.below (3);
    int used[wts::kNumModSlots] = {}; int nused = 0;
    for (int k = 0; k < nr; ++k) { int r = rng.below (6); for (int t = 0; t < 6; ++t) { bool dup = false; for (int u = 0; u < nused; ++u) dup |= used[u] == r; if (! dup) break; r = (r + 1) % 6; } used[nused++] = r; }
    for (int k = 1; k <= wts::kNumModSlots; ++k)
    {
        const juce::String n (k);
        const bool on = k <= nr; const float* r = routes[used[(size_t) std::min (k - 1, nused - 1)]];
        put (("m" + n + "_src").toRawUTF8(), on ? r[0] : 0.0f); put (("m" + n + "_dst").toRawUTF8(), on ? (r[1] == 7.0f && filter2 ? 14.0f : r[1]) : 0.0f);
        put (("m" + n + "_amt").toRawUTF8(), on ? r[2] : 0.0f); put (("m" + n + "_via").toRawUTF8(), on ? r[3] : 0.0f);
    }
    }
    if (diceLevel) diceRelevel (cat, cls);
}

namespace
{
struct ProbeHead : juce::AudioPlayHead   // fixed measuring conditions: 140 BPM, transport not running, ppq 0 (the head of the measurement bench, with which the factory trims were calibrated; with 128 BPM/playing the same patch measured up to 4.5 LU louder, because tempo-synced echo and LFO restart differ)
{
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (140.0); i.setPpqPosition (0.0); i.setIsPlaying (false); return i; }
};
}

void WTSynthProcessor::diceRelevel (int category, int cls)
{
    const auto t0 = std::chrono::steady_clock::now();
    using namespace wts::loud;
    constexpr int kBlk = 512;
    stopLevelThread();                                       // one probe: a running job is superseded
    levelCancel.store (false); levelDone.store (false);
    diceLevelInfo = {};
    double createMs = 0.0;
    if (levelProbe == nullptr)
    {
        levelProbe = std::make_unique<WTSynthProcessor>();
        levelProbe->stopTimer();                             // nothing may touch the probe while a worker renders it
        levelProbe->setPlayConfigDetails (0, 2, kSampleRate, kBlk);
        levelProbe->prepareToPlay (kSampleRate, kBlk);
        createMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();   // first use only: building the second processor
    }
    auto& pr = *levelProbe;
    // the probe plays exactly the parameter set that the dice has just written (locks are already applied in it), with the level and generator parts neutral:
    // master at the reference value (-6 dB, what the factory trims are defined at), no trim, limiter off (only the NaN guard: the measurement stays linear in the gain), no arpeggiator, no generator
    for (auto* q : getParameters())
        if (auto* src = dynamic_cast<juce::AudioProcessorParameterWithID*> (q))
            if (auto* dst = pr.apvts.getParameter (src->paramID)) dst->setValueNotifyingHost (src->getValue());   // not setValue: the APVTS raw value is updated by the listener call
    auto force = [&pr] (const char* id, float plain) { if (auto* prm = pr.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (plain)); };
    force ("master", -6.0f); force ("out_trim", 0.0f); force ("limiter", 0.0f); force ("arp_on", 0.0f); force ("gen_on", 0.0f);
    { const std::lock_guard<std::recursive_mutex> only (buildMutex); pr.setSlots (slots); pr.setPlaces (places); pr.setPlay (play); }
    pr.setRoom (room()); pr.serveEffects (wts::RoomBuilder::When::now);             // and the same room, and the memory some effects need
    pr.regenerateIfNeeded (true);                                 // wavetable and pattern are built here, not on the worker
    const double aS = pr.apvts.getRawParameterValue ("amp_a")->load(), aSlow = aS > 0.25 ? aS : 0.0;
    const bool chord = cls == wts::dice::kClsPad || cls == wts::dice::kClsSpacey || cls == wts::dice::kClsKeys;
    const bool high = wts::playsHigh (category, cls == wts::dice::kClsBass);
    auto measure = [this, high, chord, aSlow, createMs, t0]
    {
        auto r = measureLevel (high, chord, aSlow);
        r.createMs = createMs;
        r.ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() - createMs;
        return r;
    };
    if (! diceLevelInBackground) { applyLevel (measure()); return; }
    levelJobGeneration = levelGeneration.load(); levelJobCategory = category; levelJobClass = cls;
    if (auto* prm = apvts.getParameter ("out_trim")) levelJobTrim = prm->getValue();
    levelJob = true;
    levelThread = std::thread ([this, measure] { levelResult = measure(); levelDone.store (true, std::memory_order_release); });
}

void WTSynthProcessor::diceLevelPoll()
{
    if (! levelJob || ! levelDone.load (std::memory_order_acquire)) return;
    const bool current = levelGeneration.load() == levelJobGeneration;
    stopLevelThread();
    auto* prm = apvts.getParameter ("out_trim");
    if (current && prm != nullptr && std::abs (prm->getValue() - levelJobTrim) < 1.0e-6f) applyLevel (levelResult);
}

void WTSynthProcessor::applyLevel (const DiceLevelInfo& info)
{
    if (! info.ran) return;
    if (auto* prm = apvts.getParameter ("out_trim"))
    {
        const float n = prm->convertTo0to1 ((float) info.trim);
        if (std::abs (prm->getValue() - n) > 1.0e-7f) { const Mute quiet (*this); prm->beginChangeGesture(); prm->setValueNotifyingHost (n); prm->endChangeGesture(); }
        levelled (prm->getValue());
    }
    diceLevelInfo = info;
}

WTSynthProcessor::DiceLevelInfo WTSynthProcessor::measureLevel (bool high, bool chord, double aSlow)
{
    using namespace wts::loud;
    constexpr int kBlk = 512;
    auto& pr = *levelProbe; ProbeHead head;
    const int hold = (int) ((kHoldSec + aSlow) * kSampleRate);
    const int note = high ? 60 : 36;                                  // same measuring notes as the factory calibration
    juce::AudioBuffer<float> b (2, kBlk); juce::MidiBuffer m;
    auto render = [&] (const std::vector<int>& notes, std::vector<float>& L, std::vector<float>& R, unsigned nth = 0)
    {
        pr.setPlayHead (nullptr); b.clear(); m.clear(); pr.processBlock (b, m);     // one silent block first: reset() snaps the engine's smoothers to the parameters it saw last, so it has to have seen the new ones
        pr.reset(); pr.engine.countNotesFrom (nth); b.clear();      // nth: the random phases of the nth note since the start, reset() alone would give the first one every time; no playhead while settling: LFOs start from phase 0 with the note (the playhead is set again below for the note itself)
        for (int i = 0; i < 12; ++i) { b.clear(); pr.processBlock (b, m); }     // settles the smoothers (master, fx, cutoff) on the new values
        pr.setPlayHead (&head);
        L.assign ((size_t) hold, 0.0f); R.assign ((size_t) hold, 0.0f);
        for (int pos = 0; pos < hold && ! levelCancel.load(); pos += kBlk)
        {
            m.clear();
            if (pos == 0) for (int n : notes) { const juce::uint8 on[3] = { 0x90, (juce::uint8) n, 110 }; m.addEvent (on, 3, 0); }
            b.clear(); pr.processBlock (b, m);
            const int cnt = std::min (kBlk, hold - pos);
            std::copy (b.getReadPointer (0), b.getReadPointer (0) + cnt, L.begin() + pos); std::copy (b.getReadPointer (1), b.getReadPointer (1) + cnt, R.begin() + pos);
        }
        m.clear(); for (int n : notes) { const juce::uint8 off[3] = { 0x80, (juce::uint8) n, 0 }; m.addEvent (off, 3, 0); } b.clear(); pr.processBlock (b, m);
    };
    std::vector<float> L, R;
    render ({ note }, L, R);
    const double lu0 = momentaryMaxLu (L.data(), R.data(), hold), pk0 = db20 (std::max (samplePeak (L.data(), hold), samplePeak (R.data(), hold)));
    double chordPk = -200.0;
    if (chord && ! levelCancel.load()) { render ({ 48, 52, 55, 59 }, L, R); chordPk = db20 (std::max (samplePeak (L.data(), hold), samplePeak (R.data(), hold))); }
    auto res = solveTrim (lu0, pk0, chordPk, -12.0, 24.0);
    if (! res.silent && pk0 + res.trim > -14.0 && ! levelCancel.load())
    {   // close to the limit one note is not enough: with random start phases equal notes peak several dB apart, and the one heard may be a quiet one
        std::vector<double> peaks { pk0 }; auto more = [&] { render ({ note }, L, R, (unsigned) peaks.size()); peaks.push_back (db20 (std::max (samplePeak (L.data(), hold), samplePeak (R.data(), hold)))); };
        more();
        if (std::abs (peaks[1] - pk0) > 0.01)      // otherwise nothing in it is random
        {
            while (peaks.size() < 5 && ! levelCancel.load()) more();
            std::sort (peaks.begin(), peaks.end()); res = solveTrim (lu0, std::max (pk0, peaks[peaks.size() / 2] + kCapSingleDb - kCapMedianDb), chordPk, -12.0, 24.0);
        }
    }
    pr.setPlayHead (nullptr);
    if (levelCancel.load()) return {};
    return { true, res.peakCapped, res.clamped, res.silent, lu0, pk0, chordPk, res.trim, 0.0, 0.0, note, chord };
}
#else
void WTSynthProcessor::diceMutate() {}
void WTSynthProcessor::diceSmart() {}
void WTSynthProcessor::diceRelevel (int, int) {}
void WTSynthProcessor::diceLevelPoll() {}
void WTSynthProcessor::applyLevel (const DiceLevelInfo&) {}
WTSynthProcessor::DiceLevelInfo WTSynthProcessor::measureLevel (bool, bool, double) { return {}; }
#endif
