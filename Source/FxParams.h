#pragma once
// The parameters of the effect section (orders "Effekte" and "Effekte 2", docs/Effekte-Plan.md, docs/Effekte-2-Plan.md), all appended in one go behind the older ones. One table for everything that needs to know them:
// layout, cached pointers, reset by the programs 0-2, Smart Dice, effect templates, editor. NEVER reorder, rename, or change a range, a default or the length of a list: hosts store
// automation as a fraction of the range. Lists of selections carry spare entries for that reason; a spare entry sounds like "off" / "Classic" and the editor does not offer it.
#include <cmath>
#include <algorithm>
#include <cstddef>
#include <iterator>

namespace wts
{
enum FxModuleId { fxOff, fxDrive, fxEcho, fxSpace, fxHall, fxMultiDrive, fxCrush, fxPhaser, fxFlanger, fxRotor, fxShifter, fxTremolo, fxComp, fxPress, fxTransient, fxEq,
                  fxSpectral, fxGranular, fxBody, fxChord, fxMelody, fxRoom, fxFilter, fxTool, fxDrive2, fxEq2, kNumFxModules };
inline constexpr int kFxSlots = 10, kFxOldSlots = 6, kFxSlotList = 32, kFxSendList = 16, kFxModeList = 16, kModTargetList = 128;
inline constexpr const char* kFxModuleNames[kNumFxModules] = { "Aus", "Verzerrung", "Echo", "Space", "Hall", "Multiband-Zerre", "Bitcrusher", "Phaser", "Flanger", "Rotor", "Frequenzschieber",
    "Tremolo", "Kompressor", "3-Band-Druck", "Transienten", "EQ", "Spektral", "K\xc3\xb6rner", "Klangk\xc3\xb6rper", "Akkordhall", "Melodie-Echo", "Eigener Raum", "Filter", "Werkzeug", "Zerre 2", "EQ 2" };
inline bool fxModuleExists (int id) noexcept { return id > fxOff && id < kNumFxModules; }
// Send way: which module a list entry means (0 off)
inline constexpr int kFxSendModule[] = { fxOff, fxHall, fxEcho, fxBody, fxChord, fxSpectral, fxGranular, fxRoom };
inline constexpr const char* kFxSendNames[] = { "Aus", "Hall 2", "Echo 2", "Klangk\xc3\xb6rper", "Akkordhall", "Spektral", "K\xc3\xb6rner", "Eigener Raum" };
inline int fxSendModule (int entry) noexcept { return entry > 0 && entry < (int) std::size (kFxSendModule) ? kFxSendModule[entry] : fxOff; }

enum class FxKind { linear, logarithmic, quadratic, cubic, toggle, choice, whole, ratio };       // whole: a linear knob that stops at whole numbers; ratio: a logarithmic one that snaps to them
struct FxParamDef { const char* id; const char* name; FxKind kind; float lo, hi, def; const char* const* names; int numNames, listLength; };      // choice: numNames real entries, listLength with the spare ones

namespace fxn     // texts of the choices
{
inline constexpr const char* src[] { "Aus", "Vor der Kette", "Hinter Platz 3" };
inline constexpr const char* engine[] { "Classic", "Hall 2" };
inline constexpr const char* chars[] { "Raum", "Platte", "Halle", "Wolke", "Feder", "Shimmer", "Freeze" };
inline constexpr const char* echo[] { "Classic", "Band", "Eimerkette", "Digital", "Diffus", "R\xc3\xbc" "ckw\xc3\xa4rts", "Mehrkopf", "Tonh\xc3\xb6he" };
inline constexpr const char* heads[] { "3 K\xc3\xb6pfe", "4 K\xc3\xb6pfe", "Punkt + Triole", "Goldener Schnitt" };
inline constexpr const char* drive[] { "Classic", "R\xc3\xb6hre", "Band", "Diode", "Sinusfalter", "Gleichrichter", "Nulldurchgang", "Eigene Kennlinie" };
inline constexpr const char* stages[] { "6 Stufen", "12 Stufen" };
inline constexpr const char* lfoSync[] { "Frei", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1 Takt", "2 Takte", "4 Takte", "8 Takte" };
inline constexpr const char* chorus[] { "Classic", "Quadratur", "Ensemble 2" };
inline constexpr const char* rotor[] { "Langsam", "Schnell", "Bremse" };
inline constexpr const char* trem[] { "Mono", "Auto-Pan", "Harmonisch" };
inline constexpr const char* mode[] { "Skala", "Akkord", "Sequenz" };
inline constexpr const char* echoSync[] { "Frei", "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "3/4", "1 Takt" };
inline constexpr const char* oct[] { "0", "+1", "\xc2\xb1" "1" };
inline constexpr const char* spectral[] { "Standbild", "Verwischen", "Teilton-Echo" };
inline constexpr const char* when[] { "Hand", "Jeder Anschlag", "Jeder Takt" };
inline constexpr const char* grid[] { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
inline constexpr const char* pattern[] { "Auf", "Ab", "Auf und ab", "Gew\xc3\xbcrfelt" };
inline constexpr const char* grainGrid[] { "Frei", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
inline constexpr const char* roomBeat[] { "Frei", "1/4", "1/2", "1 Takt", "2 Takte" };
}

enum FxP { pSlot0, pSlot1, pSlot2, pSlot3, pSlot4, pSlot5, pOn0, pOn1, pOn2, pOn3, pOn4, pOn5, pSendSrc, pSendSlot, pSendLvl, pSendHp, pBassHz,
    pRevEngine, pRev2Char, pRev2Size, pRev2Er, pRev2Mod, pRev2Lo, pRev2Hi, pRev2Shim, pRev2Freeze,
    pEchoEngine, pEcho2Age, pEcho2Diff, pEcho2Heads, pEcho2Sat,
    pDriveExt, pMbdOn, pMbdLo, pMbdMid, pMbdHi, pMbdF2, pMbdMix, pCrushMix, pCrushBits, pCrushRate, pCrushDither, pCrushClean,
    pPhMix, pPhRate, pPhDepth, pPhFb, pPhStages, pPhFreq, pPhSync, pFlMix, pFlRate, pFlDepth, pFlFb, pFlTzf, pFlManual,
    pChorusExt, pCh2Rate, pCh2Depth, pCh2Tone, pRotMix, pRotSpeed, pRotDrive, pRotBal, pRotSpread, pShMix, pShHz, pShFine, pShFb, pShStereo,
    pTrDepth, pTrRate, pTrSync, pTrMode, pTrShape, pCoMix, pCoThresh, pCoRatio, pCoAtt, pCoRel, pCoHp, pCoMakeup,
    pPrDepth, pPrTime, pPrUp, pPrDn, pPrLo, pPrMid, pPrHi, pTsOn, pTsAtt, pTsSus, pTsSpeed,
    pEqOn, pEq1Hz, pEq1Db, pEq2Hz, pEq2Db, pEq2Q, pEq3Hz, pEq3Db, pEq3Q, pEq4Hz, pEq4Db,
    pBoMix, pBoDecay, pBoMorph, pBoAuto, pBoTune, pBoDiff, pChMix, pChDecay, pChSymp, pChStiff, pChHold,
    pMeMix, pMeMode, pMeSync, pMeFb, pMeSpread, pMeOct, pHall2Presets,
    // second round (docs/Effekte-2-Plan.md section 7)
    pSpMix, pSpMode, pSpAmt, pSpTilt, pSpFb, pSpFreeze, pSpWhen, pSpTime, pSpSync, pSpSteps, pSpPattern,
    pGrMix, pGrSize, pGrDens, pGrPitch, pGrSpray, pGrRev, pGrFb, pGrOct, pGrSync, pEcho2Pitch,
    pCvMix, pCvLen, pCvPre, pCvTone, pCvTune, pCvRev, pCvSync, kNumFxParams };

#define WTS_L(n) fxn::n, (int) std::size (fxn::n)
inline constexpr FxParamDef kFxParams[] = {
    { "fx_slot0", "FX Slot 1", FxKind::choice, 0, 0, fxDrive, kFxModuleNames, kNumFxModules, kFxSlotList }, { "fx_slot1", "FX Slot 2", FxKind::choice, 0, 0, fxEcho, kFxModuleNames, kNumFxModules, kFxSlotList },
    { "fx_slot2", "FX Slot 3", FxKind::choice, 0, 0, fxSpace, kFxModuleNames, kNumFxModules, kFxSlotList }, { "fx_slot3", "FX Slot 4", FxKind::choice, 0, 0, fxHall, kFxModuleNames, kNumFxModules, kFxSlotList },
    { "fx_slot4", "FX Slot 5", FxKind::choice, 0, 0, fxOff, kFxModuleNames, kNumFxModules, kFxSlotList }, { "fx_slot5", "FX Slot 6", FxKind::choice, 0, 0, fxOff, kFxModuleNames, kNumFxModules, kFxSlotList },
    { "fx_on0", "FX Slot 1 On", FxKind::toggle, 0, 1, 1 }, { "fx_on1", "FX Slot 2 On", FxKind::toggle, 0, 1, 1 }, { "fx_on2", "FX Slot 3 On", FxKind::toggle, 0, 1, 1 },
    { "fx_on3", "FX Slot 4 On", FxKind::toggle, 0, 1, 1 }, { "fx_on4", "FX Slot 5 On", FxKind::toggle, 0, 1, 1 }, { "fx_on5", "FX Slot 6 On", FxKind::toggle, 0, 1, 1 },
    { "fx_send_src", "FX Send Source", FxKind::choice, 0, 0, 0, WTS_L (src), 3 }, { "fx_send_slot", "FX Send Effect", FxKind::choice, 0, 0, 0, kFxSendNames, (int) std::size (kFxSendNames), kFxSendList },
    { "fx_send_lvl", "FX Send Level", FxKind::linear, 0, 1, 0 }, { "fx_send_hp", "FX Send Highpass (Hz)", FxKind::logarithmic, 60, 400, 150 }, { "fx_bass_hz", "FX Bass Mono (Hz)", FxKind::logarithmic, 60, 250, 150 },
    { "rev_engine", "Reverb Engine", FxKind::choice, 0, 0, 0, WTS_L (engine), 2 }, { "rev2_char", "Hall 2 Character", FxKind::choice, 0, 0, 2, WTS_L (chars), kFxModeList },
    { "rev2_size", "Hall 2 Size", FxKind::logarithmic, 0.35f, 1.8f, 1 }, { "rev2_er", "Hall 2 Early Reflections", FxKind::linear, 0, 1, 0.45f }, { "rev2_mod", "Hall 2 Movement", FxKind::linear, 0, 1, 0.35f },
    { "rev2_lo_rt", "Hall 2 Bass Time", FxKind::linear, 0.3f, 2, 1.1f }, { "rev2_hi_hz", "Hall 2 Damping (Hz)", FxKind::logarithmic, 1000, 12000, 4000 }, { "rev2_shim", "Hall 2 Shimmer", FxKind::linear, 0, 1, 0 }, { "rev2_freeze", "Hall 2 Freeze", FxKind::toggle, 0, 1, 0 },
    { "echo_engine", "Echo Engine", FxKind::choice, 0, 0, 0, WTS_L (echo), kFxModeList }, { "echo2_age", "Echo 2 Age", FxKind::quadratic, 0, 1, 0 }, { "echo2_diff", "Echo 2 Diffusion", FxKind::linear, 0, 1, 0 },
    { "echo2_heads", "Echo 2 Heads", FxKind::choice, 0, 0, 0, WTS_L (heads), 4 }, { "echo2_sat", "Echo 2 Saturation", FxKind::linear, 0, 1, 0.25f },
    { "drive_ext", "Drive Character", FxKind::choice, 0, 0, 0, WTS_L (drive), kFxModeList }, { "mbd_on", "Multiband Drive On", FxKind::toggle, 0, 1, 0 }, { "mbd_lo_drv", "Multiband Drive Low", FxKind::linear, 0, 1, 0 },
    { "mbd_mid_drv", "Multiband Drive Mid", FxKind::linear, 0, 1, 0.35f }, { "mbd_hi_drv", "Multiband Drive High", FxKind::linear, 0, 1, 0.25f }, { "mbd_f2", "Multiband Drive Split (Hz)", FxKind::logarithmic, 800, 6000, 2500 }, { "mbd_mix", "Multiband Drive Mix", FxKind::linear, 0, 1, 0 },
    { "crush_mix", "Crusher Mix", FxKind::linear, 0, 1, 0 }, { "crush_bits", "Crusher Bits", FxKind::logarithmic, 2, 16, 16 }, { "crush_rate", "Crusher Rate (Hz)", FxKind::logarithmic, 500, 48000, 48000 }, { "crush_dither", "Crusher Dither", FxKind::linear, 0, 1, 0.3f }, { "crush_bass_clean", "Crusher Clean Bass", FxKind::toggle, 0, 1, 1 },
    { "phaser_mix", "Phaser Mix", FxKind::linear, 0, 1, 0 }, { "phaser_rate", "Phaser Rate (Hz)", FxKind::logarithmic, 0.05f, 8, 0.4f }, { "phaser_depth", "Phaser Depth", FxKind::linear, 0, 1, 0.7f }, { "phaser_fb", "Phaser Feedback", FxKind::linear, -0.9f, 0.9f, 0.5f },
    { "phaser_stages", "Phaser Stages", FxKind::choice, 0, 0, 0, WTS_L (stages), 2 }, { "phaser_freq", "Phaser Frequency (Hz)", FxKind::logarithmic, 150, 4000, 900 }, { "phaser_sync", "Phaser Sync", FxKind::choice, 0, 0, 0, WTS_L (lfoSync), 11 },
    { "flang_mix", "Flanger Mix", FxKind::linear, 0, 1, 0 }, { "flang_rate", "Flanger Rate (Hz)", FxKind::logarithmic, 0.05f, 6, 0.25f }, { "flang_depth", "Flanger Depth", FxKind::linear, 0, 1, 0.6f }, { "flang_fb", "Flanger Feedback", FxKind::linear, -0.9f, 0.9f, 0.4f },
    { "flang_tzf", "Flanger Through Zero", FxKind::toggle, 0, 1, 0 }, { "flang_manual", "Flanger Delay (ms)", FxKind::logarithmic, 0.2f, 6, 1.5f },
    { "chorus_ext", "Chorus Character", FxKind::choice, 0, 0, 0, WTS_L (chorus), kFxModeList }, { "chorus2_rate", "Chorus 2 Rate (Hz)", FxKind::logarithmic, 0.1f, 5, 0.6f }, { "chorus2_depth", "Chorus 2 Depth", FxKind::linear, 0, 1, 0.5f }, { "chorus2_tone", "Chorus 2 Tone (Hz)", FxKind::logarithmic, 1500, 16000, 8000 },
    { "rotor_mix", "Rotor Mix", FxKind::linear, 0, 1, 0 }, { "rotor_speed", "Rotor Speed", FxKind::choice, 0, 0, 0, WTS_L (rotor), 3 }, { "rotor_drive", "Rotor Drive", FxKind::linear, 0, 1, 0.2f }, { "rotor_bal", "Rotor Horn/Drum", FxKind::linear, 0, 1, 0.55f }, { "rotor_spread", "Rotor Spread", FxKind::linear, 0, 1, 0.8f },
    { "fshift_mix", "Freq Shift Mix", FxKind::linear, 0, 1, 0 }, { "fshift_hz", "Freq Shift (Hz)", FxKind::cubic, -500, 500, 0 }, { "fshift_fine", "Freq Shift Fine (Hz)", FxKind::linear, -10, 10, 0 }, { "fshift_fb", "Freq Shift Feedback", FxKind::linear, -0.85f, 0.85f, 0 }, { "fshift_stereo", "Freq Shift Stereo", FxKind::toggle, 0, 1, 1 },
    { "trem_depth", "Tremolo Depth", FxKind::linear, 0, 1, 0 }, { "trem_rate", "Tremolo Rate (Hz)", FxKind::logarithmic, 0.1f, 20, 4 }, { "trem_sync", "Tremolo Sync", FxKind::choice, 0, 0, 0, WTS_L (lfoSync), 11 }, { "trem_mode", "Tremolo Mode", FxKind::choice, 0, 0, 0, WTS_L (trem), 3 }, { "trem_shape", "Tremolo Shape", FxKind::linear, 0, 1, 0 },
    { "comp_mix", "Comp Mix", FxKind::linear, 0, 1, 0 }, { "comp_thresh", "Comp Threshold (dB)", FxKind::linear, -48, 0, -16 }, { "comp_ratio", "Comp Ratio", FxKind::logarithmic, 1, 20, 4 }, { "comp_att", "Comp Attack (ms)", FxKind::logarithmic, 0.5f, 100, 10 }, { "comp_rel", "Comp Release (ms)", FxKind::logarithmic, 20, 1000, 120 },
    { "comp_sc_hp", "Comp Sidechain HP (Hz)", FxKind::logarithmic, 20, 300, 120 }, { "comp_makeup", "Comp Makeup (dB)", FxKind::linear, -6, 18, 0 },
    { "mbc_depth", "Press Depth", FxKind::linear, 0, 1, 0 }, { "mbc_time", "Press Time", FxKind::logarithmic, 0.25f, 4, 1 }, { "mbc_up", "Press Up", FxKind::linear, 0, 1, 0.6f }, { "mbc_dn", "Press Down", FxKind::linear, 0, 1, 0.6f },
    { "mbc_lo_gain", "Press Low (dB)", FxKind::linear, -12, 12, 0 }, { "mbc_mid_gain", "Press Mid (dB)", FxKind::linear, -12, 12, 0 }, { "mbc_hi_gain", "Press High (dB)", FxKind::linear, -12, 12, 0 },
    { "trans_on", "Transient On", FxKind::toggle, 0, 1, 0 }, { "trans_att", "Transient Attack (%)", FxKind::linear, -100, 100, 0 }, { "trans_sus", "Transient Sustain (%)", FxKind::linear, -100, 100, 0 }, { "trans_speed", "Transient Speed", FxKind::logarithmic, 0.5f, 2, 1 },
    { "eq_on", "EQ On", FxKind::toggle, 0, 1, 0 }, { "eq_b1_hz", "EQ 1 Freq (Hz)", FxKind::logarithmic, 30, 400, 100 }, { "eq_b1_db", "EQ 1 Gain (dB)", FxKind::linear, -15, 15, 0 },
    { "eq_b2_hz", "EQ 2 Freq (Hz)", FxKind::logarithmic, 150, 2000, 500 }, { "eq_b2_db", "EQ 2 Gain (dB)", FxKind::linear, -15, 15, 0 }, { "eq_b2_q", "EQ 2 Q", FxKind::logarithmic, 0.4f, 8, 1 },
    { "eq_b3_hz", "EQ 3 Freq (Hz)", FxKind::logarithmic, 800, 8000, 2500 }, { "eq_b3_db", "EQ 3 Gain (dB)", FxKind::linear, -15, 15, 0 }, { "eq_b3_q", "EQ 3 Q", FxKind::logarithmic, 0.4f, 8, 1 },
    { "eq_b4_hz", "EQ 4 Freq (Hz)", FxKind::logarithmic, 2000, 16000, 8000 }, { "eq_b4_db", "EQ 4 Gain (dB)", FxKind::linear, -15, 15, 0 },
    { "body_mix", "Body Mix", FxKind::linear, 0, 1, 0 }, { "body_decay", "Body Decay (s)", FxKind::logarithmic, 0.15f, 6, 1.2f }, { "body_morph", "Body A>B", FxKind::linear, 0, 1, 0 }, { "body_auto_morph", "Body Drift", FxKind::linear, -1, 1, 0.5f }, { "body_tune", "Body Tune (st)", FxKind::linear, -24, 24, 0 }, { "body_diffuse", "Body Diffusion", FxKind::linear, 0, 1, 0.45f },
    { "chord_mix", "Chord Reverb Mix", FxKind::linear, 0, 1, 0 }, { "chord_decay", "Chord Reverb Decay (s)", FxKind::logarithmic, 0.3f, 8, 2.2f }, { "chord_symp", "Chord Reverb Strings", FxKind::linear, 0, 1, 0.6f }, { "chord_stiff", "Chord Reverb Stiffness", FxKind::linear, 0, 1, 0.2f }, { "chord_hold", "Chord Reverb Hold", FxKind::toggle, 0, 1, 0 },
    { "mecho_mix", "Melody Echo Mix", FxKind::linear, 0, 1, 0 }, { "mecho_mode", "Melody Echo Mode", FxKind::choice, 0, 0, 0, WTS_L (mode), kFxModeList }, { "mecho_sync", "Melody Echo Time", FxKind::choice, 0, 0, 3, WTS_L (echoSync), 9 }, { "mecho_fb", "Melody Echo Repeat", FxKind::linear, 0, 0.85f, 0.45f },
    { "mecho_spread", "Melody Echo Spread", FxKind::linear, 0, 1, 0.65f }, { "mecho_oct", "Melody Echo Octaves", FxKind::choice, 0, 0, 0, WTS_L (oct), 3 },
    { "fx_hall2_presets", "Factory Presets With Hall 2", FxKind::toggle, 0, 1, 0 },
    { "specfx_mix", "Spectral Mix", FxKind::linear, 0, 1, 0 }, { "specfx_mode", "Spectral Mode", FxKind::choice, 0, 0, 0, WTS_L (spectral), kFxModeList }, { "specfx_amt", "Spectral Life", FxKind::linear, 0, 1, 0.35f }, { "specfx_tilt", "Spectral Noise/Tone", FxKind::linear, -1, 1, 0 }, { "specfx_fb", "Spectral Feedback", FxKind::linear, 0, 0.85f, 0.55f },
    { "specfx_freeze", "Spectral Freeze", FxKind::toggle, 0, 1, 0 }, { "specfx_when", "Spectral Freeze When", FxKind::choice, 0, 0, 2, WTS_L (when), kFxModeList }, { "specfx_time", "Spectral Time (s)", FxKind::logarithmic, 0.2f, 12, 2 }, { "specfx_sync", "Spectral Step", FxKind::choice, 0, 0, 2, WTS_L (grid), kFxModeList },
    { "specfx_steps", "Spectral Steps", FxKind::whole, 3, 16, 8 }, { "specfx_pattern", "Spectral Pattern", FxKind::choice, 0, 0, 2, WTS_L (pattern), kFxModeList },
    { "gran_mix", "Grains Mix", FxKind::linear, 0, 1, 0 }, { "gran_size", "Grains Size (ms)", FxKind::logarithmic, 20, 400, 110 }, { "gran_dens", "Grains Density (Hz)", FxKind::logarithmic, 4, 40, 14 }, { "gran_pitch", "Grains Pitch (st)", FxKind::whole, -12, 12, 0 }, { "gran_spray", "Grains Spray", FxKind::linear, 0, 1, 0.35f },
    { "gran_rev", "Grains Reverse", FxKind::linear, 0, 1, 0.2f }, { "gran_fb", "Grains Feedback", FxKind::linear, 0, 0.75f, 0.2f }, { "gran_oct", "Grains Octave", FxKind::linear, 0, 1, 0 }, { "gran_sync", "Grains Sync", FxKind::choice, 0, 0, 0, WTS_L (grainGrid), kFxModeList },
    { "echo2_pitch", "Echo 2 Pitch (st)", FxKind::whole, -12, 12, 12 },
    { "conv_mix", "Room Mix", FxKind::linear, 0, 1, 0 }, { "conv_len", "Room Length (s)", FxKind::logarithmic, 0.2f, 6, 2.5f }, { "conv_pre", "Room Pre-Delay (ms)", FxKind::quadratic, 0, 250, 0 }, { "conv_tone", "Room Tone", FxKind::linear, -1, 1, 0 }, { "conv_tune", "Room Tune (st)", FxKind::whole, -12, 12, 0 },
    { "conv_rev", "Room Reverse", FxKind::toggle, 0, 1, 0 }, { "conv_sync", "Room Length In Time", FxKind::choice, 0, 0, 0, WTS_L (roomBeat), kFxModeList } };
#undef WTS_L
static_assert ((int) std::size (kFxParams) == kNumFxParams, "enum FxP and kFxParams must have the same order and length");

// 0..1 -> value and back
inline float fxFromNorm (const FxParamDef& d, float n) noexcept
{
    n = std::min (1.0f, std::max (0.0f, n));
    switch (d.kind)
    {
        case FxKind::logarithmic: return n <= 0.0f ? d.lo : n >= 1.0f ? d.hi : d.lo * std::pow (d.hi / d.lo, n);
        case FxKind::quadratic:   return d.lo + (d.hi - d.lo) * n * n;
        case FxKind::cubic:       { const float x = 2.0f * n - 1.0f; return d.hi * x * x * x; }                  // symmetrical around 0, fine in the middle
        case FxKind::whole:       return std::floor (d.lo + (d.hi - d.lo) * n + 0.5f);
        case FxKind::ratio:       { const float x = n <= 0.0f ? d.lo : n >= 1.0f ? d.hi : d.lo * std::pow (d.hi / d.lo, n), k = std::floor (x + 0.5f); return k >= 1.0f && std::abs (x - k) < 0.03f * k ? k : x; }
        default:                  return d.lo + (d.hi - d.lo) * n;
    }
}
inline float fxToNorm (const FxParamDef& d, float v) noexcept
{
    v = std::min (d.hi, std::max (d.lo, v));
    switch (d.kind)
    {
        case FxKind::ratio:
        case FxKind::logarithmic: return std::log (v / d.lo) / std::log (d.hi / d.lo);
        case FxKind::quadratic:   return std::sqrt (std::max (0.0f, (v - d.lo) / (d.hi - d.lo)));
        case FxKind::cubic:       return 0.5f + 0.5f * std::cbrt (v / d.hi);
        default:                  return (v - d.lo) / (d.hi - d.lo);
    }
}

// Matrix targets inside the effects, in the order of the buffers the engine fills. 64 to 78, 86 and 87 belong to the voice, the rest up to 127 are spare entries of the list.
enum FxMod { fmSize, fmShim, fmAge, fmCrushRate, fmCrushBits, fmPhaserFreq, fmFlangDepth, fmRotor, fmShift, fmTrem, fmBodyMorph, fmChord, fmEchoPitch, fmGrainDens, fmSpectral, fmGrainSize, fmRoom,
             fmFilterHz, fmFilterVar, fmWayA, fmWayB, fmDrive2, fmSplit, fmShTime, fmShBlur, kNumFxMod };
inline constexpr int kNumOldFxMod = fmFilterHz, kFirstNewGlobal = 79, kLastNewGlobal = 84;      // those behind the first 17 came with Hybrid 3
inline constexpr int kFxModTarget[kNumFxMod] = { 47, 48, 49, 51, 52, 53, 54, 55, 56, 57, 59, 60, 50, 58, 61, 62, 63, 79, 80, 81, 82, 83, 84, 99, 100 };
inline constexpr const char* kFxModNames[kNumFxMod] = { "Hall 2 Gr\xc3\xb6\xc3\x9f" "e", "Hall 2 Shimmer", "Echo 2 Alter", "Crusher Rate", "Crusher Bits", "Phaser Mitte", "Flanger Tiefe", "Rotor Tempo", "Frequenzversatz", "Tremolo Tiefe", "K\xc3\xb6rper A wird B", "Akkordhall", "Echo-Tonh\xc3\xb6he", "K\xc3\xb6rner-Dichte", "Spektral-St\xc3\xa4rke", "K\xc3\xb6rner-Gr\xc3\xb6\xc3\x9f" "e", "Eigener Raum Anteil",
    "Filter-Effekt Ecke", "Filter-Effekt Var", "Weg A", "Weg B", "Zerre 2", "Trennfrequenz", "Shift Zeit", "Shift Unsch\xc3\xa4rfe" };

// Which module stands on which place, after the rules for double and impossible entries: the first place counts, a module in the send way is silent in the row.
// way: 0 main, 1 way A, 2 way B; band: what the place works on (Source/WayParams.h). The melody echo stays in the main way, wherever it is put: its notes come from the engine.
// thru: a module of kind fxWetAlone on way A or B uses its own mix there, as in the main way, instead of giving its wet signal alone.
constexpr bool fxWetAlone (int module) noexcept { return module == fxEcho || module == fxHall || module == fxRoom || module == fxSpectral || module == fxGranular || module == fxBody || module == fxChord; }
struct FxRouting
{
    int slot[kFxSlots] {}, way[kFxSlots] {}, band[kFxSlots] {}, sendSrc = 0, send = fxOff; bool thru[kFxSlots] {};
    bool operator== (const FxRouting& o) const noexcept { return std::equal (slot, slot + kFxSlots, o.slot) && std::equal (way, way + kFxSlots, o.way) && std::equal (band, band + kFxSlots, o.band) && std::equal (thru, thru + kFxSlots, o.thru) && sendSrc == o.sendSrc && send == o.send; }
    bool operator!= (const FxRouting& o) const noexcept { return ! (*this == o); }
    int placeOf (int module) const noexcept { for (int k = 0; k < kFxSlots; ++k) if (slot[k] == module) return k; return -1; }
    bool uses (int module) const noexcept { return module != fxOff && (send == module || placeOf (module) >= 0); }
    int wayOf (int module) const noexcept { const int k = placeOf (module); return k < 0 ? 0 : way[k]; }
    int bandOf (int module) const noexcept { const int k = placeOf (module); return k < 0 ? 0 : band[k]; }
    bool thruOf (int module) const noexcept { const int k = placeOf (module); return k >= 0 && thru[k]; }
    static FxRouting from (const int* wanted, int sendSource, int sendEntry, const int* ways = nullptr, const int* bands = nullptr, const bool* thrus = nullptr) noexcept
    {
        FxRouting r; r.sendSrc = sendSource; r.send = sendSource > 0 ? fxSendModule (sendEntry) : fxOff; if (r.send == fxOff) r.sendSrc = 0;
        for (int k = 0; k < kFxSlots; ++k)
        {
            const int m = wanted[k]; bool free = fxModuleExists (m) && m != r.send;
            for (int j = 0; j < k && free; ++j) free = r.slot[j] != m;
            r.slot[k] = free ? m : fxOff;
            r.way[k] = free && ways != nullptr && m != fxMelody && ways[k] > 0 && ways[k] < 3 ? ways[k] : 0;      // of an empty place it does not matter
            r.band[k] = free && bands != nullptr && m != fxMelody && bands[k] > 0 && bands[k] < 5 ? bands[k] : 0;      // the melody echo adds its voices and leaves the rest alone
            r.thru[k] = thrus != nullptr && thrus[k] && r.way[k] > 0 && fxWetAlone (m);      // elsewhere the switch does nothing
        }
        return r;
    }
};
}
