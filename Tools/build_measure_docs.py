#!/usr/bin/env python3
"""Builds docs/Messung-Paket3.md, docs/Messung-Paket4.md and docs/Messung-Paket2-OS.md from raw measurement files.
Usage: build_measure_docs.py <presets.csv> <before.csv> <dice.md> <dice_old_level.md> <feat.md> <os.md> <oscpu.md>
All inputs come from `WTSynthMeasure <dir> presets -6 <csv>`, `... dice`, `... feat`, `... os`, `... oscpu` (CLAUDE.md section 32)."""
import csv, re, statistics as st, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CATS = ["Init", "808/Sub", "Saw/Dirty", "Reese", "Acid", "Echo/Dub", "Sequenced", "Pluck/Perc", "Showcase", "Lead", "Pad/Spacey", "Arp/Keys/FX"]
cur, before, dice, diceold, feat, osmd, oscpu = sys.argv[1:8]
rows = [r for r in csv.reader(open(cur))]
brows = {r[1]: r for r in csv.reader(open(before)) if r[3] == '0'}
src = open(os.path.join(ROOT, 'Source', 'FactoryPresets.cpp')).read()
params = {}
for m in re.finditer(r'const FactoryParam p(\d+)\[\] = \{ (.*?) \};', src):
    params[int(m.group(1))] = dict((k, float(v)) for k, v in re.findall(r'\{ "(\w+)", ([-\d.e+]+)f \}', m.group(2)))
names = re.findall(r'\{ "([^"]+)", (\d+), p(\d+), \d+ \}', src)
byname = {n: (int(c), params[int(i)]) for n, c, i in names}
fmt = lambda r: f"| {r[0]} | {r[1]} | {'Legacy' if int(r[2]) < 0 else CATS[int(r[2])]} | {'Akkord C3-E3-G3-B3' if r[3] == '1' else ('Note 36' if (int(r[2]) < 9) else 'Note 60')} | {float(r[4]):+.2f} | {float(r[5]):.1f} | {float(r[6]):.1f} | {float(r[7]):.1f} | {float(r[8]):.1f} | {float(r[9]):.1f} | {float(r[10]):.2f} | {float(r[11]):.3f} |"
HEAD = "| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |\n|---|---|---|---|---|---|---|---|---|---|---|---|"
single = [r for r in rows if r[3] == '0']; chord = [r for r in rows if r[3] == '1']
lu = [float(r[8]) for r in single if int(r[0]) >= 3]; REF = -17.0
inside = sum(1 for x in lu if abs(x - REF) <= 3.0)
bl = [float(r[8]) for r in single if int(r[0]) >= 3]
# "vorher": alte Master (aus der Git-Historie der Kalibrierung, Tools/preset_master.txt vor diesem Schritt) wirken wie out_trim = Master + 6 dB
old = {}
try:
    import subprocess
    txt = subprocess.run(['git', 'show', '1aa458f:Tools/preset_master.txt'], cwd=ROOT, capture_output=True, text=True).stdout
    for ln in txt.split('\n'):
        if ln.strip() and not ln.startswith('#'): n, v = ln.rsplit(' ', 1); old[n] = float(v)
