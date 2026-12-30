#!/usr/bin/env python3
"""Generates Source/FactoryPresets.cpp (Paket 4). Usage: python3 Tools/gen_presets.py [Tools/preset_trim.txt]
Presets list only parameters that differ from the parameter default (setCurrentProgram resets everything else, except gen_*).
`master` is -6 dB for every preset; the level of the preset is `out_trim` from Tools/preset_trim.txt (Tools/calc_trims.py, CLAUDE.md section 32).  Names: prefix + words, no brand names."""
import sys, re, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATS = ["Init", "808/Sub", "Saw/Dirty", "Reese", "Acid", "Echo/Dub", "Sequenced", "Pluck/Perc", "Showcase", "Lead", "Pad/Spacey", "Arp/Keys/FX", "Kern", "Archiv", "Werkklang", "Welle 3", "Welle 4", "Welle 5", "Welle 6", "Welle 7", "Welle 8", "Welle 9"]
presets = []   # (name, category index, dict)

# parameter conventions: choice/bool values are indices; unison is the index (0 = 1 voice ... 6 = 7 voices); times in seconds
def mk(cat, name, base, **kw):
    d = dict(base); d.update(kw)
    presets.append((name, cat, d))

def macros(grit=True, motion=True, wheel=True, **kw):
    """Slots: Grit -> dist drive + warp, Motion -> wt position + cutoff, mod wheel -> cutoff (only opens). Source/target indices: see SynthEngine.h"""
    d = {}
    k = 1
    def slot(src, dst, amt):
        nonlocal k
        d[f"m{k}_src"] = src; d[f"m{k}_dst"] = dst; d[f"m{k}_amt"] = amt; k += 1
    if grit: slot(9, 10, kw.get("gd", 0.5)); slot(9, 3, kw.get("gw", 0.3))
    if motion: slot(10, 2, kw.get("mw", 0.3)); slot(10, 7, kw.get("mc", 0.25))
    if wheel: slot(8, 7, kw.get("wc", 0.4))
    return d


# ---------------------------------------------------------------- single source for the three measured programs
# Source/Presets.h is the one place where "Fat Saw Bass" / "Echo Bass" / "Sub 808" are defined (the measurement bench uses them).
# The factory bases SAW and B808 are derived from those rows, so both sets can never drift apart again (Neon review 1.A.1).
def legacy(name):
    txt = open(os.path.join(ROOT, "Source", "Presets.h")).read()
    m = re.search(r'\{\s*"' + re.escape(name) + r'"\s*,(.*?)\}\s*,?\s*(?=\n\s*(?://|\{|\}))', txt, re.S)
    body = m.group(1)
    body = re.sub(r'//[^\n]*', '', body)
    groups = re.findall(r'\{([^{}]*)\}', body)
    amp = [float(x.strip().rstrip('f')) for x in groups[0].split(',')]
    flt = [float(x.strip().rstrip('f')) for x in groups[1].split(',')]
    rest = re.sub(r'\{[^{}]*\}', '', body).replace('}', '')
    v = [float(x.strip().rstrip('f')) for x in rest.replace('\n', ' ').split(',') if x.strip()]
    keys = ["master","wt_pos","filter_mode","cutoff","resonance","flt_env_amt","drive","drive_mode","unison","detune","echo_mix","echo_sync","echo_fb","echo_lp","echo_hp",
            "voice_mode","glide","sub_level","sub_wave","sub_oct","sub_bypass","spread","pitch_env_amt","pitch_env_ms","tone"]
    d = dict(zip(keys, v))
    assert len(v) == len(keys), (name, len(v))
    for k, a in zip("ads r".replace(" ", ""), amp): d["amp_" + k] = a
    for k, a in zip("ads r".replace(" ", ""), flt): d["flt_" + k] = a
    del d["master"]
    for k in ("filter_mode","echo_mix","echo_sync","echo_fb","echo_lp","echo_hp"): d.pop(k)
    for k in ("drive_mode","unison","voice_mode","sub_wave","sub_oct","sub_bypass"): d[k] = int(d[k])
    d["limiter"] = 1
    return d

# --------------------------------------------------------------------------------------- bases
INIT = dict(wt_pos=0.667, cutoff=9000, resonance=0.1, flt_env_amt=0.0, amp_a=0.003, amp_d=0.3, amp_s=1.0, amp_r=0.15, flt_a=0.001, flt_d=0.3, flt_s=0.5, flt_r=0.2, limiter=1)
B808 = dict(legacy("Sub 808"), dist_bias=0.5, dist_comp=0.75, xover_hz=150)   # measured program 2 (Presets.h)
SUB = dict(wt_pos=0.0, cutoff=260, resonance=0.0, flt_env_amt=0.0, sub_level=0.8, sub_wave=0, sub_oct=2, sub_bypass=1, amp_a=0.004, amp_d=0.6, amp_s=0.85, amp_r=0.25, voice_mode=1, glide=0.03, limiter=1)
SAW = dict(legacy("Fat Saw Bass"), fund_remove=1, xover_dry=1, dist_comp=0.75)   # measured program 0 (Presets.h)
RES = dict(wt_pos=0.667, cutoff=380, resonance=0.35, flt_env_amt=0.0, unison=2, detune=22, spread=0.5, drift_cents=3.0, voice_mode=1, glide=0.03, sub_level=0.6, sub_wave=0, sub_oct=0, sub_bypass=1,
           xover_dry=1, drive=0.15, dist_comp=0.75, tone=7000, amp_a=0.01, amp_d=0.4, amp_s=0.9, amp_r=0.3, flt_a=0.001, flt_d=0.3, flt_s=0.5, flt_r=0.3,
           lfo_dest=1, lfo_shape=0, lfo_rate=0.4, lfo_depth=0.35, limiter=1, fund_remove=1)
ACD = dict(wt_pos=0.667, cutoff=300, resonance=0.72, flt_env_amt=3.2, voice_mode=2, glide=0.06, accent=0.6, drive=0.2, dist_comp=0.75, tone=8000, sub_level=0.0,
           amp_a=0.002, amp_d=0.35, amp_s=0.6, amp_r=0.08, flt_a=0.001, flt_d=0.22, flt_s=0.0, flt_r=0.12, limiter=1)
ECH = dict(wt_pos=0.55, cutoff=520, resonance=0.35, flt_env_amt=2.5, drive=0.2, unison=1, detune=7, echo_mix=0.2, echo_sync=3, echo_fb=0.38, echo_lp=2600, echo_hp=250, echo_duck=8,
           sub_level=0.5, sub_wave=0, sub_oct=0, sub_bypass=1, amp_a=0.005, amp_d=0.5, amp_s=0.6, amp_r=0.4, flt_a=0.002, flt_d=0.35, flt_s=0.3, flt_r=0.3, limiter=1, dist_comp=0.75)
SEQ = dict(wt_pos=0.667, cutoff=450, resonance=0.4, flt_env_amt=2.8, drive=0.25, unison=1, detune=9, spread=0.4, voice_mode=2, glide=0.04, sub_level=0.6, sub_wave=0, sub_oct=0, sub_bypass=1,
           xover_dry=1, dist_comp=0.75, tone=7000, accent=0.4, amp_a=0.003, amp_d=0.25, amp_s=0.55, amp_r=0.1, flt_a=0.001, flt_d=0.2, flt_s=0.1, flt_r=0.15, gen_build=0.7, limiter=1, fund_remove=1)
PLK = dict(wt_pos=0.667, cutoff=1500, resonance=0.25, drive=0.5, drive_mode=0, tone=6000, flt_env_amt=3.0, amp_a=0.001, amp_d=0.22, amp_s=0.0, amp_r=0.12, flt_a=0.001, flt_d=0.15, flt_s=0.0, flt_r=0.1, sub_level=0.3, sub_oct=0, sub_bypass=1, limiter=1)

# --------------------------------------------------------------------------------------- Init (5)
mk(0, "INIT Saw", INIT)
mk(0, "INIT Sine", INIT, wt_pos=0.0, cutoff=12000, resonance=0.0)
mk(0, "INIT Square", INIT, wt_pos=1.0, cutoff=7000)
mk(0, "INIT Triangle", INIT, wt_pos=0.333, cutoff=10000, resonance=0.0)
mk(0, "INIT Table", INIT, wt_table=1, wt_pos=0.5, cutoff=11000, resonance=0.05)

# --------------------------------------------------------------------------------------- 808 / Sub (15)
mk(1, "808 Classic", B808)
mk(1, "808 Long", B808, amp_d=3.6, amp_r=0.9, pitch_env_amt=9, pitch_env_ms=55)
mk(1, "808 Short Punch", B808, amp_d=0.55, amp_r=0.2, pitch_env_amt=14, pitch_env_ms=28, click_level=0.15, click_ms=7)
mk(1, "808 Dirty", B808, drive=0.85, drive_mode=1, dist_bias=0.7, tone=5000, cutoff=420, dist_comp=0.8)
mk(1, "808 Glide", B808, glide=0.16, amp_d=2.8, pitch_env_amt=6, pitch_env_ms=60)
mk(1, "808 Fold", B808, drive=0.6, drive_mode=2, dist_bias=0.3, dist_comp=0.85, cutoff=350)
mk(1, "808 Click", B808, click_level=0.4, click_ms=9, click_color=1, pitch_env_amt=16, pitch_env_ms=32, amp_d=1.6)
mk(1, "808 Boom", B808, sub_oct=0, amp_d=3.0, pitch_env_amt=18, pitch_env_ms=70, cutoff=260, drive=0.4, amp_r=0.7)
mk(1, "SUB Pure", SUB, drive=0.0)
mk(1, "SUB Round", SUB, wt_pos=0.333, sub_level=0.6, cutoff=260, drive=0.1, drive_mode=0, sub_bypass=0, dist_comp=0.8)
mk(1, "SUB Square", SUB, sub_wave=1, sub_level=0.7, cutoff=260)
mk(1, "SUB Deep", SUB, sub_oct=0, sub_level=0.9, amp_a=0.01, amp_r=0.35)
mk(1, "SUB Warm", SUB, drive=0.3, drive_mode=0, sub_bypass=0, dist_bias=0.4, dist_comp=0.8, tone=3000)
mk(1, "SUB Pump", SUB, lfo_dest=1, lfo_sync=3, lfo_depth=0.4, lfo_shape=0, cutoff=260, wt_pos=0.333, sub_level=0.6)
mk(1, "SUB Hollow", SUB, wt_table=7, wt_pos=0.1, cutoff=260, sub_level=0.7)

# --------------------------------------------------------------------------------------- Saw / Dirty (16)
mk(2, "SAW Fat", SAW)
mk(2, "SAW Tight", SAW, unison=0, spread=0.0, detune=0, cutoff=380, flt_d=0.18)
mk(2, "SAW Wide Stack", SAW, unison=4, detune=14, spread=0.7, uni_shape=0.5, cutoff=460, flt_env_amt=2.6, chorus_mode=1, chorus_mix=0.35)
mk(2, "SAW Dirty Hard", SAW, drive=0.7, drive_mode=1, dist_bias=0.3, tone=4500, resonance=0.5, dist_comp=0.8, **macros())
mk(2, "SAW Fold Grit", SAW, drive=0.55, drive_mode=2, dist_aa=1, dist_bias=0.2, tone=5000, **macros())
mk(2, "SAW Square Growl", SAW, wt_pos=1.0, pm_depth=0.25, pm_ratio=1, cutoff=520, resonance=0.5, lfo_dest=1, lfo_sync=2, lfo_depth=0.3, **macros())
mk(2, "SAW Warp", SAW, osc_warp=0.45, cutoff=560, flt_env_amt=2.4, **macros())
mk(2, "SAW Sync Bite", SAW, sync_ratio=1.5, cutoff=620, resonance=0.45, unison=0, spread=0.0, **macros())
mk(2, "SAW Ring Edge", SAW, ring_mix=0.25, ring_ratio=2, cutoff=700, drive=0.4, **macros())
mk(2, "SAW Formant Talk", SAW, wt_table=3, wt_pos=0.4, cutoff=900, resonance=0.35, lfo_dest=3, lfo_sync=4, lfo_depth=0.5, **macros())
mk(2, "SAW Neuro Bite", SAW, wt_table=29, wt_pos=0.5, drive=0.45, drive_mode=1, f2_type=1, f2_cutoff=900, f2_res=0.55, f2_drive=0.3, f2_env=1.5, lfo_dest=1, lfo_sync=3, lfo_depth=0.5, **macros())
mk(2, "SAW Mono Stab", SAW, voice_mode=1, glide=0.02, amp_d=0.18, amp_s=0.2, amp_r=0.1, flt_d=0.14, flt_env_amt=3.6)
mk(2, "SAW Chorus Wide", SAW, chorus_mode=3, chorus_mix=0.45, spread=0.7, unison=3, detune=14, cutoff=480)
mk(2, "SAW Detune Beast", SAW, unison=6, detune=26, spread=0.6, uni_shape=0.6, drift_cents=2.0, cutoff=500, resonance=0.4, sub_level=0.7)
mk(2, "SAW Rasp", SAW, wt_table=28, wt_pos=0.6, cutoff=760, resonance=0.5, drive=0.4, drive_mode=1, tone=5500, **macros())
mk(2, "SAW Soft Round", SAW, drive=0.1, tone=3500, cutoff=330, resonance=0.2, flt_env_amt=2.0, wt_pos=0.6)

# --------------------------------------------------------------------------------------- Reese (12)
mk(3, "RES Classic", RES)
mk(3, "RES Deep", RES, cutoff=260, sub_level=0.7, detune=18, lfo_rate=0.25)
mk(3, "RES Phase", RES, lfo_sync=3, lfo_depth=0.5, lfo_shape=1, cutoff=340)
mk(3, "RES Dark Drift", RES, drift_cents=5.0, var_amt=0.6, cutoff=280, uni_rand_phase=1, detune=26)
mk(3, "RES Moving", RES, lfo_dest=0, m1_src=4, m1_dst=7, m1_amt=0.45, lfo2_rate=0.7, lfo2_shape=0, cutoff=330, **{})
mk(3, "RES Wide Chorus", RES, chorus_mode=3, chorus_mix=0.5, spread=0.75, cutoff=360)
mk(3, "RES Growl", RES, f2_type=1, f2_cutoff=500, f2_res=0.6, f2_drive=0.35, f2_env=1.0, resonance=0.5, drive=0.3, drive_mode=1, **macros())
mk(3, "RES Sub Heavy", RES, sub_level=0.85, cutoff=300, unison=1, detune=14)
mk(3, "RES Fold", RES, drive=0.45, drive_mode=2, dist_aa=1, tone=4500, cutoff=420, **macros())
mk(3, "RES Hollow", RES, wt_table=8, wt_pos=0.3, cutoff=520, unison=2, detune=20)
mk(3, "RES Neuro Formant", RES, wt_table=4, wt_pos=0.5, cutoff=700, resonance=0.45, lfo_sync=4, lfo_depth=0.5, **macros())
mk(3, "RES Slow Swell", RES, amp_a=0.12, amp_r=0.8, flt_env_amt=2.0, flt_a=0.25, flt_d=1.2, flt_s=0.4, cutoff=300, lfo_rate=0.15)

# --------------------------------------------------------------------------------------- Acid (10)
mk(4, "ACD Classic", ACD)
mk(4, "ACD Squelch", ACD, resonance=0.86, flt_env_amt=3.6, cutoff=260, accent=0.75)
mk(4, "ACD Square", ACD, wt_pos=1.0, resonance=0.68, cutoff=340)
mk(4, "ACD Slide", ACD, glide=0.12, amp_s=0.8, amp_d=0.5)
mk(4, "ACD Ladder", ACD, f2_type=1, f2_cutoff=500, f2_res=0.5, f2_drive=0.4, f2_env=2.4, f2_accmem=0.6, cutoff=3000, resonance=0.1, flt_env_amt=0.0, accent=0.5, drive=0.4)
mk(4, "ACD Sallen", ACD, f2_type=2, f2_cutoff=380, f2_res=0.65, f2_env=2.2, f2_key=0.4, cutoff=3500, resonance=0.1, flt_env_amt=0.0)
mk(4, "ACD Dirty", ACD, drive=0.6, drive_mode=1, dist_bias=0.2, tone=4500, dist_comp=0.8, resonance=0.65)
mk(4, "ACD Deep", ACD, cutoff=190, resonance=0.6, flt_env_amt=3.0, sub_level=0.5, sub_oct=0, sub_bypass=1)
mk(4, "ACD Rubber", ACD, mod_env_pitch=3.0, menv_a=1.0, menv_d=90, flt_d=0.3, resonance=0.7)
mk(4, "ACD Bite", ACD, osc_warp=0.3, resonance=0.78, flt_d=0.16, accent=0.85, mod_vel_cut=1.2)

# --------------------------------------------------------------------------------------- Echo / Dub (9)
mk(5, "ECH Dub Roller", ECH)
mk(5, "ECH Tape Slap", ECH, echo_sync=1, echo_fb=0.3, echo_mix=0.18, echo_lp=3200)
mk(5, "ECH Dotted Dub", ECH, echo_sync=3, echo_fb=0.5, echo_mix=0.22, echo_lp=2200, echo_hp=300)
mk(5, "ECH Wide Space", ECH, chorus_mode=3, chorus_mix=0.4, disp_amt=0.4, spread=0.6, unison=2, detune=11)
mk(5, "ECH Short", ECH, echo_sync=2, echo_fb=0.28, amp_d=0.3, amp_s=0.4)
mk(5, "ECH Long Tail", ECH, echo_sync=5, echo_fb=0.58, echo_mix=0.2, echo_lp=1800, echo_hp=350, amp_r=0.5)
mk(5, "ECH Sub Dub", ECH, wt_pos=0.0, cutoff=240, sub_level=0.9, sub_oct=2, sub_bypass=0, drive=0.4, dist_bias=0.5, pitch_env_amt=7, pitch_env_ms=45, voice_mode=2, glide=0.05, amp_d=1.6, amp_s=0.0, amp_r=0.5, echo_fb=0.35)
mk(5, "ECH Skank", ECH, wt_pos=1.0, cutoff=1400, flt_env_amt=2.0, amp_d=0.12, amp_s=0.0, amp_r=0.1, echo_sync=3, echo_fb=0.45, echo_mix=0.3, sub_level=0.0, fund_remove=0)
mk(5, "ECH Dark Drift", ECH, cutoff=320, drift_cents=4.0, unison=2, detune=16, echo_lp=1600, echo_fb=0.42, lfo_dest=1, lfo_rate=0.3, lfo_depth=0.3)

# --------------------------------------------------------------------------------------- Sequenced (12): profile index of the melody generator, the generator itself stays off (user starts it)
mk(6, "SEQ Peak Pulse", SEQ, gen_profile=1, wt_pos=0.667, amp_d=0.18, amp_s=0.2)
mk(6, "SEQ Detroit Long", SEQ, gen_profile=4, amp_d=0.5, amp_s=0.65, amp_r=0.2, cutoff=520)
mk(6, "SEQ Acid Run", SEQ, gen_profile=3, resonance=0.7, flt_env_amt=3.3, cutoff=280, accent=0.7, glide=0.07, unison=0, spread=0.0)
mk(6, "SEQ Hard Drone", SEQ, gen_profile=5, drive=0.55, drive_mode=1, tone=4500, cutoff=380, amp_s=0.8, dist_comp=0.8)
mk(6, "SEQ Louis Drone", SEQ, gen_profile=0, cutoff=340, amp_s=0.85, flt_env_amt=2.0, **macros())
mk(6, "SEQ Melodic", SEQ, gen_profile=2, cutoff=600, resonance=0.3, wt_table=22, wt_pos=0.4)
mk(6, "SEQ Free", SEQ, gen_profile=6, cutoff=500, chorus_mode=1, chorus_mix=0.3, **macros())
mk(6, "SEQ Rolling Offbeat", SEQ, gen_profile=1, voice_mode=1, glide=0.0, amp_d=0.12, amp_s=0.0, amp_r=0.08, flt_d=0.1, cutoff=700)
mk(6, "SEQ Deep Offbeat", SEQ, gen_profile=1, cutoff=260, sub_level=0.75, resonance=0.3, amp_d=0.2, amp_s=0.3)
mk(6, "SEQ Growl Drone", SEQ, gen_profile=0, f2_type=1, f2_cutoff=450, f2_res=0.55, f2_env=1.2, drive=0.4, drive_mode=1, **macros())
mk(6, "SEQ Auto Build", SEQ, gen_profile=4, gen_auto=1, cutoff=480, **macros())
mk(6, "SEQ Dub Long", SEQ, gen_profile=4, echo_mix=0.2, echo_sync=3, echo_fb=0.4, echo_lp=2400, echo_hp=250, echo_duck=8, amp_s=0.7)

# --------------------------------------------------------------------------------------- Pluck / Perc (7)
mk(7, "PLK Short Saw", PLK)
mk(7, "PLK Square Pluck", PLK, wt_pos=1.0, cutoff=1200, amp_d=0.3, resonance=0.3)
mk(7, "PLK PM Bell", PLK, wt_pos=0.0, pm_depth=0.45, pm_ratio=2, cutoff=6000, flt_env_amt=1.0, amp_d=0.5, resonance=0.0, sub_level=0.0)
mk(7, "PLK Mallet", PLK, wt_table=27, wt_pos=0.3, cutoff=2400, amp_d=0.35, flt_d=0.2, resonance=0.1)
mk(7, "PLK Perc Click", PLK, wt_pos=0.0, cutoff=2000, click_level=0.7, click_ms=14, click_color=1, amp_d=0.12, pitch_env_amt=10, pitch_env_ms=30, sub_level=0.5, sub_oct=2, sub_bypass=0)
mk(7, "PLK Rubber", PLK, mod_env_pitch=-7.0, menv_a=0.5, menv_d=70, cutoff=1100, resonance=0.4, amp_d=0.25)
mk(7, "PLK Pizz", PLK, wt_pos=0.333, cutoff=900, amp_d=0.16, flt_env_amt=2.5, resonance=0.15, sub_level=0.45)


# --------------------------------------------------------------------------------------- Roadmap step 5, wave 1 (appended: indices of the older presets stay put)
# Source: docs/Neon_WT-Synth_Vollwert-Ausbau_Roadmap.pdf (recipe tables; numbers are guide values, UNHEARD). Choice values are indices checked
# against createLayout(): unison idx 0 = 1 voice, sub_oct idx 2 = played pitch, f2_type 1 Ladder / 2 Sallen-Key, pm_ratio 1 = 2:1 / 2 = 3:2,
# echo_sync 3 = 3/16, 4 = 1/4, 5 = 3/8, 7 = 3/4, wt_table index = generator table + 1.  Slot sources: 2 mod env, 3 LFO1, 4 LFO2, 5 velocity, 6 key, 8 mod wheel;
# slot targets: 1 pitch, 2 WT position, 3 warp+PM, 7 cutoff, 17 PM only.  Deviation: where the recipe says "ModEnv->Warp/PM" together with
# "osc_warp=0, only pm_depth active" the PM-only target (17) is used, otherwise warp would be modulated as well.
SEED_MASTER = {}
def neon(name, master, cat=8, **kw):
    d = dict(limiter=1); d.update(kw); mk(cat, name, d); SEED_MASTER[name] = master
neon("PAD Warm Analog", -11, wt_table=1, wt_pos=0.55, cutoff=1250, resonance=0.18, flt_env_amt=1.4, f2_type=1, f2_cutoff=2000, f2_res=0.20, f2_drive=0.18, f2_key=0.6,
     unison=4, detune=14, spread=0.85, uni_shape=0.5, uni_rand_phase=1, uni_wt_spread=0.45, drift_cents=3.2, var_amt=0.45, xover_hz=80,
     amp_a=0.65, amp_d=1.2, amp_s=0.85, amp_r=2.2, flt_a=0.9, flt_d=1.6, flt_s=0.55, flt_r=2.5, chorus_mode=1, chorus_mix=0.70, disp_amt=0.30,
     lfo_rate=0.18, lfo_dest=1, lfo_depth=0.22, m1_src=4, m1_dst=2, m1_amt=0.25, lfo2_rate=0.22)
neon("LED Stack Saw", -9, wt_pos=0.667, cutoff=1800, resonance=0.22, flt_env_amt=2.4, f2_type=2, f2_cutoff=4500, f2_res=0.25, f2_drive=0.25, f2_key=0.7,
     unison=4, detune=14, spread=0.85, uni_shape=0.4, uni_rand_phase=1, drift_cents=2.0, xover_hz=120,
     amp_a=0.005, amp_d=0.25, amp_s=0.85, amp_r=0.28, flt_d=0.18, flt_s=0.35, drive=0.18, tone=11000, dist_comp=0.7, chorus_mode=1, chorus_mix=0.35,
     echo_mix=0.20, echo_sync=3, echo_fb=0.35, echo_lp=4800, echo_hp=350, mod_key_cut=0.8,
     m1_src=3, m1_dst=1, m1_amt=0.015, m1_via=8, m2_src=8, m2_dst=7, m2_amt=0.35, lfo_rate=5.4)
neon("808 Tight Punch", -6, cat=8, wt_pos=0.0, cutoff=260, resonance=0.0, flt_env_amt=0.0, sub_level=0.9, sub_oct=2, sub_bypass=0, voice_mode=2, glide=0.05,
     pitch_env_amt=10, pitch_env_ms=18, amp_a=0.002, amp_d=3.0, amp_s=0.0, amp_r=0.45, click_level=0.18, click_ms=7, click_color=1,
     drive=0.72, dist_bias=0.6, dist_comp=0.75, xover_hz=150)
neon("ARP Crisp Pluck", -7, wt_pos=0.667, cutoff=420, resonance=0.28, flt_env_amt=3.8, unison=2, detune=10, spread=0.65, uni_shape=0.5,
     click_level=0.22, click_ms=6, click_color=0, amp_a=0.001, amp_d=0.20, amp_s=0.0, amp_r=0.14, flt_a=0.001, flt_d=0.12, flt_s=0.0, flt_r=0.12,
     drive=0.15, dist_comp=0.75, echo_mix=0.28, echo_sync=3, echo_fb=0.42, echo_lp=5500, echo_hp=350, mod_vel_cut=2.0, mod_key_cut=0.5)
neon("PAD Vowel Choir", -11, wt_table=3, wt_pos=0.25, filter_mode=1, cutoff=190, resonance=0.1, flt_env_amt=0.0, f2_type=2, f2_cutoff=3400, f2_res=0.22, f2_drive=0.12,
     unison=6, detune=18, spread=0.90, uni_shape=0.55, uni_rand_phase=1, uni_wt_spread=0.30, drift_cents=4.2, var_amt=0.50, xover_hz=90,
     amp_a=0.90, amp_d=1.2, amp_s=0.90, amp_r=2.8, chorus_mode=2, chorus_mix=0.75, disp_amt=0.45, lfo_rate=0.12, lfo_dest=3, lfo_depth=0.18,
     m1_src=6, m1_dst=2, m1_amt=-1.0, m2_src=4, m2_dst=2, m2_amt=0.12, echo_mix=0.22, echo_sync=5, echo_fb=0.42, echo_lp=5200, echo_hp=350)
neon("SAW Tight Core", -11, wt_pos=0.667, cutoff=320, resonance=0.25, flt_env_amt=2.4, unison=2, detune=7, spread=0.40, uni_shape=0.5, fund_remove=1,
     sub_level=0.80, sub_oct=2, sub_bypass=1, xover_hz=250, xover_dry=1, drive=0.32, tone=5500, dist_comp=0.75,
     amp_a=0.003, amp_d=0.30, amp_s=0.82, amp_r=0.14, flt_d=0.22, flt_s=0.15)
neon("SPC Ether Halo", -12, wt_table=18, wt_pos=0.85, pm_depth=0.22, pm_ratio=1, filter_mode=1, cutoff=320, resonance=0.15, f2_type=2, f2_cutoff=5200, f2_res=0.35, f2_drive=0.15,
     unison=6, detune=12, spread=1.0, uni_shape=0.6, uni_rand_phase=1, uni_wt_spread=0.80, drift_cents=3.8, xover_hz=80,
     amp_a=1.8, amp_d=3.0, amp_s=0.78, amp_r=6.0, chorus_mode=2, chorus_mix=0.90, disp_amt=0.85,
     echo_mix=0.55, echo_sync=7, echo_fb=0.76, echo_lp=7800, echo_hp=480, m1_src=2, m1_dst=17, m1_amt=0.25, menv_a=1500, menv_d=4500, m2_src=3, m2_dst=2, m2_amt=0.25, lfo_rate=0.08)
neon("KEY Warm Tine", -9, wt_pos=0.0, pm_depth=0.28, pm_ratio=1, cutoff=2600, resonance=0.10, flt_env_amt=2.0, unison=0, drift_cents=0.8, var_amt=0.25,
     click_level=0.08, click_ms=14, click_color=1, amp_a=0.003, amp_d=2.4, amp_s=0.15, amp_r=0.55, flt_a=0.001, flt_d=0.22, flt_s=0.05,
     drive=0.16, dist_bias=0.35, dist_comp=0.8, chorus_mode=1, chorus_mix=0.45, mod_vel_cut=2.2,
     m1_src=2, m1_dst=17, m1_amt=0.35, menv_a=0.5, menv_d=140, m2_src=5, m2_dst=17, m2_amt=0.20)
neon("ACD Ladder Pulse", -9, wt_pos=0.667, cutoff=8000, resonance=0.05, flt_env_amt=0.0, f2_type=1, f2_cutoff=360, f2_res=0.50, f2_drive=0.55, f2_env=2.8, f2_key=0.5, f2_accmem=0.70,
     accent=0.75, voice_mode=2, glide=0.06, drive=0.35, dist_bias=0.25, dist_comp=0.75,
     amp_a=0.002, amp_d=0.35, amp_s=0.55, amp_r=0.08, flt_a=0.001, flt_d=0.20, flt_s=0.0)
neon("LED Mono Glide", -9, wt_pos=0.667, voice_mode=2, glide=0.09, cutoff=1100, resonance=0.42, flt_env_amt=2.6, f2_type=1, f2_cutoff=2200, f2_res=0.35, f2_drive=0.35, f2_key=0.85,
     unison=1, detune=7, spread=0.25, sub_level=0.30, sub_wave=1, sub_oct=2, sub_bypass=1, drive=0.25, dist_bias=0.35, dist_comp=0.75,
     amp_a=0.006, amp_d=0.35, amp_s=0.90, amp_r=0.22, flt_d=0.22, flt_s=0.35, lfo_rate=5.8,
     m1_src=3, m1_dst=1, m1_amt=0.018, m1_via=8, m2_src=2, m2_dst=7, m2_amt=0.2, menv_a=4, menv_d=350,
     echo_mix=0.24, echo_sync=4, echo_fb=0.42, echo_lp=3800, echo_hp=350)
neon("BEL Shimmer Chime", -10, wt_pos=0.0, pm_depth=0.50, pm_ratio=2, ring_mix=0.22, ring_ratio=1, cutoff=9500, resonance=0.0, flt_env_amt=0.8,
     unison=1, detune=4, spread=0.50, click_level=0.14, click_ms=7, amp_a=0.001, amp_d=3.2, amp_s=0.0, amp_r=1.8, flt_d=0.8, flt_s=0.2, disp_amt=0.50,
     echo_mix=0.30, echo_sync=4, echo_fb=0.48, echo_lp=10000, echo_hp=600, m1_src=2, m1_dst=17, m1_amt=0.30, menv_d=650)
neon("RES Dark Drift Fold", -8, wt_table=28, wt_pos=0.45, cutoff=420, resonance=0.25, f2_type=1, f2_cutoff=600, f2_res=0.52, f2_drive=0.4, f2_env=1.2,
     unison=2, detune=22, spread=0.55, drift_cents=4.5, fund_remove=1, sub_level=0.8, sub_oct=2, sub_bypass=1, xover_dry=1,
     drive=0.45, drive_mode=2, dist_aa=1, dist_bias=0.25, tone=4500, dist_comp=0.8, m1_src=4, m1_dst=7, m1_amt=0.4, voice_mode=1)
