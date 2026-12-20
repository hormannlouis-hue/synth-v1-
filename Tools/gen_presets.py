#!/usr/bin/env python3
"""Generates Source/FactoryPresets.cpp (Paket 4). Usage: python3 Tools/gen_presets.py [Tools/preset_master.txt]
Presets list only parameters that differ from the parameter default (setCurrentProgram resets everything else, except gen_*).
`master` comes from Tools/preset_master.txt (produced by the calibration run of HostContractTest, see CLAUDE.md section 19);
without that file every preset gets master -6 dB.  Names: prefix + words, no brand names."""
import sys, re, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATS = ["Init", "808/Sub", "Saw/Dirty", "Reese", "Acid", "Echo/Dub", "Sequenced", "Pluck/Perc"]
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

# --------------------------------------------------------------------------------------- output
masters = {}
if len(sys.argv) > 1 and os.path.exists(sys.argv[1]):
    for ln in open(sys.argv[1]):
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            n, v = ln.rsplit(' ', 1); masters[n] = float(v)
src = open(os.path.join(ROOT, 'Source', 'PluginProcessor.cpp')).read()
ids = set(re.findall(r'ParameterID \{ "([a-z0-9_]+)"', src)) | {f"{a}_{s}" for a in ("amp", "flt") for s in "adsr"} | {f"m{k}_{s}" for k in range(1, 9) for s in ("src", "dst", "amt", "via")}
names = set()
out = ['// Generated by Tools/gen_presets.py - do not edit by hand. Factory presets (Paket 4): parameter overrides on top of the parameter defaults.',
       '#include "FactoryPresets.h"', 'namespace wts', '{', 'namespace', '{']
entries = []
for i, (name, cat, d) in enumerate(presets):
    assert name not in names, name; names.add(name)
    d = dict(d); d["master"] = masters.get(name, -6.0)
    for k in d: assert k in ids, (name, k)
    out.append(f'const FactoryParam p{i}[] = {{ ' + ', '.join(f'{{ "{k}", {float(v)!r}f }}' for k, v in sorted(d.items())) + ' };')
    entries.append(f'    {{ "{name}", {cat}, p{i}, {len(d)} }}')
out += ['}', f'const FactoryPreset kFactoryPresets[] = {{', ',\n'.join(entries), '};',
        f'const int kNumFactoryPresets = {len(presets)};', '}', '']
open(os.path.join(ROOT, 'Source', 'FactoryPresets.cpp'), 'w').write('\n'.join(out))
print(len(presets), 'presets;', ', '.join(f'{CATS[c]} {sum(1 for p in presets if p[1] == c)}' for c in range(8)))
