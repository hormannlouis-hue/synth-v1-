#!/usr/bin/env python3
"""Reads the output of `WTSynthMeasure <dir> sound` (';' separated) and prints a table (movement, fullness, presence) and, for the chosen presets, the closest pairs.
Usage: similarity.py <sound.csv> [file with preset names, one per line]
Distance of two presets = rms difference of 26 third-octave bands in four time sections (note C3, normalised to the highest band, floor -50 dB), in dB.
Below 5 dB two presets count as twins (the pairs "alt/neu" of round 4 are at 0 to 2.5 dB, "ECH Dub Roller" and "ECH Dotted Dub" at 0.2)."""
import sys, math
rows = [l.rstrip('\n').split(';') for l in open(sys.argv[1]) if l.count(';') > 50]
names = [l.strip() for l in open(sys.argv[2])] if len(sys.argv) > 2 else None
sel = [r for r in rows if names is None or r[1] in names]
if names:
    for n in names:
        if n not in {r[1] for r in rows}: print('missing:', n)
vec = {r[1]: [float(x) for x in r[8:]] for r in sel}
def dist(a, b): return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)) / len(a))
print('| Preset | Bewegung dB | Fülle (Terzen) | 1-4 kHz dBFS | nächster Nachbar | Abstand dB |\n|---|---|---|---|---|---|')
pairs = []
for r in sel:
    near = min(((dist(vec[r[1]], v), n) for n, v in vec.items() if n != r[1]), default=(0, '-'))
    pairs.append((near[0], r[1], near[1])); print(f"| {r[1]} | {float(r[4]):.1f} | {r[5]} | {float(r[6]):.1f} | {near[1]} | {near[0]:.1f} |")
print('closest:', '; '.join(f'{a} / {b} {d:.1f}' for d, a, b in sorted(pairs)[:6]))