# variants (Neon roadmap rows "808 Classic Allround", "SAW Wide Stack"; 808 long tail and the 250 Hz side split from the DSP-review parts C and D)
neon("808 Classic Allround", -6, cat=1, wt_pos=0.0, cutoff=260, resonance=0.0, flt_env_amt=0.0, sub_level=0.9, sub_oct=2, sub_bypass=0, voice_mode=2, glide=0.05,
     pitch_env_amt=12, pitch_env_ms=25, amp_a=0.002, amp_d=4.0, amp_s=0.0, amp_r=0.6, click_level=0.10, click_ms=9, click_color=1,
     drive=0.75, dist_bias=0.65, dist_comp=0.75, xover_hz=150)
neon("808 Long Tail", -6, cat=1, wt_pos=0.0, cutoff=260, resonance=0.0, flt_env_amt=0.0, sub_level=0.9, sub_oct=2, sub_bypass=0, voice_mode=2, glide=0.05,
     pitch_env_amt=16, pitch_env_ms=40, amp_a=0.002, amp_d=6.0, amp_s=0.0, amp_r=0.8, click_level=0.0,
     drive=0.7, dist_bias=0.55, dist_comp=0.75, tone=250, xover_hz=150)
neon("SAW Wide Core", -11, cat=2, wt_pos=0.667, cutoff=320, resonance=0.25, flt_env_amt=2.4, unison=4, detune=14, spread=0.70, uni_shape=0.5, fund_remove=1,
     sub_level=0.85, sub_oct=2, sub_bypass=1, xover_hz=280, xover_dry=1, drive=0.42, drive_mode=1, tone=5500, dist_comp=0.75, chorus_mode=1, chorus_mix=0.25,
     amp_a=0.003, amp_d=0.30, amp_s=0.82, amp_r=0.14, flt_d=0.22, flt_s=0.15)
neon("SAW Split 250", -11, cat=2, wt_pos=0.667, cutoff=320, resonance=0.25, flt_env_amt=2.4, unison=4, detune=14, spread=0.70, uni_shape=0.5, fund_remove=1,
     sub_level=0.85, sub_oct=2, sub_bypass=1, xover_hz=280, xover_dry=1, side_mono_hz=250, drive=0.42, drive_mode=1, tone=5500, dist_comp=0.75, chorus_mode=1, chorus_mix=0.25,
     amp_a=0.003, amp_d=0.30, amp_s=0.82, amp_r=0.14, flt_d=0.22, flt_s=0.15)

# --------------------------------------------------------------------------------------- Roadmap step 5, wave 2 (15 presets -> 120 programs)
# Recipes from Neon's roadmap tables where they are readable (Hollow Square, Sync Fifth, Crystal Glass, Bowed Strings, Slow Evolution, Deep Drone, Glass Bell,
# Pulse Saw, Clav Snap, Laser Drop, Tension Riser; gaps filled by me); "LED PM Brass", "PAD Tape Soft", "SPC Glass Horizon", "BEL Pure FM" are my own settings.
LEAD, PADSP, AKF = 9, 10, 11
neon("LED Hollow Square", -9, cat=LEAD, wt_table=8, wt_pos=0.25, osc_warp=0.30, cutoff=1400, resonance=0.32, flt_env_amt=2.2, unison=2, detune=9, spread=0.60, uni_shape=0.5,
     drift_cents=1.8, drive=0.22, dist_bias=0.2, dist_comp=0.75, amp_a=0.004, amp_d=0.22, amp_s=0.80, amp_r=0.22, flt_d=0.20, flt_s=0.30,
     lfo_dest=3, lfo_rate=0.8, lfo_depth=0.25, echo_mix=0.22, echo_sync=4, echo_fb=0.38, echo_lp=4200, echo_hp=350, m1_src=3, m1_dst=1, m1_amt=0.012, m1_via=8)
neon("LED Sync Fifth", -9, cat=LEAD, wt_pos=0.667, sync_ratio=3.0, cutoff=2400, resonance=0.35, flt_env_amt=2.8, f2_type=2, f2_cutoff=5500, f2_res=0.35, f2_drive=0.45, f2_key=0.8,
     unison=1, detune=8, spread=0.50, amp_a=0.004, amp_d=0.25, amp_s=0.80, amp_r=0.20, flt_d=0.25, flt_s=0.30, m1_src=8, m1_dst=7, m1_amt=0.35,
     echo_mix=0.20, echo_sync=4, echo_fb=0.36, echo_lp=4500, echo_hp=350)
neon("LED PM Brass", -9, cat=LEAD, wt_pos=0.667, pm_depth=0.35, pm_ratio=0, cutoff=1500, resonance=0.15, flt_env_amt=2.6, unison=2, detune=10, spread=0.50,
     amp_a=0.04, amp_d=0.30, amp_s=0.85, amp_r=0.25, flt_a=0.05, flt_d=0.40, flt_s=0.40, drive=0.15, dist_comp=0.75, chorus_mode=1, chorus_mix=0.30,
     m1_src=2, m1_dst=17, m1_amt=0.25, menv_a=60, menv_d=300, m2_src=8, m2_dst=7, m2_amt=0.30)
neon("PAD Crystal Glass", -11, cat=PADSP, wt_table=16, wt_pos=0.35, filter_mode=1, cutoff=260, resonance=0.12, flt_env_amt=0.0, f2_type=2, f2_cutoff=4200, f2_res=0.28, f2_key=0.8, f2_env=1.2,
     unison=4, detune=10, spread=0.72, uni_shape=0.6, uni_rand_phase=1, uni_wt_spread=0.45, drift_cents=2.2, xover_hz=80,
     amp_a=0.45, amp_d=1.8, amp_s=0.72, amp_r=3.0, flt_a=0.6, flt_d=2.2, flt_s=0.45, chorus_mode=2, chorus_mix=0.65, disp_amt=0.60,
     echo_mix=0.32, echo_sync=5, echo_fb=0.52, echo_lp=8500, echo_hp=450, lfo_rate=0.14, m1_src=3, m1_dst=2, m1_amt=0.35, m2_src=4, m2_dst=7, m2_amt=0.15)
neon("PAD Bowed Strings", -11, cat=PADSP, wt_pos=0.667, filter_mode=1, cutoff=180, resonance=0.10, flt_env_amt=0.0, f2_type=1, f2_cutoff=2800, f2_res=0.15, f2_key=0.65,
     unison=6, detune=15, spread=0.90, uni_shape=0.6, uni_rand_phase=1, drift_cents=3.0, var_amt=0.35, xover_hz=90,
     amp_a=0.55, amp_d=1.0, amp_s=0.90, amp_r=1.4, flt_a=0.5, flt_d=1.0, flt_s=0.60, chorus_mode=2, chorus_mix=0.60, disp_amt=0.30, m1_src=8, m1_dst=7, m1_amt=0.30)
neon("PAD Tape Soft", -11, cat=PADSP, wt_table=2, wt_pos=0.50, cutoff=1600, resonance=0.10, flt_env_amt=0.5, unison=2, detune=12, spread=0.80, uni_shape=0.5, uni_rand_phase=1,
     drift_cents=3.0, xover_hz=90, amp_a=0.50, amp_d=1.5, amp_s=0.80, amp_r=2.0, flt_a=0.5, flt_d=1.5, flt_s=0.60, tone=7000, drive=0.18, dist_comp=0.75,
     chorus_mode=1, chorus_mix=0.55, echo_mix=0.20, echo_sync=5, echo_fb=0.40, echo_lp=4500, echo_hp=400)
neon("SPC Slow Evolution", -13, cat=PADSP, wt_table=22, wt_pos=0.50, cutoff=620, resonance=0.30, flt_env_amt=2.0, f2_type=2, f2_cutoff=2400, f2_res=0.30, f2_key=0.5,
     unison=6, detune=16, spread=0.95, uni_shape=0.6, uni_rand_phase=1, uni_wt_spread=0.95, drift_cents=4.5, var_amt=0.70, xover_hz=70,
     amp_a=2.5, amp_d=3.0, amp_s=0.90, amp_r=6.0, flt_a=2.0, flt_d=3.0, flt_s=0.60, chorus_mode=1, chorus_mix=0.60, disp_amt=0.50,
     echo_mix=0.40, echo_sync=7, echo_fb=0.70, echo_lp=6500, echo_hp=400, lfo_rate=0.05, m1_src=3, m1_dst=2, m1_amt=0.25, lfo2_rate=0.10, m2_src=4, m2_dst=7, m2_amt=0.20)
neon("SPC Deep Drone", -13, cat=PADSP, wt_table=20, wt_pos=0.50, filter_mode=2, cutoff=420, resonance=0.55, flt_env_amt=0.0, f2_type=1, f2_cutoff=1100, f2_res=0.40, f2_drive=0.38,
     unison=6, detune=24, spread=0.95, uni_shape=0.5, uni_rand_phase=1, uni_wt_spread=1.0, drift_cents=5.5, sub_level=0.35, sub_oct=0, sub_bypass=1, xover_hz=100,
     amp_a=3.5, amp_d=4.0, amp_s=0.95, amp_r=7.0, drive=0.25, dist_bias=0.35, dist_comp=0.8, chorus_mode=1, chorus_mix=0.50,
     echo_mix=0.40, echo_sync=7, echo_fb=0.65, echo_lp=5000, echo_hp=400, lfo_rate=0.08, m1_src=3, m1_dst=2, m1_amt=0.25)
neon("SPC Glass Horizon", -12, cat=PADSP, wt_table=17, wt_pos=0.40, filter_mode=1, cutoff=300, resonance=0.15, f2_type=2, f2_cutoff=6000, f2_res=0.25, f2_key=0.7,
     unison=5, detune=14, spread=1.0, uni_shape=0.5, uni_rand_phase=1, uni_wt_spread=0.60, drift_cents=3.5, xover_hz=80,
     amp_a=1.6, amp_d=2.5, amp_s=0.80, amp_r=5.0, chorus_mode=2, chorus_mix=0.80, disp_amt=0.70,
     echo_mix=0.45, echo_sync=5, echo_fb=0.65, echo_lp=9000, echo_hp=500, lfo_rate=0.10, m1_src=3, m1_dst=2, m1_amt=0.30)
neon("ARP Glass Bell", -8, cat=AKF, wt_table=17, wt_pos=0.28, cutoff=6800, resonance=0.12, flt_env_amt=1.2, unison=1, detune=4, spread=0.35, click_level=0.12, click_ms=10, click_color=0,
     amp_a=0.001, amp_d=0.45, amp_s=0.0, amp_r=0.32, flt_d=0.22, flt_s=0.10, drive=0.20, dist_comp=0.30, disp_amt=0.40, echo_mix=0.34, echo_sync=3, echo_fb=0.50, echo_lp=9000, echo_hp=500, mod_vel_cut=1.6)
neon("ARP Pulse Saw", -10, cat=AKF, wt_pos=0.667, cutoff=750, resonance=0.35, flt_env_amt=3.2, f2_type=2, f2_cutoff=2800, f2_res=0.22, f2_env=1.6, f2_key=0.6,
     unison=4, detune=15, spread=0.80, uni_shape=0.6, uni_rand_phase=1, xover_hz=140, amp_a=0.002, amp_d=0.28, amp_s=0.12, amp_r=0.22, flt_a=0.001, flt_d=0.16, flt_s=0.08,
     drive=0.20, dist_comp=0.75, chorus_mode=1, chorus_mix=0.30, echo_mix=0.28, echo_sync=3, echo_fb=0.40, echo_lp=5500, echo_hp=350, m1_src=10, m1_dst=7, m1_amt=0.5)
neon("KEY Clav Snap", -8, cat=AKF, wt_table=9, wt_pos=0.45, osc_warp=0.25, cutoff=2000, resonance=0.38, flt_env_amt=2.8, f2_type=2, f2_cutoff=2400, f2_res=0.28, f2_drive=0.30, f2_key=0.75,
     click_level=0.20, click_ms=9, amp_a=0.001, amp_d=0.38, amp_s=0.05, amp_r=0.14, flt_a=0.001, flt_d=0.18, flt_s=0.08, drive=0.30, dist_bias=0.3, dist_comp=0.40, mod_vel_cut=2.4)
neon("BEL Pure FM", -10, cat=AKF, wt_pos=0.0, pm_depth=0.45, pm_ratio=2, cutoff=12000, resonance=0.0, flt_env_amt=0.5, click_level=0.06, click_ms=8,
     amp_a=0.001, amp_d=2.8, amp_s=0.0, amp_r=1.5, m1_src=2, m1_dst=17, m1_amt=0.40, menv_d=500, m2_src=5, m2_dst=17, m2_amt=0.20,
     echo_mix=0.20, echo_sync=4, echo_fb=0.40, echo_lp=9000, echo_hp=500)
neon("FX Laser Drop", -8, cat=AKF, wt_pos=0.667, cutoff=3200, resonance=0.68, flt_env_amt=3.0, pitch_env_amt=24, pitch_env_ms=120, voice_mode=1,
     amp_a=0.001, amp_d=0.9, amp_s=0.0, amp_r=0.4, flt_d=0.6, drive=0.45, drive_mode=2, dist_aa=1, disp_amt=0.70, echo_mix=0.45, echo_sync=2, echo_fb=0.62, echo_lp=6000, echo_hp=300)
neon("FX Tension Riser", -12, cat=AKF, wt_table=27, wt_pos=0.2, filter_mode=2, cutoff=420, resonance=0.50, f2_type=2, f2_cutoff=1800, f2_res=0.45, drive=0.35, dist_comp=0.5,
     unison=6, detune=45, spread=1.0, drift_cents=6.0, amp_a=4.0, amp_d=4.0, amp_s=1.0, amp_r=2.5, chorus_mode=3, chorus_mix=0.90, disp_amt=0.90,
     m1_src=2, m1_dst=1, m1_amt=1.0, menv_a=2000, menv_d=5000)

# --------------------------------------------------------------------------------------- round 4, step 1 (own values, unheard)
neon("ARP Tide Steps", -8, cat=AKF, wt_pos=0.50, cutoff=900, resonance=0.30, flt_env_amt=3.0, unison=2, detune=9, spread=0.5,
     amp_a=0.002, amp_d=0.35, amp_s=0.15, amp_r=0.2, flt_a=0.001, flt_d=0.22, flt_s=0.10, mod_vel_cut=1.2,
     echo_mix=0.30, echo_sync=3, echo_fb=0.45, echo_lp=6000, echo_hp=350)

# hall: name -> (mix, time s, damping, pre-delay ms, low cut Hz). Pad, spacey, lead and keys/bell presets only; bass presets stay dry.
# The mixes are set by measurement (WTSynthMeasure wet: short chord, hall against dry over the first 0.5 s): lead, arp and keys -14..-10 dB,
# pad, spacey and bells -9..-4 dB. SPC Deep Drone has a 3.5 s attack and is judged on the settled tone (docs/Messung-Runde4.md).
HALL = {
    "PAD Warm Analog": (0.34, 3.2, 0.50, 20, 200), "PAD Vowel Choir": (0.35, 4.0, 0.45, 30, 220), "PAD Crystal Glass": (0.40, 5.0, 0.25, 25, 250),
    "PAD Bowed Strings": (0.28, 2.8, 0.45, 15, 200), "PAD Tape Soft": (0.36, 2.2, 0.65, 10, 200),
    "SPC Ether Halo": (0.42, 6.0, 0.30, 40, 250), "SPC Glass Horizon": (0.40, 5.5, 0.30, 40, 250), "SPC Slow Evolution": (0.38, 5.0, 0.40, 35, 220),
    "SPC Deep Drone": (0.45, 6.0, 0.60, 30, 300),
    "LED Stack Saw": (0.22, 1.8, 0.45, 20, 250), "LED Mono Glide": (0.16, 2.0, 0.45, 25, 250), "LED PM Brass": (0.18, 1.6, 0.50, 15, 200),
    "LED Hollow Square": (0.20, 2.2, 0.40, 20, 250), "LED Sync Fifth": (0.18, 1.6, 0.45, 15, 250),
    "KEY Warm Tine": (0.18, 2.0, 0.45, 10, 200), "KEY Clav Snap": (0.20, 1.5, 0.50, 5, 250),
    "BEL Shimmer Chime": (0.30, 4.5, 0.30, 20, 250), "BEL Pure FM": (0.26, 4.0, 0.30, 15, 200),
}
PINGPONG = ["ARP Glass Bell", "ARP Pulse Saw", "ARP Tide Steps", "SPC Slow Evolution", "SPC Glass Horizon"]
# arpeggiator: name -> (mode 0 Up/1 Down/2 Up-Down/3 Random/4 As Played, rate index 1/32,1/16T,1/16,1/8T,1/8,3/16,1/4,1/2, gate, swing %, octave index)
ARP = {"ARP Crisp Pluck": (0, 2, 0.55, 50, 1), "ARP Glass Bell": (2, 4, 0.80, 50, 1), "ARP Pulse Saw": (4, 2, 0.50, 58, 0), "ARP Tide Steps": (0, 5, 0.65, 50, 2)}
by_name = {n: d for n, _, d in presets}
for n, (mix, t, damp, pre, low) in HALL.items():
    by_name[n].update(reverb_mix=mix, reverb_time=t, reverb_damp=damp, reverb_pre=pre, reverb_low=low)
for n in PINGPONG:
    assert by_name[n].get("echo_mix", 0) > 0, n
    by_name[n]["echo_mode"] = 1
for n, (mode, rate, gate, swing, octv) in ARP.items():
    by_name[n].update(arp_on=1, arp_mode=mode, arp_rate=rate, arp_gate=gate, arp_swing=swing, arp_oct=octv)

# round 4, M02: every preset with the ladder as second filter keeps its bass under resonance (engine default stays 0)
for d in by_name.values():
    if d.get("f2_type") == 1:
        d["ladder_comp"] = 0.75

# --------------------------------------------------------------------------------------- round 4, step 4: listening pairs "alt" / "neu" (Showcase, appended)
# "alt" = the base preset without everything round 4 added (reverb, ping-pong, ladder compensation, the new settings); "neu" = the same plus what is named.
# Engine fixes of round 4 step 2 are in both. Own values, unheard.
NEW_IN_ROUND4 = {"reverb_mix", "reverb_time", "reverb_damp", "reverb_pre", "reverb_low", "echo_mode", "echo_offset", "ladder_comp", "pre_sat", "noise_level", "noise_color", "noise_hp", "noise_post",
                 "click_pre_flt", "drift_mode", "voice_var", "lfo1_delay", "lfo1_fade", "lfo2_delay", "lfo2_fade", "lfo1_oneshot", "lfo1_phase", "lfo1_uni", "lfo2_sync",
                 "mono_prio", "glide_mode", "glide_fingered", "poly_glide"}

def pair(title, base, both, neu, hall_in_both=False):
    # leads: the reverb of the base preset stays in both, because it is not what the pair compares
    strip = NEW_IN_ROUND4 - ({k for k in NEW_IN_ROUND4 if k.startswith("reverb_")} if hall_in_both else set())
    alt = {k: v for k, v in by_name[base].items() if k not in strip}
    alt.update(both)
    new = dict(alt); new.update(neu)
    mk(8, title + " alt", alt)
    mk(8, title + " neu", new)

def hall(mix, t, damp, pre, low):
    return dict(reverb_mix=mix, reverb_time=t, reverb_damp=damp, reverb_pre=pre, reverb_low=low)

# 1 lead: the vibrato (matrix LFO 1 -> pitch, per note) comes in late instead of at once
pair("LED Vibrato", "LED Stack Saw", dict(lfo1_retrig=1, lfo_rate=5.6, m1_src=3, m1_dst=1, m1_amt=0.018, m1_via=0),
     dict(lfo1_delay=350, lfo1_fade=600), hall_in_both=True)
# 2 lead: glide from the last note, also between separate notes
pair("LED Glide", "LED Hollow Square", {}, dict(poly_glide=1, glide=0.08), hall_in_both=True)
# 3 pad: hall, a little breath noise, variance and free drift
pair("PAD Atem", "PAD Warm Analog", {},
     dict(noise_level=0.03, noise_color=0.7, noise_hp=1500, noise_post=1, voice_var=0.8, drift_mode=1, drift_cents=5, ladder_comp=0.75, **hall(0.34, 3.2, 0.50, 20, 200)))
# 4 pad
pair("PAD Raum", "PAD Vowel Choir", {},
     dict(noise_level=0.06, noise_color=0.4, noise_hp=2500, voice_var=1.0, drift_mode=1, **hall(0.33, 4.5, 0.40, 35, 220)))
# 5 arp: ping-pong, hall, variance
pair("ARP Raum", "ARP Pulse Saw", {}, dict(echo_mode=1, voice_var=0.8, **hall(0.18, 1.8, 0.45, 20, 300)))
# 6 ladder bass: the resonance keeps the bass, a little saturation in front of the filter
pair("ACD Bass", "ACD Ladder", {}, dict(ladder_comp=0.75, pre_sat=0.35))
# 6b: with compensation and saturation the highs (1-4 kHz) sit about 6 dB under "alt": a third version with the ladder opened until they are level again
assert presets[-1][0] == "ACD Bass neu"
mk(8, "ACD Bass neu hell", dict(presets[-1][2], f2_cutoff=880))

# --------------------------------------------------------------------------------------- core rebuild, step 6: category "Kern" (own values, unheard)
# One note without hall, echo, chorus, disperser and distortion has to carry the sound. Every preset uses at least two of the new blocks:
# filter types 3/4, oscillator 2, the tables of the bank Core, the attack settings, timbre_drift (docs/Messung-Kern.md, section 6).
# timbre_drift is four times stronger since docs/Messung-Kern-2.md, section 1: old value a -> (0.235 a)^(1/0.7), so these presets move as much as before.
KERN = 12
CORE = ["Basic Shapes", "Tilt Open", "Formant A-O", "Formant E-I", "Saw to Square", "Square to Hollow", "Pulse Narrowing", "PM 1-2", "PM 2-3", "Comb 2", "Comb 4", "Morph B", "Phase Dispersed Saw",
        "Analog Warmth", "Vocal A-E-I-O-U", "Wavefold Smooth", "Comb Glide", "Harmonic Stack", "Metallic Bell", "Reed Nasal", "Bowed String", "Spectral Glass"]
def t1(n): return 31 + CORE.index(n)          # index in wt_table
def t2(n): return 32 + CORE.index(n)          # index in osc2_table (0 pulse, 1 classic)
LP1 = dict(filter_mode=0, cutoff=14000, resonance=0.0, flt_env_amt=0.0, limiter=1, flt_env_fine=1)   # filter 1 open: filter 2 makes the sound
MIX, PM, RING, SYNC = 0, 1, 2, 3
def slots(*rows):
    d = {}
    for k, (src, dst, amt, *via) in enumerate(rows, 1):
        d[f"m{k}_src"] = src; d[f"m{k}_dst"] = dst; d[f"m{k}_amt"] = amt; d[f"m{k}_via"] = via[0] if via else 0
    return d
WHEEL = (8, 14, 0.4)                          # mod wheel opens filter 2
def kern(name, **kw): mk(KERN, name, LP1, **kw)

# ---- basses (measured at C2)
kern("BAS Leiter Tief", wt_table=t1("Tilt Open"), wt_pos=0.70, osc2_level=0.45, osc2_table=0, osc2_pw=0.5, osc2_semi=-12, osc2_fine=4, f2_type=3, ladder_comp=0.75, f2_cutoff=240, f2_res=0.38, f2_drive=0.35, f2_env=2.4,
     timbre_drift=0.034, phase_mode=1, voice_mode=1, glide=0.03, amp_a=0.002, amp_d=0.8, amp_s=0.65, amp_r=0.15, flt_a=0.001, flt_d=0.35, flt_s=0.18, flt_r=0.15, env_decay_shape=-0.3, **slots(WHEEL, (9, 9, 0.5), (10, 2, 0.3)))
kern("BAS Knurr", wt_table=t1("Saw to Square"), wt_pos=0.35, osc2_level=0.45, osc2_table=t2("Formant A-O"), osc2_pos=0.35, osc2_fine=-6, f2_type=4, f2_cutoff=420, f2_res=0.52, f2_drive=0.60, f2_env=2.0,
     timbre_drift=0.047, voice_mode=1, glide=0.04, amp_a=0.003, amp_d=0.7, amp_s=0.75, amp_r=0.15, flt_a=0.012, flt_d=0.30, flt_s=0.25, flt_r=0.15, flt_attack_curve=2, **slots(WHEEL, (9, 9, 0.4), (10, 24, 0.5)))
kern("BAS Holzrohr", wt_table=t1("Reed Nasal"), wt_pos=0.40, osc2_level=0.55, osc2_table=t2("Basic Shapes"), osc2_pos=0.0, osc2_semi=-12, f2_type=3, f2_cutoff=520, f2_res=0.18, f2_drive=0.25, f2_env=1.6,
     timbre_drift=0.076, phase_mode=1, phase_angle=90, voice_mode=1, amp_a=0.002, amp_d=1.0, amp_s=0.55, amp_r=0.18, flt_a=0.030, flt_d=0.45, flt_s=0.30, flt_r=0.2, flt_attack_curve=2, env_decay_shape=0.3, **slots(WHEEL, (10, 2, 0.4)))
kern("BAS Stahlseil", wt_pos=0.0, osc2_level=0.34, osc2_table=1, osc2_pos=0.0, osc2_semi=0, osc2_route=PM, f2_type=4, f2_cutoff=900, f2_res=0.22, f2_drive=0.40, f2_env=1.5,
     timbre_drift=0.075, phase_mode=1, voice_mode=1, glide=0.02, amp_a=0.001, amp_d=1.2, amp_s=0.5, amp_r=0.15, flt_a=0.001, flt_d=0.5, flt_s=0.2, flt_r=0.15, env_decay_shape=-0.4, menv_a=1, menv_d=350, **slots((2, 22, 0.35), WHEEL, (10, 22, 0.3)))
# ---- leads (C4)
VIB = (3, 1, 0.014)
VIBSET = dict(lfo1_retrig=1, lfo_rate=5.3, lfo1_delay=350, lfo1_fade=600)
kern("LED Stimme", wt_table=t1("Vocal A-E-I-O-U"), wt_pos=0.12, osc2_level=0.30, osc2_table=t2("Formant E-I"), osc2_pos=0.4, osc2_fine=7, f2_type=3, f2_cutoff=3200, f2_res=0.15, f2_drive=0.20, f2_env=0.8,
     timbre_drift=0.076, voice_mode=2, glide=0.06, amp_a=0.02, amp_d=0.8, amp_s=0.8, amp_r=0.2, flt_a=0.06, flt_d=0.6, flt_s=0.5, flt_r=0.2, flt_attack_curve=2, menv_a=180, menv_d=900, **VIBSET, **slots(VIB, (2, 2, 0.55), (10, 2, 0.6), WHEEL))
kern("LED Zungenschlag", wt_table=t1("Analog Warmth"), wt_pos=0.80, osc2_level=0.80, osc2_table=1, osc2_pos=0.667, osc2_semi=7, osc2_route=SYNC, f2_type=4, f2_cutoff=2600, f2_res=0.25, f2_drive=0.35, f2_env=1.0,
     timbre_drift=0.025, voice_mode=2, glide=0.04, amp_a=0.004, amp_d=0.6, amp_s=0.8, amp_r=0.15, flt_a=0.002, flt_d=0.4, flt_s=0.45, flt_r=0.2, menv_a=2, menv_d=600, **VIBSET, **slots(VIB, (2, 23, 0.9), (10, 23, 0.6), WHEEL))
kern("LED Rohrblatt", wt_table=t1("Reed Nasal"), wt_pos=0.65, osc2_level=0.45, osc2_table=0, osc2_pw=0.32, osc2_fine=6, f2_type=3, f2_cutoff=1900, f2_res=0.22, f2_drive=0.30, f2_env=1.0,
     timbre_drift=0.092, phase_mode=3, voice_mode=2, glide=0.05, amp_a=0.012, amp_d=0.6, amp_s=0.8, amp_r=0.15, flt_a=0.04, flt_d=0.5, flt_s=0.55, flt_r=0.2, flt_attack_curve=2, lfo2_rate=0.35, **VIBSET, **slots(VIB, (4, 25, 0.35), (10, 2, 0.4), WHEEL))
kern("LED Glasdraht", wt_table=t1("Spectral Glass"), wt_pos=0.30, osc2_level=0.35, osc2_table=1, osc2_pos=0.0, osc2_semi=12, osc2_fine=3, osc2_route=RING, f2_type=4, f2_cutoff=3800, f2_res=0.18, f2_drive=0.20, f2_env=0.8,
     timbre_drift=0.061, voice_mode=1, glide=0.03, amp_a=0.003, amp_d=1.0, amp_s=0.6, amp_r=0.25, flt_a=0.001, flt_d=0.5, flt_s=0.4, flt_r=0.25, env_decay_shape=0.3, **VIBSET, **slots(VIB, (1, 2, 0.4), (10, 22, 0.6), WHEEL))
# ---- pads (C4)
kern("PAD Streicher Nah", wt_table=t1("Bowed String"), wt_pos=0.35, unison=2, detune=8, spread=0.45, uni_rand_phase=1, osc2_level=0.45, osc2_table=t2("Bowed String"), osc2_pos=0.70, osc2_semi=-12, osc2_fine=-5,
     f2_type=3, f2_cutoff=1700, f2_res=0.12, f2_drive=0.20, f2_env=0.8, timbre_drift=0.126, phase_mode=3, amp_a=0.35, amp_d=1.5, amp_s=0.85, amp_r=0.9, flt_a=0.6, flt_d=1.5, flt_s=0.7, flt_r=0.9, attack_curve=1, lfo2_rate=0.15, **slots((4, 2, 0.35), (10, 2, 0.5), WHEEL))
kern("PAD Dunst", wt_table=t1("Phase Dispersed Saw"), wt_pos=0.30, unison=2, detune=10, spread=0.5, uni_rand_phase=1, osc2_level=0.55, osc2_table=t2("Comb Glide"), osc2_pos=0.25, osc2_fine=6, f2_type=4, f2_cutoff=1200, f2_res=0.20, f2_drive=0.25, f2_env=1.0,
     timbre_drift=0.109, phase_mode=2, amp_a=0.8, amp_d=2.0, amp_s=0.9, amp_r=1.5, flt_a=1.2, flt_d=2.0, flt_s=0.6, flt_r=1.5, flt_attack_curve=2, lfo2_rate=0.10, **slots((4, 24, 0.6), (10, 24, 0.5), WHEEL))
# ---- plucks (C4)
kern("PLK Zupfdraht", wt_table=t1("Harmonic Stack"), wt_pos=0.45, osc2_level=0.40, osc2_table=t2("Pulse Narrowing"), osc2_pos=0.3, osc2_fine=4, f2_type=3, f2_cutoff=420, f2_res=0.25, f2_drive=0.30, f2_env=3.6,
     timbre_drift=0.034, phase_mode=1, phase_angle=90, amp_a=0.001, amp_d=0.9, amp_s=0.0, amp_r=0.2, flt_a=0.001, flt_d=0.45, flt_s=0.0, flt_r=0.2, env_decay_shape=-0.2, mod_vel_cut=0.8, **slots((5, 14, 0.25), (10, 2, 0.4), WHEEL))
kern("PLK Metallstab", wt_table=t1("Metallic Bell"), wt_pos=0.35, osc2_level=0.30, osc2_table=1, osc2_pos=0.0, osc2_semi=19, osc2_route=PM, f2_type=4, f2_cutoff=1500, f2_res=0.12, f2_drive=0.20, f2_env=2.0,
     timbre_drift=0.047, phase_mode=1, amp_a=0.001, amp_d=1.6, amp_s=0.0, amp_r=0.4, flt_a=0.001, flt_d=0.9, flt_s=0.0, flt_r=0.4, env_decay_shape=-0.3, menv_a=1, menv_d=180, **slots((2, 22, 0.35), (10, 22, 0.4), WHEEL))

# ---- four listening pairs: "alt" and "neu" differ in exactly one thing
def kpair(title, both, alt, neu):
    mk(KERN, title + " alt", LP1, **both, **alt)
    mk(KERN, title + " neu", LP1, **both, **neu)