except Exception: pass
oldlu = [float(brows[n][8]) + (old.get(n, -6.0) + 6.0) for n in brows if int(brows[n][0]) >= 3 and n in old]
oldmed = st.median(oldlu) if oldlu else 0
oldout = sum(1 for x in oldlu if abs(x - oldmed) > 3.0)
tps = sorted((float(r[6]), r[1], r[3]) for r in rows)
d4 = []
d4.append("# Messung Paket 4 (Presets und Würfel, True Peak, Pegel, Mono)\n")
d4.append("Alle Zahlen: **gemessen** (`WTSynthMeasure <dir> presets -6 <csv>` und `... dice`, 48 kHz, voller Effektweg), **ungehört**. Erzeugt mit `Tools/build_measure_docs.py`.\n")
d4.append("## Messmethode\n- **Master in der Mitte** = −6 dB (Voreinstellung; die Reglermitte liegt bei etwa −7,1 dB). Der Pegel des Presets steckt in `out_trim` (fester Ausgangs-Trim hinter dem Master, Spalte 5), nicht mehr im Master.\n- Einzelnote: Kategorien 0–8 C2 (36), Lead/Pad/Spacey/Arp/Keys/FX C4 (60); Velocity 110, 4 s gehalten (+ Attackzeit bei langsamen Pads), 6 s Gesamtlänge. Pads/Keys (Namen PAD, SPC, KEY, BEL): zusätzlich Vierklang C3-E3-G3-B3 (48, 52, 55, 59).\n- **Spitze** = Sample-Maximum beider Kanäle. **True Peak** = 4× überabgetastet (gefenstertes Sinc, 3 Zwischenphasen), Maximum beider Kanäle. **RMS** = Mittel von L/R im Fenster 0,05–0,55 s nach der Attacke. **Crest** = Spitze − RMS. **Mono-Verlust** = −20·log10(RMS(L+R)/2 ÷ Mittel-RMS(L, R)) im selben Fenster. **Korrelation < 150 Hz** = Pearson-Korrelation von L und R nach einem Butterworth-Tiefpass 4. Ordnung bei 150 Hz, vom Attackende bis zum Ende der Haltezeit.\n- **Lautheit** = größte Momentan-Lautheit (400-ms-Blöcke, 100 ms Schritt) nach ITU-R BS.1770 (K-Gewichtung, Koeffizienten für 48 kHz, ohne Gating), in LU re 1 LUFS-Skala. Ein Wert, kein Hörurteil: die K-Gewichtung unterschätzt tiefe Bassnoten gegenüber dem Gehör und bewertet sehr kurze Stabs (< 0,4 s) niedrig.\n- Programme 0–2 sind die drei Legacy-Presets, nicht angefasst; für die Messung wird auch bei ihnen der Master auf −6 dB gesetzt (ihre gespeicherten Master zählen hier nicht), Trim 0.\n")
d4.append("## Pegelabgleich (Entscheidung a: Master nicht über +6 dB, alle Werks-Presets innerhalb ±3 LU)\n")
ref = float(open(os.path.join(ROOT, 'Tools', 'preset_trim.txt')).readline().split('reference ')[1].split(' ')[0])
inside = sum(1 for x in lu if abs(x - ref) <= 3.0)
d4.append(f"- Referenz {ref:.1f} LU (so gewählt, dass bei Spitzendeckel −5 dBFS die meisten Presets innerhalb ±3 LU liegen). **{inside} von {len(lu)} Werks-Presets** liegen jetzt innerhalb ±3 LU (Master −6 dB, Einzelnote); Bereich {min(lu):.1f} … {max(lu):.1f} LU, Median {st.median(lu):.1f}.\n- **Vorher** (alte Preset-Master, gleiche Messung): Median {oldmed:.1f} LU, Bereich {min(oldlu):.1f} … {max(oldlu):.1f} LU, **{oldout} von {len(oldlu)}** außerhalb ±3 LU um den Median. Darunter PAD Warm Analog und ACD Ladder Pulse (Master bei +6 dB am Anschlag). **Die neue Referenz liegt {oldmed - ref:.1f} LU unter dem alten Median:** bei gleichem Master sind die Presets im Schnitt entsprechend leiser, weil der alte Spitzenkorridor (≤ −5 dBFS) beibehalten wurde.\n- Methode: `Tools/calc_trims.py` (inkrementell, Fixpunkt geprüft) setzt `out_trim` = aktueller Trim + (Referenz − gemessene Lautheit), begrenzt so, dass die Einzelnote (voller Effektweg) höchstens −5,05 dBFS, die trockene C1/C2/C3-Messung des HostTests höchstens −5,15 dBFS und der Vierklang höchstens −2 dBFS erreicht. Ergebnis in `Tools/preset_trim.txt`; `Tools/gen_presets.py` schreibt `master` = −6 und `out_trim`.\n- **Ausnahme, spitzenbegrenzt** (Allow-Liste im HostTest; ein weiteres leises Preset ließe den Test fehlschlagen):\n")
lim = sorted(((float(r[8]) - ref, r[1], float(r[5])) for r in single if int(r[0]) >= 3 and abs(float(r[8]) - ref) > 3.0))
for dv, n, pk in lim: d4.append(f"  - {n}: {dv:+.1f} LU, Spitze {pk:.1f} dBFS\n")
d4.append("- **Alternativen zur Entscheidung** (gleiche Messdaten, Trim linear nachgerechnet; die Referenz lässt sich nur nach unten frei wählen, nach oben begrenzt der Spitzendeckel):\n\n| Spitzendeckel Einzelnote / trocken | höchste Referenz, bei der alle 117 innerhalb ±3 LU liegen | Ausnahmen bei Referenz −17 LU (altes Niveau) |\n|---|---|---|")
dat = []
chordp = {r[1]: float(r[5]) for r in chord}
for r in single:
    if int(r[0]) < 3: continue
    dat.append((r[1], float(r[8]), float(r[5]), float(r[12]) if len(r) > 12 else -200.0, chordp.get(r[1], -200.0)))
