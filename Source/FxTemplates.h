#pragma once
// Effect templates (page "Effekte", menu "Vorlagen"): they load the effects only, the sound itself stays as it is. 56 of our own, starting points nobody has heard yet
// (docs/Neon_WT-Synth_Effekt-Architektur.pdf 7, two for each effect of the second round, and behind those 16 that need the ways A and B, the bands or the modules of docs/Hybrid-Plan.md 6, and two spirals), and those the user stores, one small XML file each.
#include "WayParams.h"
#include "FactoryPresets.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <vector>
#include <utility>

namespace wts
{
// The parameters of the older effects. The crossover frequency is missing on purpose: the sub oscillator uses it too, so it belongs to the sound.
inline constexpr const char* kClassicFxIds[] = { "drive", "drive_mode", "tone", "dist_aa", "dist_bias", "dist_fb", "dist_comp", "xover_dry", "echo_mix", "echo_time", "echo_sync", "echo_fb", "echo_lp", "echo_hp", "echo_mode",
    "echo_offset", "echo_duck", "reverb_mix", "reverb_time", "reverb_damp", "reverb_pre", "reverb_low", "chorus_mode", "chorus_mix", "disp_amt" };
inline bool isEffectParam (const juce::String& id)
{
    for (auto* c : kClassicFxIds) if (id == c) return true;
    for (int k = 0; k < kNumFxValues; ++k) if (fxOfChain (k) && k != pHall2Presets && id == fxDef (k).id) return true;
    return false;
}

// The parameters of WT Synth FX: the same effects under the same names. What belongs to the melody or the voices is missing: the melody echo, the switch for the factory presets, and what each
// source sends to the ways (there is one source, the input, and it takes the place of the finished voice).
inline bool belongsToFx (const juce::String& id)
{
    if (id == "xover_hz") return true;
    if ((id.startsWith ("sa_") || id.startsWith ("sb_")) && ! id.endsWith ("_sum")) return false;
    return ! id.startsWith ("mecho_") && isEffectParam (id);
}
inline constexpr int kNumFxGroups = 5;
inline constexpr const char* kFxGroupNames[kNumFxGroups] = { "Bass", "Lead", "Fl\xc3\xa4" "che", "Gezupft", "Arp" };
struct FxTemplate { const char* name; int group; int slot[kFxSlots]; FactoryParam p[32]; const char* soundA = nullptr; const char* soundB = nullptr; const char* room = nullptr; };      // p ends at the first empty id; sounds: for the body, only if no sound is loaded
inline constexpr FxTemplate kFxTemplates[] = {
    { "Sauberer Druck", 0, { fxMultiDrive, fxEq, fxComp }, { { "mbd_on", 1 }, { "mbd_mix", 0.45f }, { "mbd_lo_drv", 0 }, { "mbd_mid_drv", 0.48f }, { "mbd_hi_drv", 0.30f }, { "mbd_f2", 2200 }, { "eq_on", 1 }, { "eq_b1_hz", 65 }, { "eq_b1_db", 2.5f }, { "eq_b2_hz", 260 }, { "eq_b2_db", -2 }, { "eq_b2_q", 1.2f },
        { "comp_mix", 0.65f }, { "comp_thresh", -18 }, { "comp_ratio", 4.5f }, { "comp_att", 14 }, { "comp_rel", 90 }, { "comp_sc_hp", 130 }, { "comp_makeup", 2 } } },
    { "R\xc3\xb6hrenw\xc3\xa4rme", 0, { fxDrive, fxTransient, fxEq }, { { "drive_ext", 1 }, { "drive", 0.38f }, { "xover_dry", 1 }, { "dist_comp", 1 }, { "trans_on", 1 }, { "trans_att", 28 }, { "trans_sus", -10 }, { "eq_on", 1 }, { "eq_b1_hz", 80 }, { "eq_b1_db", 2 }, { "eq_b4_hz", 6000 }, { "eq_b4_db", -3.5f } } },
    { "Phaserwand", 0, { fxMultiDrive, fxPhaser, fxPress }, { { "mbd_on", 1 }, { "mbd_mix", 0.55f }, { "mbd_lo_drv", 0.05f }, { "mbd_mid_drv", 0.62f }, { "mbd_hi_drv", 0.45f }, { "phaser_mix", 0.42f }, { "phaser_stages", 1 }, { "phaser_rate", 0.22f }, { "phaser_depth", 0.75f }, { "phaser_fb", 0.55f }, { "phaser_freq", 750 },
        { "mbc_depth", 0.38f }, { "mbc_up", 0.45f }, { "mbc_dn", 0.65f }, { "mbc_lo_gain", 1.5f } } },
    { "S\xc3\xa4urediode", 0, { fxDrive, fxEcho, fxHall }, { { "drive_ext", 3 }, { "drive", 0.52f }, { "dist_comp", 1 }, { "xover_dry", 1 }, { "echo_engine", 2 }, { "echo_mix", 0.20f }, { "echo_sync", 3 }, { "echo_fb", 0.32f }, { "echo_hp", 240 }, { "echo_lp", 2800 }, { "echo2_age", 0.35f },
        { "rev_engine", 1 }, { "rev2_char", 0 }, { "reverb_mix", 0.14f }, { "reverb_time", 0.55f }, { "rev2_er", 0.70f }, { "reverb_low", 220 } } },
    { "Bitknirschen", 0, { fxCrush, fxComp, fxEq }, { { "crush_mix", 0.48f }, { "crush_bits", 6.5f }, { "crush_rate", 9500 }, { "crush_dither", 0.25f }, { "crush_bass_clean", 1 }, { "comp_mix", 0.80f }, { "comp_thresh", -16 }, { "comp_ratio", 5 }, { "comp_att", 8 }, { "comp_rel", 80 }, { "comp_sc_hp", 150 },
        { "eq_on", 1 }, { "eq_b3_hz", 1800 }, { "eq_b3_db", 2.5f }, { "eq_b4_hz", 8000 }, { "eq_b4_db", -4 } } },
    { "Cellok\xc3\xb6rper", 0, { fxDrive, fxBody, fxComp }, { { "drive_ext", 2 }, { "drive", 0.28f }, { "dist_comp", 1 }, { "xover_dry", 1 }, { "body_mix", 0.26f }, { "body_decay", 0.45f }, { "body_morph", 0 }, { "body_auto_morph", 0.25f }, { "body_diffuse", 0.20f }, { "comp_mix", 0.70f }, { "comp_thresh", -15 }, { "comp_ratio", 3.5f }, { "comp_sc_hp", 140 } }, "cellogruppe-vibrato", "kontrabass-gestrichen-1958" },

    { "Stadionplatte", 1, { fxDrive, fxEq, fxPress, fxEcho }, { { "drive_ext", 1 }, { "drive", 0.18f }, { "dist_comp", 1 }, { "eq_on", 1 }, { "eq_b1_hz", 140 }, { "eq_b1_db", -3 }, { "eq_b3_hz", 3200 }, { "eq_b3_db", 2.5f }, { "mbc_depth", 0.32f }, { "mbc_up", 0.50f }, { "mbc_dn", 0.55f }, { "echo_engine", 1 }, { "echo_mix", 0.26f }, { "echo_sync", 3 }, { "echo_fb", 0.42f },
        { "echo2_age", 0.30f }, { "echo_duck", 5 }, { "fx_send_src", 2 }, { "fx_send_slot", 1 }, { "fx_send_lvl", 0.30f }, { "rev2_char", 1 }, { "reverb_time", 2.2f }, { "rev2_mod", 0.40f } } },
    { "Durch-Null-Jet", 1, { fxDrive, fxFlanger, fxComp, fxHall }, { { "drive_ext", 3 }, { "drive", 0.44f }, { "dist_comp", 1 }, { "flang_mix", 0.85f }, { "flang_tzf", 1 }, { "flang_rate", 0.18f }, { "flang_depth", 0.75f }, { "flang_fb", 0.35f }, { "comp_mix", 0.60f }, { "comp_thresh", -14 }, { "comp_ratio", 4 }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.22f }, { "reverb_time", 1.6f } } },
    { "Skalenkanon", 1, { fxEq, fxMelody, fxHall }, { { "eq_on", 1 }, { "eq_b3_hz", 2600 }, { "eq_b3_db", 2 }, { "mecho_mix", 0.36f }, { "mecho_mode", 0 }, { "mecho_sync", 2 }, { "mecho_fb", 0.42f }, { "mecho_spread", 0.75f }, { "mecho_oct", 0 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.24f }, { "reverb_time", 2.4f }, { "reverb_pre", 25 } } },
    { "Rotororgel", 1, { fxRotor, fxDrive, fxHall }, { { "rotor_mix", 0.85f }, { "rotor_speed", 1 }, { "rotor_drive", 0.25f }, { "rotor_bal", 0.60f }, { "rotor_spread", 0.85f }, { "drive_ext", 1 }, { "drive", 0.12f }, { "dist_comp", 1 }, { "rev_engine", 1 }, { "rev2_char", 4 }, { "reverb_mix", 0.25f }, { "reverb_time", 1.8f }, { "rev2_mod", 0.15f } } },
    { "Schmutznebel", 1, { fxHall, fxDrive, fxEq, fxComp }, { { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.48f }, { "reverb_time", 3.2f }, { "reverb_low", 220 }, { "drive_ext", 1 }, { "drive", 0.55f }, { "dist_comp", 1 }, { "dist_bias", 0.35f }, { "eq_on", 1 }, { "eq_b4_hz", 6500 }, { "eq_b4_db", -4.5f }, { "comp_mix", 0.75f }, { "comp_thresh", -18 }, { "comp_ratio", 4 } } },
    { "Eimer-Dub", 1, { fxEcho, fxPhaser, fxHall }, { { "echo_engine", 2 }, { "echo_mix", 0.34f }, { "echo_sync", 3 }, { "echo_fb", 0.58f }, { "echo2_age", 0.55f }, { "echo_lp", 3200 }, { "echo_hp", 180 }, { "echo_duck", 4 }, { "phaser_mix", 0.30f }, { "phaser_stages", 0 }, { "phaser_rate", 0.32f }, { "phaser_fb", 0.45f }, { "rev_engine", 1 }, { "rev2_char", 4 }, { "reverb_mix", 0.22f }, { "reverb_time", 1.9f } } },
    { "Kristallschweben", 1, { fxShifter, fxSpace, fxEcho, fxHall }, { { "fshift_mix", 0.28f }, { "fshift_hz", 0 }, { "fshift_fine", 1.6f }, { "fshift_stereo", 1 }, { "fshift_fb", 0.15f }, { "chorus_ext", 1 }, { "chorus_mix", 0.35f }, { "echo_engine", 4 }, { "echo_mix", 0.24f }, { "echo2_diff", 0.5f }, { "echo_sync", 4 }, { "echo_fb", 0.35f }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.28f }, { "reverb_time", 2.5f } } },
    { "Glasglocken", 1, { fxTransient, fxBody, fxEcho }, { { "trans_on", 1 }, { "trans_att", 20 }, { "body_mix", 0.38f }, { "body_decay", 1.6f }, { "body_morph", 0.10f }, { "body_auto_morph", 0.75f }, { "body_diffuse", 0.50f }, { "echo_engine", 1 }, { "echo_mix", 0.22f }, { "echo_sync", 3 }, { "echo_fb", 0.35f }, { "echo2_age", 0.25f } }, "cellogruppe-vibrato", "hand-chimes" },

    { "Shimmer-Kathedrale", 2, { fxSpace, fxHall, fxEq }, { { "chorus_ext", 1 }, { "chorus_mix", 0.48f }, { "chorus2_rate", 0.38f }, { "chorus2_tone", 7500 }, { "rev_engine", 1 }, { "rev2_char", 5 }, { "reverb_mix", 0.38f }, { "reverb_time", 7.5f }, { "rev2_size", 1.35f }, { "rev2_mod", 0.55f }, { "rev2_shim", 0.42f }, { "reverb_low", 180 }, { "eq_on", 1 }, { "eq_b4_hz", 9000 }, { "eq_b4_db", -2.5f } } },
    { "K\xc3\xb6rper-Kathedrale", 2, { fxSpace, fxBody, fxComp }, { { "chorus_ext", 2 }, { "chorus_mix", 0.35f }, { "chorus2_tone", 6500 }, { "body_mix", 0.62f }, { "body_decay", 3.8f }, { "body_morph", 0.05f }, { "body_auto_morph", 0.85f }, { "body_diffuse", 0.70f }, { "comp_mix", 0.45f }, { "comp_thresh", -20 }, { "comp_ratio", 2.5f }, { "comp_att", 30 }, { "comp_rel", 280 } }, "cellogruppe-vibrato", "weinglas-gerieben" },
    { "Akkord-Dom", 2, { fxChord, fxEcho, fxEq }, { { "chord_mix", 0.55f }, { "chord_decay", 4.8f }, { "chord_symp", 0.68f }, { "chord_stiff", 0.25f }, { "chord_hold", 0 }, { "echo_engine", 4 }, { "echo_mix", 0.30f }, { "echo_sync", 4 }, { "echo_fb", 0.52f }, { "echo2_diff", 0.75f }, { "eq_on", 1 }, { "eq_b1_hz", 160 }, { "eq_b1_db", -2.5f } } },
    { "Bandnostalgie", 2, { fxEcho, fxPhaser, fxHall }, { { "echo_engine", 1 }, { "echo_mix", 0.38f }, { "echo_sync", 5 }, { "echo_fb", 0.55f }, { "echo2_age", 0.72f }, { "echo2_sat", 0.45f }, { "echo_lp", 3800 }, { "phaser_mix", 0.32f }, { "phaser_stages", 1 }, { "phaser_rate", 0.14f }, { "phaser_depth", 0.65f }, { "phaser_fb", 0.35f }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.42f }, { "reverb_time", 4 }, { "rev2_hi_hz", 2800 } } },
    { "Glasdrohne", 2, { fxHall, fxShifter, fxRotor }, { { "rev_engine", 1 }, { "rev2_char", 6 }, { "reverb_mix", 0.70f }, { "rev2_freeze", 1 }, { "rev2_mod", 0.45f }, { "fshift_mix", 0.35f }, { "fshift_fine", 0.8f }, { "fshift_stereo", 1 }, { "rotor_mix", 0.35f }, { "rotor_speed", 0 }, { "rotor_drive", 0.12f }, { "rotor_spread", 0.90f } } },
    { "Spektral-Nebel", 2, { fxSpectral, fxHall, fxSpace }, { { "specfx_mix", 0.52f }, { "specfx_mode", 1 }, { "specfx_amt", 0.72f }, { "specfx_fb", 0.45f }, { "rev_engine", 1 }, { "rev2_char", 3 }, { "reverb_mix", 0.45f }, { "reverb_time", 5.5f }, { "rev2_size", 1.45f }, { "rev2_er", 0.1f }, { "rev2_mod", 0.65f }, { "chorus_ext", 1 }, { "chorus_mix", 0.3f } } },
    { "R\xc3\xbc" "ckw\xc3\xa4" "rts-Himmel", 2, { fxGranular, fxHall, fxEq }, { { "gran_mix", 0.44f }, { "gran_size", 240 }, { "gran_dens", 18 }, { "gran_pitch", 12 }, { "gran_spray", 0.65f }, { "gran_rev", 0.6f }, { "gran_fb", 0.35f }, { "rev_engine", 1 }, { "rev2_char", 3 }, { "reverb_mix", 0.38f }, { "reverb_time", 6 }, { "rev2_mod", 0.5f }, { "eq_on", 1 }, { "eq_b3_hz", 3500 }, { "eq_b3_db", -2 } } },
    { "Spektral-Horizont", 2, { fxSpectral, fxTremolo, fxHall }, { { "specfx_mix", 0.40f }, { "specfx_mode", 2 }, { "specfx_amt", 0.68f }, { "specfx_tilt", 0.65f }, { "specfx_fb", 0.5f }, { "trem_depth", 0.28f }, { "trem_rate", 0.35f }, { "trem_mode", 2 }, { "rev_engine", 1 }, { "rev2_char", 3 }, { "reverb_mix", 0.28f }, { "reverb_time", 4.8f } } },

    { "Kristallzupfer", 3, { fxTransient, fxEq, fxEcho, fxHall }, { { "trans_on", 1 }, { "trans_att", 42 }, { "trans_sus", -18 }, { "trans_speed", 1.2f }, { "eq_on", 1 }, { "eq_b3_hz", 4200 }, { "eq_b3_db", 2.5f }, { "echo_engine", 6 }, { "echo_mix", 0.26f }, { "echo_sync", 4 }, { "echo2_heads", 1 }, { "echo_fb", 0.38f }, { "echo_duck", 4.5f }, { "rev_engine", 1 }, { "rev2_char", 0 }, { "reverb_mix", 0.22f }, { "reverb_time", 1.1f }, { "rev2_er", 0.68f } } },
    { "Mitschwinger", 3, { fxTransient, fxChord, fxComp }, { { "trans_on", 1 }, { "trans_att", 25 }, { "chord_mix", 0.42f }, { "chord_decay", 2.8f }, { "chord_symp", 0.78f }, { "chord_stiff", 0.35f }, { "comp_mix", 0.55f }, { "comp_thresh", -16 }, { "comp_ratio", 3.5f }, { "comp_att", 18 }, { "comp_rel", 110 } } },
    { "Holzmarimba", 3, { fxDrive, fxBody, fxPress }, { { "drive_ext", 2 }, { "drive", 0.12f }, { "dist_comp", 1 }, { "body_mix", 0.38f }, { "body_decay", 0.85f }, { "body_morph", 0 }, { "body_auto_morph", 0.35f }, { "body_diffuse", 0.30f }, { "mbc_depth", 0.28f }, { "mbc_up", 0.45f }, { "mbc_dn", 0.45f }, { "mbc_time", 0.75f } } },
    { "R\xc3\xbc" "ckw\xc3\xa4" "rts-Bl\xc3\xbc" "te", 3, { fxEcho, fxGranular, fxHall }, { { "echo_engine", 5 }, { "echo_mix", 0.35f }, { "echo_sync", 4 }, { "echo_fb", 0.45f }, { "echo_lp", 5500 }, { "gran_mix", 0.25f }, { "gran_size", 90 }, { "gran_dens", 20 }, { "gran_pitch", 12 }, { "gran_rev", 0.75f }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.3f }, { "reverb_time", 2.4f } } },
    { "Eingefrorener Anschlag", 3, { fxSpectral, fxHall }, { { "specfx_mix", 0.55f }, { "specfx_mode", 0 }, { "specfx_when", 1 }, { "specfx_amt", 0.35f }, { "specfx_time", 1.6f }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.18f }, { "reverb_time", 1.6f } } },
    { "K\xc3\xb6" "rnerschleier", 3, { fxGranular, fxEq }, { { "gran_mix", 0.4f }, { "gran_size", 240 }, { "gran_dens", 18 }, { "gran_spray", 0.5f }, { "gran_rev", 0.45f }, { "gran_fb", 0.3f }, { "gran_oct", 0.45f }, { "eq_on", 1 }, { "eq_b1_hz", 180 }, { "eq_b1_db", -2 } } },
    { "Oktavleiter", 3, { fxEcho, fxHall }, { { "echo_engine", 7 }, { "echo_mix", 0.34f }, { "echo_sync", 3 }, { "echo_fb", 0.62f }, { "echo2_pitch", 12 }, { "rev_engine", 1 }, { "rev2_char", 0 }, { "reverb_mix", 0.14f }, { "reverb_time", 1.1f } } },
    { "Trommelraum", 3, { fxRoom, fxComp }, { { "conv_mix", 0.35f }, { "conv_len", 3.5f }, { "comp_mix", 0.4f }, { "comp_thresh", -16 }, { "comp_ratio", 3 } }, nullptr, nullptr, "meerestrommel" },

    { "Sequenzkanon", 4, { fxTransient, fxMelody, fxHall }, { { "trans_on", 1 }, { "trans_att", 30 }, { "trans_sus", -12 }, { "mecho_mix", 0.42f }, { "mecho_mode", 2 }, { "mecho_sync", 3 }, { "mecho_fb", 0.48f }, { "mecho_spread", 0.80f }, { "mecho_oct", 1 }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.24f }, { "reverb_time", 1.8f }, { "reverb_pre", 18 } } },
    { "Trommelk\xc3\xb6pfe", 4, { fxEcho, fxTremolo, fxPress }, { { "echo_engine", 6 }, { "echo_mix", 0.34f }, { "echo_sync", 4 }, { "echo2_heads", 2 }, { "echo_fb", 0.46f }, { "echo2_sat", 0.30f }, { "echo_duck", 4 }, { "trem_depth", 0.35f }, { "trem_sync", 2 }, { "trem_mode", 1 }, { "mbc_depth", 0.35f }, { "mbc_up", 0.50f }, { "mbc_dn", 0.50f } } },
    { "Pixelregen", 4, { fxCrush, fxEcho, fxHall }, { { "crush_mix", 0.52f }, { "crush_bits", 5.5f }, { "crush_rate", 11000 }, { "crush_dither", 0.20f }, { "crush_bass_clean", 1 }, { "echo_engine", 3 }, { "echo_mix", 0.28f }, { "echo_sync", 2 }, { "echo_fb", 0.40f }, { "echo2_age", 0.50f }, { "rev_engine", 1 }, { "rev2_char", 0 }, { "reverb_mix", 0.18f }, { "reverb_time", 0.9f } } },
    { "Akkordf\xc3\xa4" "cher", 4, { fxMelody, fxChord, fxComp }, { { "mecho_mix", 0.32f }, { "mecho_mode", 1 }, { "mecho_sync", 3 }, { "mecho_fb", 0.40f }, { "mecho_spread", 0.70f }, { "chord_mix", 0.36f }, { "chord_decay", 3.2f }, { "chord_symp", 0.55f }, { "comp_mix", 0.50f }, { "comp_thresh", -16 }, { "comp_ratio", 3.5f }, { "comp_att", 12 }, { "comp_rel", 90 } } },
    { "Teiltontreppe", 4, { fxSpectral, fxComp }, { { "specfx_mix", 0.6f }, { "specfx_mode", 2 }, { "specfx_sync", 2 }, { "specfx_steps", 8 }, { "specfx_pattern", 2 }, { "specfx_fb", 0.55f }, { "comp_mix", 0.45f }, { "comp_thresh", -16 }, { "comp_ratio", 3 } } },
    { "K\xc3\xb6" "rner im Takt", 4, { fxGranular, fxEcho }, { { "gran_mix", 0.5f }, { "gran_sync", 3 }, { "gran_size", 90 }, { "gran_spray", 0.12f }, { "gran_rev", 0.25f }, { "gran_fb", 0.25f }, { "gran_oct", 0.35f }, { "echo_mix", 0.16f }, { "echo_sync", 3 }, { "echo_fb", 0.3f } } },
    { "Quintensprung", 4, { fxEcho, fxHall }, { { "echo_engine", 7 }, { "echo_mix", 0.3f }, { "echo_sync", 3 }, { "echo_fb", 0.55f }, { "echo2_pitch", 7 }, { "echo_mode", 1 }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.16f }, { "reverb_time", 1.4f } } },
    { "Chor r\xc3\xbc" "ckw\xc3\xa4" "rts", 4, { fxRoom, fxEq }, { { "conv_mix", 0.45f }, { "conv_len", 2 }, { "conv_rev", 1 }, { "conv_sync", 2 }, { "eq_on", 1 }, { "eq_b4_hz", 7000 }, { "eq_b4_db", -2.5f } }, nullptr, nullptr, "chor-sopran-ee" },
    // behind kFirstWayTemplate: the core stays dry, the effects stand beside it or take a part of it
    { "Kellerrollen", 0, { fxHall, fxDrive2, fxTool }, { { "fx_way0", 1 }, { "fx_band0", 2 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "way_a", 0.7f }, { "way_a_hp", 20 }, { "fx_split", 150 }, { "zr2_type", 1 }, { "zr2_amt", 0.45f }, { "zr2_hp", 30 }, { "util_mono", 400 }, { "util_lp", 400 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.5f }, { "reverb_time", 1.4f }, { "reverb_low", 20 } } },
    { "Zerre nur oben", 0, { fxDrive, fxComp }, { { "fx_band0", 1 }, { "fx_split", 320 }, { "drive_ext", 1 }, { "drive", 0.55f }, { "dist_comp", 1 }, { "comp_mix", 0.5f }, { "comp_thresh", -18 }, { "comp_ratio", 3 }, { "comp_att", 15 }, { "comp_rel", 100 } } },
    { "Dreck daneben", 0, { fxFilter, fxDrive2, fxComp }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "way_a", 0.45f }, { "way_a_hp", 180 }, { "ffx_kind", 5 }, { "ffx_hz", 900 }, { "ffx_res", 0.35f }, { "ffx_mix", 1 }, { "zr2_type", 3 }, { "zr2_amt", 0.7f }, { "comp_mix", 1 }, { "comp_thresh", -24 }, { "comp_ratio", 6 }, { "comp_att", 5 }, { "comp_rel", 80 } } },
    { "Breiter Hals", 0, { fxSpace, fxTool }, { { "fx_band0", 1 }, { "fx_split", 400 }, { "chorus_ext", 1 }, { "chorus_mix", 0.5f }, { "chorus2_rate", 0.4f }, { "chorus2_depth", 0.6f }, { "util_mono", 140 }, { "util_width", 140 } } },
    { "Geister-Weg", 1, { fxShifter, fxEcho, fxHall, fxTool }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "fx_way3", 1 }, { "sa_sum", 1 }, { "way_a_hp", 150 }, { "fshift_mix", 1 }, { "fshift_fine", 7 }, { "fshift_stereo", 1 }, { "echo_engine", 3 }, { "echo_mix", 1 }, { "echo_sync", 3 }, { "echo_fb", 0.45f }, { "echo_lp", 4500 }, { "echo_hp", 350 }, { "echo_mode", 1 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.45f }, { "fx_thru1", 1 }, { "fx_thru2", 1 }, { "reverb_time", 3.2f }, { "reverb_low", 300 }, { "util_gain", -6.2f } } },
    { "Schattenchor", 1, { fxGranular, fxHall, fxEcho }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 2 }, { "sa_sum", 1 }, { "sb_sum", 1 }, { "way_a", 0.7f }, { "way_b", 0.35f }, { "way_a_hp", 300 }, { "way_b_hp", 300 }, { "gran_mix", 1 }, { "gran_pitch", 12 }, { "gran_size", 140 }, { "gran_dens", 20 }, { "gran_spray", 0.3f }, { "gran_rev", 0.3f }, { "echo_engine", 1 }, { "echo_mix", 0.5f }, { "echo_sync", 4 }, { "echo_fb", 0.35f }, { "echo_lp", 4000 }, { "echo_hp", 350 }, { "echo_duck", 6 }, { "rev_engine", 1 }, { "rev2_char", 3 }, { "reverb_mix", 0.5f }, { "reverb_time", 2.6f }, { "reverb_low", 260 } } },
    { "Zwei R\xc3\xa4ume", 1, { fxHall, fxDrive2, fxEcho, fxPhaser }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 2 }, { "fx_way3", 2 }, { "sa_sum", 1 }, { "sb_sum", 1 }, { "way_a", 0.5f }, { "way_b", 0.4f }, { "way_a_hp", 250 }, { "way_b_hp", 350 }, { "zr2_type", 1 }, { "zr2_amt", 0.35f }, { "echo_engine", 2 }, { "echo_mix", 0.5f }, { "echo_sync", 5 }, { "echo_fb", 0.4f }, { "echo_lp", 3500 }, { "echo_mode", 1 }, { "phaser_mix", 0.5f }, { "phaser_rate", 0.2f }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.5f }, { "reverb_time", 1.6f }, { "reverb_low", 260 } } },
    { "Hall nur auf den Seiten", 2, { fxHall }, { { "fx_band0", 4 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.55f }, { "reverb_time", 3.4f }, { "reverb_low", 260 } } },
    { "Rauschfahne", 2, { fxSpectral, fxFilter, fxHall }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "sa_noise", 1 }, { "way_a", 0.6f }, { "way_a_hp", 700 }, { "specfx_mix", 1 }, { "specfx_mode", 1 }, { "specfx_time", 4 }, { "specfx_tilt", -0.8f }, { "ffx_kind", 5 }, { "ffx_hz", 2800 }, { "ffx_res", 0.2f }, { "ffx_mix", 1 }, { "rev_engine", 1 }, { "rev2_char", 3 }, { "reverb_mix", 0.5f }, { "reverb_time", 4.0f }, { "reverb_low", 260 } } },
    { "Eisrand", 2, { fxSpectral, fxShifter, fxHall }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 2 }, { "sa_sum", 1 }, { "sb_sum", 1 }, { "way_a", 0.45f }, { "way_b", 0.4f }, { "way_a_hp", 900 }, { "way_b_hp", 250 }, { "specfx_mix", 1 }, { "specfx_mode", 0 }, { "specfx_when", 2 }, { "specfx_amt", 0.5f }, { "specfx_time", 2 }, { "fshift_mix", 0.5f }, { "fshift_fine", 3 }, { "fshift_stereo", 1 }, { "rev_engine", 1 }, { "rev2_char", 5 }, { "reverb_mix", 0.5f }, { "reverb_time", 3.6f }, { "reverb_low", 260 }, { "rev2_shim", 0.4f } } },
    { "Saitenschatten", 3, { fxChord, fxTool, fxHall }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 2 }, { "sa_sum", 1 }, { "sb_sum", 1 }, { "way_a", 0.7f }, { "way_b", 0.4f }, { "way_a_hp", 150 }, { "way_b_hp", 300 }, { "chord_mix", 1 }, { "chord_decay", 3 }, { "chord_symp", 0.6f }, { "util_width", 150 }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.5f }, { "reverb_time", 1.5f }, { "reverb_low", 260 } } },
    { "Kammregen", 3, { fxFilter, fxEcho, fxTremolo }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "way_a", 0.8f }, { "way_a_hp", 250 }, { "ffx_kind", 7 }, { "ffx_hz", 6000 }, { "ffx_res", 0.8f }, { "ffx_var", 0.5f }, { "ffx_mix", 1 }, { "echo_engine", 3 }, { "echo_mix", 0.5f }, { "echo_sync", 3 }, { "echo_fb", 0.5f }, { "echo_lp", 6000 }, { "echo_hp", 300 }, { "echo_mode", 1 }, { "trem_depth", 0.6f }, { "trem_mode", 1 }, { "trem_sync", 4 } } },
    { "Splitterkante", 3, { fxCrush, fxHall }, { { "fx_band0", 1 }, { "fx_way1", 1 }, { "fx_split", 1500 }, { "crush_mix", 0.7f }, { "crush_bits", 6 }, { "crush_rate", 9000 }, { "sa_sum", 1 }, { "way_a", 0.4f }, { "way_a_hp", 300 }, { "rev_engine", 1 }, { "rev2_char", 0 }, { "reverb_mix", 0.5f }, { "reverb_time", 0.9f }, { "reverb_low", 260 } } },
    { "Taktnebel", 4, { fxGranular, fxTremolo, fxHall }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 2 }, { "sa_sum", 1 }, { "sb_sum", 1 }, { "way_a", 0.9f }, { "way_b", 0.3f }, { "way_a_hp", 250 }, { "way_b_hp", 300 }, { "gran_mix", 1 }, { "gran_sync", 3 }, { "gran_size", 80 }, { "gran_spray", 0.1f }, { "gran_oct", 0.4f }, { "gran_rev", 0.3f }, { "gran_fb", 0.3f }, { "trem_depth", 0.7f }, { "trem_mode", 1 }, { "trem_sync", 2 }, { "rev_engine", 1 }, { "rev2_char", 1 }, { "reverb_mix", 0.5f }, { "reverb_time", 1.4f }, { "reverb_low", 260 } } },
    { "Filterfahrt daneben", 4, { fxFilter, fxPhaser, fxEcho }, { { "fx_way0", 1 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "way_a", 0.7f }, { "way_a_hp", 200 }, { "ffx_kind", 10 }, { "ffx_hz", 1100 }, { "ffx_res", 0.5f }, { "ffx_var", 0.4f }, { "ffx_mix", 1 }, { "phaser_mix", 0.5f }, { "phaser_sync", 8 }, { "phaser_depth", 0.9f }, { "echo_engine", 1 }, { "echo_mix", 0.5f }, { "echo_sync", 3 }, { "echo_fb", 0.4f }, { "echo_lp", 5000 }, { "echo_hp", 250 }, { "echo_mode", 1 } } },
    { "Mitte trocken", 4, { fxFlanger, fxEcho, fxTool }, { { "fx_band0", 4 }, { "fx_way1", 1 }, { "fx_way2", 1 }, { "sa_sum", 1 }, { "way_a", 0.5f }, { "way_a_hp", 350 }, { "flang_mix", 0.6f }, { "flang_rate", 0.2f }, { "flang_fb", 0.4f }, { "echo_engine", 7 }, { "echo_mix", 0.5f }, { "echo_sync", 3 }, { "echo_fb", 0.45f }, { "echo2_pitch", 12 }, { "echo_mode", 1 }, { "echo_lp", 6000 }, { "util_mono", 300 }, { "util_width", 200 } } },
    { "Spirale aufw\xc3\xa4rts", 2, { fxShifter, fxHall }, { { "fshift_mix", 0.55f }, { "fshift_hz", 45 }, { "fshift_fb", 0.82f }, { "fshift_time", 170 }, { "fshift_blur", 0.35f }, { "fshift_stereo", 0 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.22f }, { "reverb_time", 2.8f }, { "reverb_low", 260 } } },
    { "Spirale abw\xc3\xa4rts", 2, { fxShifter, fxHall }, { { "fshift_mix", 0.55f }, { "fshift_hz", -38 }, { "fshift_fb", 0.82f }, { "fshift_time", 240 }, { "fshift_blur", 0.45f }, { "fshift_stereo", 0 }, { "rev_engine", 1 }, { "rev2_char", 2 }, { "reverb_mix", 0.22f }, { "reverb_time", 3.2f }, { "reverb_low", 260 } } } };