_bass = dict(wt_pos=0.667, voice_mode=1, amp_a=0.002, amp_d=0.6, amp_s=0.7, amp_r=0.15, flt_a=0.001, flt_d=0.35, flt_s=0.2, flt_r=0.15)
kpair("BAS Paar Ladder", dict(_bass, f2_cutoff=300, f2_res=0.65, f2_drive=0.5, f2_env=2.4, ladder_comp=0.75), dict(f2_type=1), dict(f2_type=3))
kpair("BAS Paar Sallen-Key", dict(_bass, f2_cutoff=380, f2_res=0.65, f2_drive=0.5, f2_env=2.2), dict(f2_type=2), dict(f2_type=4))
_lead = dict(voice_mode=1, amp_a=0.01, amp_d=0.8, amp_s=0.9, amp_r=0.2, flt_a=0.02, flt_d=0.6, flt_s=0.6, flt_r=0.2, f2_type=3, f2_cutoff=3000, f2_res=0.15, f2_drive=0.2)
kpair("LED Paar Einzelton", dict(_lead, wt_table=t1("Bowed String"), wt_pos=0.4), {}, dict(timbre_drift=0.126))
kpair("LED Paar Osz", dict(_lead, wt_table=t1("Analog Warmth"), wt_pos=0.7), {}, dict(osc2_level=0.7, osc2_table=0, osc2_pw=0.35, osc2_semi=-12, osc2_fine=5))

# --------------------------------------------------------------------------------------- the new standard (docs/Messung-Kern-2.md, section 3): start sound of a fresh instance
mk(0, "INIT Kern", LP1, wt_table=t1("Analog Warmth"), wt_pos=0.70, osc2_level=0.55, osc2_table=0, osc2_pw=0.40, osc2_fine=6, f2_type=3, ladder_comp=0.5, f2_cutoff=5200, f2_res=0.12, f2_drive=0.2,
   timbre_drift=0.3, amp_a=0.004, amp_d=0.4, amp_s=0.9, amp_r=0.2, flt_a=0.004, flt_d=0.4, flt_s=0.6, flt_r=0.2, **slots(WHEEL, (10, 2, 0.4)))

# --------------------------------------------------------------------------------------- library, wave 1 (docs/Messung-Kern-2.md, section 4): 24 old presets built anew on the new core.
# The old versions keep their program number and their name and move to the last category "Archiv" (the dice never takes them as a model).
ARCHIVE = 13
REPLACED = ["SUB Hollow", "SAW Tight", "ACD Squelch", "ACD Deep", "ECH Sub Dub",
            "LED PM Brass", "LED Sync Fifth", "LED Hollow Square", "LED Glide alt", "LED Glide neu", "LED Vibrato alt", "LED Vibrato neu", "LED Stack Saw", "LED Mono Glide",
            "PAD Tape Soft", "PAD Warm Analog", "PAD Crystal Glass", "PAD Bowed Strings", "PAD Vowel Choir", "SPC Glass Horizon", "SPC Ether Halo", "SPC Slow Evolution",
            "PLK Pizz", "PLK Square Pluck", "ARP Crisp Pluck", "ARP Glass Bell",
            "LED Paar Einzelton alt", "LED Paar Einzelton neu", "LED Paar Osz alt"]
ORIGIN = {n: c for n, c, _ in presets}
presets[:] = [(n, ARCHIVE if n in REPLACED else c, d) for n, c, d in presets]
assert sum(1 for p in presets if p[1] == ARCHIVE) == len(REPLACED)
_tables = {}; _pure_sine_free = False         # wave 2: a plain sine is a building block, not a colour
def wave(cat, name, osc1, pos, osc2, *more, **kw):
    """osc1/osc2: names of Core tables; osc2 may be 'Pulse'"""
    for t, at in ((osc1, pos), (osc2, kw.get("osc2_pos", 0.0))):
        if t != "Pulse" and not (_pure_sine_free and t == "Basic Shapes" and at <= 0.12): _tables[t] = _tables.get(t, 0) + 1
    mk(cat, name, LP1, wt_table=t1(osc1), wt_pos=pos, osc2_table=0 if osc2 == "Pulse" else t2(osc2), **{k: v for m in more for k, v in m.items()}, **kw)
def echo(mix, sync, fb, lp, hp, pingpong=0): return dict(echo_mix=mix, echo_sync=sync, echo_fb=fb, echo_lp=lp, echo_hp=hp, echo_mode=pingpong)
def env(a, d, s, r): return dict(amp_a=a, amp_d=d, amp_s=s, amp_r=r)
def flt(a, d, s, r): return dict(flt_a=a, flt_d=d, flt_s=s, flt_r=r)
def arp(mode, rate, gate, swing, octs): return dict(arp_on=1, arp_mode=mode, arp_rate=rate, arp_gate=gate, arp_swing=swing, arp_oct=octs)
def wide(n, det, spr): return dict(unison=n, detune=det, spread=spr, uni_rand_phase=1)
MOT = lambda dst, amt: (10, dst, amt)         # macro Motion

# ---- basses (C2): each with something to hear between 1 and 4 kHz
wave(1, "SUB Kellerholz", "Square to Hollow", 0.35, "Pulse", env(0.003, 0.9, 0.75, 0.2), flt(0.002, 0.5, 0.35, 0.2), osc2_level=0.55, osc2_pw=0.38, osc2_semi=-12, osc2_fine=4,       # hollow wood, the pulse below breathes
     f2_type=3, ladder_comp=0.75, f2_cutoff=700, f2_res=0.22, f2_drive=0.5, f2_env=1.6, timbre_drift=0.35, phase_mode=1, voice_mode=2, glide=0.04, lfo2_rate=0.3, **slots(WHEEL, (4, 25, 0.25), MOT(2, 0.5)))
wave(2, "SAW Blechkante", "Wavefold Smooth", 0.65, "Saw to Square", env(0.002, 0.7, 0.8, 0.15), flt(0.001, 0.35, 0.35, 0.15), osc2_level=0.6, osc2_pos=0.15, osc2_fine=6,           # sheet metal: the fold snaps back after the attack
     f2_type=4, f2_cutoff=1500, f2_res=0.42, f2_drive=0.6, f2_env=0.9, timbre_drift=0.40, voice_mode=1, glide=0.02, menv_a=1, menv_d=260, **slots(WHEEL, (8, 2, 0.35), (2, 2, 0.6), (9, 9, 0.4), MOT(24, 0.6)))
wave(4, "ACD Quecksilber", "PM 1-2", 0.45, "Pulse", env(0.002, 0.5, 0.65, 0.09), flt(0.001, 0.26, 0.08, 0.12), osc2_level=0.5, osc2_pw=0.15, osc2_fine=-6,                 # liquid: slides, overtones that come and go by themselves
     f2_type=4, f2_cutoff=420, f2_res=0.66, f2_drive=0.45, f2_env=3.1, f2_accmem=0.6, accent=0.6, timbre_drift=0.30, voice_mode=2, glide=0.07, lfo_rate=0.22, **slots(WHEEL, (3, 2, 0.5), (5, 14, 0.2), MOT(15, 0.25)))
wave(4, "ACD Gummiband", "Morph B", 0.45, "Basic Shapes", env(0.002, 0.45, 0.55, 0.1), flt(0.001, 0.20, 0.10, 0.12), osc2_level=0.6, osc2_pos=0.0, osc2_semi=-12,                     # snaps up into the note from below
     f2_type=3, ladder_comp=0.6, f2_cutoff=620, f2_res=0.55, f2_drive=0.55, f2_env=2.8, f2_accmem=0.5, accent=0.5, mod_env_pitch=-3, menv_a=0.5, menv_d=60, timbre_drift=0.25, voice_mode=2, glide=0.05, **slots(WHEEL, (1, 2, 0.5), MOT(2, 0.5)))
wave(5, "ECH Tiefseekabel", "Formant A-O", 0.25, "Comb 2", {k: v for k, v in ECH.items() if k.startswith("echo")}, env(0.005, 0.8, 0.7, 0.25), flt(0.01, 0.6, 0.4, 0.25), osc2_level=0.5, osc2_pos=0.4, osc2_semi=-12, osc2_fine=5,   # a vowel far below, answered by the echo
     f2_type=3, ladder_comp=0.75, f2_cutoff=620, f2_res=0.35, f2_drive=0.35, f2_env=1.4, timbre_drift=0.35, voice_mode=1, glide=0.05, lfo2_rate=0.12, **slots(WHEEL, (4, 2, 0.6), MOT(24, 0.6), MOT(2, 0.6)))
# ---- leads (C4): the vibrato comes in late
wave(9, "LED Nachtzug", "Saw to Square", 0.30, "Pulse", hall(0.18, 1.8, 0.45, 20, 250), echo(0.20, 3, 0.35, 4500, 350), env(0.006, 0.6, 0.85, 0.2), flt(0.004, 0.5, 0.5, 0.2), VIBSET, osc2_level=0.65, osc2_pw=0.30, osc2_semi=-12, osc2_fine=5,   # wide pulse an octave below
     f2_type=3, ladder_comp=0.4, f2_cutoff=2400, f2_res=0.22, f2_drive=0.35, f2_env=1.2, timbre_drift=0.30, voice_mode=2, glide=0.08, lfo2_rate=0.55, **slots(VIB, (4, 25, 0.45), WHEEL, MOT(2, 0.5)))
wave(9, "LED Kupferdraht", "PM 2-3", 0.55, "Comb 4", hall(0.18, 2.0, 0.40, 20, 250), echo(0.18, 4, 0.35, 5000, 400), env(0.002, 0.9, 0.7, 0.2), flt(0.001, 0.6, 0.45, 0.2), VIBSET, osc2_level=0.5, osc2_pos=0.35, osc2_fine=-7,          # struck wire: the overtones burn off
     f2_type=4, f2_cutoff=3600, f2_res=0.18, f2_drive=0.3, f2_env=0.8, timbre_drift=0.25, phase_mode=1, voice_mode=1, glide=0.03, menv_a=1, menv_d=900, **slots(VIB, (2, 2, 0.8), (5, 2, 0.3), WHEEL, MOT(24, 0.7), MOT(2, 0.45)))
wave(9, "LED Quinthorn", "Tilt Open", 0.40, "Reed Nasal", hall(0.20, 1.6, 0.50, 15, 200), env(0.03, 0.6, 0.85, 0.22), flt(0.09, 0.6, 0.6, 0.2), VIBSET, osc2_level=0.45, osc2_pos=0.35, osc2_semi=7, osc2_fine=3,                       # brass-like swell with a fifth
     f2_type=3, ladder_comp=0.5, f2_cutoff=750, f2_res=0.15, f2_drive=0.4, f2_env=2.4, flt_attack_curve=2, timbre_drift=0.30, phase_mode=3, voice_mode=2, glide=0.04, **slots(VIB, (1, 2, 0.5), (11, 14, 0.3), WHEEL, MOT(22, 0.3)))
wave(9, "LED Atemrohr", "Basic Shapes", 0.42, "Square to Hollow", hall(0.22, 2.4, 0.40, 25, 250), env(0.05, 0.5, 0.85, 0.2), flt(0.03, 0.3, 0.6, 0.2), VIBSET, osc2_level=0.6, osc2_pos=0.70, osc2_fine=-5,                              # tube with breath
     noise_level=0.14, noise_color=0.3, noise_hp=1200, f2_type=3, f2_cutoff=3400, f2_res=0.25, f2_drive=0.15, f2_env=0.7, timbre_drift=0.45, timbre_rate=0.6, phase_mode=3, voice_mode=2, glide=0.05, lfo2_rate=0.25, **slots(VIB, (4, 24, 0.5), (11, 2, 0.5), WHEEL, MOT(2, 0.6)))
wave(9, "LED Zwielicht", "Formant E-I", 0.25, "Vocal A-E-I-O-U", hall(0.20, 2.2, 0.40, 20, 250), echo(0.20, 4, 0.36, 4500, 350), env(0.015, 0.6, 0.85, 0.22), flt(0.02, 0.6, 0.6, 0.2), VIBSET, osc2_level=0.55, osc2_pos=0.55, osc2_fine=6,   # two vowels drift apart, the wheel speaks
     f2_type=4, f2_cutoff=4200, f2_res=0.12, f2_drive=0.25, f2_env=0.6, timbre_drift=0.30, voice_mode=2, glide=0.06, lfo2_rate=0.18, **slots(VIB, (8, 2, 0.9), (4, 24, 0.6), MOT(24, 0.8)))
wave(9, "LED Sturmfront", "Phase Dispersed Saw", 0.35, "Analog Warmth", hall(0.22, 1.8, 0.45, 20, 250), echo(0.20, 3, 0.35, 4800, 350), wide(4, 13, 0.75), env(0.004, 0.4, 0.9, 0.25), flt(0.002, 0.3, 0.5, 0.25), VIBSET, osc2_level=0.6, osc2_pos=0.85, osc2_fine=6,   # the big stack, playable in chords
     f2_type=3, ladder_comp=0.4, f2_cutoff=3200, f2_res=0.15, f2_drive=0.3, f2_env=1.4, timbre_drift=0.30, xover_hz=120, **slots(VIB, (1, 2, 0.5), WHEEL, (8, 2, 0.6), MOT(4, 0.25)))
wave(9, "LED Funkenflug", "Wavefold Smooth", 0.20, "PM 1-2", hall(0.16, 1.6, 0.45, 15, 250), echo(0.22, 3, 0.38, 5200, 400), env(0.002, 0.5, 0.75, 0.18), flt(0.001, 0.3, 0.35, 0.18), VIBSET, osc2_level=0.45, osc2_pos=0.45, osc2_semi=12, osc2_fine=4,   # harder keys throw sparks
     f2_type=4, f2_cutoff=1300, f2_res=0.55, f2_drive=0.5, f2_env=2.4, timbre_drift=0.25, timbre_rate=0.65, voice_mode=1, glide=0.02, **slots(VIB, (5, 2, 0.9), (1, 24, 0.5), WHEEL, MOT(2, 0.7)))
# ---- pads (C3 chord)
wave(10, "PAD Morgenrot", "Analog Warmth", 0.45, "Phase Dispersed Saw", hall(0.34, 3.2, 0.50, 20, 200), wide(2, 9, 0.6), env(0.7, 2.0, 0.9, 1.8), flt(1.8, 3.0, 0.6, 1.8), osc2_level=0.6, osc2_pos=0.40, osc2_fine=6,                     # opens like a sunrise
     f2_type=3, ladder_comp=0.4, f2_cutoff=750, f2_res=0.15, f2_drive=0.25, f2_env=2.3, flt_attack_curve=2, timbre_drift=0.40, timbre_rate=0.4, lfo2_rate=0.08, xover_hz=80, **slots((4, 24, 0.5), WHEEL, MOT(2, 0.6)))
wave(10, "PAD Chorraum", "Vocal A-E-I-O-U", 0.35, "Formant A-O", hall(0.36, 4.0, 0.45, 30, 220), wide(2, 10, 0.7), env(0.45, 1.5, 0.9, 1.4), flt(0.5, 1.5, 0.7, 1.4), osc2_level=0.6, osc2_pos=0.50, osc2_fine=-6,                         # the choir walks through the vowels
     f2_type=4, f2_cutoff=3400, f2_res=0.12, f2_drive=0.2, f2_env=0.5, noise_level=0.04, noise_color=0.4, noise_hp=2500, timbre_drift=0.40, phase_mode=2, lfo_rate=0.09, lfo2_rate=0.13, xover_hz=80, **slots((3, 2, 0.9), (4, 24, 0.7), WHEEL, MOT(2, 0.6)))
wave(10, "PAD Eisblume", "Spectral Glass", 0.60, "Metallic Bell", hall(0.40, 5.0, 0.25, 25, 250), wide(1, 6, 0.5), env(0.20, 2.5, 0.75, 2.2), flt(0.2, 2.0, 0.5, 2.0), osc2_level=0.45, osc2_pos=0.25, osc2_semi=12, osc2_fine=4,       # cold and glassy, without weight
     filter_mode=1, cutoff=320, f2_type=4, f2_cutoff=5200, f2_res=0.20, f2_drive=0.1, f2_env=0.6, timbre_drift=0.45, phase_mode=2, lfo2_rate=0.16, xover_hz=80, **slots((4, 24, 0.7), (7, 2, 0.4), WHEEL, (8, 24, 0.6), MOT(22, 0.3)))
wave(10, "PAD Cellobogen", "Bowed String", 0.55, "Bowed String", hall(0.28, 2.8, 0.45, 15, 200), wide(2, 8, 0.55), env(0.28, 1.2, 0.9, 0.9), flt(0.35, 1.2, 0.65, 0.9), osc2_level=0.65, osc2_pos=0.15, osc2_semi=-12, osc2_fine=5,    # low strings, vibrato after the bow has settled
     lfo1_retrig=1, lfo_rate=4.7, lfo1_delay=700, lfo1_fade=900, f2_type=3, ladder_comp=0.4, f2_cutoff=1500, f2_res=0.14, f2_drive=0.35, f2_env=1.0, attack_curve=1, timbre_drift=0.45, timbre_rate=0.55, phase_mode=3, xover_hz=80, **slots((3, 1, 0.009), (1, 2, 0.5), WHEEL, MOT(24, 0.6), MOT(2, -0.5)))
wave(10, "PAD Moosgrund", "Morph B", 0.40, "Comb 2", hall(0.36, 2.4, 0.65, 10, 200), wide(2, 11, 0.7), env(0.5, 2.0, 0.85, 1.6), flt(0.6, 2.0, 0.5, 1.6), osc2_level=0.6, osc2_pos=0.30, osc2_fine=7,                                    # dark and soft, every note a little different
     f2_type=3, ladder_comp=0.5, f2_cutoff=650, f2_res=0.32, f2_drive=0.3, f2_env=0.9, timbre_drift=0.50, timbre_rate=0.45, phase_mode=2, voice_var=0.8, lfo2_rate=0.12, xover_hz=80, **slots((7, 2, 0.6), (4, 14, 0.18), (4, 24, 0.6), WHEEL, MOT(2, 0.6)))
# ---- spacey
wave(10, "SPC Nordlicht", "Comb Glide", 0.30, "Spectral Glass", hall(0.42, 6.0, 0.30, 40, 250), echo(0.40, 5, 0.62, 8000, 450, 1), wide(4, 14, 0.8), env(1.8, 3.0, 0.85, 5.5), flt(1.5, 3.0, 0.7, 5.0), osc2_level=0.55, osc2_pos=0.5, osc2_fine=6,   # curtains: two slow waves against each other
     f2_type=4, f2_cutoff=3600, f2_res=0.22, f2_drive=0.1, f2_env=0.8, timbre_drift=0.45, timbre_rate=0.4, chorus_mode=2, chorus_mix=0.45, lfo_rate=0.11, lfo2_rate=0.07, xover_hz=70, **slots((4, 2, 1.0), (3, 24, 0.8), WHEEL, (8, 2, 0.7), MOT(11, 0.25)))
wave(10, "SPC Tiefenrausch", "Harmonic Stack", 0.30, "Metallic Bell", hall(0.45, 6.0, 0.55, 30, 300), echo(0.35, 7, 0.65, 5000, 400), wide(3, 12, 0.9), env(2.2, 3.0, 0.9, 6.0), flt(2.5, 3.5, 0.6, 5.0), osc2_level=0.5, osc2_pos=0.45, osc2_semi=-12, osc2_fine=7,   # deep water, bells far below
     f2_type=3, ladder_comp=0.5, f2_cutoff=700, f2_res=0.38, f2_drive=0.35, f2_env=1.8, timbre_drift=0.50, timbre_rate=0.35, disp_amt=0.5, lfo2_rate=0.06, xover_hz=70, **slots((4, 14, 0.2), (4, 24, 0.9), WHEEL, MOT(2, 0.7)))
wave(10, "SPC Sternstaub", "PM 1-2", 0.25, "Comb 4", hall(0.40, 5.5, 0.30, 40, 250), echo(0.42, 5, 0.65, 9000, 500, 1), wide(2, 9, 1.0), env(0.9, 2.5, 0.7, 4.5), flt(0.8, 2.5, 0.5, 4.0), osc2_level=0.5, osc2_pos=0.5, osc2_semi=12, osc2_fine=5,   # twinkles: a quicker triangle moves the overtones of the upper voice
     f2_type=4, f2_cutoff=4600, f2_res=0.25, f2_drive=0.1, f2_env=0.6, timbre_drift=0.45, timbre_rate=0.7, chorus_mode=1, chorus_mix=0.5, lfo_shape=1, lfo_rate=1.7, lfo2_rate=0.09, xover_hz=70, **slots((3, 24, 0.7), (4, 2, 0.7), (7, 24, 0.5), WHEEL, (8, 24, 0.5), MOT(2, 0.7)))
# ---- arp / pluck
wave(11, "ARP Regentropfen", "Metallic Bell", 0.30, "Basic Shapes", echo(0.32, 3, 0.48, 8000, 500, 1), arp(3, 4, 0.8, 50, 1), env(0.001, 0.45, 0.0, 0.4), flt(0.001, 0.35, 0.0, 0.3), osc2_level=0.6, osc2_pos=0.0, osc2_semi=-12, osc2_fine=3,   # no drop like the other
     f2_type=4, f2_cutoff=2600, f2_res=0.18, f2_drive=0.15, f2_env=1.8, timbre_drift=0.30, phase_mode=1, spread=0.3, **slots((7, 2, 0.8), (6, 14, 0.2), (5, 14, 0.25), MOT(2, 0.6), WHEEL, (8, 2, 0.5)))
wave(11, "ARP Zahnrad", "Comb 4", 0.40, "Pulse", echo(0.24, 3, 0.40, 5500, 350), arp(0, 2, 0.5, 54, 1), env(0.001, 0.30, 0.15, 0.16), flt(0.001, 0.16, 0.08, 0.14), osc2_level=0.55, osc2_pw=0.18, osc2_fine=6,                          # teeth: a slow wave runs through the pattern
     f2_type=3, ladder_comp=0.4, f2_cutoff=850, f2_res=0.38, f2_drive=0.4, f2_env=2.8, timbre_drift=0.25, lfo_rate=0.35, lfo2_rate=0.21, **slots((3, 2, 0.8), (4, 25, 0.35), (5, 14, 0.25), WHEEL, MOT(14, 0.35)))
wave(7, "PLK Daumenklavier", "Harmonic Stack", 0.10, "PM 2-3", env(0.001, 1.1, 0.0, 0.35), flt(0.001, 0.6, 0.0, 0.3), osc2_level=0.65, osc2_pos=0.75, osc2_semi=19, osc2_fine=-4,                                                      # tine with a short bright tongue
     f2_type=4, f2_cutoff=1800, f2_res=0.15, f2_drive=0.2, f2_env=1.9, menv_a=0.5, menv_d=110, timbre_drift=0.30, phase_mode=1, **slots((2, 24, 0.8), (7, 2, 0.4), (5, 14, 0.25), MOT(24, 0.6), WHEEL, (8, 2, 0.5)))
wave(7, "PLK Nylon", "Formant E-I", 0.45, "Tilt Open", env(0.001, 0.9, 0.0, 0.2), flt(0.001, 0.45, 0.05, 0.2), osc2_level=0.55, osc2_pos=0.45, osc2_semi=-12, osc2_fine=-5,                                                                             # finger on a string: soft click, quickly darker
     click_level=0.10, click_ms=8, f2_type=3, ladder_comp=0.3, f2_cutoff=1000, f2_res=0.2, f2_drive=0.35, f2_env=2.8, menv_a=0.5, menv_d=160, timbre_drift=0.30, **slots((2, 2, 0.7), (5, 14, 0.25), (7, 24, 0.6), MOT(24, 0.6), MOT(2, 0.5), WHEEL))
assert max(_tables.values()) <= 3, _tables
print("wave 1, Core tables:", ", ".join(f"{k} {v}" for k, v in sorted(_tables.items(), key=lambda x: -x[1])))


# ------------------------------------------------------------------------------- wave 2 (Motor 3, step 5): 10 leads, 8 pads, 5 spacey, 5 keys and bells, 4 arps; no basses
# Each one is built from at least two of: width, oscillator 3 / PM, drawn curve, step modulator. Values are mine, checked with `WTSynthMeasure <dir> check`.
SINE = 1                                      # osc3_table "Classic" at position 0
def t3(n): return 32 + CORE.index(n)          # index in osc3_table (0 noise, 1 classic)
SYNC_ = {"free": 0, "1/16": 1, "1/8": 2, "3/16": 3, "1/4": 4, "3/8": 5, "1/2": 6, "1": 7, "2": 8, "4": 9, "8": 10}
RATE_ = {"1/32": 0, "1/16T": 1, "1/16": 2, "1/8T": 3, "1/8": 4, "3/16": 5, "1/4": 6, "1/2": 7, "1": 8}
def osc3(level, table, pos=0.0, semi=0, fine=0.0, route=0): return dict(osc3_level=level, osc3_table=table, osc3_pos=pos, osc3_semi=semi, osc3_fine=fine, osc3_route=route)
def pmenv(amt, a, d): return dict(pm_env_amt=amt, pm_env_a=a, pm_env_d=d)
def width(w, uni=1, det=12, spr=0.5, voices=0.0): return dict(voice_width=w, osc2_unison=uni, osc2_detune=det, osc2_spread=spr, voice_spread=voices)
def curve(k, sync, mode, *pts, loop=0.0, hz=0.5):
    """pts: (place 0..1, height -1..1[, bend of the piece that starts here]); sync 'free' takes hz; mode 0 running, 1 per note, 2 once per note"""
    d = {f"curve{k}_sync": SYNC_[sync], f"curve{k}_rate": hz, f"curve{k}_mode": mode, f"curve{k}_loop": loop, f"curve{k}_n": len(pts)}
    assert pts[0][0] == 0 and pts[-1][0] == 1 and [p[0] for p in pts] == sorted(p[0] for p in pts)
    for i, p in enumerate(pts, 1):
        if 1 < i < 16: d[f"c{k}_x{i}"] = p[0]
        d[f"c{k}_y{i}"] = p[1]
        if i < len(pts) : d[f"c{k}_b{i}"] = p[2] if len(p) > 2 else 0.0
    return d
def steps(rate, vals, smooth=0.0, swing=50, mode=0): return {**dict(step_rate=RATE_[rate], step_n=len(vals), step_smooth=smooth, step_swing=swing, step_mode=mode), **{f"st_v{i}": v for i, v in enumerate(vals, 1)}}
def lfo3(shape, mode, hz=2.0, sync="free", fade=0): return dict(lfo3_shape=shape, lfo3_mode=mode, lfo3_rate=hz, lfo3_sync=SYNC_[sync], lfo3_fade=fade)
def env34(k, a, d, s, r): return {f"env{k}_a": a, f"env{k}_d": d, f"env{k}_s": s, f"env{k}_r": r}
_tables.clear(); _pure_sine_free = True        # the limit counts within one wave
PIT, POS, CUT, POS2, PM_ALL, WID, O3L, O3P, O3POS, LIV, HTIME = 1, 2, 14, 24, 30, 26, 27, 28, 29, 31, 32
FENV, MENV, L1, L2, VEL, KEY, RND, WH, GRIT, MO, AT, L3, E3, E4, C1, C2, ST = range(1, 18)

# ---- leads (C4)
wave(9, "LED Nordwind", "Saw to Square", 0.15, "Phase Dispersed Saw", hall(0.18, 1.8, 0.45, 20, 250), echo(0.18, 3, 0.34, 4500, 350), width(0.9, 3, 14, 0.7), osc3(0.28, 0, 0.62), env(0.006, 0.6, 0.85, 0.22), flt(0.004, 0.5, 0.5, 0.2), VIBSET,
     curve(1, "2", 0, (0, -0.8, 0.3), (0.55, 0.9, -0.2), (0.8, 0.2), (1, -0.8)), osc2_level=0.75, osc2_pos=0.25, osc2_fine=5,      # a cold wind: the overtones rise and fall over two bars
     f2_type=3, ladder_comp=0.4, f2_cutoff=2300, f2_res=0.18, f2_drive=0.3, f2_env=1.1, timbre_drift=0.30, voice_mode=2, glide=0.06, **slots(VIB, (C1, POS, 0.45), (C1, CUT, 0.18), (C1, O3L, 0.2), WHEEL, MOT(POS2, 0.7), MOT(CUT, 0.15)))
wave(9, "LED Glutfaden", "Basic Shapes", 0.12, "Analog Warmth", hall(0.18, 1.6, 0.50, 15, 250), width(0.55), osc3(0.80, SINE, 0.0, 19, 2, 1), pmenv(0.65, 2, 1500), env(0.012, 0.7, 0.8, 0.2), flt(0.02, 0.6, 0.6, 0.2), VIBSET,
     osc2_level=0.65, osc2_pos=0.72, osc2_fine=-6, f2_type=4, f2_cutoff=5400, f2_res=0.18, f2_drive=0.35, f2_env=0.8, timbre_drift=0.35, voice_mode=2, glide=0.05,   # a filament: glows up with the touch, then cools down
     **slots(VIB, (VEL, PM_ALL, 0.5), (AT, O3L, 0.4), WHEEL, (WH, O3L, 0.35), MOT(O3L, 0.4), MOT(POS2, -0.4)))
wave(9, "LED Scherenschnitt", "Pulse Narrowing", 0.35, "Pulse", hall(0.14, 1.5, 0.45, 15, 300), echo(0.22, 3, 0.36, 5000, 400), osc3(0.35, t3("Comb 2"), 0.4, 12, 3), env(0.001, 0.4, 0.7, 0.1), flt(0.001, 0.22, 0.25, 0.1), VIBSET,
     steps("1/16", [1, -0.6, -0.6, 0.5, -0.6, -0.6, 1, -0.6, 0.2, -0.6, 0.6, -0.6, -0.6], 0.15), osc2_level=0.6, osc2_pw=0.22, osc2_semi=-12, osc2_fine=3,     # deliberately narrow and sharp: thirteen cuts against the bar
     f2_type=4, f2_cutoff=1900, f2_res=0.45, f2_drive=0.45, f2_env=1.8, timbre_drift=0.20, voice_mode=1, glide=0.02, **slots(VIB, (ST, POS, 0.5), (ST, CUT, 0.16), WHEEL, MOT(25, 0.6), MOT(O3L, 0.4)))
wave(9, "LED Zitterpappel", "Formant A-O", 0.55, "Morph B", hall(0.22, 2.2, 0.40, 20, 250), width(0.8, 2, 10, 0.8), osc3(0.30, 0, 0.55, 0, 0, 0), env(0.02, 0.6, 0.85, 0.25), flt(0.03, 0.5, 0.6, 0.2),
     lfo3(0, 1, 6.2, "free", 900), osc2_level=0.7, osc2_pos=0.35, osc2_fine=-7, f2_type=4, f2_cutoff=3800, f2_res=0.15, f2_drive=0.25, f2_env=0.7, timbre_drift=0.40, timbre_rate=0.65, side_mono_hz=190, voice_mode=2, glide=0.05,   # aspen leaves: the tremor sets in late, in loudness, breath and width at once
     **slots((L3, 18, 0.22), (L3, WID, 0.25), (L3, O3L, 0.12), (L3, PIT, 0.008), WHEEL, (WH, O3L, 0.2), (WH, POS2, 0.6), MOT(POS, 0.8), MOT(POS2, 0.5)))
wave(9, "LED Doppelhelix", "Formant E-I", 0.50, "Square to Hollow", hall(0.20, 2.0, 0.40, 20, 250), echo(0.18, 4, 0.35, 5000, 400, 1), width(0.7, 2, 9, 0.6), env(0.008, 0.6, 0.85, 0.22), flt(0.006, 0.5, 0.6, 0.2), VIBSET,
     curve(1, "1", 0, (0, -1), (0.5, 1), (1, -1)), curve(2, "1", 0, (0, 0), (0.25, 1), (0.75, -1), (1, 0)), osc2_level=0.8, osc2_pos=0.5, osc2_semi=-12, osc2_fine=6,       # two strands wind around each other: position against position, a quarter turn apart in width
     f2_type=3, ladder_comp=0.5, f2_cutoff=1900, f2_res=0.38, f2_drive=0.3, f2_env=0.9, timbre_drift=0.25, voice_mode=2, glide=0.07, **slots(VIB, (C1, POS, 0.8), (C1, POS2, -0.8), (C2, WID, 0.3), WHEEL, MOT(CUT, 0.2), MOT(POS2, 0.5)))