def exc(rf, sc, dc):
    out = []
    for n_, lu_, pk_, dry_, ch_ in dat:
        d = min(rf - lu_, sc - pk_, dc - dry_, (-1.0 - ch_) if ch_ > -199 else 99); out.append((n_, lu_ + d - rf))
    return [n_ for n_, x in out if abs(x) > 3.0]
for sc, dc in ((-5.05, -5.15), (-3.05, -3.15), (-1.05, -1.15)):
    allref = next((k * 0.5 for k in range(-20, -80, -1) if not exc(k * 0.5, sc, dc)), None)
    e17 = exc(-17.0, sc, dc)
    d4.append(f"| {sc + 0.05:.0f} / {dc + 0.15:.0f} dBFS | {allref:.1f} LU | {len(e17)}: {', '.join(e17) if e17 else '-'} |")
d4.append("")
d4.append(f"- Trim-Bereich der Werks-Presets: {min(float(r[4]) for r in single if int(r[0]) >= 3):+.2f} … {max(float(r[4]) for r in single if int(r[0]) >= 3):+.2f} dB (Regler −12 … +24 dB). Der Master-Regler bleibt −48 … +6 dB.\n")
d4.append("## True Peak über alle Presets\n")
d4.append(f"- Höchster True Peak: {tps[-1][0]:.1f} dBTP ({tps[-1][1]}, {'Vierklang' if tps[-1][2] == '1' else 'Einzelnote'}); {sum(1 for t in tps if t[0] > -0.3)} von {len(tps)} Messungen über −0,3 dBTP (dort greift der Sicherheits-Begrenzer).\n")
d4.append("## Alle Presets nach Kategorie\n")
for ci, cn in enumerate(['Legacy'] + CATS):
    cat = -1 if ci == 0 else ci - 1
    rs = [r for r in rows if int(r[2]) == cat]
    if not rs: continue
    d4.append(f"### {cn}\n\n{HEAD}")
    for r in rs: d4.append(fmt(r))
    d4.append("")
d4.append("## Würfel (Smart-Dice 30 Würfe, danach Mutate 15 Würfe je Klasse)\n\nKlasse über `setDiceTarget`; Master −6 dB, `out_trim` wie vom Würfel gesetzt (Smart-Dice übernimmt den Trim des Archetyp-Presets, Mutate lässt ihn stehen). Arp aus. Das Würfeln ändert keine Pegel nach (kein Re-Leveling): die Streuung unten ist die der Würfe um den Archetyp.\n")
d4.append("**Jetzt (Pegel über `out_trim` des Archetyps):**\n\n" + open(dice).read().strip() + "\n")
d4.append("**Vorher-Pegel zum Vergleich** (Smart-Dice setzt den Trim so, dass der Gesamtgewinn dem alten Master des Archetyps entspricht, Master −6 dB + Trim = alter Master):\n\n" + open(diceold).read().strip() + "\n")
open(os.path.join(ROOT, 'docs', 'Messung-Paket4.md'), 'w').write('\n'.join(d4))

