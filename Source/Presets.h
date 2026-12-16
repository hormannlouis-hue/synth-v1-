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
};

// wt_pos: 0 sine, 0.333 triangle, 0.667 saw, 1 square.  mode: 0 LP, 1 HP, 2 BP.
inline constexpr Preset kPresets[] = {
    // Vorbild "Fat Saw TE" (GMS): Saege, Tiefpass, hoerbare Verzerrung. Unisono 3 (9 Cent), harte Verzerrung. Kein Sub-Oszillator (offen).
    { "Fat Saw Bass",  -9.0f, 0.667f, 0, 320.0f, 0.45f,  3.5f, 0.55f, { 0.003f, 0.30f, 0.80f, 0.15f }, { 0.001f, 0.25f, 0.15f, 0.20f },
      1, 2, 9.0f,   0.0f, 3, 0.35f, 5000.0f, 100.0f },
    // Vorbild "Cosmic Seans LS" (GMS): Bass mit Echo. Echo 3/16 (140 BPM im Projekt), Rueckkopplung 0.45, Unisono 2.
    { "Echo Bass",     -9.0f, 0.55f,  0, 520.0f, 0.35f,  2.5f, 0.20f, { 0.005f, 0.50f, 0.60f, 0.40f }, { 0.002f, 0.35f, 0.30f, 0.30f },
      0, 1, 7.0f,   0.35f, 3, 0.45f, 4500.0f, 150.0f },
    // 808-artiger Sub: Sinus, kein Filter-Spiel, langer Abfall, leichte Saettigung fuer kleine Lautsprecher.
    { "Sub 808",       -6.0f, 0.0f,   0, 400.0f, 0.00f,  0.0f, 0.25f, { 0.002f, 1.20f, 0.00f, 0.25f }, { 0.001f, 0.30f, 0.50f, 0.20f },
      0, 0, 0.0f,   0.0f, 3, 0.35f, 5000.0f, 100.0f },
};
inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
}