wave(9, "LED Stahlseil", "Comb 4", 0.55, "Basic Shapes", hall(0.18, 2.0, 0.35, 20, 300), echo(0.16, 4, 0.34, 5500, 400), osc3(0.45, SINE, 0.0, 19, 6, 2), pmenv(0.6, 0, 900), env(0.002, 0.9, 0.75, 0.22), flt(0.001, 0.6, 0.5, 0.2), VIBSET, wide(3, 11, 0.8), curve(1, "free", 2, (0, 1, -0.3), (0.12, -0.8), (0.28, 0.55), (0.46, -0.35), (0.68, 0.18), (1, 0), hz=1.6),
     osc2_level=0.68, osc2_pos=0.0, osc2_semi=12, osc2_fine=4, osc2_route=PM, f2_type=4, f2_cutoff=2700, f2_res=0.50, side_mono_hz=190, f2_drive=0.35, f2_env=0.6, timbre_drift=0.25, voice_mode=1, glide=0.03,      # a struck steel rope: three oscillators in a chain, and the rope swings out after the hit
     **slots(VIB, (C1, PM_ALL, 0.45), (C1, CUT, 0.14), (C1, PIT, 0.02), (VEL, PM_ALL, 0.5), (5, CUT, 0.15), WHEEL, (WH, PM_ALL, 0.4), MOT(POS, 0.8), MOT(O3L, 0.4)))
wave(9, "LED Waldhorn", "Tilt Open", 0.30, "Reed Nasal", hall(0.22, 2.2, 0.50, 25, 200), osc3(0.10, 0, 0.35, 0, 0, 0), env(0.045, 0.6, 0.88, 0.22), flt(0.11, 0.7, 0.55, 0.2), VIBSET, env34(3, 0.002, 0.14, 0.0, 0.1), curve(1, "free", 2, (0, -1, -0.6), (0.35, 0.35), (0.6, 0.0), (1, 0.1), hz=2.2),
     osc2_level=0.55, osc2_pos=0.20, osc2_fine=2, f2_type=3, ladder_comp=0.5, f2_cutoff=620, f2_res=0.12, f2_drive=0.4, f2_env=2.1, flt_attack_curve=2, timbre_drift=0.30, voice_mode=2, glide=0.04,   # deliberately narrow: one player, breath first, the tone settles from below
     **slots(VIB, (C1, PIT, 0.05), (E3, O3L, 0.5), (AT, CUT, 0.3), (VEL, CUT, 0.15), WHEEL, MOT(POS2, 0.6), MOT(POS, 0.4)))
wave(9, "LED Leuchtspur", "Wavefold Smooth", 0.30, "Saw to Square", hall(0.18, 1.8, 0.45, 20, 250), echo(0.24, 5, 0.40, 5000, 400, 1), width(0.95, 2, 12, 0.6), osc3(0.35, t3("Basic Shapes"), 0.35, 7, -4), env(0.004, 0.6, 0.85, 0.25), flt(0.002, 0.5, 0.5, 0.2), VIBSET,
     curve(1, "free", 2, (0, -1, -0.5), (0.25, 0.12), (0.45, 0), (1, 0), hz=3.0), osc2_level=0.7, osc2_pos=0.60, osc2_fine=7, f2_type=4, f2_cutoff=2600, f2_res=0.30, f2_drive=0.35, f2_env=1.4, timbre_drift=0.30, voice_mode=2, glide=0.05,      # tracer: every note shoots up into place, a fifth shines along
     **slots(VIB, (C1, PIT, 0.42), (C1, O3L, 0.3), WHEEL, (WH, POS, 0.5), MOT(POS, 0.8), MOT(O3L, 0.35)))
wave(9, "LED Brandung", "Phase Dispersed Saw", 0.55, "Analog Warmth", hall(0.22, 2.0, 0.45, 20, 250), echo(0.18, 3, 0.35, 4800, 350), wide(3, 13, 0.35), width(0.8, 5, 17, 0.45, 0.4), env(0.005, 0.5, 0.88, 0.28), flt(0.003, 0.4, 0.5, 0.25),
     curve(1, "1/2", 0, (0, 1, -0.5), (1, -1)), osc2_level=0.85, osc2_pos=0.80, osc2_semi=12, osc2_fine=-5, side_mono_hz=190, f2_type=3, ladder_comp=0.35, f2_cutoff=3000, f2_res=0.12, f2_drive=0.25, f2_env=1.2, timbre_drift=0.25, xover_hz=120,        # surf for chords: rolls back twice a bar like behind a kick
     **slots((C1, CUT, -0.14), (C1, 18, -0.16), (VEL, CUT, 0.12), WHEEL, (WH, POS, -0.9), (WH, POS2, -0.8), MOT(4, 0.2), MOT(CUT, -0.3)))
wave(9, "LED Flackerlicht", "Harmonic Stack", 0.45, "Comb 2", hall(0.18, 1.6, 0.40, 15, 300), echo(0.22, 3, 0.38, 6000, 400), width(1.0), osc3(0.50, t3("Metallic Bell"), 0.3, 19, 5), env(0.002, 0.5, 0.75, 0.15), flt(0.001, 0.3, 0.4, 0.15), VIBSET,
     steps("1/16", [-0.4, -0.8, 0.0, -0.8, 0.2, 1.0, -0.6, 0.4, 0.2, -0.4, 0.2, 0.8, 1.0], 0.0, 56), osc2_level=0.75, osc2_pos=0.55, osc2_fine=-5, f2_type=4, f2_cutoff=950, f2_res=0.60, f2_drive=0.4, f2_env=1.7, timbre_drift=0.25, voice_mode=1, glide=0.02,   # flicker after the digits of pi
     **slots(VIB, (ST, CUT, 0.28), (ST, O3L, 0.30), (VEL, CUT, 0.15), WHEEL, MOT(POS2, 0.8), MOT(O3P, 1.0)))

# ---- pads (chords around C3 to C4)
wave(10, "PAD Weitblick", "Pulse Narrowing", 0.20, "Tilt Open", hall(0.34, 3.6, 0.45, 25, 200), width(1.0, 3, 11, 0.8, 0.5), wide(2, 8, 0.6), osc3(0.40, t3("Pulse Narrowing"), 0.6, 19, 4), env(0.6, 2.0, 0.9, 1.8), flt(1.2, 2.5, 0.65, 1.8), curve(1, "4", 0, (0, -0.9, 0.2), (0.6, 0.9, -0.2), (1, -0.9)),
     osc2_level=0.75, osc2_pos=0.55, osc2_semi=-12, osc2_fine=-6, f2_type=4, f2_cutoff=1500, f2_res=0.35, side_mono_hz=210, f2_drive=0.2, f2_env=1.2, timbre_drift=0.40, timbre_rate=0.4, xover_hz=80,        # the horizon: as wide as it gets, opens over four bars
     **slots((C1, CUT, 0.16), (C1, POS2, 0.5), WHEEL, (WH, POS, 0.4), MOT(POS2, -0.8), MOT(LIV, 0.4)))
wave(10, "PAD Nebelbank", "Comb Glide", 0.60, "Formant A-O", hall(0.38, 4.2, 0.55, 30, 220), width(0.8, 2, 12, 0.8, 0.4), osc3(0.40, 0, 0.30), env(1.1, 2.5, 0.88, 2.4), flt(1.6, 3.0, 0.6, 2.2), curve(1, "8", 0, (0, -1), (0.3, 0.4, 0.3), (0.55, -0.2), (0.8, 1), (1, -1)),
     osc2_level=0.7, osc2_pos=0.35, osc2_fine=7, f2_type=4, f2_cutoff=1700, f2_res=0.20, f2_drive=0.15, f2_env=0.9, timbre_drift=0.45, timbre_rate=0.35, xover_hz=80,                  # fog that thickens and lifts over eight bars
     **slots((C1, O3L, 0.25), (C1, O3POS, 0.6), (C1, POS, 0.6), (L2, POS2, 0.5), WHEEL, MOT(O3L, 0.35), MOT(POS2, 0.8)), lfo2_rate=0.11)
wave(10, "PAD Samtpfote", "Basic Shapes", 0.30, "Morph B", hall(0.32, 3.0, 0.60, 15, 200), width(0.7, 2, 8, 0.6, 0.3), osc3(0.10, t3("Tilt Open"), 0.2, 12, -4), env34(3, 2.5, 3.0, 0.7, 1.5), env(0.35, 1.8, 0.88, 1.3), flt(0.5, 2.0, 0.55, 1.3),
     osc2_level=0.6, osc2_pos=0.15, osc2_semi=-12, osc2_fine=5, f2_type=3, ladder_comp=0.5, f2_cutoff=900, f2_res=0.10, f2_drive=0.3, f2_env=0.9, timbre_drift=0.45, xover_hz=80,                    # velvet: dark, after two seconds a soft octave comes out from underneath
     **slots((E3, O3L, 0.55), (E3, CUT, 0.12), (VEL, CUT, 0.12), WHEEL, MOT(POS, 0.7), MOT(O3L, 0.3)))
wave(10, "PAD Gezeiten", "Bowed String", 0.40, "Square to Hollow", hall(0.34, 3.4, 0.45, 25, 200), width(0.75, 3, 10, 0.32, 0.3), wide(2, 7, 0.22), env(0.8, 2.0, 0.92, 2.0), flt(0.8, 2.0, 0.7, 2.0), curve(1, "2", 0, (0, -1, 0.45), (0.45, 1), (0.55, 1, -0.45), (1, -1)),
     osc2_level=0.7, osc2_pos=0.45, osc2_fine=-5, f2_type=3, ladder_comp=0.4, f2_cutoff=1300, f2_res=0.22, f2_drive=0.3, f2_env=0.7, timbre_drift=0.35, xover_hz=80,                                  # tide: brightness and width swell together every two bars
     **slots((C1, CUT, 0.30), (C1, WID, 0.45), (C1, 18, 0.12), WHEEL, MOT(POS, 0.8), MOT(8, 0.2)))
wave(10, "PAD Kathedrale", "Harmonic Stack", 0.20, "Vocal A-E-I-O-U", hall(0.42, 5.5, 0.45, 35, 220), width(0.9, 2, 7, 0.7, 0.6), osc3(0.30, t3("Harmonic Stack"), 0.1, 19, 2), env(0.25, 1.5, 0.92, 1.6), flt(0.3, 1.5, 0.75, 1.6),
     lfo3(0, 0, 0.13), osc2_level=0.65, osc2_pos=0.25, osc2_fine=4, f2_type=4, f2_cutoff=3000, f2_res=0.10, f2_drive=0.15, f2_env=0.5, timbre_drift=0.40, xover_hz=80, lfo2_rate=0.09,       # pipes and voices in a stone room, a twelfth on top
     **slots((L3, POS2, 0.8), (L3, WID, 0.15), (L2, O3L, 0.15), WHEEL, MOT(O3L, 0.35), MOT(POS, 0.6), MOT(HTIME, 0.3)))
wave(10, "PAD Windharfe", "Spectral Glass", 0.35, "Tilt Open", hall(0.38, 4.5, 0.35, 25, 250), width(0.85, 2, 9, 0.8, 0.4), osc3(0.68, t3("Basic Shapes"), 0.1, 24, 3), env(0.45, 2.0, 0.85, 2.0), flt(0.5, 2.0, 0.6, 2.0),
     steps("1/8", [0, 7 / 12, 1, 0, 4 / 12 + 0.0, 1, 7 / 12, -5 / 12, 0, 1, 7 / 12], 0.0), osc2_level=0.7, osc2_pos=0.35, osc2_fine=-6, f2_type=4, f2_cutoff=2800, f2_res=0.24, side_mono_hz=190, f2_drive=0.1, f2_env=0.6, timbre_drift=0.40, xover_hz=80, lfo2_rate=0.14,   # wind harp: the third oscillator plucks a line of harmonics above the chord
     **slots((ST, O3P, 1.0), (L2, POS, 0.6), (L2, O3L, 0.12), WHEEL, MOT(O3L, 0.35), MOT(POS2, 0.7)))
wave(10, "PAD Polarnacht", "PM 1-2", 0.20, "Bowed String", hall(0.40, 5.0, 0.40, 30, 220), width(0.9, 2, 10, 0.7, 0.4), osc3(0.30, SINE, 0.0, 7, 3, 1), env(1.4, 3.0, 0.88, 3.0), flt(1.5, 3.0, 0.6, 3.0), curve(1, "4", 0, (0, -1, 0.5), (0.35, 0.3), (0.5, -0.3), (0.85, 1, -0.5), (1, -1)),
     osc2_level=0.7, osc2_pos=0.65, osc2_fine=5, f2_type=3, ladder_comp=0.4, f2_cutoff=1900, f2_res=0.15, f2_drive=0.2, f2_env=0.7, timbre_drift=0.45, timbre_rate=0.35, xover_hz=80,                # polar night: light plays over a dark sky, made by frequency modulation alone
     **slots((C1, O3L, 0.28), (C1, POS2, -0.5), WHEEL, (WH, O3L, 0.2), MOT(O3L, 0.35), MOT(POS2, -0.7)))
wave(10, "PAD Herbstlaub", "Reed Nasal", 0.55, "PM 2-3", hall(0.32, 2.8, 0.50, 15, 220), width(0.75, 2, 12, 0.9, 0.7), env(0.30, 1.5, 0.85, 1.4), flt(0.35, 1.5, 0.55, 1.4), steps("1/4", [0.7, -0.3, 0.1, -0.9, 0.4, 1.0, -0.6, 0.0, -0.2, 0.8, -1.0, 0.3, 0.5], 0.9),
     osc2_level=0.65, osc2_pos=0.40, osc2_semi=12, osc2_fine=-8, f2_type=4, f2_cutoff=1500, f2_res=0.48, f2_drive=0.3, f2_env=1.0, timbre_drift=0.50, timbre_rate=0.55, voice_var=0.7, xover_hz=80,       # leaves: no two notes the same, the wind moves them unevenly
     **slots((ST, CUT, 0.14), (ST, POS2, 0.6), (RND, POS, 0.8), (RND, CUT, 0.12), WHEEL, MOT(POS2, 0.8), MOT(POS, -0.7), MOT(4, 0.15)))

# ---- spacey
wave(10, "SPC Raumfahrer", "Vocal A-E-I-O-U", 0.60, "Comb Glide", hall(0.42, 5.0, 0.40, 40, 250), echo(0.38, 5, 0.58, 7000, 450, 1), width(1.0, 3, 15, 0.9, 0.6), osc3(0.0, 0, 0.6), env(0.9, 2.5, 0.85, 4.0), flt(1.0, 2.5, 0.6, 3.5),
     steps("1/8", [1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0], 0.25), osc2_level=0.7, osc2_pos=0.45, osc2_fine=8, f2_type=4, f2_cutoff=2600, f2_res=0.25, f2_drive=0.1, f2_env=0.6, timbre_drift=0.45, xover_hz=70, lfo2_rate=0.07,        # radio traffic: short puffs of noise run through a slow choir
     **slots((ST, O3L, 0.45), (ST, O3POS, -0.5), (L2, POS, 0.9), (L2, POS2, -0.7), WHEEL, MOT(POS, -0.9), MOT(CUT, 0.15), MOT(HTIME, 0.4)))
wave(10, "SPC Zeitlupe", "Phase Dispersed Saw", 0.75, "PM 2-3", hall(0.45, 6.0, 0.45, 20, 280), width(0.9, 2, 13, 0.9, 0.5), env(0.05, 2.0, 0.9, 4.5), flt(0.5, 2.0, 0.8, 4.0), curve(1, "1", 1, (0, -1, 0.75), (0.92, 1, -0.3), (1, -1)), curve(2, "8", 0, (0, -1), (0.5, 1), (1, -1)),
     osc2_level=0.65, osc2_pos=0.30, osc2_fine=-6, f2_type=3, ladder_comp=0.4, f2_cutoff=900, f2_res=0.25, f2_drive=0.25, f2_env=0.3, timbre_drift=0.40, chorus_mode=1, chorus_mix=0.35, xover_hz=70,         # slow motion backwards: every note swells like a tape run in reverse, again and again
     **slots((C1, CUT, 0.45), (C1, 18, 0.48), (C2, POS2, 0.9), WHEEL, MOT(POS2, 0.8), MOT(CUT, 0.15)))
wave(10, "SPC Quallentanz", "Morph B", 0.70, "Spectral Glass", hall(0.28, 5.0, 0.35, 30, 250), echo(0.35, 7, 0.55, 7000, 450), width(0.6, 2, 11, 0.3, 0.3), osc3(0.45, SINE, 0.0, 12, -5, 0), env(0.7, 2.5, 0.85, 3.5), flt(0.8, 2.5, 0.6, 3.5),
     curve(1, "1/2", 0, (0, -1, -0.7), (0.3, 1, 0.2), (1, -1)), curve(2, "4", 0, (0, -1), (0.4, 0.7), (0.6, 0.1), (1, -1)), osc2_level=0.75, osc2_pos=0.55, osc2_semi=12, osc2_fine=5, f2_type=4, f2_cutoff=1500, f2_res=0.42, f2_drive=0.1, f2_env=0.5, timbre_drift=0.45, xover_hz=70,   # jellyfish: a quick push, a long glide, width follows the pulse
     **slots((C1, WID, 0.4), (C1, CUT, 0.20), (C1, O3L, 0.15), (C2, POS, 0.8), WHEEL, (WH, POS, -0.9), MOT(POS, 0.8), MOT(O3P, 0.584)))
wave(10, "SPC Echolot", "Metallic Bell", 0.45, "Basic Shapes", hall(0.45, 6.0, 0.40, 40, 300), echo(0.45, 7, 0.66, 5000, 500, 1), osc3(0.55, SINE, 0.0, 26, 8, 2), pmenv(0.9, 0, 500), width(0.8), env(0.004, 3.5, 0.35, 5.0), flt(0.002, 2.0, 0.3, 4.0), steps("1/2", [1, -0.4, -1, -0.7, 0.3], 0.1),
     osc2_level=0.8, osc2_pos=0.05, osc2_semi=12, osc2_fine=4, f2_type=4, f2_cutoff=2300, f2_res=0.35, f2_drive=0.1, f2_env=0.8, timbre_drift=0.45, chorus_mode=2, chorus_mix=0.3, xover_hz=70,              # sonar: a ping, then the depth answers in another colour every half bar
     **slots((ST, POS, 0.8), (ST, CUT, 0.18), (VEL, PM_ALL, 0.6), WHEEL, (WH, O3L, 0.4), (WH, POS, -0.9), MOT(O3L, 0.4), MOT(POS, 0.7)))
wave(10, "SPC Kometenschweif", "Tilt Open", 0.70, "Harmonic Stack", hall(0.44, 5.0, 0.35, 30, 280), echo(0.32, 5, 0.55, 8000, 450), width(0.95, 3, 13, 0.9, 0.4), osc3(0.05, 0, 0.85), env34(3, 0.01, 3.5, 0.0, 3.0), env(0.02, 3.0, 0.75, 5.0), flt(0.01, 3.5, 0.25, 4.0),
     osc2_level=0.7, osc2_pos=0.50, osc2_semi=7, osc2_fine=-5, f2_type=3, ladder_comp=0.4, f2_cutoff=850, f2_res=0.25, side_mono_hz=190, f2_drive=0.2, f2_env=2.6, timbre_drift=0.45, xover_hz=70, lfo2_rate=0.08,        # comet: a bright head, a tail of dust that sinks while the hall grows
     **slots((E3, O3L, 0.40), (E3, O3POS, 0.6), (E3, HTIME, -0.35), (L2, POS2, 0.8), WHEEL, MOT(O3L, 0.3), MOT(CUT, 0.25)))

# ---- keys and bells: the touch decides
wave(11, "KEY Mondklavier", "Basic Shapes", 0.0, "Basic Shapes", hall(0.16, 1.8, 0.45, 15, 250), osc3(0.24, SINE, 0.0, 36, 0, 1), pmenv(0.85, 0, 260), width(0.7), lfo3(0, 1, 5.0, "free", 300), env(0.001, 2.4, 0.0, 0.25), flt(0.001, 1.2, 0.1, 0.25),
     osc2_level=0.5, osc2_pos=0.08, osc2_fine=4, f2_type=3, ladder_comp=0.3, f2_cutoff=2200, f2_res=0.05, f2_drive=0.35, f2_env=0.9, timbre_drift=0.25, phase_mode=1, vel_amp=0.8,                                              # electric tines: soft keys are round, hard ones ring and bark
     **slots((VEL, O3L, 0.35), (VEL, CUT, 0.35), (VEL, 9, 0.35), (L3, 19, 0.35, WH), (WH, POS2, 0.6), (WH, O3L, 0.5), MOT(O3L, 0.4), MOT(POS2, 0.6)))
wave(11, "KEY Glasklavier", "Spectral Glass", 0.15, "PM 1-2", hall(0.20, 2.4, 0.35, 20, 250), osc3(0.25, SINE, 0.0, 19, 4, 2), pmenv(0.8, 0, 450), width(0.9, 1, 12, 0.5, 0.4), env(0.001, 2.0, 0.0, 0.35), flt(0.001, 0.9, 0.05, 0.3),
     osc2_level=0.6, osc2_pos=0.10, osc2_fine=-4, f2_type=4, f2_cutoff=1500, f2_res=0.12, f2_drive=0.15, f2_env=1.6, timbre_drift=0.30, phase_mode=1, vel_amp=0.8,                                                                  # hammers on glass, wide open
     **slots((VEL, CUT, 0.45), (VEL, PM_ALL, 0.6), (VEL, POS, 0.4), WHEEL, (WH, POS2, 0.6), MOT(POS2, 0.8), MOT(O3L, 0.4)))
wave(11, "KEY Holzorgel", "Square to Hollow", 0.60, "Harmonic Stack", hall(0.20, 2.0, 0.50, 15, 250), osc3(0.0, 0, 0.55), env34(3, 0.001, 0.06, 0.0, 0.05), width(0.6, 2, 6, 0.7), curve(1, "free", 0, (0, -1, 0.15), (0.5, 1, -0.15), (1, -1), hz=1.1), env(0.004, 0.5, 0.85, 0.08), flt(0.002, 0.3, 0.6, 0.08),
     osc2_level=0.6, osc2_pos=0.15, osc2_fine=3, f2_type=3, ladder_comp=0.4, f2_cutoff=850, f2_res=0.10, f2_drive=0.4, f2_env=0.8, timbre_drift=0.25, vel_amp=0.6,                                                                  # wooden pipes with a chiff, a slowly turning cabinet
     **slots((E3, O3L, 0.6, VEL), (C1, WID, 0.35), (C1, 18, 0.10), (VEL, CUT, 0.7), (VEL, POS2, 0.5), WHEEL, (WH, POS, -0.9), MOT(POS2, 0.9), MOT(CUT, 0.15)))
wave(11, "BEL Turmuhr", "Metallic Bell", 0.10, "PM 2-3", hall(0.32, 4.5, 0.40, 30, 250), osc3(0.40, SINE, 0.0, 17, 35, 1), pmenv(0.7, 0, 1800), width(0.85, 1, 12, 0.5, 0.3), env(0.001, 5.0, 0.0, 2.5), flt(0.001, 3.0, 0.05, 2.0),
     osc2_level=0.6, osc2_pos=0.15, osc2_semi=-12, osc2_fine=6, f2_type=4, f2_cutoff=2000, f2_res=0.08, f2_drive=0.1, f2_env=1.4, timbre_drift=0.35, phase_mode=1, vel_amp=0.8,                                                       # tower clock: not quite in tune with itself, bright strike, long dark hum
     **slots((VEL, PM_ALL, 0.7), (VEL, CUT, 0.45), (KEY, PM_ALL, -0.25), WHEEL, (WH, O3L, 0.3), MOT(O3L, 0.45), MOT(POS2, 0.6)))
wave(11, "BEL Schneekugel", "Basic Shapes", 0.05, "Spectral Glass", hall(0.36, 4.0, 0.25, 25, 300), echo(0.22, 3, 0.42, 8000, 500, 1), osc3(0.18, t3("Metallic Bell"), 0.35, 24, 4), width(0.9, 2, 9, 0.8, 0.6), env(0.001, 2.8, 0.0, 1.8), flt(0.001, 1.5, 0.05, 1.5),
     steps("1/16", [1, -1, 0.2, -1, -1, 0.6, -1, -0.2, -1, 1, -1, -1, 0.4], 0.3), osc2_level=0.55, osc2_pos=0.20, osc2_semi=12, osc2_fine=-3, f2_type=4, f2_cutoff=2800, f2_res=0.10, f2_drive=0.05, f2_env=1.2, timbre_drift=0.35, phase_mode=1, vel_amp=0.8,   # snow globe: small bells, flakes glitter unevenly
     **slots((ST, O3L, 0.30), (VEL, CUT, 0.4), (VEL, O3L, 0.35), (VEL, POS2, 0.5), WHEEL, (WH, POS2, 0.9), (WH, O3L, 0.5), MOT(O3L, 0.3), MOT(POS, 0.35)))

# ---- arps and patterns
wave(11, "ARP Murmelbahn", "Reed Nasal", 0.60, "Pulse Narrowing", echo(0.26, 3, 0.42, 6000, 400, 1), arp(2, 2, 0.55, 54, 2), osc3(0.50, SINE, 0.0, 12, 2, 0), width(0.8), env(0.001, 0.40, 0.14, 0.2), flt(0.001, 0.2, 0.0, 0.15),
     steps("1/16", [1, -0.5, 0.0, 0.6, -0.5, 0.2, 1, -0.5, -0.2, 0.7, -0.5, 0.3, -0.5]), osc2_level=0.65, osc2_pos=0.30, osc2_fine=5, f2_type=4, f2_cutoff=850, f2_res=0.50, f2_drive=0.25, f2_env=2.2, timbre_drift=0.25,         # marble run: the accents roll on thirteen, the notes on sixteen
     **slots((ST, CUT, 0.28), (ST, POS2, 0.6), (VEL, CUT, 0.25), WHEEL, MOT(POS, 0.8), MOT(O3L, 0.4)))
wave(11, "ARP Kolibri", "Pulse Narrowing", 0.20, "Formant E-I", echo(0.24, 5, 0.40, 7000, 500, 1), arp(0, 0, 0.45, 50, 3), width(0.6, 2, 10, 0.6), env(0.001, 0.22, 0.22, 0.14), flt(0.001, 0.12, 0.2, 0.1), curve(1, "1", 0, (0, -1, 0.4), (0.7, 1), (0.75, -0.3), (1, 0.6)),
     osc2_level=0.7, osc2_pan=0.6, osc2_pos=0.45, osc2_fine=-6, f2_type=3, ladder_comp=0.35, f2_cutoff=1700, f2_res=0.30, f2_drive=0.3, f2_env=1.8, timbre_drift=0.25,                                                                          # humming bird: thirty-seconds, a drawn line leads them through the bar
     **slots((C1, CUT, 0.30), (C1, POS2, 0.7), (VEL, CUT, 0.2), WHEEL, MOT(POS, 0.8), MOT(8, 0.25)))
wave(11, "ARP Uhrwerk", "Comb 4", 0.55, "Square to Hollow", echo(0.28, 5, 0.42, 6000, 400, 1), osc3(0.25, 0, 0.7), width(0.7, 2, 9, 0.7, 0.4), env(0.002, 0.5, 0.9, 0.12), flt(0.001, 0.3, 0.6, 0.12),
     steps("1/16", [0, -1, -1, 0, -1, -1, 0, -1, -1, 0, -1, -1, 0, -1, -1, -1], 0.12, 54), curve(1, "2", 0, (0, -1), (0.6, 0.8), (1, -1)), osc2_level=0.7, osc2_pos=0.30, osc2_fine=6, f2_type=3, ladder_comp=0.4, f2_cutoff=2100, f2_res=0.30, f2_drive=0.35, f2_env=0.6, timbre_drift=0.25,   # clockwork without the arpeggiator: a held chord, chopped five in sixteen
     **slots((ST, 18, 1.0), (C1, CUT, 0.25), (C1, POS, 0.8), (VEL, CUT, 0.2), WHEEL, MOT(O3L, 0.4), MOT(POS, 0.8)))
wave(11, "ARP Spiegelsaal", "Reed Nasal", 0.25, "Comb Glide", echo(0.34, 4, 0.50, 6500, 450, 1), arp(4, 4, 0.7, 50, 2), osc3(0.35, t3("Basic Shapes"), 0.2, 0, 4), width(0.75, 2, 11, 0.8), env(0.002, 0.55, 0.1, 0.3), flt(0.001, 0.35, 0.05, 0.25),
     steps("1/8", [0, 1, 0, 7 / 12, 1, 0, 1, 7 / 12, 0, 0, 1], 0.0), osc2_level=0.65, osc2_pos=0.50, osc2_fine=-7, f2_type=4, f2_cutoff=1900, f2_res=0.22, f2_drive=0.2, f2_env=1.6, timbre_drift=0.30, lfo2_rate=0.17,          # hall of mirrors: the third oscillator jumps to fifths and octaves of its own accord
     **slots((ST, O3P, 1.0), (ST, 19, 0.4), (L2, POS2, 0.7), (VEL, CUT, 0.25), WHEEL, MOT(POS, 0.8), MOT(O3L, 0.4)))
assert max(_tables.values()) <= 4, _tables
print("wave 2, Core tables:", ", ".join(f"{k} {v}" for k, v in sorted(_tables.items(), key=lambda x: -x[1])))

# --------------------------------------------------------------------------------------- second engine, wave 1 (docs/Messung-Motor-2.md): 24 presets on the sounds of the library file
# "Sample" is the engine that plays an analysed recording; sounds are named by the identifier of docs/Klangliste.csv (Tools/werkklaenge/bauen.py, kennung).
WERK = 14
SOUNDS = {}
_ids = set()
import csv as _csv, unicodedata as _ud
def kennung(name):
    t = _ud.normalize("NFKD", name.lower()).encode("ascii", "ignore").decode(); return "-".join("".join(c if c.isalnum() else " " for c in t).split())
for _r in _csv.DictReader(open(os.path.join(ROOT, "docs", "Klangliste.csv"), encoding="utf-8"), delimiter=";"):
    if _r["welle"] == "1": _ids.add(kennung(_r["name"]))
SPL, SPP, SPO, SPT, SPH, SPF, SPW, SPS, SPE, SPI, AB = 34, 35, 36, 37, 38, 39, 42, 43, 44, 45, 46          # matrix targets: level, pitch, position, tempo, tone/breath, formant, width, stretch, even/odd, tilt, A>B
MENV, L1, L2_, RND, AFT, KEYT = 2, 3, 4, 7, 11, 6
SBASE = dict(LP1, osc1_level=0, spc_level=1.0, f2_type=4, f2_cutoff=9000, f2_res=0.05, f2_drive=0.05)
def werk(name, a, b, *more, **kw):
    assert a in _ids and (b is None or b in _ids), (name, a, b)
    SOUNDS[name] = (a, b); mk(WERK, name, SBASE, **{**{k: v for m in more for k, v in m.items()}, **kw})
SVIB = dict(lfo1_retrig=1, lfo_rate=5.1, lfo1_delay=650, lfo1_fade=900); SV = (L1, SPP, 0.016)            # a late, small vibrato
SW = (8, SPI, 0.4)                            # mod wheel: brighter (the filter of these presets is open already)
# ---- pads: the second sound comes in by itself (slow LFO, envelope) or with Motion
werk("PAD Klosterhof", "chor-alt-ee", "pfeifenorgel", hall(0.40, 4.5, 0.35, 30, 220), env(0.5, 2, 0.95, 1.8), spc_morph=0.40, spc_width=0.6, spc_tempo=0.7, spc_nature=0.8, spc_tilt=-0.8, lfo2_rate=0.07, f2_cutoff=6500,
     **slots((L2_, AB, 0.35), (VEL, 14, 0.25), SW, MOT(AB, 0.6), MOT(SPW, 0.3)))