# ---------------------------------------------------------------- Paket 3
uses = {
  'Modulation': lambda p: any(p.get(f'm{k}_amt', 0) != 0 for k in range(1, 9)) or p.get('lfo_dest', 0) != 0 or any(p.get(k, 0) != 0 for k in ('mod_vel_cut', 'mod_key_cut', 'mod_env_pitch', 'mod_lfo1_cut', 'macro_grit', 'macro_motion')),
  'Filter 2': lambda p: p.get('f2_type', 0) != 0,
  'Hall': lambda p: p.get('reverb_mix', 0) > 0,
  'Arpeggiator': lambda p: p.get('arp_on', 0) > 0.5,
}
d3 = ["# Messung Paket 3 (Modulation, Filter 2, Hall, Arpeggiator)\n",
      "Alle Zahlen: **gemessen**, **ungehört**. Erzeugt mit `Tools/build_measure_docs.py` aus `WTSynthMeasure <dir> feat` (Funktion aus/an an drei Referenz-Presets) und `... presets` (alle Werks-Presets, die die Funktion benutzen). Methode und Spalten wie in `Messung-Paket4.md` (Master −6 dB, Trim des Presets, Velocity 110, 4 s gehalten, 48 kHz, voller Effektweg).\n",
      "## Funktion aus gegen an (Referenz-Presets)\n\nZeile „aus (Preset)“ = Preset unverändert; die folgenden Zeilen schalten nur die genannten Regler zusätzlich ein. Fat Saw Bass: C2; PAD Warm Analog: Vierklang; KEY Warm Tine: C4. Arp: der Vierklang bzw. die Note wird gehalten, der Arp spielt sie nach.\n",
      open(feat).read().strip() + "\n",
      "## Werks-Presets, die die Funktion benutzen\n"]
for fn, test in uses.items():
    ps = [(n, c) for n, (c, p) in byname.items() if test(p)]
    d3.append(f"### {fn} ({len(ps)} Presets)\n")
    if not ps: d3.append("Kein Werks-Preset nutzt diese Funktion.\n"); continue
    d3.append(HEAD)
    for n, c in ps:
        for r in rows:
            if r[1] == n: d3.append(fmt(r))
    d3.append("")
open(os.path.join(ROOT, 'docs', 'Messung-Paket3.md'), 'w').write('\n'.join(d3))

# ---------------------------------------------------------------- Oversampling
d2 = ["# Messung: 2×-Oversampling der Oszillator-Extras (Warp, PM, Sync, Ring)\n",
      "Alle Zahlen: **gemessen**, **ungehört**. Erzeugt mit `WTSynthMeasure <dir> os` und `... oscpu`; Tabellenform wie *Oszillator-Extras: Aliasing* in `Messung-Paket2.md` (Engine direkt, 44,1 kHz, Wavetable-Position 2/3, Filter offen, FFT 32768 Blackman-Harris, schlechtester Bin außerhalb der Teiltöne re stärkstem Teilton in dB; Sync ×1,5: Teilton-Raster f0/2). **Vorher** = Schalter `osc_os` aus (Schalter-Aus-Pfad ist der bisherige Code, die Vorher-Werte stimmen mit den Infozeilen des heutigen RenderTests überein), **nachher** = an (Voreinstellung). **Die Vorher-Werte weichen von denen in `Messung-Paket2.md` ab** (z. B. Warp C2 −58 statt −52, PM 2:1 C4 −90 statt −66), weil jene Tabelle vom Stand bei Paket 2 stammt; seither hat sich der Motor mehrfach geändert (u. a. Tabellen und Mip-Wahl der Neon-Review-Teile). Die Ursache der einzelnen Abweichung wurde nicht eigens untersucht. Verglichen werden hier nur Vorher/Nachher am selben Stand; die Vorher-Werte stimmen mit den Infozeilen des heutigen RenderTests überein.\n",
      "## Aliasing (C2 … C6 = Noten 36, 48, 60, 72, 84)\n", open(osmd).read().strip() + "\n",
      "## CPU-Zeit (nur Engine, 16 Stimmen × Unisono 7, Block 512, 48 kHz)\n\nBester von 3 Läufen, Wanduhr, nicht deterministisch, auf diesem Container-Kern; nur Richtwert, kein Maß für Louis' Rechner. Ohne FX (die laufen unabhängig von den Extras, siehe `cpu`-Modus in Messung-Schritt1.md).\n", open(oscpu).read().strip() + "\n"]
open(os.path.join(ROOT, 'docs', 'Messung-Paket2-OS.md'), 'w').write('\n'.join(d2))
print('docs written')