inline constexpr int kFirstWayTemplate = 38;
inline constexpr int kNumFxTemplates = (int) std::size (kFxTemplates);

// What a template sets: values of effect parameters (whatever is missing goes back to its default) and, for the body, the sounds of the two slots
struct FxSet { std::vector<std::pair<juce::String, float>> values; juce::String soundA, soundB, room, roomTake[2], roomName[2]; };      // room: as WTSynthProcessor::Room, recordings packed
inline FxSet fxSetOf (const FxTemplate& t)
{
    FxSet s; for (int k = 0; k < kFxSlots; ++k) s.values.push_back ({ fxDef (slotAt (k)).id, (float) t.slot[k] });
    for (auto& q : t.p) if (q.id != nullptr) s.values.push_back ({ q.id, q.v });
    s.soundA = t.soundA; s.soundB = t.soundB; s.room = t.room; return s;
}

// The same template for WT Synth FX: the ways hear the input as much as the loudest of their sources, and the melody echo, which has no notes there, leaves its place empty
inline FxSet fxSetForInput (FxSet s)
{
    for (const char* way : { "sa_", "sb_" })
    {
        float most = 0.0f; for (auto& [id, v] : s.values) if (id.startsWith (way)) most = std::max (most, v);
        s.values.erase (std::remove_if (s.values.begin(), s.values.end(), [way] (const auto& e) { return e.first.startsWith (way); }), s.values.end()); s.values.push_back ({ juce::String (way) + "sum", most });
    }
    for (auto& [id, v] : s.values) if ((id.startsWith ("fx_slot") && (int) v == fxMelody) || (id == "fx_send_slot" && fxSendModule ((int) v) == fxMelody)) v = 0.0f;
    return s;
}