werk("PAD Polarchor", "weinglas-gerieben", "chor-sopran-ee", hall(0.42, 5.0, 0.25, 35, 260), env(0.8, 2, 0.95, 2.4), spc_morph=0.05, spc_width=0.8, spc_tempo=0.6, spc_tilt=-0.5, menv_a=2000, menv_d=5000, lfo2_rate=0.09,
     **slots((MENV, AB, 0.75), (L2_, SPO, 0.10), (VEL, 14, 0.25), SW, MOT(SPS, 0.25), MOT(SPH, -0.35)))
werk("PAD Bogenlicht", "vibrafon-gestrichen", "psalter-gestrichen", hall(0.36, 4.0, 0.30, 25, 240), env(0.6, 2, 0.95, 2.0), spc_morph=0.45, spc_width=0.7, spc_tempo=0.6, spc_tilt=-1.0, lfo2_rate=0.11,
     **slots((L2_, AB, 0.45), (VEL, 14, 0.25), SW, MOT(SPI, 0.5), MOT(AB, 0.5)))
werk("PAD Cellonebel", "cellogruppe-vibrato", "chor-bass-ah", hall(0.36, 3.6, 0.40, 25, 200), env(0.7, 2, 0.95, 1.6), spc_morph=0.15, spc_width=0.65, spc_tempo=0.8, spc_tilt=-1.0, menv_a=2000, menv_d=5000, lfo2_rate=0.08, f2_cutoff=5200,
     **slots((MENV, AB, 0.6), (L2_, SPO, 0.08), (VEL, 14, 0.25), SW, MOT(SPH, -0.4), MOT(AB, 0.4)))
werk("PAD Strandstimme", "meerestrommel", "chor-alt-ee", hall(0.42, 5.0, 0.35, 35, 240), env(0.9, 2, 0.95, 2.6), spc_morph=0.55, spc_width=0.9, spc_tempo=0.6, spc_tone=0.42, lfo2_rate=0.06,          # surf that turns into a voice and back
     **slots((L2_, AB, 0.40), (VEL, 14, 0.25), SW, MOT(AB, 0.4), MOT(SPO, 0.3)))
werk("PAD Zinkhimmel", "cyborg-zink", None, hall(0.38, 4.2, 0.30, 30, 240), env(0.7, 2, 0.95, 2.0), spc_width=0.85, spc_tempo=0.4, spc_tilt=-1.8, spc_stretch=1.01, lfo2_rate=0.10, f2_cutoff=4200,
     **slots((L2_, SPO, 0.20), (L2_, SPE, 0.35), (VEL, 14, 0.25), (8, SPI, 0.9), WHEEL, MOT(SPS, 0.3), MOT(SPI, 0.4)))
werk("PAD Beckenmeer", "becken-gestrichen", "weinglas-gerieben", hall(0.40, 5.0, 0.30, 30, 280), env(1.0, 2, 0.95, 2.6), spc_morph=0.65, spc_width=0.8, spc_tempo=0.5, spc_tilt=-1.4, spc_tone=0.4, lfo2_rate=0.08, f2_cutoff=5000,
     **slots((L2_, AB, 0.33), (VEL, 14, 0.25), SW, MOT(AB, -0.4), MOT(SPF, 0.3)))
werk("PAD Atemzug", "floete-ohne-vibrato", None, hall(0.38, 3.8, 0.35, 25, 240), env(0.6, 2, 0.95, 1.6), spc_width=0.7, spc_tempo=0.6, spc_tone=0.72, spc_tilt=-0.6, lfo2_rate=0.14,
     **slots((L2_, SPH, 0.22), (VEL, 14, 0.25), SW, MOT(SPH, 0.4), MOT(SPF, 0.4)))
# ---- leads: plain, close to the recording
LEADS = dict(voice_mode=2, glide=0.045, glide_fingered=1, spc_width=0.12)
werk("LED Erhu Abend", "erhu-gestrichen", None, LEADS, hall(0.22, 2.4, 0.4, 25, 300), env(0.02, 0.6, 0.95, 0.35), SVIB, **slots(SV, (VEL, SPI, 0.25), SW, (L1, SPP, 0.025, 8), MOT(SPH, 0.35), MOT(SPO, 0.4)))
werk("LED Holzwind", "floete-ohne-vibrato", "klarinette", LEADS, hall(0.22, 2.2, 0.4, 20, 300), env(0.02, 0.6, 0.95, 0.25), SVIB, menv_a=900, menv_d=5000,          # begins as a flute, a held note turns into a clarinet
     **slots(SV, (MENV, AB, 0.9), (VEL, SPI, 0.25), SW, MOT(AB, 0.8), MOT(SPE, 0.4)))
werk("LED Okarina", "okarina", None, LEADS, hall(0.24, 2.4, 0.35, 25, 320), env(0.015, 0.6, 0.95, 0.3), spc_nature=0.9, **slots((VEL, SPI, 0.25), SW, MOT(SPH, 0.4), MOT(SPF, 0.4)))
werk("LED Blechschatten", "trompete-harmon-daempfer", "baritonsax-growl", LEADS, hall(0.20, 2.0, 0.4, 20, 300), env(0.015, 0.6, 0.95, 0.22), SVIB, menv_a=1400, menv_d=5000, spc_tilt=-0.6,
     **slots(SV, (MENV, AB, 0.7), (VEL, SPI, 0.25), SW, MOT(AB, 0.7), MOT(SPH, 0.3)))
werk("LED Saxkehle", "altsax-weresax", "chor-tenor-ah", LEADS, hall(0.22, 2.2, 0.4, 20, 280), env(0.02, 0.6, 0.95, 0.25), SVIB, menv_a=1600, menv_d=5000,
     **slots(SV, (MENV, AB, 0.8), (VEL, SPI, 0.25), SW, MOT(AB, 0.8), MOT(SPF, 0.3)))
werk("LED Orgeldraht", "transistororgel-trompette", "cyborg-zink", LEADS, hall(0.20, 2.0, 0.4, 20, 300), env(0.005, 0.6, 0.95, 0.2), echo(0.16, 3, 0.35, 5000, 350, 1), spc_morph=0.2, spc_tilt=-1.0, lfo2_rate=0.23,
     **slots((L2_, AB, 0.2), (VEL, SPI, 0.25), SW, MOT(AB, 0.8), MOT(SPS, 0.25)))
# ---- plucked: the attack belongs to A, the tail to B
werk("PLK Harfenbogen", "psalter-gezupft", None, hall(0.20, 2.6, 0.3, 15, 300), env(0.001, 4, 0.0, 0.8), spc_width=0.4, **slots((VEL, 14, 0.4), (RND, SPO, 0.01), SW, MOT(SPS, 0.3), MOT(SPE, 0.4)))
werk("PLK Daumenglocke", "mbira-nyamaropa", "hand-chimes", hall(0.20, 2.8, 0.3, 15, 300), env(0.001, 3.5, 0.0, 0.9), menv_a=220, menv_d=5000, spc_width=0.4,
     **slots((MENV, AB, 0.9), (VEL, 14, 0.4), SW, MOT(SPS, 0.2), MOT(SPI, 0.3)))
werk("PLK Bordunlaute", "strumstick", "psalter-gezupft", hall(0.14, 1.8, 0.4, 10, 300), env(0.001, 3.0, 0.0, 0.5), menv_a=350, menv_d=4000, spc_width=0.3,
     **slots((MENV, AB, 0.8), (VEL, 14, 0.4), SW, MOT(SPE, 0.4), MOT(SPH, 0.3)))
werk("PLK Kammerton", "pianet-t", "hand-chimes", hall(0.18, 2.2, 0.35, 15, 300), env(0.001, 4.5, 0.0, 0.4), menv_a=600, menv_d=5000, spc_width=0.35,
     **slots((MENV, AB, 0.8), (VEL, 14, 0.4), SW, MOT(SPS, 0.2), MOT(SPI, 0.4)))
werk("PLK Runenharfe", "tagelharpa-gezupft", "erhu-gestrichen", hall(0.20, 2.6, 0.35, 20, 280), env(0.001, 2.6, 0.15, 0.6), menv_a=500, menv_d=5000, spc_width=0.4,          # plucked, and then somebody takes the bow
     **slots((MENV, AB, 0.9), (VEL, 14, 0.4), SW, MOT(SPS, 0.25), MOT(SPH, 0.4)))
# ---- basses: mono, dry
SBAS = dict(voice_mode=2, glide=0.03, spc_nature=0.4)
werk("BAS Darmsaite", "ergo-gezupft", None, SBAS, env(0.001, 3.0, 0.2, 0.15), sub_level=0.25, sub_oct=2, sub_bypass=1, f2_cutoff=2600, **slots((VEL, 14, 0.4), SW, MOT(SPH, 0.4), MOT(SPE, 0.4)))
werk("BAS Knurrhahn", "growlybass", "didgeridoo", SBAS, env(0.001, 1.5, 0.85, 0.15), f2_cutoff=3200, f2_drive=0.3, menv_a=500, menv_d=3000,
     **slots((MENV, AB, 0.7), (VEL, 14, 0.4), SW, MOT(AB, 0.6), MOT(SPF, 0.4)))
werk("BAS Weichsaite", "pastabass", None, SBAS, env(0.001, 3.0, 0.35, 0.15), sub_level=0.20, sub_oct=2, sub_bypass=1, f2_cutoff=2200, **slots((VEL, 14, 0.4), SW, MOT(SPE, 0.5), MOT(SPI, 0.4)))
werk("BAS Erdhorn", "didgeridoo", "kriegstuba-lang", SBAS, env(0.02, 1.5, 0.95, 0.2), spc_morph=0.4, lfo2_rate=0.20, f2_cutoff=2600, spc_tempo=0.8,
     **slots((L2_, AB, 0.4), (VEL, 14, 0.4), SW, MOT(AB, 0.6), MOT(SPF, 0.4)))
werk("BAS Tiefstrich", "kontrabass-gestrichen-1958", None, SBAS, env(0.03, 1.5, 0.95, 0.2), spc_nature=0.7, f2_cutoff=2800, **slots((VEL, 14, 0.4), SW, MOT(SPH, 0.4), MOT(SPI, 0.5)))
assert len(SOUNDS) == 24 and sum(b is not None for _, b in SOUNDS.values()) >= 10

# --------------------------------------------------------------------------------------- wave 3 (docs/Messung-Effekte.md, step 7): 32 presets around the new effects, 8 basses, 8 leads, 8 pads, 8 plucked/arps
# Starting values from docs/Effekte-Plan.md 6 (heard) and docs/Neon_WT-Synth_Effekt-Architektur.pdf 7 (not heard). Every one leans on at least one new effect.
W3 = 15
FXM = dict(drive=1, echo=2, space=3, hall=4, mbd=5, crush=6, phaser=7, flanger=8, rotor=9, shift=10, trem=11, comp=12, press=13, trans=14, eq=15, body=18, chord=19, melody=20)
HSIZE, HSHIM, EAGE, CRATE, CBITS, PHZ, FLDEP, ROTT, SHF, TRMD, BDYAB, CHMIX = 47, 48, 49, 51, 52, 53, 54, 55, 56, 57, 59, 60     # matrix targets in the effects
def chain(*names): return {f"fx_slot{i}": FXM[names[i]] if i < len(names) else 0 for i in range(6)}
def send(what, level, src=2, hp=150): return dict(fx_send_slot=dict(hall=1, echo=2, body=3, chord=4)[what], fx_send_src=src, fx_send_lvl=level, fx_send_hp=hp)
ROOM, PLATE, HALL, CLOUD, SPRING, SHIMMER, FREEZE = range(7)
def hall2(char, mix, t, size=1.0, pre=15, low=170, er=0.4, mod=0.35, lo=1.15, hi=4500, shim=0.0): return dict(rev_engine=1, rev2_char=char, reverb_mix=mix, reverb_time=t, rev2_size=size, reverb_pre=pre, reverb_low=low, rev2_er=er, rev2_mod=mod, rev2_lo_rt=lo, rev2_hi_hz=hi, rev2_shim=shim)
TAPE, BUCKET, DIGITAL, DIFFUSE, REVERSE, HEADS = range(1, 7)
def echo2(engine, mix, sync, fb, lp, hp, duck=0, age=0.0, sat=0.25, diff=0.0, heads=0): return dict(echo_engine=engine, echo_mix=mix, echo_sync=sync, echo_fb=fb, echo_lp=lp, echo_hp=hp, echo_duck=duck, echo2_age=age, echo2_sat=sat, echo2_diff=diff, echo2_heads=heads)
def body(mix, decay, morph, drift, diffuse, tune=0): return dict(body_mix=mix, body_decay=decay, body_morph=morph, body_auto_morph=drift, body_diffuse=diffuse, body_tune=tune)
def chord(mix, decay, strings, stiff=0.3): return dict(chord_mix=mix, chord_decay=decay, chord_symp=strings, chord_stiff=stiff)
SCALE, CHRD, SEQU = 0, 1, 2
def melody(mix, mode, sync, fb, spread, octs=0): return dict(mecho_mix=mix, mecho_mode=mode, mecho_sync=sync, mecho_fb=fb, mecho_spread=spread, mecho_oct=octs)
def comp(mix, thresh, ratio, att, rel, hp=120, up=0): return dict(comp_mix=mix, comp_thresh=thresh, comp_ratio=ratio, comp_att=att, comp_rel=rel, comp_sc_hp=hp, comp_makeup=up)
def press(depth, up, dn, time=1.0, lo=0, mid=0, hi=0): return dict(mbc_depth=depth, mbc_up=up, mbc_dn=dn, mbc_time=time, mbc_lo_gain=lo, mbc_mid_gain=mid, mbc_hi_gain=hi)
def trans(att, sus=0, speed=1.0): return dict(trans_on=1, trans_att=att, trans_sus=sus, trans_speed=speed)
def phaser(mix, rate, depth, fb, hz=900, twelve=1, sync=0): return dict(phaser_mix=mix, phaser_rate=rate, phaser_depth=depth, phaser_fb=fb, phaser_freq=hz, phaser_stages=twelve, phaser_sync=sync)
def flanger(mix, rate, depth, fb, zero=1, ms=1.5): return dict(flang_mix=mix, flang_rate=rate, flang_depth=depth, flang_fb=fb, flang_tzf=zero, flang_manual=ms)
def rotor(mix, speed, drv, bal=0.6, spr=0.85): return dict(rotor_mix=mix, rotor_speed=speed, rotor_drive=drv, rotor_bal=bal, rotor_spread=spr)
def shifter(mix, hz, fine, fb=0.0): return dict(fshift_mix=mix, fshift_hz=hz, fshift_fine=fine, fshift_stereo=1, fshift_fb=fb)
def tremolo(depth, sync, mode, shape=0.0, hz=4.0): return dict(trem_depth=depth, trem_sync=sync, trem_mode=mode, trem_shape=shape, trem_rate=hz)
def crush(mix, bits, rate, dither=0.2): return dict(crush_mix=mix, crush_bits=bits, crush_rate=rate, crush_dither=dither, crush_bass_clean=1)
def mbd(mix, lo, mid, hi, f2=2500): return dict(mbd_on=1, mbd_mix=mix, mbd_lo_drv=lo, mbd_mid_drv=mid, mbd_hi_drv=hi, mbd_f2=f2)
def eq(**kw): return dict(eq_on=1, **{"eq_" + k: v for k, v in kw.items()})
TUBE, TAPED, DIODE = 1, 2, 3
def dirt(kind, amount, dry=0, comp_=0.8, bias=0.0): return dict(drive_ext=kind, drive=amount, xover_dry=dry, dist_comp=comp_, dist_bias=bias)
def chor(kind, mix, rate=0.5, depth=0.5, tone=8000): return dict(chorus_ext=kind, chorus_mix=mix, chorus2_rate=rate, chorus2_depth=depth, chorus2_tone=tone)
def lib3(name, a, b, *more, **kw):
    assert a in _ids and (b is None or b in _ids), (name, a, b)
    SOUNDS[name] = (a, b); mk(W3, name, SBASE, **{**{k: v for m in more for k, v in m.items()}, **kw})
def syn3(name, osc1, pos, osc2, *more, rooms=None, **kw):            # rooms: sounds for the body only, the sound engine itself is off
    if rooms: assert all(r in _ids for r in rooms), rooms; SOUNDS[name] = rooms
    wave(W3, name, osc1, pos, osc2, *more, **kw)
_tables.clear()

# ---- basses (C2): the fundamental stays clean and in the middle
syn3("BAS Kettenhund", "Saw to Square", 0.25, "Pulse", chain("mbd", "phaser", "press"), mbd(0.55, 0.05, 0.62, 0.40), phaser(0.45, 0.22, 0.75, 0.60, 750), press(0.45, 0.6, 0.7, 1.0, 1.0), env(0.003, 0.8, 0.85, 0.15), flt(0.002, 0.4, 0.4, 0.15),
     osc2_level=0.6, osc2_pw=0.35, osc2_fine=9, f2_type=3, ladder_comp=0.75, f2_cutoff=620, f2_res=0.25, f2_drive=0.5, f2_env=1.8, sub_level=0.35, sub_oct=2, sub_bypass=1, timbre_drift=0.35, voice_mode=2, glide=0.05, lfo2_rate=0.25,      # growls while the phaser walks through it
     **slots(WHEEL, (L2, POS, 0.35), (VEL, CUT, 0.25), (L2, 25, 0.3), MOT(PHZ, 0.35), MOT(POS, 0.4)))
lib3("BAS Grubenlampe", "baritonsax-subtone", "kontrabass-gestrichen-1958", SBAS, chain("drive", "body", "comp"), dirt(TUBE, 0.30, 1), body(0.38, 0.9, 0.1, 0.6, 0.35), comp(0.7, -20, 3.5, 12, 110, 130), env(0.006, 1.5, 0.9, 0.18), sub_level=0.20, sub_oct=2, sub_bypass=1,      # breath in a wooden room that turns into strings
     f2_cutoff=2600, f2_drive=0.2, menv_a=700, menv_d=3000, **slots((MENV, AB, 0.5), (VEL, CUT, 0.35), SW, MOT(BDYAB, 0.5), MOT(SPH, 0.35)))
syn3("BAS Torfstecher", "Formant A-O", 0.30, "Basic Shapes", chain("body", "press"), body(0.55, 0.7, 0.0, 0.8, 0.25), press(0.35, 0.6, 0.6), env(0.002, 0.7, 0.45, 0.2), flt(0.001, 0.25, 0.15, 0.2), rooms=("didgeridoo", "gong"),
     osc2_level=0.7, osc2_pos=0.0, osc2_semi=-12, f2_type=3, ladder_comp=0.6, f2_cutoff=900, f2_res=0.30, f2_drive=0.4, f2_env=2.0, timbre_drift=0.30, voice_mode=2, glide=0.03, menv_a=1, menv_d=220,                    # each stroke wakes a hollow tube, and far behind it a gong
     **slots(WHEEL, (MENV, POS, 0.45), (VEL, CUT, 0.3), MOT(BDYAB, 0.6), MOT(POS, 0.4)))
syn3("BAS Rollbahn", "Wavefold Smooth", 0.45, "Saw to Square", chain("drive", "flanger", "comp"), dirt(DIODE, 0.35, 1), flanger(0.7, 0.14, 0.7, 0.30), comp(0.7, -18, 4, 10, 90, 140), env(0.003, 0.8, 0.85, 0.16), flt(0.001, 0.4, 0.45, 0.15),
     osc2_level=0.6, osc2_pos=0.30, osc2_fine=-7, f2_type=4, f2_cutoff=1300, f2_res=0.28, f2_drive=0.4, f2_env=1.3, sub_level=0.35, sub_oct=2, sub_bypass=1, timbre_drift=0.30, voice_mode=2, glide=0.04, lfo2_rate=0.18,       # a jet that takes off through zero, the sub stays on the ground
     **slots(WHEEL, (L2, POS, 0.3), (VEL, CUT, 0.25), MOT(FLDEP, 0.25), MOT(POS, 0.4)))
syn3("BAS Knirschkies", "PM 1-2", 0.45, "Pulse", chain("crush", "eq", "comp"), crush(0.55, 6.0, 8500), eq(b3_hz=1800, b3_db=2.5, b4_hz=8000, b4_db=-4), comp(0.75, -18, 4.5, 8, 80, 150), env(0.002, 0.5, 0.6, 0.12), flt(0.001, 0.25, 0.2, 0.12),
     steps("1/16", [1, 0.1, 0.6, -0.4, 0.2, 0.9, -0.2, 0.4], 0.1), osc2_level=0.5, osc2_pw=0.28, osc2_semi=-12, osc2_fine=4, f2_type=4, f2_cutoff=1100, f2_res=0.35, f2_drive=0.4, f2_env=2.0, sub_level=0.3, sub_oct=2, sub_bypass=1, timbre_drift=0.25, voice_mode=2, glide=0.04,      # gravel in sixteenths
     **slots(WHEEL, (ST, CRATE, 0.22), (ST, CUT, 0.15), (VEL, CUT, 0.25), MOT(CBITS, -0.35), MOT(POS, 0.4)))
syn3("BAS Echolot", "Comb 2", 0.35, "Basic Shapes", chain("echo", "phaser"), echo2(BUCKET, 0.30, 3, 0.55, 2800, 240, 4, 0.5), phaser(0.35, 0.30, 0.6, 0.45, 800, 0), env(0.002, 0.45, 0.35, 0.2), flt(0.001, 0.22, 0.1, 0.2),
     osc2_level=0.75, osc2_pos=0.05, osc2_semi=-12, f2_type=3, ladder_comp=0.75, f2_cutoff=520, f2_res=0.42, f2_drive=0.35, f2_env=2.6, timbre_drift=0.30, voice_mode=2, glide=0.05, lfo2_rate=0.13,                       # a ping, and the old echo box answers darker every time
     **slots(WHEEL, (L2, POS, 0.4), (VEL, CUT, 0.3), MOT(EAGE, 0.35), MOT(POS, 0.5)))
lib3("BAS Schmiede", "kriegstuba-lang", "growlybass", SBAS, chain("drive", "eq", "press"), dirt(TAPED, 0.35, 1), eq(b1_hz=70, b1_db=2, b2_hz=280, b2_db=-2.5, b3_hz=1500, b3_db=2), press(0.75, 1.0, 1.0, 1.0), env(0.004, 1.5, 0.9, 0.16), spc_morph=0.35, f2_cutoff=2400, f2_drive=0.3, lfo2_rate=0.21,
     menv_a=350, menv_d=2500, **slots((MENV, AB, 0.5), (L2, AB, 0.25), (VEL, CUT, 0.35), SW, MOT(AB, 0.4), MOT(SPF, 0.4)))                      # everything pressed to the front, hot iron
syn3("BAS Zwiesprache", "Tilt Open", 0.55, "Pulse", chain("melody", "comp"), melody(0.60, SCALE, 3, 0.50, 0.7, 1), comp(0.55, -18, 3, 12, 100, 130), env(0.002, 0.40, 0.25, 0.18), flt(0.001, 0.20, 0.1, 0.15),
     osc2_level=0.45, osc2_pw=0.40, osc2_semi=-12, osc2_fine=3, f2_type=3, ladder_comp=0.75, f2_cutoff=480, f2_res=0.35, f2_drive=0.35, f2_env=2.8, timbre_drift=0.30, voice_mode=2, glide=0.03, menv_a=1, menv_d=180,            # the bass asks, a second player answers in the scale
     **slots(WHEEL, (MENV, POS, 0.4), (VEL, CUT, 0.35), MOT(CUT, 0.25), MOT(POS, 0.4)))

# ---- leads (C4)
syn3("LED Stadionfeuer", "Phase Dispersed Saw", 0.40, "Saw to Square", VIBSET, chain("drive", "eq", "press", "echo"), send("hall", 0.35), dirt(TUBE, 0.26), eq(b1_hz=140, b1_db=-3, b3_hz=3200, b3_db=2.5), press(0.32, 0.5, 0.55), echo2(TAPE, 0.26, 3, 0.42, 5000, 300, 5, 0.30), hall2(PLATE, 0.0, 2.2, mod=0.40),
     wide(5, 16, 0.5), width(0.7, 3, 13, 0.6), env(0.004, 0.6, 0.9, 0.25), flt(0.002, 0.5, 0.6, 0.2), osc2_level=0.7, osc2_pos=0.2, osc2_semi=12, osc2_fine=5, f2_type=4, f2_cutoff=4200, f2_res=0.15, f2_drive=0.35, f2_env=1.0, side_mono_hz=190, timbre_drift=0.25, voice_mode=2, glide=0.06,      # hands in the air
     **slots(VIB, (VEL, CUT, 0.25), WHEEL, (WH, WID, 0.2), MOT(POS, 0.5), MOT(EAGE, 0.25)))
lib3("LED Gletscherhorn", "horn-gestopft", "trompete-harmon-daempfer", LEADS, SVIB, chain("echo", "hall"), echo2(TAPE, 0.22, 4, 0.40, 4200, 320, 4, 0.40), hall2(HALL, 0.36, 2.8), env(0.02, 0.6, 0.95, 0.3), menv_a=1200, menv_d=5000, spc_tilt=-0.4,      # calls across the ice
     **slots(SV, (MENV, AB, 0.7), (VEL, SPI, 0.3), SW, MOT(AB, 0.6), MOT(HSIZE, 0.6)))
lib3("LED Himmelsleiter", "psalter-gestrichen", "erhu-gestrichen", LEADS, SVIB, chain("hall", "eq"), hall2(SHIMMER, 0.42, 5.0, 1.25, 20, 220, shim=0.50, lo=1.0), eq(b4_hz=9000, b4_db=-2), env(0.03, 0.6, 0.95, 0.4), spc_morph=0.25, lfo2_rate=0.13,           # every note climbs on by itself
     **slots(SV, (L2_, AB, 0.25), (VEL, SPI, 0.25), SW, MOT(HSHIM, 0.35), MOT(AB, 0.5)))
syn3("LED Drehorgel", "Harmonic Stack", 0.35, "Basic Shapes", chain("rotor", "drive", "hall"), rotor(0.85, 0, 0.40), dirt(TUBE, 0.22), hall2(SPRING, 0.24, 1.8, mod=0.15), osc3(0.35, SINE, 0.0, 19, 0), env(0.004, 0.5, 0.95, 0.10), flt(0.002, 0.4, 0.8, 0.1), env34(3, 0.001, 0.09, 0.0, 0.05),
     osc2_level=0.7, osc2_pos=0.0, osc2_semi=-12, f2_type=3, ladder_comp=0.6, f2_cutoff=4200, f2_res=0.08, f2_drive=0.3, f2_env=0.4, timbre_drift=0.20, voice_mode=0, lfo2_rate=0.3,                           # organ: the wheel makes the horn turn faster
     **slots((WH, ROTT, 1.0), (E3, O3L, 0.6), (L2, POS, 0.2), (VEL, CUT, 0.15), (WH, CUT, 0.2), MOT(O3L, 0.4), MOT(POS, 0.4)))
syn3("LED Spiegelkanon", "PM 2-3", 0.35, "Comb 4", VIBSET, chain("eq", "melody", "hall"), eq(b3_hz=2600, b3_db=2), melody(0.45, SCALE, 2, 0.50, 0.8, 0), hall2(HALL, 0.26, 2.4, pre=25), width(0.6), env(0.002, 0.7, 0.45, 0.25), flt(0.001, 0.45, 0.35, 0.2), menv_a=1, menv_d=500,
     osc2_level=0.5, osc2_pos=0.3, osc2_fine=-5, f2_type=4, f2_cutoff=3400, f2_res=0.2, f2_drive=0.3, f2_env=1.0, timbre_drift=0.25, voice_mode=2, glide=0.03,                                                   # one finger plays, four mirrors answer in the scale
     **slots(VIB, (MENV, POS, 0.5), (VEL, CUT, 0.3), WHEEL, MOT(POS2, 0.6), MOT(POS, 0.4)))
syn3("LED Strahltriebwerk", "Saw to Square", 0.35, "Phase Dispersed Saw", VIBSET, chain("drive", "flanger", "comp", "hall"), dirt(DIODE, 0.40), flanger(0.85, 0.18, 0.75, 0.35), comp(0.6, -16, 4, 10, 100), hall2(PLATE, 0.22, 1.6), wide(3, 12, 0.4), width(0.7, 3, 14, 0.6),
     env(0.005, 0.6, 0.9, 0.2), flt(0.003, 0.5, 0.6, 0.2), osc2_level=0.7, osc2_pos=0.45, osc2_fine=6, f2_type=4, f2_cutoff=3600, f2_res=0.2, f2_drive=0.3, f2_env=1.0, side_mono_hz=190, timbre_drift=0.25, voice_mode=2, glide=0.07,           # the whole tone is sucked through zero
     **slots(VIB, (VEL, CUT, 0.25), WHEEL, (WH, FLDEP, 0.2), MOT(POS, 0.6), MOT(POS2, 0.4)))
lib3("LED Glasatem", "floete-ohne-vibrato", "weinglas-gerieben", LEADS, SVIB, chain("trans", "body", "echo", "hall"), trans(20), body(0.42, 1.8, 0.1, 0.9, 0.5), echo2(TAPE, 0.18, 3, 0.35, 5000, 350, 4, 0.25), hall2(HALL, 0.20, 2.4), env(0.012, 0.6, 0.9, 0.3), spc_tone=0.58,      # a flute whose room is made of glass
     **slots(SV, (VEL, SPH, 0.2), (VEL, SPI, 0.2), SW, MOT(BDYAB, 0.5), MOT(SPH, 0.35)))
syn3("LED Geisterfunk", "Vocal A-E-I-O-U", 0.35, "Pulse", VIBSET, chain("shift", "echo", "hall"), shifter(0.42, 0, 2.4, 0.35), echo2(DIGITAL, 0.26, 5, 0.45, 5200, 350, 4, 0.55), hall2(SPRING, 0.24, 1.9, mod=0.2), width(0.5), env(0.01, 0.6, 0.85, 0.25), flt(0.008, 0.5, 0.6, 0.2),
     curve(1, "1", 0, (0, -0.8), (0.3, 0.6, 0.3), (0.65, -0.2), (1, -0.8)), osc2_level=0.45, osc2_pw=0.25, osc2_fine=6, f2_type=4, f2_cutoff=3200, f2_res=0.25, f2_drive=0.35, f2_env=0.8, timbre_drift=0.35, voice_mode=2, glide=0.08,          # a voice on a wrong frequency
     **slots(VIB, (C1, POS, 0.6), (VEL, CUT, 0.25), WHEEL, MOT(SHF, 0.30), MOT(POS, 0.5)))

# ---- pads (chord C3): slow in themselves
lib3("PAD Wolkenorgel", "pfeifenorgel", "chor-sopran-ee", chain("space", "hall", "eq"), chor(1, 0.35, 0.38, 0.5, 7500), hall2(SHIMMER, 0.44, 6.0, 1.25, 25, 200, er=0.2, mod=0.5, shim=0.53, lo=1.0), eq(b4_hz=9000, b4_db=-2.5), env(0.6, 2, 0.95, 1.8), spc_morph=0.25, spc_width=0.6, spc_tempo=0.7, spc_tilt=-0.8, lfo2_rate=0.08,
     **slots((L2_, AB, 0.35), (VEL, CUT, 0.25), SW, MOT(AB, 0.5), MOT(HSHIM, 0.3)))                                                                             # the organ loft is above the clouds
lib3("PAD Glockengrund", "cellogruppe-vibrato", "hand-chimes", chain("body", "hall"), body(0.60, 3.2, 0.0, 1.0, 0.5), hall2(HALL, 0.16, 4.1), env(0.35, 2, 0.9, 0.9), spc_width=0.6, spc_tempo=0.7, spc_tilt=-0.6, lfo2_rate=0.10,                        # let go: the cello ends as a bell
     **slots((L2_, SPO, 0.08), (L2_, SPI, 0.10), (VEL, CUT, 0.25), SW, MOT(BDYAB, 0.6), MOT(SPH, -0.35)))
