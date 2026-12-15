#pragma once
// Start presets (parameter values only, no extra DSP). Source of the sound family: docs/Klangziel_1422.md.
// Nothing here has been heard in FL Studio; the values are proposals derived from the described sounds.
namespace wts
{
struct Preset
{
    const char* name;
    float master, wtPos, mode, cutoff, res, envAmt, drive;
    float amp[4], flt[4];      // A, D, S, R
};

// wt_pos: 0 sine, 0.333 triangle, 0.667 saw, 1 square.  mode: 0 LP, 1 HP, 2 BP.
inline constexpr Preset kPresets[] = {
    // Vorbild "Fat Saw TE" (GMS): Saege, Tiefpass, hoerbare Verzerrung. Kein Unisono/Sub im Synth (offen).
    { "Fat Saw Bass",  -9.0f, 0.667f, 0, 320.0f, 0.45f,  3.5f, 0.55f, { 0.003f, 0.30f, 0.80f, 0.15f }, { 0.001f, 0.25f, 0.15f, 0.20f } },
    // Vorbild "Cosmic Seans LS" (GMS): Bass mit Echo. Echo fehlt im Plugin (offen), daher laengerer Ausklang.
    { "Echo Bass",     -9.0f, 0.55f,  0, 520.0f, 0.35f,  2.5f, 0.20f, { 0.005f, 0.50f, 0.60f, 0.40f }, { 0.002f, 0.35f, 0.30f, 0.30f } },
    // 808-artiger Sub: Sinus, kein Filter-Spiel, langer Abfall, leichte Saettigung fuer kleine Lautsprecher.
    { "Sub 808",       -6.0f, 0.0f,   0, 400.0f, 0.00f,  0.0f, 0.25f, { 0.002f, 1.20f, 0.00f, 0.25f }, { 0.001f, 0.30f, 0.50f, 0.20f } },
};
inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
}