// The user's own templates: <user data>/WT Synth/Effekt-Vorlagen/<name>.xml. Message thread only.
struct FxStore
{
    struct Entry { juce::String name; juce::File file; };
    static juce::File& folder() { static juce::File f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("WT Synth").getChildFile ("Effekt-Vorlagen"); return f; }
    static juce::String cleanName (const juce::String& n) { return n.trim().removeCharacters ("\r\n\t").substring (0, 40).trim(); }
    static std::vector<Entry> list()
    {
        std::vector<Entry> v; auto files = folder().findChildFiles (juce::File::findFiles, false, "*.xml"); files.sort();
        for (auto& f : files) if (v.size() < 200 && f.getSize() < (8 << 20)) if (auto x = juce::parseXML (f)) if (x->hasTagName ("WTS_EFFEKTE")) v.push_back ({ cleanName (x->getStringAttribute ("name", f.getFileNameWithoutExtension())), f });
        return v;
    }
    static bool save (const juce::String& wanted, const FxSet& s)            // the same name again: replaced
    {
        const auto name = cleanName (wanted), file = juce::File::createLegalFileName (name).trimCharactersAtEnd (". "); if (name.isEmpty() || file.isEmpty() || ! folder().createDirectory()) return false;
        juce::XmlElement x ("WTS_EFFEKTE"); x.setAttribute ("version", 1); x.setAttribute ("name", name); if (s.soundA.isNotEmpty()) x.setAttribute ("a", s.soundA); if (s.soundB.isNotEmpty()) x.setAttribute ("b", s.soundB);
        if (s.room.isNotEmpty()) x.setAttribute ("room", s.room);
        for (int k = 0; k < 2; ++k) if (s.roomTake[k].isNotEmpty()) { auto* t = x.createNewChildElement ("ROOM"); t->setAttribute ("side", k); t->setAttribute ("name", s.roomName[k]); t->setAttribute ("data", s.roomTake[k]); }
        for (auto& [id, v] : s.values) { auto* p = x.createNewChildElement ("P"); p->setAttribute ("id", id); p->setAttribute ("v", (double) v); }
        return x.writeTo (folder().getChildFile (file + ".xml"));
    }
    static bool load (const juce::File& f, FxSet& s)
    {
        auto x = juce::parseXML (f); if (x == nullptr || ! x->hasTagName ("WTS_EFFEKTE")) return false;
        s = {}; s.soundA = x->getStringAttribute ("a").substring (0, 80); s.soundB = x->getStringAttribute ("b").substring (0, 80);
        s.room = x->getStringAttribute ("room").substring (0, 80);
        for (auto* t : x->getChildWithTagNameIterator ("ROOM")) { const int k = juce::jlimit (0, 1, t->getIntAttribute ("side")); s.roomTake[k] = t->getStringAttribute ("data"); s.roomName[k] = t->getStringAttribute ("name").substring (0, 80); }
        for (auto* p : x->getChildWithTagNameIterator ("P")) { const auto id = p->getStringAttribute ("id"); const double v = p->getDoubleAttribute ("v"); if (isEffectParam (id) && std::isfinite (v)) s.values.push_back ({ id, (float) v }); }
        return true;
    }
};
}