syn3("PAD Akkorddom", "Analog Warmth", 0.40, "Bowed String", chain("chord", "echo", "hall"), chord(0.45, 4.5, 0.65), echo2(DIFFUSE, 0.16, 4, 0.48, 5000, 250, diff=0.75), hall2(HALL, 0.13, 3.4), wide(3, 9, 0.4), width(0.6, 2, 10, 0.6), env(0.35, 1.5, 0.75, 0.6), flt(0.5, 1.5, 0.6, 0.6), curve(1, "2", 0, (0, -0.7), (0.5, 0.7), (1, -0.7)),
     osc2_level=0.6, osc2_pos=0.35, osc2_fine=5, f2_type=3, ladder_comp=0.5, f2_cutoff=1500, f2_res=0.12, f2_drive=0.2, f2_env=1.0, side_mono_hz=190, timbre_drift=0.40, lfo2_rate=0.09,                       # the room sings your chord on
     **slots((C1, POS, 0.4), (L2, POS2, 0.35), (VEL, CUT, 0.2), WHEEL, MOT(CHMIX, 0.35), MOT(POS2, 0.4)))
lib3("PAD Zitterlicht", "cellogruppe-tremolo", "chor-alt-ee", chain("space", "chord", "hall"), chor(2, 0.35, 0.5, 0.5, 6500), chord(0.42, 3.8, 0.6), hall2(HALL, 0.24, 3.6), env(0.5, 2, 0.9, 1.2), spc_morph=0.25, spc_width=0.65, spc_tilt=-0.6, lfo2_rate=0.11,       # bows trembling, voices behind them
     **slots((L2_, AB, 0.4), (VEL, CUT, 0.25), (VEL, SPT, 0.15), SW, MOT(CHMIX, 0.3), MOT(AB, 0.5)))
lib3("PAD Gegenstrom", "vibrafon-gestrichen", "chor-bass-ah", chain("echo", "hall"), echo2(REVERSE, 0.45, 6, 0.45, 6000, 250), hall2(CLOUD, 0.28, 7.0, 1.5, 20, 200, 0.05, 0.9, 1.0, 5000), env(0.4, 2, 0.85, 1.4), spc_morph=0.2, spc_width=0.12, spc_tempo=0.7, spc_tilt=-0.6, lfo2_rate=0.09,        # the echo swims against the current
     **slots((L2_, AB, 0.35), (VEL, CUT, 0.25), SW, MOT(AB, 0.5), MOT(HSIZE, -0.5)))
syn3("PAD Nebelhorizont", "Spectral Glass", 0.35, "Analog Warmth", chain("shift", "space", "hall"), shifter(0.35, 0, 0.9), chor(1, 0.40, 0.33, 0.6, 7000), hall2(CLOUD, 0.50, 8.0, 1.5, 20, 200, 0.05, 0.6, 1.0, 5000), wide(3, 8, 0.4), width(0.6), osc3(0.12, 0, 0.35), env(0.9, 2, 0.9, 1.6), flt(1.2, 2, 0.6, 1.2),
     osc2_level=0.65, osc2_pos=0.30, osc2_semi=-12, osc2_fine=4, f2_type=4, f2_cutoff=2400, f2_res=0.12, f2_drive=0.15, f2_env=0.8, side_mono_hz=190, timbre_drift=0.45, lfo2_rate=0.07,                    # no edge, no ground, slow beating
     **slots((L2, POS, 0.45), (L2, O3L, 0.08), (VEL, CUT, 0.2), WHEEL, MOT(POS, 0.5), MOT(CUT, 0.2)))
lib3("PAD Bandsalat", "wurlitzer", "cellogruppe-vibrato", chain("echo", "phaser", "hall"), echo2(TAPE, 0.36, 5, 0.60, 3800, 200, 0, 0.75, 0.45), phaser(0.38, 0.22, 0.75, 0.55, 900), hall2(HALL, 0.32, 4.0, hi=3200), env(0.04, 2.5, 0.75, 1.2), spc_width=0.5, spc_tilt=-0.4, menv_a=1500, menv_d=5000, lfo2_rate=0.12,
     **slots((MENV, AB, 0.6), (L2_, SPI, 0.12), (VEL, CUT, 0.3), SW, MOT(EAGE, 0.2), MOT(AB, 0.5)))                                                              # a tape that has been played too often
lib3("PAD Gongtempel", "gong", "becken-gestrichen", chain("body", "trem", "hall"), body(0.45, 4.0, 0.2, 0.7, 0.7), tremolo(0.40, 7, 2, 0.0), hall2(HALL, 0.30, 4.5), env(0.25, 3, 0.8, 1.8), osc1_level=0.45, wt_table=t1("Bowed String"), wt_pos=0.35, spc_level=0.8, spc_width=0.7, spc_tilt=-1.0, spc_tempo=0.6, lfo2_rate=0.08, f2_cutoff=4200,        # metal that breathes with the bar
     **slots((L2_, AB, 0.35), (L2_, POS, 0.3), (VEL, CUT, 0.3), SW, WHEEL, MOT(TRMD, 0.3), MOT(BDYAB, 0.5)))

# ---- plucked and arps (C4)
lib3("PLK Banjonebel", "banjo-gitarre", "psalter-gezupft", chain("trans", "chord", "comp", "hall"), trans(25), chord(0.42, 2.8, 0.75, 0.35), comp(0.5, -18, 3, 18, 120), hall2(ROOM, 0.12, 1.1, er=0.65, low=260), env(0.001, 3.0, 0.0, 0.5), menv_a=300, menv_d=4000, spc_width=0.15,           # open strings of the whole chord ring along
     **slots((MENV, AB, 0.7), (VEL, CUT, 0.4), (RND, SPO, 0.01), SW, MOT(CHMIX, 0.35), MOT(SPE, 0.4)))
lib3("PLK Tropfstein", "blasen", "mbira-nyamaropa", chain("trans", "echo", "hall"), trans(35, -15), echo2(HEADS, 0.32, 4, 0.40, 6000, 300, 4.5, heads=1), hall2(ROOM, 0.24, 1.6, er=0.68, low=260), env(0.001, 2.2, 0.0, 0.6), spc_morph=0.75, spc_width=0.45, menv_a=1, menv_d=140,          # drops in a cave, four heads repeat them
     **slots((MENV, AB, -0.35), (VEL, CUT, 0.4), (RND, SPF, 0.05), SW, MOT(AB, -0.3), MOT(HSIZE, 0.7)))
lib3("PLK Kettenglied", "kette", "vibrafon-gestrichen", chain("body", "hall"), body(0.50, 1.4, 0.55, 0.45, 0.3), hall2(PLATE, 0.18, 1.8, low=260), env(0.001, 1.6, 0.0, 0.4), flt(0.001, 0.4, 0.0, 0.3), osc1_level=0.8, wt_table=t1("Metallic Bell"), wt_pos=0.25, spc_level=0.35, spc_width=0.4, f2_cutoff=5200, f2_env=1.0,       # iron strikes, the bars of a vibraphone answer
     menv_a=1, menv_d=300, **slots((MENV, POS, 0.4), (VEL, CUT, 0.4), (RND, SPO, 0.05), WHEEL, MOT(BDYAB, 0.4), MOT(POS, 0.5)))
lib3("PLK Kaffeehaus", "wurlitzer", "pianet-t", chain("drive", "trem", "hall"), dirt(TAPED, 0.32), tremolo(0.36, 0, 1, 0.1, 4.6), hall2(SPRING, 0.18, 1.7, mod=0.15), env(0.001, 4.0, 0.0, 0.3), spc_morph=0.3, spc_width=0.15, menv_a=1, menv_d=260,                   # wanders from ear to ear, a spring behind the amplifier
     **slots((VEL, AB, -0.3), (VEL, SPI, 0.3), (VEL, CUT, 0.35), (MENV, SPI, 0.2), SW, MOT(TRMD, 0.3), MOT(SPE, 0.3)))
syn3("ARP Laufmasche", "Pulse Narrowing", 0.35, "Morph B", arp(0, 2, 0.45, 54, 2), chain("trans", "melody", "hall"), trans(30, -12), melody(0.42, SEQU, 3, 0.48, 0.8, 1), hall2(PLATE, 0.24, 1.8, pre=18), width(0.4), env(0.001, 0.28, 0.1, 0.15), flt(0.001, 0.18, 0.05, 0.12), menv_a=1, menv_d=160,
     osc2_level=0.6, osc2_pos=0.35, osc2_fine=6, f2_type=4, f2_cutoff=1900, f2_res=0.3, f2_drive=0.3, f2_env=2.2, timbre_drift=0.25, lfo2_rate=0.15,                                               # the pattern of the melody page runs after every note
     **slots((MENV, POS, 0.4), (L2, POS2, 0.4), (VEL, CUT, 0.35), WHEEL, MOT(CUT, 0.25), MOT(POS2, 0.5)))
syn3("ARP Akkordregen", "Reed Nasal", 0.30, "Square to Hollow", arp(2, 2, 0.5, 50, 2), chain("melody", "chord", "comp", "hall"), melody(0.38, CHRD, 3, 0.42, 0.75), chord(0.40, 3.2, 0.6), comp(0.5, -18, 3.5, 12, 90), hall2(HALL, 0.14, 2.2), width(0.4), env(0.001, 0.35, 0.05, 0.2), flt(0.001, 0.22, 0.1, 0.15), menv_a=1, menv_d=200,
     osc2_level=0.6, osc2_pos=0.35, osc2_semi=12, osc2_fine=4, f2_type=3, ladder_comp=0.5, f2_cutoff=1700, f2_res=0.25, f2_drive=0.25, f2_env=2.0, timbre_drift=0.30, lfo2_rate=0.11,                      # chord tones fall through the room and make it ring
     **slots((MENV, POS2, 0.4), (L2, POS, 0.4), (VEL, CUT, 0.35), WHEEL, MOT(CHMIX, 0.3), MOT(POS, 0.5)))
syn3("ARP Pixelpfad", "Pulse Narrowing", 0.55, "Pulse", arp(0, 2, 0.4, 50, 3), chain("crush", "comp", "echo", "hall"), comp(0.7, -20, 4, 3, 90), crush(0.6, 5.5, 11000), echo2(DIGITAL, 0.28, 2, 0.42, 7000, 300, 0, 0.5), hall2(ROOM, 0.18, 0.9, low=260), env(0.001, 0.22, 0.15, 0.08), flt(0.001, 0.15, 0.2, 0.08), steps("1/8", [0.8, -0.3, 0.3, -0.8, 0.6, 0.0, -0.5, 0.2, 1.0, -0.6, 0.1], 0.0),
     osc2_level=0.55, osc2_pw=0.25, osc2_semi=12, osc2_fine=3, f2_type=4, f2_cutoff=3400, f2_res=0.2, f2_drive=0.3, f2_env=1.4, timbre_drift=0.15,                                             # eleven colours over a straight grid
     **slots((ST, CBITS, 0.25), (ST, 25, 0.4), (VEL, CUT, 0.35), WHEEL, MOT(CRATE, -0.3), MOT(POS, 0.5)))
lib3("ARP Trommelreigen", "strumstick", "cyborg-zink", arp(2, 2, 0.45, 56, 2), chain("echo", "trem", "press", "hall"), echo2(HEADS, 0.30, 4, 0.40, 6000, 280, 4, sat=0.3, heads=2), tremolo(0.28, 2, 1), press(0.45, 0.5, 0.5), hall2(ROOM, 0.12, 1.0, low=260), env(0.001, 1.2, 0.0, 0.16), spc_morph=0.2, spc_width=0.15, lfo2_rate=0.14,        # the heads of a drum echo dance a round
     **slots((L2_, AB, 0.3), (VEL, CUT, 0.4), (VEL, SPI, 0.2), (RND, SPO, 0.01), SW, MOT(AB, 0.4), MOT(TRMD, 0.25)))
assert sum(1 for p in presets if p[1] == W3) == 32 and max(_tables.values()) <= 4, _tables
_uses = lambda key: sum(1 for p in presets if p[1] == W3 and p[2].get(key, 0) > 0)
print("wave 3: body", _uses("body_mix"), "chord", _uses("chord_mix"), "melody echo", _uses("mecho_mix")); assert min(_uses("body_mix"), _uses("chord_mix"), _uses("mecho_mix")) >= 4

# --------------------------------------------------------------------------------------- wave 4 (docs/Effekte-2-Plan.md 8): 16 presets around the four new effects, 4 basses, 4 leads, 4 pads, 4 plucked/arps
# Starting values from the heard examples of the plan. Basses get no hall and no room. Not heard by anybody yet.
W4 = 16
FXM.update(spek=16, grains=17, room=21)
EPITCH, GDENS, SPMIX, GSIZE, RMMIX = 50, 58, 61, 62, 63      # matrix targets of the four new effects
ROOMS = {}                                                   # preset name -> library sound the room is made of
def spek(mix, mode, **kw): return dict(specfx_mix=mix, specfx_mode=mode, **{"specfx_" + k: v for k, v in kw.items()})
def grain(mix, size, dens, **kw): return dict(gran_mix=mix, gran_size=size, gran_dens=dens, **{"gran_" + k: v for k, v in kw.items()})
def pecho(mix, sync, fb, semis, lp=6000, hp=250, duck=0): return dict(**echo2(7, mix, sync, fb, lp, hp, duck), echo2_pitch=semis)
def conv(mix, length, **kw): return dict(conv_mix=mix, conv_len=length, **{"conv_" + k: v for k, v in kw.items()})
def syn4(name, osc1, pos, osc2, *more, room=None, **kw):
    if room: assert room in _ids, (name, room); ROOMS[name] = room
    wave(W4, name, osc1, pos, osc2, *more, **kw)
def lib4(name, a, b, *more, room=None, **kw):
    if room: assert room in _ids, (name, room); ROOMS[name] = room
    assert a in _ids and (b is None or b in _ids), (name, a, b)
    SOUNDS[name] = (a, b); mk(W4, name, SBASE, **{**{k: v for m in more for k, v in m.items()}, **kw})
_tables.clear()

# ---- basses (C2): dry, the fundamental stays clean and in the middle
syn4("BAS Kiesgrube", "Saw to Square", 0.20, "Pulse", chain("drive", "grains", "comp"), dirt(TUBE, 0.30, 1), grain(0.28, 60, 30, sync=3, rev=0.2, spray=0.10, fb=0.15, oct=0.2), comp(0.7, -18, 4, 10, 90, 140), env(0.003, 0.8, 0.8, 0.14), flt(0.001, 0.35, 0.3, 0.14),
     osc2_level=0.6, osc2_pw=0.30, osc2_fine=7, f2_type=3, ladder_comp=0.7, f2_cutoff=800, f2_res=0.25, f2_drive=0.45, f2_env=1.8, sub_level=0.35, sub_oct=2, sub_bypass=1, timbre_drift=0.30, voice_mode=2, glide=0.04,     # gravel in the sixteenth note grid
     **slots(WHEEL, (VEL, CUT, 0.3), MOT(GDENS, 0.35), MOT(POS, 0.4)))
syn4("BAS Schlagschatten", "PM 1-2", 0.35, "Basic Shapes", chain("echo", "comp"), pecho(0.64, 2, 0.45, 12, 4200, 120, 0), comp(0.7, -18, 4, 10, 100, 130), env(0.002, 0.45, 0.35, 0.12), flt(0.001, 0.22, 0.15, 0.12),
     osc2_level=0.65, osc2_pos=0.0, osc2_semi=-12, f2_type=4, f2_cutoff=1100, f2_res=0.35, f2_drive=0.4, f2_env=2.2, sub_level=0.30, sub_oct=2, sub_bypass=1, timbre_drift=0.30, voice_mode=2, glide=0.03,               # every stroke throws a shadow one octave up
     **slots(WHEEL, (VEL, CUT, 0.35), MOT(EPITCH, -0.3), MOT(POS, 0.4)))
syn4("BAS Frostkante", "Wavefold Smooth", 0.35, "Saw to Square", chain("drive", "spek", "comp"), dirt(DIODE, 0.25, 1), spek(0.30, 2, sync=2, steps=6, pattern=0, fb=0.35, amt=0.3), comp(0.7, -18, 4, 8, 90, 140), env(0.002, 0.6, 0.5, 0.14), flt(0.001, 0.28, 0.2, 0.14),
     osc2_level=0.55, osc2_pos=0.2, osc2_fine=-8, f2_type=3, ladder_comp=0.6, f2_cutoff=950, f2_res=0.30, f2_drive=0.4, f2_env=2.0, sub_level=0.35, sub_oct=2, sub_bypass=1, timbre_drift=0.30, voice_mode=2, glide=0.04,    # the partials run up the edge behind the note
     **slots(WHEEL, (VEL, CUT, 0.3), MOT(SPMIX, 0.35), MOT(POS, 0.4)))
syn4("BAS Sandsturm", "Formant A-O", 0.40, "Pulse", chain("grains", "press"), grain(0.25, 90, 22, pitch=12, rev=0.35, spray=0.35, fb=0.2), press(0.4, 0.6, 0.6), env(0.004, 0.9, 0.85, 0.18), flt(0.002, 0.45, 0.45, 0.18),
     osc2_level=0.6, osc2_pw=0.4, osc2_semi=-12, osc2_fine=5, f2_type=3, ladder_comp=0.75, f2_cutoff=700, f2_res=0.22, f2_drive=0.5, f2_env=1.5, sub_level=0.35, sub_oct=2, sub_bypass=1, timbre_drift=0.35, voice_mode=2, glide=0.05, lfo2_rate=0.22,
     **slots(WHEEL, (L2, POS, 0.3), (L2, GSIZE, 0.35), MOT(GDENS, 0.4), MOT(POS, 0.3)))

# ---- leads (C4)
syn4("LED Quintenecho", "Harmonic Stack", 0.30, "Pulse", chain("echo", "hall"), pecho(0.40, 3, 0.45, 7, 5500, 300, 2), hall2(PLATE, 0.14, 1.6, low=250), env(0.004, 0.6, 0.8, 0.2), flt(0.003, 0.4, 0.5, 0.2), VIBSET,
     osc2_level=0.5, osc2_pw=0.32, osc2_fine=6, f2_type=3, ladder_comp=0.5, f2_cutoff=2600, f2_res=0.18, f2_drive=0.3, f2_env=1.0, timbre_drift=0.25, voice_mode=2, glide=0.06,                                    # each repeat a fifth higher
     **slots(VIB, (VEL, CUT, 0.2), WHEEL, MOT(EPITCH, -0.25), MOT(POS, 0.5)))
syn4("LED Kristallbahn", "Spectral Glass", 0.45, "Basic Shapes", chain("grains", "echo", "hall"), grain(0.30, 120, 16, pitch=12, rev=0.3, spray=0.3, fb=0.25), echo2(3, 0.18, 4, 0.35, 6000, 300, 4), hall2(HALL, 0.20, 2.4, low=280), env(0.008, 0.8, 0.8, 0.3), flt(0.005, 0.5, 0.55, 0.3), VIBSET,
     osc2_level=0.55, osc2_pos=0.0, osc2_fine=-5, f2_type=4, f2_cutoff=6500, f2_res=0.10, f2_drive=0.2, f2_env=0.6, timbre_drift=0.25, voice_mode=2, glide=0.05,
     **slots(VIB, (VEL, CUT, 0.2), WHEEL, MOT(GDENS, 0.35), MOT(POS, 0.5)))
syn4("LED Treppenhaus", "Reed Nasal", 0.35, "Pulse", chain("echo", "room"), echo2(2, 0.14, 3, 0.30, 4500, 350, 4), conv(0.28, 2.2, pre=18), env(0.01, 0.6, 0.85, 0.25), flt(0.02, 0.5, 0.6, 0.25), VIBSET, room="hand-chimes",
     osc2_level=0.55, osc2_pw=0.25, osc2_semi=12, osc2_fine=4, f2_type=3, ladder_comp=0.45, f2_cutoff=2000, f2_res=0.18, f2_drive=0.35, f2_env=1.2, timbre_drift=0.30, voice_mode=2, glide=0.07,                  # a voice in a room that rings by itself
     **slots(VIB, (VEL, CUT, 0.2), WHEEL, MOT(RMMIX, 0.35), MOT(POS, 0.5)))
syn4("LED Eisorgel", "Analog Warmth", 0.50, "Comb 2", chain("spek", "hall"), spek(0.28, 0, when=1, amt=0.45, time=0.8, tilt=0.2), hall2(PLATE, 0.16, 1.6, low=260), env(0.012, 0.6, 0.85, 0.3), flt(0.01, 0.5, 0.6, 0.3), VIBSET,
     osc2_level=0.45, osc2_pos=0.3, osc2_semi=12, osc2_fine=2, f2_type=4, f2_cutoff=4200, f2_res=0.14, f2_drive=0.25, f2_env=0.8, timbre_drift=0.20, voice_mode=2, glide=0.03,                                  # the last note stays as glass under the next one
     **slots(VIB, (VEL, CUT, 0.2), WHEEL, MOT(SPMIX, 0.35), MOT(POS, 0.5)))

# ---- pads (C4)
syn4("PAD Standbild", "Vocal A-E-I-O-U", 0.35, "Morph B", chain("spek", "hall"), spek(0.42, 0, when=2, amt=0.45, time=1.6), hall2(HALL, 0.30, 3.2, low=240), env(0.35, 1.5, 0.85, 1.4), flt(0.5, 2.0, 0.6, 1.4),
     osc2_level=0.55, osc2_pos=0.3, osc2_fine=7, f2_type=4, f2_cutoff=3200, f2_res=0.10, f2_drive=0.2, f2_env=1.0, timbre_drift=0.30, unison=2, detune=9, spread=0.6, uni_rand_phase=1, lfo2_rate=0.10,          # every bar stays and breathes under the next
     **slots(WHEEL, (L2, POS, 0.3), MOT(SPMIX, 0.35), MOT(POS, 0.4)))
syn4("PAD Nebelmeer", "Bowed String", 0.45, "Tilt Open", chain("spek", "space", "hall"), spek(0.46, 1, amt=0.3, time=3.5, tilt=0.6), chor(1, 0.30, 0.3, 0.55), hall2(HALL, 0.20, 2.8, low=240), env(0.45, 1.5, 0.88, 1.8), flt(0.6, 2.0, 0.6, 1.8),
     osc2_level=0.6, osc2_pos=0.35, osc2_semi=-12, osc2_fine=4, f2_type=3, ladder_comp=0.4, f2_cutoff=2400, f2_res=0.14, f2_drive=0.25, f2_env=1.0, timbre_drift=0.35, unison=2, detune=10, spread=0.65, uni_rand_phase=1, lfo2_rate=0.08,
     **slots(WHEEL, (L2, POS, 0.35), MOT(SPMIX, 0.35), MOT(POS, 0.4)))
syn4("PAD Gegenlicht", "Phase Dispersed Saw", 0.30, "Morph B", chain("room", "eq"), conv(0.42, 2.0, rev=1, sync=3), eq(b4_hz=7000, b4_db=-2.5), env(0.25, 1.5, 0.85, 1.0), flt(0.4, 1.8, 0.6, 1.0), room="chor-sopran-ee",
     osc2_level=0.5, osc2_pos=0.2, osc2_fine=-6, f2_type=4, f2_cutoff=3600, f2_res=0.10, f2_drive=0.2, f2_env=0.9, timbre_drift=0.30, unison=2, detune=11, spread=0.7, uni_rand_phase=1, lfo2_rate=0.12,          # the room runs backwards towards the next bar
     **slots(WHEEL, (L2, POS, 0.3), MOT(RMMIX, 0.35), MOT(POS, 0.4)))
syn4("PAD Staubwolke", "Comb Glide", 0.25, "Basic Shapes", chain("grains", "hall"), grain(0.45, 240, 18, rev=0.45, spray=0.5, fb=0.3, oct=0.45), hall2(CLOUD, 0.28, 4.0, size=1.3, low=260), env(0.4, 1.5, 0.85, 1.6), flt(0.5, 2.0, 0.6, 1.6),
     osc2_level=0.6, osc2_pos=0.1, osc2_semi=-12, osc2_fine=3, f2_type=3, ladder_comp=0.4, f2_cutoff=2200, f2_res=0.12, f2_drive=0.2, f2_env=1.1, timbre_drift=0.30, unison=2, detune=8, spread=0.55, uni_rand_phase=1, lfo2_rate=0.09,
     **slots(WHEEL, (L2, POS, 0.35), MOT(GSIZE, -0.35), MOT(GDENS, 0.3)))

# ---- plucked and arps (C4)
syn4("PLK Frostperle", "Metallic Bell", 0.30, "Basic Shapes", chain("echo", "hall"), pecho(0.34, 3, 0.60, 12, 6500, 300), hall2(ROOM, 0.14, 1.1, low=260), env(0.001, 0.9, 0.0, 0.25), flt(0.001, 0.4, 0.15, 0.25),
     osc2_level=0.55, osc2_pos=0.0, osc2_fine=4, f2_type=4, f2_cutoff=3800, f2_res=0.18, f2_drive=0.2, f2_env=1.4, timbre_drift=0.20,                                                                             # a ladder of octaves climbs out of every pluck
     **slots(WHEEL, (VEL, CUT, 0.3), MOT(EPITCH, -0.3), MOT(POS, 0.5)))
syn4("PLK Trommelkeller", "Square to Hollow", 0.40, "Pulse", chain("room", "comp"), conv(0.31, 1.8, tone=-0.2), comp(0.5, -16, 3, 15, 120), env(0.001, 0.8, 0.0, 0.2), flt(0.001, 0.3, 0.1, 0.2), room="meerestrommel",
     osc2_level=0.5, osc2_pw=0.2, osc2_semi=12, osc2_fine=3, f2_type=3, ladder_comp=0.6, f2_cutoff=1500, f2_res=0.28, f2_drive=0.35, f2_env=2.2, timbre_drift=0.25,
     **slots(WHEEL, (VEL, CUT, 0.35), MOT(RMMIX, 0.35), MOT(POS, 0.5)))
syn4("ARP Korntakt", "Pulse Narrowing", 0.45, "Saw to Square", arp(2, 2, 0.45, 54, 2), chain("grains", "echo"), grain(0.48, 90, 14, sync=3, spray=0.12, rev=0.25, fb=0.25, oct=0.35), echo2(3, 0.16, 3, 0.30, 6500, 300, 4), env(0.001, 0.3, 0.2, 0.1), flt(0.001, 0.18, 0.1, 0.1),
     osc2_level=0.45, osc2_pos=0.2, osc2_fine=6, f2_type=4, f2_cutoff=3000, f2_res=0.25, f2_drive=0.3, f2_env=1.6, timbre_drift=0.20,
     **slots(WHEEL, (VEL, CUT, 0.3), MOT(GDENS, 0.35), MOT(GSIZE, 0.3)))
syn4("ARP Teiltonleiter", "Tilt Open", 0.55, "Comb 4", arp(0, 2, 0.40, 50, 2), chain("spek", "comp"), spek(0.55, 2, sync=2, steps=8, pattern=2, fb=0.55, amt=0.4), comp(0.45, -16, 3, 12, 110), env(0.001, 0.25, 0.15, 0.1), flt(0.001, 0.15, 0.1, 0.1),
     osc2_level=0.45, osc2_pos=0.3, osc2_semi=12, osc2_fine=2, f2_type=4, f2_cutoff=4200, f2_res=0.18, f2_drive=0.25, f2_env=1.2, timbre_drift=0.20,
     **slots(WHEEL, (VEL, CUT, 0.3), MOT(SPMIX, 0.3), MOT(POS, 0.5)))
_w4 = [p for p in presets if p[1] == W4]
assert len(_w4) == 16 and max(_tables.values()) <= 4, (_tables, len(_w4))
_fx4 = {k: sum(1 for p in _w4 if p[2].get(key, 0) > 0) for k, key in (("spectral", "specfx_mix"), ("grains", "gran_mix"), ("pitch echo", "echo2_pitch"), ("room", "conv_mix"))}
print("wave 4:", _fx4); assert min(_fx4.values()) >= 3
assert not any(p[2].get("reverb_mix", 0) > 0 or p[2].get("conv_mix", 0) > 0 for p in _w4 if p[0].startswith("BAS"))

# --------------------------------------------------------------------------------------- wave 5 (docs/Hybrid-Plan.md 4.7, 4.8, 12): 12 presets of the hybrid core, 4 basses, 3 leads, 3 plucked, 2 pads
# The seven marked "prototype" are rebuilt from examples Louis has heard and compared with them (Tools/hybrid_vergleich.py, docs/Messung-Hybrid-1.md). Everything else is not heard by anybody yet.
W5 = 17
BEND, SYNC, SKEW, MIRROR, FOLD, TUBEW, DARK = 1, 8, 4, 5, 10, 12, 14            # shapers
VTUBE, VTAPE, VDIODE, VHARD, BEFORE, BETWEEN, BEHIND = 1, 2, 3, 4, 0, 1, 2       # drive per note, its places
KNOTCH, KMORPH, KCOMB, KDIFF, KVOWEL = 1, 6, 7, 9, 10                            # kinds of filter
W1A, W2A, V1A, V2A, VSA, F1V, F2V, BAL, AB1, NOI, LEV1 = 64, 65, 66, 67, 68, 69, 70, 71, 72, 86, 33
CLEAN = dict(limiter=1, flt_env_fine=1, flt_env_amt=0, wt_pos=0.667, filter_mode=0)             # filter 1 makes the sound, the matrix opens it with the wheel
WHEEL1 = (WH, 7, 0.4)
def w5(name, *more, **kw): mk(W5, name, CLEAN, **{**{k: v for m in more for k, v in m.items()}, **kw})

# ---- basses (C2)
# prototype "growl": two saws, bend to the middle and windowed sync against each other in eighth triplets, a clean sub beside them
_growl = dict(voice_mode=1, glide=0.023, unison=1, detune=28.5, spread=0.566, vel_amp=0.3, osc1_level=0.922, sub_level=0.608, sub_oct=2, sub_bypass=1, cutoff=628, resonance=0.162, o1_w1=BEND, o1_w1a=0.0, o1_w2=SYNC, o1_w2a=0.55,
              side_mono_hz=110, **env(0.009, 0.3, 1.0, 0.18), **steps("1/8T", [0.15, 0.7, 0.3, 0.95, 0.1, 0.55, 0.8, 0.25, 0.45, 1.0, 0.2, 0.6], 0.176))
w5("BAS Raubtier", _growl, vs_type=VDIODE, vs_pos=BEFORE, vs_amt=0.0, vs_bias=0.25, vs_hp=110, **slots((ST, 7, 0.83), (ST, W1A, 0.75), (ST, W2A, -0.55), (ST, VSA, 0.142), (ST, LEV1, 0.205), WHEEL1, MOT(W1A, 0.25), MOT(VSA, 0.35)))
w5("BAS Raubtier Tiefgang", _growl, vs_type=VDIODE, vs_pos=BEFORE, vs_amt=0.0, vs_bias=0.25, o_fund=1, **slots((ST, 7, 0.83), (ST, W1A, 0.75), (ST, W2A, -0.55), (ST, VSA, 0.142), (ST, LEV1, 0.205), WHEEL1, MOT(W1A, 0.25), MOT(VSA, 0.35)))      # the same, but its fundamental is taken out in front of the drive instead of the high-pass behind it
w5("BAS Zahnriemen", o1_w1=SKEW, o1_w1a=0.2, o1_w2=FOLD, o1_w2a=0.06, o_fund=1, voice_mode=2, glide=0.04, unison=3, detune=17, spread=0.6, osc1_level=0.9, sub_level=0.62, sub_oct=2, sub_bypass=1, cutoff=520, resonance=0.22, side_mono_hz=120, vel_amp=0.4,
   **env(0.004, 0.5, 0.9, 0.16), **steps("1/8T", [0.2, 0.55, 0.9, 0.35, 0.1, 0.75, 0.5, 1.0, 0.25, 0.65, 0.0, 0.8], 0.3), **slots((ST, 7, 0.6), (ST, W1A, 0.55), (ST, W2A, 0.22), WHEEL1, MOT(W2A, 0.3), MOT(W1A, 0.3)))      # the Reese: two shapers in triplets
