#pragma once
// Start presets (parameter values only). Source of the sound family: docs/Klangziel_1422.md.
// Nothing here has been heard in FL Studio; the values are proposals derived from the described sounds.
namespace wts
{
struct Preset
{
    const char* name;
    float master, wtPos, mode, cutoff, res, envAmt, drive;
    float amp[4], flt[4];      // A, D, S, R
    int   distMode, unison; float detune;                 // distortion mode (0 soft, 1 hard, 2 fold), unison voices - 1 (0..3), detune in cents
    float echoMix; int echoSync; float echoFb, echoLp, echoHp;   // echoSync: index into kEchoBeats (0 free, 3 = 3/16)
    // Round 2 (after listening): voices, sub, stereo, pitch envelope, tone in front of the distortion
    int voiceMode; float glide;                              // 0 poly, 1 mono, 2 legato; glide time in s
    float subLevel; int subWave, subOct, subBypass;          // subOct: 0 = -1, 1 = -2, 2 = 0 (same pitch); subBypass 1 = "Sauber"
    float spread, pitchAmt, pitchMs, tone;                   // stereo width 0..1, pitch drop in semitones, time in ms, tone low-pass Hz (20000 = off)
};

// wt_pos: 0 sine, 0.333 triangle, 0.667 saw, 1 square.  mode: 0 LP, 1 HP, 2 BP.
inline constexpr Preset kPresets[] = {
    // Vorbild "Fat Saw TE" (GMS): Saege, Tiefpass, Verzerrung. Runde 2: Unisono 7 (22 Cent) mit Stereo-Spreizung (unter ~150 Hz mono),
    // weiche Verzerrung (Soft, weniger Drive) mit Tone-Tiefpass davor, sauberer Sinus-Sub (-1 Okt.) am Verzerrer vorbei.
    { "Fat Saw Bass",  -2.3f, 0.667f, 0, 320.0f, 0.45f,  3.5f, 0.30f, { 0.003f, 0.30f, 0.80f, 0.15f }, { 0.001f, 0.25f, 0.15f, 0.20f },
      0, 2, 12.0f,   0.0f, 3, 0.35f, 5000.0f, 100.0f,
      0, 0.0f,   0.60f, 0, 2, 1,   0.60f, 0.0f, 60.0f, 6000.0f },
    // Vorbild "Cosmic Seans LS" (GMS): Bass mit Echo. Runde 2: Echo klar unter dem Direktsignal (Mix 0,18, Rueckkopplung 0,35, Hoehen stark gedaempft).
    { "Echo Bass",     -6.2f, 0.55f,  0, 520.0f, 0.35f,  2.5f, 0.20f, { 0.005f, 0.50f, 0.60f, 0.40f }, { 0.002f, 0.35f, 0.30f, 0.30f },
      0, 1, 7.0f,   0.18f, 3, 0.35f, 2500.0f, 200.0f,
      0, 0.0f,   0.0f, 0, 0, 1,   0.0f, 0.0f, 60.0f, 20000.0f },
    // 808: Sub-Sinus auf der Grundfrequenz hoch, Wavetable (Sinus) leise/dunkel (Tiefpass 260 Hz; war 120 Hz bis Paket 3, angehoben wegen Regel (c) der Werkspresets, siehe CLAUDE.md 22), Legato + Glide, Pitch-Huellkurve (12 Halbtoene, 40 ms),
    // lange Release. Der Sub laeuft DURCH die Verzerrung (subBypass 0, Bias 0,5 und Auto-Gain kommen aus setCurrentProgram), nicht daran vorbei.
    // Diese drei Zeilen sind die einzige Quelle: Tools/gen_presets.py liest sie fuer die Basen SAW und B808 ein (Neon-Review 1.A.1).
    { "Sub 808",       -6.0f, 0.0f,   0, 260.0f, 0.00f,  0.0f, 0.60f, { 0.002f, 2.40f, 0.00f, 0.60f }, { 0.001f, 0.30f, 0.50f, 0.20f },
      0, 0, 0.0f,   0.0f, 3, 0.35f, 5000.0f, 100.0f,
      2, 0.06f,  0.90f, 0, 2, 0,   0.0f, 12.0f, 40.0f, 20000.0f },
};
inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
}
