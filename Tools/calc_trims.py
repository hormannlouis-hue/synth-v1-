#!/usr/bin/env python3
"""Level matching of the factory presets (Neon follow-up, CLAUDE.md section 32). Incremental: run it on a measurement of the CURRENT presets
until it reports a fixed point (no trim changes by more than 0.05 dB).
Usage: calc_trims.py <presets.csv> <Tools/preset_trim.txt (read and rewritten)> [ref_LU|auto] [only: comma-separated preset names; all others keep their trim]
Input : CSV from `WTSynthMeasure <dir> presets -6 <csv>` (master -6 dB, the out_trim stored in the presets).
        Columns: prog,name,category,pass(0 single/1 chord),out_trim,peak dBFS,true peak dBTP,rms dB,momentary-max LU,crest,mono loss,corr<150Hz,dry peak (C1/C2/C3, FX off, vel 100)
Rule  : new trim = current trim + (ref - LU), limited so that the single note stays <= SINGLE_CAP dBFS (full chain), the dry C1/C2/C3 peak (what the HostTest
        checks) <= DRY_CAP and the chord <= CHORD_CAP. `auto` picks the reference (0.5 LU steps) with the most presets inside +-3 LU (ties: the loudest)."""
import csv, sys
SINGLE_CAP, DRY_CAP, CHORD_CAP = -5.05, -5.15, -2.0
rows = list(csv.reader(open(sys.argv[1])))
cur = {}
for ln in open(sys.argv[2]):
    if ln.strip() and not ln.startswith('#'): n, v = ln.rsplit(' ', 1); cur[n] = float(v)
chord = {r[1]: r for r in rows if r[3] == '1'}
data = []
for r in rows:
    if r[3] != '0' or int(r[0]) < 3: continue
    name, t0, pk, lu, dry = r[1], float(r[4]), float(r[5]), float(r[8]), float(r[12])
    cap = min(SINGLE_CAP - pk, DRY_CAP - dry)
    if name in chord: cap = min(cap, CHORD_CAP - float(chord[name][5]))
    data.append((name, t0, lu, cap))
def outcome(ref):
    res = []
    for name, t0, lu, cap in data:
        d = min(ref - lu, cap); t = max(-12.0, min(24.0, t0 + d)); res.append((name, t, lu + (t - t0)))
    return res
if len(sys.argv) > 3 and sys.argv[3] != 'auto': ref = float(sys.argv[3])
else:
    best = None
    for k in range(-60, -20):
        ref = k * 0.5; n = sum(1 for _, _, l in outcome(ref) if abs(l - ref) <= 3.0)
        if best is None or n >= best[0]: best = (n, ref)
    ref = best[1]
res = outcome(ref)
only = set(sys.argv[4].split(',')) if len(sys.argv) > 4 else None
if only is not None:
    res = [(n, t, l) if n in only else (n, cur[n], l + (cur[n] - t)) for n, t, l in res]
# fixed ceilings on the trim of single presets, for what the single-note rule cannot see (the measurement runs with the arpeggiator off):
# ARP Raum: a triad with the running arpeggiator at velocity 127 has to stay under the limiter (HostContractTest checks it; Louis, after round 4).
CEILING = {"ARP Raum alt": 8.3, "ARP Raum neu": 7.8}
# trims taken back in dB, so that held notes of one group stay within 4 LU (Motor 3, step 5): sustained sounds next to decaying ones that sit at the peak cap
# ARP Kolibri: thirty-seconds over four octaves are 3 dB louder than the held note this file measures (Louis measured -15.3 LUFS with the arpeggiator running; HostContractTest checks it)
# ARP Teiltonleiter: the same, the partials that repeat pile up (-16.5 LUFS with the arpeggiator running, at most -17)
LESS = {"KEY Holzorgel": 1.5, "ARP Uhrwerk": 1.5, "ARP Kolibri": 2.72, "ARP Teiltonleiter": 1.0}
res = [(n, t, l) if only is not None and n not in only else (n, t - LESS.get(n, 0.0), l - LESS.get(n, 0.0)) for n, t, l in res]      # what is not asked for keeps its trim: it has had this taken off already
res = [(n, min(t, CEILING.get(n, t)), l + min(t, CEILING.get(n, t)) - t) for n, t, l in res]
# listening pairs "X alt" / "X neu": the two must be equally loud, otherwise the louder one wins the comparison. A single note is matched by the rule above;
# where the pair is also measured as a chord (pads), the middle of the single-note and the chord difference is split off. Only the louder one is lowered;
# if only one of the two is in the `only` list, that one follows the other (the other keeps its trim bit for bit).
base_t = {name: t0 for name, t0, _, _ in data}
cap_of = {name: t0 + cap for name, t0, _, cap in data}
by_res = {n: (t, l) for n, t, l in res}
def moved(name, delta):                      # trim of one preset moved by delta dB (up only inside its own peak caps)
    t, l = by_res[name]
    nt = max(-12.0, t + delta) if delta <= 0 else max(t, min(t + delta, cap_of[name], 24.0))
    by_res[name] = (nt, l + nt - t)
for n in [n for n in by_res if n.endswith(' alt')]:
    other = n[:-4] + ' neu'
    if other not in by_res: continue
    fixed_a, fixed_b = only is not None and n not in only, only is not None and other not in only
    if fixed_a and fixed_b: continue
    (ta, la), (tb, lb) = by_res[n], by_res[other]
    diff = lb - la
    if n in chord and other in chord:
        diff = 0.5 * (diff + (float(chord[other][8]) + tb - base_t[other]) - (float(chord[n][8]) + ta - base_t[n]))
    if fixed_a: moved(other, -diff)          # only one of the two is being recalculated: it follows the other
    elif fixed_b: moved(n, diff)
    else: moved(other if diff > 0 else n, -abs(diff))
# a third version "X neu hell" takes the loudness of "X neu" (only itself is moved, inside its own peak caps)
for n in [n for n in by_res if n.endswith(' neu hell') and (only is None or n in only)]:
    if n[:-5] in by_res: moved(n, by_res[n[:-5]][1] - by_res[n][1])
res = [(n, *by_res[n]) for n, _, _ in res]
changed = max(abs(t - cur.get(n, 0.0)) for n, t, _ in res)
measured = {n: round(t, 2) for n, t, _ in res}
out = [(n, measured.get(n, v)) for n, v in cur.items()] + [(n, t) for n, t in measured.items() if n not in cur]   # presets that were not measured keep their trim
open(sys.argv[2], 'w').write('# name out_trim_dB (Tools/calc_trims.py from a presets measurement at master -6 dB; reference %.1f LU momentary max; caps: single %.2f, dry C1-C3 %.2f, chord %.1f dBFS)\n' % (ref, SINGLE_CAP, DRY_CAP, CHORD_CAP) + '\n'.join(f'{n} {v}' for n, v in out) + '\n')
outside = [(n, round(l - ref, 1)) for n, _, l in res if abs(l - ref) > 3.0]
print(f'reference {ref} LU, {len(res) - len(outside)} of {len(res)} inside +-3 LU, outside: {outside}')
print(f'max trim change {changed:.3f} dB; trim range {min(v for _, v in out)} .. {max(v for _, v in out)}')