# prototype "diffusor": a short saw through 28 all-passes, the amplitude falls in front of them, so the zap may ring
w5("BAS Zapfenstreich", osc1_level=0.0, cutoff=246, resonance=0.28, flt_env_amt=5.0, **flt(0.001, 0.16, 0.0, 0.1), **env34(3, 0.001, 0.39, 0.1, 0.243), **env(0.001, 1.0, 1.0, 0.236), pitch_env_amt=12, pitch_env_ms=15.4,
   f2_ext=KDIFF, f2_cutoff=392, f2_res=0.328, f2_var=0.545, **slots((E3, LEV1, 1.0), (RND, CUT, 0.21), WHEEL1, MOT(F2V, 0.35), MOT(CUT, 0.3)))

# ---- leads (C4)
# prototype "vokal": three saws through a vowel that walks in eighths
w5("LED Selbstlaut", chain("hall"), hall2(PLATE, 0.12, 1.5, low=260), voice_mode=1, glide=0.015, unison=2, detune=9, spread=0.62, f1_ext=KVOWEL, f1_var=0.0, cutoff=1093, resonance=0.501, lfo_rate=5.2, lfo1_retrig=1, lfo1_fade=500, **env(0.016, 0.3, 1.0, 0.492), **steps("1/8", [0, 0.8, 0.2, 0.5, 0, 1.0, 0.25, 0.75], 0.303),
   **slots((L1, 1, 0.01), (ST, F1V, 1.0), (WH, 7, 0.25), MOT(7, 0.2), MOT(F1V, -0.4)))
w5("LED Klingentanz", chain("echo", "hall"), echo2(DIGITAL, 0.14, 3, 0.30, 6000, 300, 4), hall2(PLATE, 0.12, 1.5, low=260), VIBSET, o1_w1=SYNC, o1_w1a=0.25, unison=2, uni_stack=1, detune=8, spread=0.5, voice_mode=2, glide=0.05, cutoff=5200, resonance=0.15,
   vs_type=VTUBE, vs_pos=BEHIND, vs_amt=0.22, menv_a=1, menv_d=420, **env(0.004, 0.6, 0.8, 0.2), **slots(VIB, (MENV, W1A, 0.45), (VEL, 7, 0.2), WHEEL1, MOT(W1A, 0.45), MOT(VSA, 0.3)))      # a windowed sync that sweeps on every note, octaves above it
w5("LED Doppelzunge", chain("echo", "hall"), echo2(TAPE, 0.13, 4, 0.28, 5000, 300, 4), hall2(HALL, 0.12, 1.9, low=260), VIBSET, wt_pos=1.0, osc2_level=0.7, osc2_table=1, osc2_pos=0.667, osc2_fine=7, voice_mode=2, glide=0.06, flt_route=1, flt_bal=0.5, way_o1=1, way_o2=2,
   f1_ext=KMORPH, f1_var=0.35, cutoff=1500, resonance=0.45, f2_ext=KVOWEL, f2_var=0.6, f2_cutoff=1000, f2_res=0.4, lfo2_rate=0.35, **env(0.006, 0.6, 0.85, 0.22), **slots(VIB, (L2, F1V, 0.35), (VEL, 7, 0.2), WHEEL1, MOT(BAL, 0.4), MOT(F2V, -0.5)))      # each oscillator in a filter of its own

# ---- plucked (C4)
# prototype "zerre": a chord stays clear because every note is driven by itself
w5("PLK Stromschlag", phase_mode=2, unison=1, detune=6, osc1_level=0.6, cutoff=479, resonance=0.103, flt_env_amt=3.09, **flt(0.001, 0.3, 0.131, 0.2), **env(0.003, 0.35, 0.35, 0.12), vs_type=VTUBE, vs_pos=BEHIND, vs_amt=0.565, **slots(WHEEL1, MOT(VSA, 0.3), MOT(7, 0.25)))
# prototype "falten": the folder follows the touch
w5("PLK Papierschwalbe", wt_pos=0.156, osc1_level=0.918, osc2_level=0.381, osc2_table=1, osc2_pos=0.0, osc2_semi=-12, o1_w1=FOLD, o1_w1a=0.014, o2_w1=FOLD, o2_w1a=0.124, cutoff=9105, resonance=0.05, **env34(3, 0.001, 0.424, 0.05, 0.2), **env(0.001, 0.5, 0.12, 0.25), voice_spread=0.3,
   **slots((E3, W1A, 0.42), (E3, W1A, 0.75, VEL), (E3, V1A, 0.45), (E3, V1A, 0.85, VEL), WHEEL1, MOT(W1A, 0.3), MOT(7, -0.3)))
# prototype "kamm": 20 ms of saw and noise into a tuned comb: a string
w5("PLK Drahtseilakt", osc1_level=0.0, noise_level=0.0, cutoff=5682, resonance=0.043, f2_ext=KCOMB, f2_var=0.5, f2_cutoff=10392, f2_res=0.891, **env34(3, 0.001, 0.038, 0.0, 0.02), **env(0.001, 1.0, 1.0, 0.293), voice_spread=0.35,
   **slots((E3, LEV1, 0.338), (E3, NOI, 0.212), WHEEL1, MOT(CUT, -0.3), MOT(NOI, 0.3)))

# ---- pads (C4)
w5("PAD Wandelstern", chain("space", "hall"), chor(1, 0.30, 0.3, 0.5), hall2(HALL, 0.28, 3.2, low=240), wt_table=t1("Bowed String"), wt_pos=0.4, o1_tbl_b=1 + t1("Spectral Glass"), o1_morph=0.0, unison=1, detune=9, spread=0.6, uni_rand_phase=1, o1_w1=BEND, o1_w1a=0.1, cutoff=3200, resonance=0.1,
   timbre_drift=0.0, lfo2_rate=0.09, menv_a=2000, menv_d=5000, **env(0.4, 1.5, 0.88, 1.5), **slots((MENV, AB1, 0.6), (L2, AB1, 0.35), (L2, W1A, 0.2), WHEEL1, MOT(AB1, 0.6), MOT(W1A, 0.3)))      # one table becomes another while the chord stands
w5("PAD Doppelbelichtung", chain("space", "hall"), chor(1, 0.25, 0.25, 0.5), hall2(CLOUD, 0.26, 4.0, low=250), wt_table=t1("Analog Warmth"), wt_pos=0.45, osc2_level=0.7, osc2_table=t2("Morph B"), osc2_pos=0.3, osc2_fine=-6, flt_route=1, flt_bal=0.5, way_o1=1, way_o2=2,
   f1_ext=KNOTCH, f1_var=0.4, cutoff=900, resonance=0.25, f2_ext=KMORPH, f2_var=0.15, f2_cutoff=1600, f2_res=0.2, unison=1, detune=8, spread=0.6, uni_rand_phase=1, sub_ext=1, sub_level=0.15, sub_oct=0, timbre_drift=0.0, lfo2_rate=0.1, curve1_sync=9,
   **env(0.45, 1.5, 0.85, 1.6), **slots((L2, 7, 0.3), (L2, CUT, -0.25), (VEL, CUT, 0.15), WHEEL1, MOT(BAL, 0.4), MOT(F1V, 0.4)))      # two pictures on one film, each through its own filter
_w5 = [p for p in presets if p[1] == W5]
assert len(_w5) == 12 and [sum(1 for p in _w5 if p[0].startswith(x)) for x in ("BAS", "LED", "PLK", "PAD")] == [4, 3, 3, 2]

# --------------------------------------------------------------------------------------- wave 6 (docs/Hybrid-Plan.md 5.4): 12 presets of the new sources, 4 grain pads, 2 grain arps in time, 4 with a table made from a sound of the library, 2 with one made from a formula
# The four marked "prototype" are rebuilt from examples Louis has heard and compared with them (docs/Messung-Hybrid-2.md). Everything else is not heard by anybody yet.
W6 = 18
TABLES = {}                                                  # preset name -> the way its table is made (WTSynthProcessor::setPresetTable)
KLEV, KPIT, KPOS, KSIZ, KDEN, KSPR = 73, 74, 75, 76, 77, 78     # targets
PRESET = 5                                                   # o1_own ..: "Aus dem Preset"
def korn(size, dens, spray=0.22, pos=0.15, scan=0.1, oct=0.2, rev=0.25, width=0.9, **kw): return dict(korn_level=1.0, korn_size=size, korn_dens=dens, korn_spray=spray, korn_pos=pos, korn_scan=scan, korn_oct=oct, korn_rev=rev, korn_width=width, **{"korn_" + k: v for k, v in kw.items()})
def k6(name, a, b, *more, **kw):
    assert a in _ids and (b is None or b in _ids), (name, a, b); SOUNDS[name] = (a, b)
    mk(W6, name, CLEAN, **{**dict(osc1_level=0.0), **{k: v for m in more for k, v in m.items()}, **kw})
def t6(name, sound, formula, *more, **kw):
    assert sound is None or sound in _ids, (name, sound); TABLES[name] = "klang:" + sound if sound else "formel:" + formula
    mk(W6, name, CLEAN, **{**dict(o1_own=PRESET), **{k: v for m in more for k, v in m.items()}, **kw})

WHEELD = (WH, 7, -0.4)      # these filters are wide open: the wheel closes them, opening them further moves nothing
# ---- grain pads (C4)
_wolke = dict(chain("hall"), **hall2(HALL, 0.12, 1.8, low=250), cutoff=6500, resonance=0.043, korn_ptch=0.0, **env(0.5, 1.0, 1.0, 1.8))
# prototypes "chor" and "glas": 26 grains a second of 190 ms; every note starts at another place and walks on slowly
k6("PAD Chorwolke", "chor-sopran-ee", None, _wolke, korn(190, 26, pos=0.40, scan=0.12, oct=0.2), **slots((RND, KPOS, 0.25), WHEELD, MOT(KSPR, 0.5), MOT(7, -0.2)))
k6("PAD Glaswolke", "weinglas-gerieben", None, _wolke, korn(190, 26, pos=0.40, scan=0.12, oct=0.1, semi=12), **slots((RND, KPOS, 0.25), WHEELD, MOT(KSPR, 0.5), MOT(KDEN, -0.3)))
k6("PAD Nebelchor", "cellogruppe-vibrato", "chor-alt-ee", chain("hall"), hall2(HALL, 0.24, 3.4, low=240), korn(260, 18, spray=0.35, pos=0.30, scan=0.08, oct=0.12, rev=0.3, src=2, ptch=0.12), cutoff=3800, resonance=0.06, lfo2_rate=0.08, sub_ext=1, sub_level=0.10, sub_oct=0, **env(0.7, 1.5, 0.95, 2.2),
   **slots((L2, KPOS, 0.2), (RND, KPOS, 0.15), (VEL, 7, 0.12), WHEELD, MOT(KSIZ, 0.4), MOT(KSPR, 0.4)))      # strings and altos in one cloud
k6("PAD Erhuschleier", "erhu-gestrichen", None, chain("space", "hall"), chor(1, 0.22, 0.25, 0.5), hall2(CLOUD, 0.24, 3.8, low=250), korn(120, 34, spray=0.15, pos=0.35, scan=0.15, oct=0.3, rev=0.15, ptch=0.1), osc1_level=0.30, wt_table=t1("Bowed String"), wt_pos=0.35, unison=1, detune=7, spread=0.5, uni_rand_phase=1,
   cutoff=4200, resonance=0.05, timbre_drift=0.0, lfo2_rate=0.12, **env(0.45, 1.5, 0.9, 1.7), **slots((L2, KDEN, 0.3), (RND, KPOS, 0.2), (VEL, 7, 0.12), WHEELD, MOT(KPOS, 0.4), MOT(KSIZ, -0.4)))      # a veil of grains over the bowed table

# ---- grain arps in time (C4)
k6("ARP Hagelschauer", "mbira-nyamaropa", None, arp(2, 2, 0.55, 54, 2), chain("echo", "hall"), echo2(DIGITAL, 0.18, 3, 0.34, 6500, 300, 4), hall2(ROOM, 0.12, 1.0, low=260), korn(70, 26, spray=0.02, pos=0.02, scan=0.4, oct=0.25, rev=0.0, width=0.8, sync=1, ptch=0.0),
   cutoff=5200, resonance=0.12, **env(0.001, 0.35, 0.35, 0.14), **slots((VEL, 7, 0.2), WHEELD, MOT(KSIZ, 0.4), MOT(KSPR, 0.15)))      # every key a handful of hail in thirty-seconds
k6("ARP Glasperlenspiel", "hand-chimes", "psalter-gezupft", arp(0, 2, 0.6, 50, 2), chain("echo", "hall"), echo2(DIGITAL, 0.20, 4, 0.36, 7000, 320, 4), hall2(PLATE, 0.16, 1.6, low=260), korn(110, 26, spray=0.04, pos=0.03, scan=0.3, oct=0.35, rev=0.0, width=0.9, sync=3, src=2, ptch=0.0),
   cutoff=6800, resonance=0.08, **env(0.001, 0.45, 0.3, 0.2), **slots((VEL, 7, 0.15), WHEELD, MOT(KDEN, 0.4), MOT(KPOS, 0.2)))

# ---- tables made from sounds: prototype "tabelle": two voices, another place of the table on every sixteenth, a short filter
_sprung = dict(wt_pos=0.1, unison=1, detune=5, spread=0.37, phase_mode=2, cutoff=1100, resonance=0.117, **env(0.002, 0.7, 0.25, 0.3), **env34(3, 0.001, 0.35, 0.1, 0.3), **steps("1/16", [0, 0.5, 0.15, 0.8, 0.3, 1.0, 0.1, 0.65]))
_sprungwege = ((ST, POS, 1.0), (ST, POS, 0.1), (E3, POS, 0.6), (E3, 7, 0.26), (E3, 7, 0.65, VEL), WHEELD)
t6("PLK Raubsax", "baritonsax-growl", None, _sprung, **slots(*_sprungwege, MOT(7, 0.3), MOT(POS, 0.4)))
t6("PLK Steppenrohr", "didgeridoo", None, _sprung, **slots(*_sprungwege, MOT(7, 0.3), MOT(POS, 0.4)))
t6("BAS Kehlgesang", "didgeridoo", None, voice_mode=1, glide=0.03, wt_pos=0.2, phase_mode=1, osc1_level=0.9, sub_level=0.5, sub_oct=2, sub_bypass=1, o_fund=1, cutoff=700, resonance=0.25, side_mono_hz=120, vel_amp=0.4, vs_type=VTUBE, vs_pos=BEHIND, vs_amt=0.2,
   **env(0.004, 0.6, 0.9, 0.16), **steps("1/8T", [0.1, 0.7, 0.35, 0.9, 0.0, 0.55, 1.0, 0.25, 0.8, 0.45, 0.6, 0.15], 0.35), **slots((ST, POS, 1.0), (ST, 7, 0.45), WHEEL1, MOT(VSA, 0.35), MOT(7, 0.25)))      # the pipe speaks in triplets, a clean sub beside it
t6("PAD Tenorfenster", "chor-tenor-ah", None, chain("space", "hall"), chor(1, 0.28, 0.25, 0.5), hall2(HALL, 0.26, 3.4, low=240), wt_pos=0.3, unison=2, detune=9, spread=0.6, uni_rand_phase=1, o1_w1=BEND, o1_w1a=0.0, cutoff=3000, resonance=0.08, timbre_drift=0.0, lfo2_rate=0.09,
   **env(0.45, 1.5, 0.9, 1.6), **slots((L2, POS, 0.6), (RND, POS, 0.3), (VEL, 7, 0.15), WHEELD, MOT(W1A, 0.4), MOT(POS, 0.5)))      # tenors as a wavetable, every voice of the chord at another place of the vowel

# ---- tables made from formulas (C4)
t6("LED Formelflug", None, "sin(2*pi*w + 6*y*sin(2*pi*3*w))", chain("echo", "hall"), echo2(TAPE, 0.14, 4, 0.30, 5500, 300, 4), hall2(PLATE, 0.13, 1.6, low=260), VIBSET, wt_pos=0.12, unison=1, detune=6, spread=0.4, voice_mode=2, glide=0.05, cutoff=6000, resonance=0.1, menv_a=4, menv_d=520,
   **env(0.005, 0.6, 0.85, 0.22), **slots(VIB, (MENV, POS, 0.7), (VEL, POS, 0.25), (VEL, 7, 0.15), (WH, POS, 0.6), MOT(POS, 0.6), MOT(7, -0.2)))      # the depth of the modulation is the place in the table
t6("PAD Zahlenreihe", None, "q <= rint(y*64 + 1) ? 1/q : 0", chain("space", "hall"), chor(1, 0.25, 0.25, 0.5), hall2(HALL, 0.26, 3.2, low=240), wt_pos=0.08, unison=2, detune=8, spread=0.6, uni_rand_phase=1, cutoff=9000, resonance=0.05, timbre_drift=0.0, lfo2_rate=0.07, menv_a=2000, menv_d=5000,
   **env(0.4, 1.5, 0.9, 1.6), **slots((MENV, POS, 0.8), (L2, POS, 0.15), (VEL, POS, 0.15), WHEELD, MOT(POS, 0.7), MOT(7, -0.3)))      # one partial after the other joins in while the chord stands
_w6 = [p for p in presets if p[1] == W6]
assert len(_w6) == 12 and len(TABLES) == 6 and sum(p[2].get("korn_level", 0) > 0 for p in _w6) == 6

# --------------------------------------------------------------------------------------- wave 7 (docs/Hybrid-Plan.md 6.4 to 6.6): 12 presets of the ways, the bands, the new modules and the additions to the voice
# "LED Geisterzug" is rebuilt from an example Louis has heard as a prototype. Everything else is not heard by anybody yet.
W7 = 19
FXM.update(filter=22, tool=23, drive2=24, eq2=25)
MAIN, WA, WB = 0, 1, 2
ALL, HIGHS, LOWS, MIDDLE, SIDES = range(5)
FFH, FFV, TWA, TWB, ZR2, SPLIT, FM = 79, 80, 81, 82, 83, 84, 87      # targets
VOCT = 5
def ways(*rows):
    d = {f"fx_slot{i}": 0 for i in range(6)}
    for i, (what, way, *band) in enumerate(rows):
        d[f"fx_slot{i}"] = FXM[what]
        if way: d[f"fx_way{i}"] = way
        if band: d[f"fx_band{i}"] = band[0]
    return d
def zr2(kind, amt, hp=150, bias=0.0, mix=1.0, gain=0.0): return dict(zr2_type=kind, zr2_amt=amt, zr2_hp=hp, zr2_bias=bias, zr2_mix=mix, zr2_gain=gain)
def tool(**kw): return {"util_" + k: v for k, v in kw.items()}
def w7(name, *more, base=CLEAN, **kw): mk(W7, name, base, **{**{k: v for m in more for k, v in m.items()}, **kw})

# ---- kicks (C2): a sine with a steep fall and a click, dry in the main way. Way A: reverb of the lows only, driven, in the middle, and out of the way of the next stroke
_kick = dict(wt_pos=0.0, phase_mode=1, unison=0, voice_mode=1, osc1_level=0.95, cutoff=14000, resonance=0.0, vel_amp=0.4, sa_sum=1, way_a_hp=20, fx_split=140)
w7("BAS Kick Tunnelbau", _kick, ways(("hall", WA, LOWS), ("drive2", WA), ("tool", WA)), hall2(HALL, 0.5, 1.5, pre=0, low=20, er=0.15, mod=0.1, lo=1.3, hi=1500), zr2(VTUBE, 0.45, hp=30), tool(mono=400, lp=260, gain=6),
   pitch_env_amt=36, pitch_env_ms=34, click_level=0.35, click_ms=6, **env(0.001, 0.30, 0.0, 0.08), way_a=0.8, **steps("1/16", [-1, -0.35, 0.0, 0.1], 0.35),
   **slots((ST, TWA, 1.0), (WH, ZR2, 0.5), (VEL, 6, 0.2), MOT(HTIME, 0.35), MOT(SPLIT, 0.25)))      # the rumble rolls on the three sixteenths behind every beat
w7("BAS Kick Walzwerk", _kick, ways(("hall", WA, LOWS), ("drive2", WA), ("tool", WA), ("drive", MAIN, HIGHS)), hall2(ROOM, 0.5, 1.6, pre=0, low=20, er=0.3, mod=0.0, lo=1.6, hi=1200), zr2(VDIODE, 0.6, hp=35, bias=0.2), tool(mono=400, lp=420, gain=11.5), dirt(TUBE, 0.35),
   pitch_env_amt=30, pitch_env_ms=55, click_level=0.25, click_ms=9, **env(0.001, 0.42, 0.0, 0.1), way_a=0.58, **env34(3, 0.001, 0.20, 0.0, 0.1),
   **slots((E3, TWA, -1.0), (WH, ZR2, 0.4), (VEL, 6, 0.2), MOT(SPLIT, 0.35), MOT(HTIME, 0.3)))      # here the kick itself holds the rumble down and lets it come up behind it

# ---- growls (C2): an oscillator shouts at the filter
_schrei = dict(voice_mode=1, unison=0, vel_amp=0.3, sub_level=0.55, sub_oct=2, sub_bypass=1, side_mono_hz=110, vs_hp=100)
w7("BAS Flusspferd", _schrei, ways(("drive2", MAIN, HIGHS), ("phaser", MAIN, HIGHS), ("comp", MAIN)), zr2(VDIODE, 0.35, hp=200), phaser(0.5, 0.25, 0.7, 0.4), comp(0.6, -18, 4, 10, 100, 130), fx_split=300, glide=0.03, osc1_level=0.9, cutoff=480, resonance=0.30, f1_fm=0.25, f1_fm_src=0, f1_fm_ratio=1,
   vs_type=VDIODE, vs_pos=BEHIND, vs_amt=0.3, vs_bias=0.2, **env(0.005, 0.4, 1.0, 0.15), **steps("1/8T", [0.1, 0.8, 0.4, 1.0, 0.0, 0.55, 0.9, 0.2, 0.65, 0.35, 1.0, 0.5], 0.25),
   **slots((ST, FM, 0.6), (ST, 7, 0.45), (WH, 7, 0.5), (WH, ZR2, 0.6), (WH, FM, 0.2), MOT(VSA, 0.4), MOT(8, 0.3)))
w7("BAS Keilerei", _schrei, ways(("drive2", MAIN, HIGHS), ("space", MAIN, HIGHS)), zr2(VTAPE, 0.35, hp=200), chor(1, 0.35, 0.5, 0.5), glide=0.05, fx_split=350, osc1_level=0.85, osc2_level=0.35, osc2_table=1, osc2_pos=0.667, osc2_semi=7, osc2_fine=4, cutoff=380, resonance=0.42,
   f1_fm=0.35, f1_fm_src=2, vs_type=VTUBE, vs_pos=BEHIND, vs_amt=0.35, **env(0.006, 0.5, 0.95, 0.18), **curve(1, "1/2", 0, (0, -0.9, 0.3), (0.3, 0.9, -0.4), (0.55, -0.2), (0.75, 0.7, 0.2), (1, -0.9)),
   **slots((C1, 7, 0.42), (C1, FM, 0.35), (WH, FM, 0.4), (WH, 7, 0.2), MOT(ZR2, 0.45), MOT(POS2, -0.4)))      # the fifth in oscillator 2 moves the filter: a rough, uneven roar

# ---- a wide bass (C2): the detune gets narrower the lower the key
w7("BAS Breitwand", ways(("space", MAIN, HIGHS), ("tool", MAIN)), chor(1, 0.35, 0.35, 0.6), tool(mono=110, width=130), voice_mode=1, glide=0.02, fx_split=300, unison=4, detune=22, spread=0.85, uni_low=1, osc1_level=0.85, osc2_level=0.35, osc2_table=1, osc2_pos=0.667, osc2_semi=-12, sub_level=0.5, sub_oct=2, sub_bypass=1,
   side_mono_hz=110, vel_amp=0.4, cutoff=620, resonance=0.12, flt_env_amt=1.6, **flt(0.002, 0.5, 0.35, 0.2), **env(0.004, 0.8, 0.9, 0.18), vs_type=VTAPE, vs_pos=BEHIND, vs_amt=0.25, vs_hp=70, lfo2_rate=0.2, **slots(WHEEL1, (L2, 7, 0.12), (VEL, 7, 0.2), MOT(VSA, 0.4), MOT(4, 0.3)))

# ---- leads (C4)
_zug = {k: v for k, v in next(p for p in presets if p[0] == "LED Nachtzug")[2].items() if not k.startswith(("reverb_", "echo_"))}
w7("LED Geisterzug", ways(("shift", WA), ("echo", WA), ("hall", WA), ("tool", WA)), shifter(1.0, 0, 7), echo2(DIGITAL, 1.0, 3, 0.45, 4500, 350), hall2(HALL, 0.45, 3.2, low=300), tool(gain=-6.2), base=_zug, echo_mode=1, fx_thru1=1, fx_thru2=1, sa_sum=1, way_a=1.0, way_a_hp=150)      # the core dry, the ghost beside it 5 dB below
w7("LED Oktavbrand", ways(("echo", WA), ("hall", WB)), echo2(TAPE, 0.5, 4, 0.35, 5000, 350, 4), hall2(PLATE, 0.5, 1.6, low=280), VIBSET, sa_sum=1, sb_sum=1, way_a=0.30, way_b=0.30, way_a_hp=250, way_b_hp=300, unison=0, voice_mode=2, glide=0.05, osc1_level=0.9, vs_type=VOCT, vs_pos=BEHIND, vs_amt=0.35, vs_mix=0.8,
   cutoff=3800, resonance=0.12, menv_a=2, menv_d=500, **env(0.005, 0.6, 0.88, 0.2), **slots(VIB, (MENV, 7, 0.25), (VEL, 7, 0.2), (WH, VSA, 0.6), MOT(7, 0.2), MOT(TWA, 0.4)))      # one voice, sung an octave above itself

# ---- pads (C4)
w7("PAD Randlicht", ways(("hall", MAIN, SIDES), ("space", MAIN, HIGHS)), hall2(HALL, 0.45, 3.6, low=240), chor(1, 0.25, 0.3, 0.5), fx_split=700, wt_table=t1("Bowed String"), wt_pos=0.4, unison=2, detune=9, spread=0.7, uni_rand_phase=1, osc2_level=0.55, osc2_table=t2("Analog Warmth"), osc2_pos=0.4, osc2_semi=-12, osc2_fine=-5, osc2_unison=1, osc2_detune=8, osc2_spread=0.6,
   cutoff=2600, resonance=0.1, timbre_drift=0.0, lfo2_rate=0.09, **env(0.4, 1.5, 0.9, 1.7), **slots((L2, POS, 0.35), (L2, 7, 0.12), (VEL, 7, 0.15), (WH, 7, -1.0), (WH, POS, 0.4), MOT(POS2, 0.5), MOT(HTIME, 0.4)))      # the middle stays dry and near, only the edges ring
w7("PAD Schneetreiben", ways(("filter", WA), ("spek", WA), ("hall", WB), ("space", MAIN)), dict(ffx_kind=5, ffx_hz=2600, ffx_res=0.35, ffx_mix=1), spek(0.5, 1, amt=0.4, time=4.0, tilt=-0.5), hall2(CLOUD, 0.5, 4.0, low=260), chor(1, 0.25, 0.25, 0.5), sa_noise=1, sa_sum=0.4, sb_sum=1, way_a=0.7, way_b=0.4, way_a_hp=700, way_b_hp=250,
   wt_table=t1("Tilt Open"), wt_pos=0.35, unison=2, detune=8, spread=0.6, uni_rand_phase=1, noise_level=0.10, noise_color=0.5, noise_hp=1500, cutoff=2200, resonance=0.08, timbre_drift=0.0, lfo2_rate=0.13, **env(0.5, 1.5, 0.9, 1.8), **slots((L2, FFH, 0.4), (L2, POS, 0.3), (VEL, 7, 0.15), WHEEL1, MOT(TWA, 0.3), MOT(NOI, 0.3)))      # noise drifts past the chord on a way of its own

# ---- plucked and an arp (C4)
w7("PLK Kammerflimmern", ways(("filter", WA), ("echo", WA), ("trem", WA), ("hall", WB)), dict(ffx_kind=KCOMB, ffx_hz=7000, ffx_res=0.75, ffx_var=0.5, ffx_mix=1), echo2(DIGITAL, 0.5, 3, 0.5, 6500, 300), tremolo(0.6, 4, 1), hall2(PLATE, 0.5, 1.4, low=280), echo_mode=1, sa_sum=1, sb_sum=1, way_a=1.0, way_b=0.5, way_a_hp=220, way_b_hp=280,
   wt_table=t1("Harmonic Stack"), wt_pos=0.25, unison=0, phase_mode=2, cutoff=1200, resonance=0.15, **env34(3, 0.001, 0.3, 0.05, 0.2), **env(0.001, 0.6, 0.1, 0.25), voice_spread=0.3, **slots((E3, 7, 0.35), (E3, 7, 0.3, VEL), (RND, FFV, 0.25), WHEEL1, (WH, POS, 0.5), MOT(FFV, 0.4), MOT(TWA, 0.4)))      # every echo answers through a comb that is tuned a little differently
w7("PLK Glasbruch", ways(("crush", MAIN, HIGHS), ("hall", WA)), crush(0.45, 7, 14000), hall2(ROOM, 0.5, 1.1, low=260), fx_split=2500, sa_sum=1, way_a=0.65, way_a_hp=280, wt_pos=0.0, unison=0, phase_mode=1, osc2_level=0.35, osc2_table=1, osc2_pos=0.667, osc2_semi=12, osc2_fine=3, cutoff=1500, resonance=0.25,
   f1_fm=0.05, f1_fm_src=0, f1_fm_ratio=3, **env34(3, 0.001, 0.22, 0.0, 0.2), **env(0.001, 0.7, 0.08, 0.3), voice_spread=0.35, **slots((E3, FM, 0.55), (E3, FM, 0.4, VEL), (E3, 7, 0.3), WHEEL1, (WH, FM, 0.4), (WH, 22, 0.5), MOT(FM, 0.3), MOT(TWA, 0.4)))      # the sine shakes the filter for a fifth of a second: a bell that splinters
w7("ARP Regentanz", arp(2, 2, 0.85, 54, 2), ways(("grains", WA), ("trem", WA), ("hall", WB)), grain(0.5, 80, 14, sync=3, spray=0.08, rev=0.25, fb=0.15, oct=0.4), tremolo(0.7, 2, 1), hall2(PLATE, 0.5, 1.5, low=280), sa_sum=1, sb_sum=1, way_a=0.55, way_b=0.25, way_a_hp=250, way_b_hp=300, unison=1, detune=6, spread=0.5,
   cutoff=1900, resonance=0.2, **env34(3, 0.001, 0.18, 0.05, 0.1), **env(0.002, 0.6, 0.45, 0.12), **steps("1/8", [0.0, 0.5, 0.2, 0.8, 0.35, 1.0, 0.1, 0.65], 0.2), **slots((E3, 7, 0.3), (ST, 7, 0.25), (VEL, 7, 0.2), WHEEL1, (WH, 8, 0.5), MOT(TWA, 0.35), MOT(GDENS, 0.35)))      # the rain keeps the beat beside a dry arpeggio
_w7 = [p for p in presets if p[1] == W7]
assert len(_w7) == 12 and all(any(k.startswith("fx_way") or k.startswith("fx_band") for k in p[2]) for p in _w7)

# --------------------------------------------------------------------------------------- wave 8 (docs/Hybrid-Plan.md 7.5, 7.6): 4 arps with a pattern, 4 pads with chaos, 4 layered by key or stroke
# Heard as prototypes: the movement of "PAD Wetterleuchten" and the pattern of "ARP Vierzehnender". Everything else is not heard by anybody yet.
W8 = 20
CH1X, CH1Y, CH2X, CH2Y, LF4, LF5, LF6, MAC3, MAC4 = range(18, 27); ALT, DICE, VOICE, ACTIVE, CARD, PX, PY = range(31, 38)      # sources
PANO, AMP, DET, FDEC, RESO, OSC2L = 19, 18, 4, 85, 8, 22      # targets
def more(*rows):
    """connections 17 to 24: source, target, amount[, via[, bend[, map]]]"""
    d = {}
    for k, r in enumerate(rows, 17):
        for f, v in zip(("src", "dst", "amt", "via", "crv", "map"), r):
            if v or f in ("src", "dst", "amt"): d[f"m{k}_{f}"] = v
    assert len(rows) <= 8
    return d
