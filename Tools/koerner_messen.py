#!/usr/bin/env python3
"""Hybrid 2, Welle 6: vergleicht die vier Nachbauten mit dem Prototyp (docs/Messung-Hybrid-2.md).
Aufruf: koerner_messen.py <WTSynthMeasure> <Prototyp hybrid> <Ordner mit n/*.txt aus notes.py> <Arbeitsordner>
Der Prototyp las eine einzige Aufnahme. Das Plugin nimmt je Note die Aufnahme mit der nächsten Tonhöhe, deshalb
spielt hier jede Note im Prototyp ihre eigene Höhe, und die Teile werden addiert. Beide lesen denselben Rohklang."""
import math, os, re, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hybrid_vergleich import lufs, bands, CENTRES
MEASURE, PROTO, NOTES, OUT = sys.argv[1:5]; os.makedirs(OUT, exist_ok=True)
CASES = [("PAD Chorwolke", "chor-sopran-ee", "koerner", "pad", 0, "0.2"), ("PAD Glaswolke", "weinglas-gerieben", "koerner", "pad", 12, "0.1"),
         ("PLK Raubsax", "baritonsax-growl", "tabelle", "arp", 0, None), ("PLK Steppenrohr", "didgeridoo", "tabelle", "arp", 0, None)]
only = sys.argv[5].split(",") if len(sys.argv) > 5 else None
def run(*a): return subprocess.run(a, check=True, capture_output=True, text=True).stdout
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); src = open(os.path.join(here, "Source", "FactoryPresets.cpp"), encoding="utf-8").read()
names = re.findall(r'^    \{ "([^"]+)", \d+, p\d+', src, re.M)
for name, sound, mode, part, up, octave in CASES:
    if only and name not in only: continue
    zones = [l.split(";") for l in run(MEASURE, OUT, "raw", sound).splitlines() if l.startswith("raw;")]
    notes = [l.split() for l in open(f"{NOTES}/n/{part}.txt") if l.strip()]; 
    SECONDS = "9.4"
    if mode == "koerner":        # every note starts at another place of the recording: nine chords of the prototype differ from nine others of it by up to 3.6 dB, so the piece is played five times
        length = max(float(n[0]) for n in notes) + 1.84615; notes = [[f"{float(t) + r * length:.5f}", d, n, v] for r in range(5) for t, d, n, v in notes]; SECONDS = f"{5 * length + 1.5:.2f}"
    notes = [n for n in notes if float(n[0]) < float(SECONDS)]
    hz = lambda n: 440 * 2 ** ((n - 69) / 12); total = None
    if mode == "tabelle": groups = {len(zones) // 2: notes}      # an own table is made from the zone in the middle
    else:
        groups = {}
        for n in notes: groups.setdefault(min(range(len(zones)), key=lambda z: abs(math.log2(hz(int(n[2]) + up) / float(zones[z][3])))), []).append(n)
    for z, ns in groups.items():
        f = f"{OUT}/{sound}_{z}.txt"; open(f, "w").write("\n".join(f"{t} {d} {int(n) + up} {v}" for t, d, n, v in ns)); o = f"{OUT}/{sound}_{z}_proto.f32"
        run(PROTO, mode, f, o, SECONDS, zones[z][1], *([zones[z][3], octave] if octave else [])); x = np.fromfile(o, dtype=np.float32).reshape(-1, 2).astype(float); total = x if total is None else total + x
    total.astype(np.float32).tofile(f"{OUT}/{sound}_proto.f32"); played = f"{OUT}/{sound}_noten.txt"; open(played, "w").write("\n".join(" ".join(n) for n in notes)); k = 3 + names.index(name); mine = f"{OUT}/{sound}_plugin.f32"
    line = run(MEASURE, OUT, "notes", str(k), played, mine, SECONDS).strip().splitlines()[-1]
    b = np.fromfile(mine, dtype=np.float32).reshape(-1, 2).astype(float); n = min(len(b), len(total)); a, b = total[:n], b[:n]; la, lb = lufs(a), lufs(b); d = bands(b) - bands(a) - (lb - la)
    print(f"{name} ({k}): {la:.1f} / {lb:.1f} LUFS; Terzbänder im Mittel {np.abs(d).mean():.2f} dB daneben, höchstens {np.abs(d).max():.1f} dB bei {CENTRES[int(np.abs(d).argmax())]:.0f} Hz; {line}")
    print("   " + " ".join(f"{c:.0f}:{v:+.1f}" for c, v in zip(CENTRES, d)))