def zone(what, kl=0, kh=127, vl=0, vh=127): return {f"z_{what}_{a}": v for a, v, plain in (("kl", kl, 0), ("kh", kh, 127), ("vl", vl, 0), ("vh", vh, 127)) if v != plain}
def chaos(k, kind, rate, each): return {f"cha{k}_type": kind, f"cha{k}_rate": rate, f"cha{k}_voice": each}
def pattern(which, rate, swing=50, octs=1, prob=1.0): return dict(arp_on=1, arp_pat=which, arp_rate=rate, arp_swing=swing, arp_oct=octs, arp_prob=prob)
def w8(name, *parts, **kw): mk(W8, name, CLEAN, **{**{k: v for m in parts for k, v in m.items()}, **kw})
LORENZ, ROESSLER = 0, 1
FULLER = (ACTIVE, AMP, -0.45)      # the more keys, the softer each: a dense chord does not get louder

# ---- pads with chaos (C4)
# prototype "chaos": Lorenz per note, 0.9 as the prototype counted = 0.703 turns a second. X moves the filter round 900 Hz by 1.5 octaves (prototype x/17, here x/19.5: 1.72/4), Y the place in the table and the tuning of the two saws against each other (as far as in the prototype, which took z for Y: Tools/hybrid_prototyp, measured in docs/Messung-Hybrid-4.md)
w8("PAD Wetterleuchten", chain("hall"), hall2(HALL, 0.12, 2.4, low=240), chaos(1, LORENZ, 0.703, 1), wt_pos=0.6, unison=1, detune=12, spread=0.566, uni_rand_phase=1, cutoff=900, resonance=0.55, timbre_drift=0.0, **env(0.45, 1.0, 1.0, 1.6), **slots((VEL, 7, 0.1), WHEEL1, MOT(8, 0.25), MOT(POS, 0.4)),
   **more((CH1X, 7, 0.43), (CH1Y, POS, 0.27), (CH1Y, DET, 0.43), FULLER))      # never the same twice, and never at rest
w8("PAD Quallenlicht", chain("space", "hall"), chor(1, 0.25, 0.25, 0.5), hall2(HALL, 0.24, 3.2, low=240), chaos(1, ROESSLER, 0.35, 1), chaos(2, LORENZ, 0.12, 0), wt_table=t1("Vocal A-E-I-O-U"), wt_pos=0.4, unison=2, detune=9, spread=0.6, uni_rand_phase=1, osc2_level=0.45, osc2_table=t2("Analog Warmth"), osc2_pos=0.4, osc2_semi=-12, osc2_fine=4,
   cutoff=2400, resonance=0.1, timbre_drift=0.0, karten=0.6, **env(0.6, 1.5, 0.9, 1.9), **slots((VEL, 7, 0.15), WHEELD, MOT(POS2, 0.5), MOT(HTIME, 0.4)), **more((CH1X, POS, 0.55), (CH1Y, 7, 0.16), (CH2X, PANO, 0.25), (CH2Y, POS2, 0.3), FULLER))      # vowels that drift round each other, every key at its own pace
# the LFO plays a formula: every turn another picture, after 64 turns from the beginning
TABLES["PAD Formelnebel"] = "formel:sin(2*pi*w + 4*y*sin(2*pi*2*w)) * (1 - 0.5*y*sin(2*pi*5*w))"
w8("PAD Formelnebel", chain("space", "hall"), chor(1, 0.25, 0.3, 0.5), hall2(HALL, 0.25, 3.4, low=240), chaos(1, LORENZ, 0.25, 1), wt_table=t1("Analog Warmth"), wt_pos=0.5, unison=2, detune=8, spread=0.6, uni_rand_phase=1, cutoff=1500, resonance=0.12, timbre_drift=0.0, lfo4_shape=11, lfo4_rate=0.22,
   **env(0.5, 1.5, 0.9, 1.8), **slots((VEL, 7, 0.15), (WH, 7, -0.55), MOT(HTIME, 0.4), MOT(8, 0.3)), **more((LF4, 7, 0.22), (LF4, POS, 0.45), (CH1X, PANO, 0.2), (CH1Y, DET, 0.08), FULLER))
# the drawn way: a slack loop, five points, one round in eleven seconds
def way(points, rate, closed=1): return {**dict(path_form=6, path_n=len(points), path_closed=closed, path_rate=rate), **{f"path_{a}{i}": q[k] for i, q in enumerate(points, 1) for k, a in enumerate("xyb")}}
w8("PAD Trampelpfad", chain("space", "hall"), chor(1, 0.22, 0.3, 0.5), hall2(CLOUD, 0.22, 3.2, low=260), way([(-0.8, -0.5, 0.4), (-0.3, 0.8, 0.3), (0.5, 0.35, -0.4), (0.9, -0.7, 0.5), (0.0, -0.2, -0.3)], 0.09), chaos(1, ROESSLER, 0.2, 1), wt_table=t1("Harmonic Stack"), wt_pos=0.45, unison=2, detune=8, spread=0.65, uni_rand_phase=1,
   osc2_level=0.5, osc2_table=1, osc2_pos=0.667, osc2_semi=-12, osc2_fine=-4, osc2_unison=1, osc2_detune=9, osc2_spread=0.5, cutoff=1500, resonance=0.15, timbre_drift=0.0, **env(0.4, 1.5, 0.9, 1.7), **slots((VEL, 7, 0.15), WHEEL1, MOT(8, 0.3), MOT(HTIME, 0.4)), **more((PX, POS, 0.7), (PY, 7, 0.26), (PX, PANO, 0.2), (CH1X, POS2, 0.3), FULLER))

# ---- arps with a pattern (C4): the filter and the level answer to the strokes of the pattern
_zupf = dict(unison=1, detune=7, spread=0.45, phase_mode=2, vel_amp=0.7)
w8("ARP Vierzehnender", _zupf, pattern(1, 2), ways(("echo", MAIN), ("hall", MAIN)), echo2(DIGITAL, 0.16, 3, 0.35, 6000, 320), hall2(PLATE, 0.13, 1.5, low=280), echo_mode=1, cutoff=900, resonance=0.18, **env34(3, 0.001, 0.22, 0.05, 0.12), **env(0.002, 0.45, 0.35, 0.12), **slots((E3, 7, 0.32), (E3, 7, 0.38, VEL), WHEEL1, MOT(8, 0.35), MOT(POS, -0.4)),
   **more((ALT, PANO, 0.18), (DICE, 7, 0.06), (VEL, FDEC, 0.3)))      # pattern "Vierzehn": fourteen steps against the bar
w8("ARP Zugvogel", _zupf, pattern(17, 1, octs=2), ways(("space", MAIN), ("echo", MAIN), ("hall", MAIN)), chor(1, 0.2, 0.4, 0.4), echo2(TAPE, 0.15, 4, 0.36, 5000, 320, 4), hall2(PLATE, 0.15, 1.8, low=280), wt_table=t1("Harmonic Stack"), wt_pos=0.3, osc2_level=0.35, osc2_table=1, osc2_pos=0.667, osc2_semi=12, osc2_fine=3, cutoff=1400, resonance=0.15,
   **env34(3, 0.001, 0.3, 0.1, 0.15), **env(0.002, 0.5, 0.4, 0.15), **slots((E3, 7, 0.3), (E3, 7, 0.25, VEL), WHEEL1, (WH, POS, 0.4), MOT(POS2, -0.5), MOT(8, 0.3)), **more((ALT, PANO, -0.16), (CH1X, POS, 0.35), (DICE, POS, 0.1)), **chaos(1, LORENZ, 0.15, 0))      # triplets in two octaves, the timbre wanders over the bars
w8("ARP Pfuetzenregen", _zupf, pattern(24, 2, prob=0.9), ways(("echo", WA), ("hall", WB)), echo2(DIGITAL, 0.5, 4, 0.42, 6500, 350, 2), hall2(PLATE, 0.5, 2.0, low=300), echo_mode=1, sa_sum=1, sb_sum=1, way_a=0.45, way_b=0.4, way_a_hp=250, way_b_hp=300, wt_table=t1("Tilt Open"), wt_pos=0.25, unison=0, phase_mode=1, cutoff=1600, resonance=0.35,
   **env34(3, 0.001, 0.12, 0.0, 0.1), **env(0.001, 0.35, 0.05, 0.25), **slots((E3, 7, 0.35), (E3, 7, 0.3, VEL), WHEEL1, (WH, POS, 0.5), MOT(TWA, 0.35), MOT(8, 0.3)), **more((DICE, PANO, 0.35), (DICE, 7, 0.14), (DICE, POS, 0.3), (VEL, FDEC, 0.35)))      # drops: whether one falls hangs on the place in the song, the export sounds like the play
w8("ARP Akkordpresse", _zupf, pattern(21, 2, swing=54), ways(("drive2", MAIN, HIGHS), ("space", MAIN, HIGHS), ("hall", MAIN)), zr2(VTAPE, 0.3, hp=200), chor(1, 0.25, 0.4, 0.5), hall2(ROOM, 0.14, 0.9, low=260), fx_split=300, osc2_level=0.6, osc2_table=1, osc2_pos=0.667, osc2_fine=-7, cutoff=700, resonance=0.2,
   **env34(3, 0.001, 0.2, 0.0, 0.1), **env(0.002, 0.4, 0.5, 0.09), **curve(1, "2", 0, (0, -0.7, 0.3), (0.4, 0.5), (0.7, -0.1), (1, -0.7)), **slots((E3, 7, 0.4), (E3, 7, 0.3, VEL), (C1, 7, 0.14), WHEEL1, MOT(ZR2, 0.4), MOT(8, 0.3)), **more((CH1X, 89, 0.35), (ALT, PANO, 0.12)), **chaos(1, ROESSLER, 0.3, 0))      # whole chords in the pattern; chaos lifts the point of the curve that opens the filter

# ---- layered by key or stroke (C4)
w8("KEY Tag und Nacht", ways(("space", MAIN, HIGHS), ("hall", MAIN, HIGHS)), chor(1, 0.25, 0.35, 0.5), hall2(PLATE, 0.2, 1.8, low=280), dict(fx_split=350), zone("o1", kh=59), zone("sub", kh=59), zone("o2", kl=60), zone("o3", kl=60), wt_pos=0.667, unison=0, sub_level=0.45, sub_oct=1, osc2_level=0.7, osc2_table=t2("Analog Warmth"), osc2_pos=0.5, osc2_unison=2, osc2_detune=9, osc2_spread=0.6,
   osc3_level=0.35, osc3_table=0, osc3_pos=0.5, osc3_semi=12, osc3_fine=4, cutoff=1100, resonance=0.12, vel_amp=0.5, karten=0.5, **env34(3, 0.002, 0.5, 0.25, 0.3), **env(0.003, 1.2, 0.6, 0.35), **slots((E3, 7, 0.25), (VEL, 7, 0.25), (KEY, 7, 0.2), WHEEL1, MOT(POS2, 0.5), MOT(8, 0.25)), **more((CH1X, POS2, 0.25), (VEL, FDEC, 0.25)), **chaos(1, LORENZ, 0.2, 1))      # a bass under middle C, a choir of strings from there on
w8("KEY Samtpfote", ways(("space", MAIN), ("hall", MAIN)), chor(1, 0.2, 0.35, 0.45), hall2(ROOM, 0.18, 1.5, low=260), zone("o2", vl=60), zone("o3", vl=96), wt_pos=0.0, unison=0, phase_mode=1, osc1_level=0.8, osc2_level=0.55, osc2_table=1, osc2_pos=0.667, osc2_fine=4, osc2_unison=1, osc2_detune=8, osc2_spread=0.5, osc3_level=0.45, osc3_table=0, osc3_pos=0.7, osc3_semi=12,
   cutoff=1300, resonance=0.15, vel_amp=0.55, karten=0.5, **env34(3, 0.001, 0.35, 0.08, 0.25), **env(0.002, 1.3, 0.35, 0.3), **slots((E3, 7, 0.3, VEL), (VEL, 7, 0.3), WHEEL1, MOT(POS2, -0.5), MOT(8, 0.3)), **more((VEL, FDEC, 0.5), (DICE, 7, 0.05)))      # stroked softly only the sine, from the middle on a saw, struck hard the claws
SOUNDS["KEY Chor im Keller"] = ("chor-sopran-ee", None)
w8("KEY Chor im Keller", ways(("hall", MAIN)), hall2(HALL, 0.2, 2.6, low=250), korn(180, 24, pos=0.4, scan=0.12, oct=0.1), zone("korn", kl=55), zone("o1", kh=66), zone("sub", kh=54), korn_ptch=0.0, osc1_level=0.55, wt_table=t1("Bowed String"), wt_pos=0.35, unison=2, detune=8, spread=0.55, uni_rand_phase=1, sub_level=0.4, sub_oct=1, cutoff=3200, resonance=0.08, timbre_drift=0.0, tuning=1,
   **env(0.15, 1.2, 0.85, 0.9), **slots((RND, KPOS, 0.25), (VEL, 7, 0.2), WHEELD, MOT(KSPR, 0.5), MOT(POS, 0.4)), **more((CH1X, KPOS, 0.12), (CH1Y, POS, 0.3), FULLER), **chaos(1, ROESSLER, 0.25, 1))      # low strings below, sopranos above, a fifth of both in the middle; thirds and fifths pure over C
w8("KEY Blechglocke", ways(("echo", WA), ("hall", WA)), echo2(TAPE, 0.4, 4, 0.35, 5000, 350, 4), hall2(PLATE, 0.4, 1.8, low=300), dict(fx_thru0=1, fx_thru1=1, sa_sum=1, way_a=0.35, way_a_hp=300), zone("o2", kl=48, vl=48), zone("o3", kl=60), wt_table=t1("Harmonic Stack"), wt_pos=0.3, unison=0, phase_mode=1, osc2_level=0.5, osc2_table=1, osc2_pos=0.0, osc2_semi=19, osc2_fine=2, osc3_level=0.3, osc3_table=0, osc3_pos=0.0, osc3_semi=24,
   osc3_fine=-3, cutoff=2600, resonance=0.1, vel_amp=0.6, amp_rel_crv=0.4, karten=0.8, **env34(3, 0.001, 0.5, 0.0, 0.4), **env(0.001, 1.6, 0.0, 0.6), **slots((E3, 7, 0.25), (E3, OSC2L, 0.4, VEL), (WH, 7, -0.7), (WH, POS, 0.45), MOT(POS, 0.5), MOT(TWA, 0.35)), **more((VEL, FDEC, 0.4), (VOICE, PANO, 0.3), (DICE, 7, 0.06)))      # plain below, metal from the second octave on, a glass edge above middle C; every voice at its own place in the room
_w8 = [p for p in presets if p[1] == W8]
assert len(_w8) == 12 and [sum(p[0][:3] == k for p in _w8) for k in ("PAD", "ARP", "KEY")] == [4, 4, 4] and sum(any(k.startswith("cha") for k in p[2]) for p in _w8) >= 4

# --------------------------------------------------------------------------------------- wave 9 (docs/Hybrid-Plan.md 13): oscillators that modulate each other, feedback, new filters. Nobody has heard them yet.
W9 = 21
FM1, FM2, BACK1, Y1, Y2 = range(92, 97)      # targets
THROUGH, EXPO, CLAMPED, RINGING = 1, 2, 3, 4      # o1_fm_kind
LADDER, CLEANL, FORMS, TINT, INVERT, TWOCOMB = range(15, 21)      # f1_ext
def fm(o, kind, depth, src=0, ratio=1): return {f"o{o}_fm_kind": kind, f"o{o}_fm": depth, f"o{o}_fm_src": src, f"o{o}_fm_ratio": ratio}
def w9(name, *parts, **kw): mk(W9, name, CLEAN, **{**{k: v for m in parts for k, v in m.items()}, **kw})
_tief = dict(unison=0, phase_mode=1, voice_mode=2, timbre_drift=0.0)
# ---- basses (C2)
w9("BAS Eisenherz", _tief, ways(("drive2", MAIN, HIGHS), ("comp", MAIN)), zr2(VTAPE, 0.25, hp=200), comp(0.5, -18, 3, 10, 100, 120), fm(1, THROUGH, 0.07), fx_split=250, glide=0.03, wt_pos=0.0, osc1_level=0.85, sub_level=0.45, sub_oct=1, cutoff=2600, resonance=0.1, f1_ext=CLEANL, f1_var=0.3,
   **env34(3, 0.001, 0.28, 0.15, 0.12), **env(0.002, 0.5, 0.85, 0.12), **slots((E3, FM1, 0.28), (E3, FM1, 0.2, VEL), (WH, FM1, 0.3), (WH, 7, 0.2), MOT(FM1, 0.15), MOT(ZR2, 0.4)))      # a sine through zero: hard at the stroke, round behind it, always in tune
w9("BAS Dampfhammer", _tief, ways(("drive2", MAIN, HIGHS), ("space", MAIN, HIGHS)), zr2(VTUBE, 0.3, hp=200), chor(1, 0.2, 0.4, 0.4), fm(1, CLAMPED, 0.05, 1), fx_split=280, glide=0.04, wt_pos=0.667, osc1_level=0.9, osc2_level=0.0, osc2_table=1, osc2_pos=0.0, osc2_semi=12, sub_level=0.4, sub_oct=1, cutoff=600, resonance=0.25, f1_ext=LADDER, f1_var=0.35,
   **env(0.003, 0.5, 0.9, 0.13), **steps("1/8", [0.15, 0.7, 0.3, 1.0, 0.1, 0.5, 0.85, 0.25], 0.3), **slots((ST, FM1, 0.25), (ST, 7, 0.25), (WH, FM1, 0.55), (WH, 7, 0.8), (WH, 8, 0.3), MOT(ZR2, 0.4), MOT(8, 0.3)))      # oscillator 2 only pushes the first one, the ladder growls along in eighths
w9("BAS Kettenbiss", _tief, ways(("drive2", MAIN, HIGHS), ("comp", MAIN)), zr2(VDIODE, 0.25, hp=200), comp(0.5, -18, 3, 10, 100, 120), dict(o1_fb=0.12), fx_split=250, glide=0.03, wt_pos=0.667, osc1_level=0.85, sub_level=0.45, sub_oct=1, cutoff=700, resonance=0.35,
   **env34(3, 0.001, 0.3, 0.1, 0.12), **env(0.003, 0.5, 0.9, 0.13), **slots((E3, 7, 0.3), (E3, BACK1, 0.12, VEL), (WH, BACK1, 0.3), (WH, 7, 0.25), MOT(BACK1, 0.15), MOT(ZR2, 0.4)))      # the filter bites its own oscillator: clean at rest, rough with the wheel
# ---- lead (C4)
w9("LED Lichtbogen", ways(("echo", WA), ("hall", WB)), echo2(TAPE, 0.5, 4, 0.32, 5000, 350, 4), hall2(PLATE, 0.5, 1.6, low=280), VIBSET, fm(1, EXPO, 0.08, 0, 2), sa_sum=1, sb_sum=1, way_a=0.28, way_b=0.28, way_a_hp=250, way_b_hp=300, unison=0, voice_mode=2, glide=0.05, wt_pos=0.0, osc1_level=0.8, osc2_level=0.4, osc2_table=1, osc2_pos=0.667, osc2_fine=5,
   cutoff=4200, resonance=0.1, **env34(3, 0.002, 0.35, 0.3, 0.2), **env(0.004, 0.6, 0.88, 0.2), **slots(VIB, (E3, FM1, 0.15), (VEL, FM1, 0.1), (WH, FM1, 0.5), (WH, 7, 0.3), MOT(FM1, 0.15), MOT(TWA, 0.4)))      # bright sparks an octave up, without leaving the note
# ---- pad (C4)
w9("PAD Wandelgang", chain("space", "hall"), chor(1, 0.25, 0.25, 0.5), hall2(HALL, 0.24, 3.0, low=240), chaos(1, LORENZ, 0.25, 1), f1_ext=FORMS, f1_set=0, f1_var=0.4, f1_y=0.4, wt_pos=0.667, unison=2, detune=9, spread=0.6, uni_rand_phase=1, osc2_level=0.4, osc2_table=1, osc2_pos=0.667, osc2_semi=-12, osc2_fine=4, cutoff=1000, resonance=0.25, timbre_drift=0.0,
   **env(0.5, 1.5, 0.9, 1.8), **slots((WH, Y1, 0.6), (WH, 7, 0.25), MOT(F1V, 0.4), MOT(HTIME, 0.4)), **more((CH1X, F1V, 0.45), (CH1Y, Y1, 0.4), (CH1X, PANO, 0.2), FULLER))      # four vowels at the corners of a square, chaos walks between them
# ---- pluck (C4)
w9("PLK Zwillingssaite", ways(("echo", MAIN), ("hall", MAIN)), echo2(DIGITAL, 0.14, 3, 0.3, 6000, 320), hall2(PLATE, 0.14, 1.4, low=280), echo_mode=1, f1_ext=TWOCOMB, f1_var=0.5, f1_y=0.29167, wt_pos=0.667, unison=0, phase_mode=1, osc1_level=0.8, cutoff=5000, resonance=0.55, voice_spread=0.3, timbre_drift=0.0,
   **env34(3, 0.001, 0.09, 0.0, 0.08), **env(0.001, 1.4, 0.0, 0.5), **slots((VEL, 7, 0.25), (WH, 7, -0.5), (WH, 8, 0.25), MOT(8, 0.25), MOT(7, -0.3)))      # two strings a fifth apart, the first sets the second ringing
# ---- second half (order Hybrid 5b): unison, shapers, waves of a sound, smooth frames, spirals
UB1, UB2, SHT, SHB = range(97, 101)      # targets
SUPER, INNER, OUTER, ONLYODD = 2, 3, 4, 16
def original(name, sound): assert sound in _ids, sound; TABLES[name] = "original:" + sound      # the waves of the sound with their phases
w9("LED Weitwinkel", ways(("echo", WA), ("hall", WB)), echo2(TAPE, 0.5, 4, 0.3, 5500, 350, 4), hall2(PLATE, 0.5, 1.7, low=280), VIBSET, dict(o1_uni_crv=SUPER, o1_uni_blend=0.6, uni_sym=1), sa_sum=1, sb_sum=1, way_a=0.25, way_b=0.25, way_a_hp=280, way_b_hp=300, unison=6, detune=20, spread=0.85, uni_rand_phase=1, voice_mode=2, glide=0.05, wt_pos=0.667, osc1_level=0.85, sub_level=0.2, sub_oct=1,
   cutoff=2000, resonance=0.08, **env34(3, 0.002, 0.4, 0.25, 0.2), **env(0.004, 0.6, 0.9, 0.22), **slots(VIB, (E3, 7, 0.2), (VEL, 7, 0.1), (WH, UB1, 0.4), (WH, 7, 0.45), MOT(UB1, -0.5), MOT(TWA, 0.4)))      # seven saws, dense in the middle, as much high as low on either side
w9("BAS Hohlkehle", _tief, ways(("drive2", MAIN, HIGHS), ("comp", MAIN)), zr2(VTUBE, 0.25, hp=200), comp(0.5, -18, 3, 10, 100, 120), dict(o1_w1=ONLYODD, o1_w1a=0.9), fx_split=250, glide=0.03, wt_pos=0.667, osc1_level=0.9, sub_level=0.4, sub_oct=1, cutoff=520, resonance=0.25, f1_ext=CLEANL, f1_var=0.3,
   **env34(3, 0.001, 0.26, 0.1, 0.12), **env(0.002, 0.5, 0.85, 0.12), **slots((E3, 7, 0.3), (E3, 7, 0.15, VEL), (WH, W1A, -0.7), (WH, 7, 0.4), MOT(W1A, -0.5), MOT(ZR2, 0.4)))      # hollow like a pipe; the wheel lets the even partials back in
original("LED Zinkruf", "cyborg-zink")
w9("LED Zinkruf", ways(("echo", WA), ("hall", WB)), echo2(TAPE, 0.5, 4, 0.3, 5000, 350, 4), hall2(HALL, 0.5, 2.0, low=280), VIBSET, dict(o1_own=PRESET), sa_sum=1, sb_sum=1, way_a=0.25, way_b=0.3, way_a_hp=280, way_b_hp=300, unison=0, voice_mode=2, glide=0.06, wt_pos=0.25, osc1_level=0.9, cutoff=1500, resonance=0.08, timbre_drift=0.0, lfo2_rate=0.25,
   **env34(3, 0.01, 0.8, 0.3, 0.3), **env(0.02, 0.6, 0.9, 0.2), **slots(VIB, (E3, POS, 0.2), (L2, POS, 0.12), (VEL, 7, 0.15), (WH, POS, 0.5), (WH, 7, 0.5), MOT(POS, 0.4), MOT(TWA, 0.4)))      # the waves of a horn that is half machine
original("PAD Stopfhorn", "horn-gestopft")
w9("PAD Stopfhorn", chain("space", "hall"), chor(1, 0.25, 0.25, 0.5), hall2(HALL, 0.25, 3.0, low=240), dict(o1_own=PRESET, wt_smooth=1), wt_pos=0.35, unison=2, detune=8, spread=0.6, uni_rand_phase=1, sub_ext=1, sub_level=0.12, cutoff=1000, resonance=0.08, timbre_drift=0.0, lfo2_rate=0.09,
   **env(0.45, 1.5, 0.9, 1.7), **slots((L2, POS, 0.4), (RND, POS, 0.2), (VEL, 7, 0.15), (WH, 7, 0.55), (WH, POS, 0.3), MOT(POS, 0.5), MOT(HTIME, 0.4)), **more(FULLER))      # stopped horns, every voice at another place of the breath
TABLES["PAD Weichzeichner"] = "formel:asinh(6*y*sin(2*pi*w) + 3*y**2*sin(2*pi*3*w + 2*pi*y)) + (1 - y)*sin(2*pi*w)"
w9("PAD Weichzeichner", chain("space", "hall"), chor(1, 0.25, 0.3, 0.5), hall2(CLOUD, 0.25, 3.6, low=240), chaos(1, LORENZ, 0.2, 1), dict(o1_own=PRESET, wt_smooth=1), wt_pos=0.35, unison=2, detune=9, spread=0.6, uni_rand_phase=1, osc2_level=0.3, osc2_table=1, osc2_pos=0.0, osc2_semi=-12, osc2_fine=3, cutoff=2600, resonance=0.1, timbre_drift=0.0, lfo2_rate=0.07,
   **env(0.5, 1.5, 0.9, 1.8), **slots((L2, POS, 0.55), (VEL, 7, 0.12), (WH, 7, 0.45), (WH, POS, 0.4), MOT(POS, 0.5), MOT(HTIME, 0.4)), **more((CH1X, POS, 0.25), (CH1Y, PANO, 0.2), FULLER))      # one long walk through the table without a corner
w9("PAD Schneckenhaus", chain("shift", "hall"), shifter(0.5, 24, 0.0, 0.72), hall2(CLOUD, 0.25, 3.2, low=260), dict(fshift_stereo=0, fshift_time=190, fshift_blur=0.4, wt_smooth=1), wt_pos=0.5, unison=1, detune=6, spread=0.5, uni_rand_phase=1, osc2_level=0.35, osc2_table=1, osc2_pos=0.0, osc2_semi=12, osc2_fine=2, cutoff=2200, resonance=0.1, timbre_drift=0.0,
   **env(0.35, 1.2, 0.85, 1.6), **slots((VEL, 7, 0.15), (WH, 7, 0.45), (WH, 56, 0.25), MOT(SHB, 0.4), MOT(SHT, 0.15)), **more(FULLER))      # every chord climbs its own endless stair
_w9 = [p for p in presets if p[1] == W9]
assert len(_w9) == 12

# --------------------------------------------------------------------------------------- output
masters = {}
if len(sys.argv) > 1 and os.path.exists(sys.argv[1]):
    for ln in open(sys.argv[1]):
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            n, v = ln.rsplit(' ', 1); masters[n] = float(v)
src = open(os.path.join(ROOT, 'Source', 'PluginProcessor.cpp')).read()
ids = set(re.findall(r'ParameterID \{ "([a-z0-9_]+)"', src)) | set(re.findall(r'(?:lfoMs|unit) \("([a-z0-9_]+)"', src)) | {f"{a}_{s}" for a in ("amp", "flt") for s in "adsr"} | {f"m{k}_{s}" for k in range(1, 17) for s in ("src", "dst", "amt", "via")} \
    | set(re.findall(r'(?:choice|rate|range) \("([a-z0-9_]+)"', src)) | {f"env{k}_{x}" for k in (3, 4) for x in "adsr"} | {f"curve{k}_{x}" for k in (1, 2) for x in ("sync", "rate", "mode", "loop", "n")} \
    | {f"c{k}_x{i}" for k in (1, 2) for i in range(2, 16)} | {f"c{k}_{a}{i}" for k in (1, 2) for a in "yb" for i in range(1, 17)} | {f"st_v{i}" for i in range(1, 33)} \
    | set(re.findall(r'\{ "([a-z0-9_]+)", "', open(os.path.join(ROOT, 'Source', 'FxParams.h')).read() + open(os.path.join(ROOT, 'Source', 'HybridParams.h')).read() + open(os.path.join(ROOT, 'Source', 'KornParams.h')).read() + open(os.path.join(ROOT, 'Source', 'WayParams.h')).read())) | {f"fx_{a}{k}" for a in ("slot", "way", "band", "thru") for k in range(10)} \
    | set(re.findall(r'\{ "([a-z0-9_]+)", "', open(os.path.join(ROOT, 'Source', 'PlayParams.h')).read() + open(os.path.join(ROOT, 'Source', 'CoreParams2.h')).read() + open(os.path.join(ROOT, 'Source', 'CoreParams3.h')).read())) | {'o1_uni_crv', 'o2_uni_crv'} | {f"m{k}_{x}" for k in range(17, 25) for x in ("src", "dst", "amt", "via", "crv", "map")} | {f"cha{k}_{x}" for k in (1, 2) for x in ("type", "rate", "voice")} \
    | {f"lfo{k}_{x}" for k in (4, 5, 6) for x in ("shape", "rate", "sync", "mode", "phase", "fade")} | {f"path_{a}{k}" for a in "xyb" for k in range(1, 17)} | {f"macro{k}" for k in range(3, 9)} | {f"z_{a}_{x}" for a in ("o1", "o2", "o3", "spc", "korn", "sub") for x in ("kl", "kh", "vl", "vh")}
names = set()
out = ['// Generated by Tools/gen_presets.py - do not edit by hand. Factory presets (Paket 4): parameter overrides on top of the parameter defaults.',
       '#include "FactoryPresets.h"', 'namespace wts', '{', 'namespace', '{']
entries = []
for i, (name, cat, d) in enumerate(presets):
    assert name not in names, name; names.add(name)
    d = dict(d); d["master"] = -6.0; d["out_trim"] = masters.get(name, 0.0)   # level matching: master stays in the middle, the preset's level sits in the fixed output trim (CLAUDE.md section 32)
    for k in d: assert k in ids, (name, k)
    out.append(f'const FactoryParam p{i}[] = {{ ' + ', '.join(f'{{ "{k}", {float(v)!r}f }}' for k, v in sorted(d.items())) + ' };')
    snd = ''.join(', "' + x + '"' if x else ', nullptr' for x in SOUNDS[name]) if name in SOUNDS else ''
    if name in ROOMS: snd = (snd or ', nullptr, nullptr') + ', "' + ROOMS[name] + '"'
    if name in TABLES: snd = (snd or ', nullptr, nullptr') + ('' if name in ROOMS else ', nullptr') + ', "' + TABLES[name] + '"'
    entries.append(f'    {{ "{name}", {cat}, p{i}, {len(d)}, {ORIGIN.get(name, cat)}{snd} }}')
out += ['}', f'const FactoryPreset kFactoryPresets[] = {{', ',\n'.join(entries), '};',
        f'const int kNumFactoryPresets = {len(presets)};', '}', '']
open(os.path.join(ROOT, 'Source', 'FactoryPresets.cpp'), 'w').write('\n'.join(out))
print(len(presets), 'presets;', ', '.join(f'{CATS[c]} {sum(1 for p in presets if p[1] == c)}' for c in range(len(CATS))))
