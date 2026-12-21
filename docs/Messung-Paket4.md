# Messung Paket 4 (Presets und Würfel, True Peak, Pegel, Mono)

Alle Zahlen: **gemessen** (`WTSynthMeasure <dir> presets -6 <csv>` und `... dice`, 48 kHz, voller Effektweg), **ungehört**. Erzeugt mit `Tools/build_measure_docs.py`.

## Messmethode
- **Master in der Mitte** = −6 dB (Voreinstellung; die Reglermitte liegt bei etwa −7,1 dB). Der Pegel des Presets steckt in `out_trim` (fester Ausgangs-Trim hinter dem Master, Spalte 5), nicht mehr im Master.
- Einzelnote: Kategorien 0–8 C2 (36), Lead/Pad/Spacey/Arp/Keys/FX C4 (60); Velocity 110, 4 s gehalten (+ Attackzeit bei langsamen Pads), 6 s Gesamtlänge. Pads/Keys (Namen PAD, SPC, KEY, BEL): zusätzlich Vierklang C3-E3-G3-B3 (48, 52, 55, 59).
- **Spitze** = Sample-Maximum beider Kanäle. **True Peak** = 4× überabgetastet (gefenstertes Sinc, 3 Zwischenphasen), Maximum beider Kanäle. **RMS** = Mittel von L/R im Fenster 0,05–0,55 s nach der Attacke. **Crest** = Spitze − RMS. **Mono-Verlust** = −20·log10(RMS(L+R)/2 ÷ Mittel-RMS(L, R)) im selben Fenster. **Korrelation < 150 Hz** = Pearson-Korrelation von L und R nach einem Butterworth-Tiefpass 4. Ordnung bei 150 Hz, vom Attackende bis zum Ende der Haltezeit.
- **Lautheit** = größte Momentan-Lautheit (400-ms-Blöcke, 100 ms Schritt) nach ITU-R BS.1770 (K-Gewichtung, Koeffizienten für 48 kHz, ohne Gating), in LU re 1 LUFS-Skala. Ein Wert, kein Hörurteil: die K-Gewichtung unterschätzt tiefe Bassnoten gegenüber dem Gehör und bewertet sehr kurze Stabs (< 0,4 s) niedrig.
- Programme 0–2 sind die drei Legacy-Presets, nicht angefasst; für die Messung wird auch bei ihnen der Master auf −6 dB gesetzt (ihre gespeicherten Master zählen hier nicht), Trim 0.

## Pegelabgleich (Entscheidung a: Master nicht über +6 dB, alle Werks-Presets innerhalb ±3 LU)

- Referenz -22.5 LU (so gewählt, dass bei Spitzendeckel −5 dBFS die meisten Presets innerhalb ±3 LU liegen). **116 von 117 Werks-Presets** liegen jetzt innerhalb ±3 LU (Master −6 dB, Einzelnote); Bereich -32.5 … -22.5 LU, Median -22.5.
- **Vorher** (alte Preset-Master, gleiche Messung): Median -16.9 LU, Bereich -30.0 … -9.0 LU, **39 von 117** außerhalb ±3 LU um den Median. Darunter PAD Warm Analog und ACD Ladder Pulse (Master bei +6 dB am Anschlag). **Die neue Referenz liegt 5.6 LU unter dem alten Median:** bei gleichem Master sind die Presets im Schnitt entsprechend leiser, weil der alte Spitzenkorridor (≤ −5 dBFS) beibehalten wurde.
- Methode: `Tools/calc_trims.py` (inkrementell, Fixpunkt geprüft) setzt `out_trim` = aktueller Trim + (Referenz − gemessene Lautheit), begrenzt so, dass die Einzelnote (voller Effektweg) höchstens −5,05 dBFS, die trockene C1/C2/C3-Messung des HostTests höchstens −5,15 dBFS und der Vierklang höchstens −2 dBFS erreicht. Ergebnis in `Tools/preset_trim.txt`; `Tools/gen_presets.py` schreibt `master` = −6 und `out_trim`.
- **Ausnahme, spitzenbegrenzt** (Allow-Liste im HostTest; ein weiteres leises Preset ließe den Test fehlschlagen):

  - SEQ Rolling Offbeat: -10.0 LU, Spitze -6.9 dBFS

- **Alternativen zur Entscheidung** (gleiche Messdaten, Trim linear nachgerechnet; die Referenz lässt sich nur nach unten frei wählen, nach oben begrenzt der Spitzendeckel):

| Spitzendeckel Einzelnote / trocken | höchste Referenz, bei der alle 117 innerhalb ±3 LU liegen | Ausnahmen bei Referenz −17 LU (altes Niveau) |
|---|---|---|
| -5 / -5 dBFS | -29.5 LU | 14: SAW Mono Stab, ECH Skank, SEQ Peak Pulse, SEQ Rolling Offbeat, SEQ Deep Offbeat, PLK Short Saw, PLK Perc Click, PLK Rubber, PLK Pizz, ARP Crisp Pluck, BEL Shimmer Chime, ARP Glass Bell, ARP Pulse Saw, KEY Clav Snap |
| -3 / -3 dBFS | -27.5 LU | 10: ECH Skank, SEQ Peak Pulse, SEQ Rolling Offbeat, PLK Short Saw, PLK Rubber, PLK Pizz, ARP Crisp Pluck, BEL Shimmer Chime, ARP Pulse Saw, KEY Clav Snap |
| -1 / -1 dBFS | -25.5 LU | 6: ECH Skank, SEQ Peak Pulse, SEQ Rolling Offbeat, ARP Crisp Pluck, BEL Shimmer Chime, KEY Clav Snap |

- Trim-Bereich der Werks-Presets: -8.64 … +12.27 dB (Regler −12 … +24 dB). Der Master-Regler bleibt −48 … +6 dB.

## True Peak über alle Presets

- Höchster True Peak: -2.0 dBTP (KEY Clav Snap, Vierklang); 0 von 133 Messungen über −0,3 dBTP (dort greift der Sicherheits-Begrenzer).

## Alle Presets nach Kategorie

### Legacy

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Fat Saw Bass | Legacy | Note 36 | +0.00 | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| 1 | Echo Bass | Legacy | Note 36 | +0.00 | -10.3 | -10.3 | -24.4 | -19.2 | 14.0 | 0.00 | 1.000 |
| 2 | Sub 808 | Legacy | Note 36 | +0.00 | -9.7 | -9.7 | -16.0 | -14.6 | 6.3 | 0.00 | 1.000 |

### Init

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 3 | INIT Saw | Init | Note 36 | +1.24 | -14.9 | -14.9 | -23.7 | -22.5 | 8.8 | 0.00 | 1.000 |
| 4 | INIT Sine | Init | Note 36 | -1.44 | -18.7 | -18.7 | -22.3 | -22.5 | 3.7 | 0.00 | 1.000 |
| 5 | INIT Square | Init | Note 36 | -2.95 | -17.4 | -17.4 | -23.1 | -22.5 | 5.7 | 0.00 | 1.000 |
| 6 | INIT Triangle | Init | Note 36 | +0.27 | -17.4 | -17.4 | -22.4 | -22.5 | 5.0 | 0.00 | 1.000 |
| 7 | INIT Table | Init | Note 36 | +1.34 | -18.1 | -18.1 | -23.0 | -22.5 | 4.9 | 0.00 | 1.000 |

### 808/Sub

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 | 808 Classic | 808/Sub | Note 36 | -7.85 | -17.6 | -17.6 | -23.8 | -22.5 | 6.3 | 0.00 | 1.000 |
| 9 | 808 Long | 808/Sub | Note 36 | -8.50 | -18.2 | -18.2 | -23.3 | -22.5 | 5.2 | 0.00 | 1.000 |
| 10 | 808 Short Punch | 808/Sub | Note 36 | -2.90 | -12.7 | -12.7 | -27.2 | -22.5 | 14.5 | 0.00 | 1.000 |
| 11 | 808 Dirty | 808/Sub | Note 36 | -7.83 | -17.9 | -17.9 | -23.6 | -22.5 | 5.6 | 0.00 | 1.000 |
| 12 | 808 Glide | 808/Sub | Note 36 | -8.06 | -17.7 | -17.7 | -23.5 | -22.5 | 5.8 | 0.00 | 1.000 |
| 13 | 808 Fold | 808/Sub | Note 36 | -7.59 | -18.6 | -18.6 | -23.4 | -22.5 | 4.9 | 0.00 | 1.000 |
| 14 | 808 Click | 808/Sub | Note 36 | -6.86 | -16.7 | -16.7 | -24.5 | -22.5 | 7.8 | 0.00 | 1.000 |
| 15 | 808 Boom | 808/Sub | Note 36 | -5.18 | -16.1 | -16.1 | -23.6 | -22.5 | 7.6 | 0.00 | 1.000 |
| 16 | SUB Pure | 808/Sub | Note 36 | -5.07 | -17.9 | -17.9 | -22.4 | -22.5 | 4.6 | 0.00 | 1.000 |
| 17 | SUB Round | 808/Sub | Note 36 | -5.42 | -18.0 | -18.0 | -22.4 | -22.5 | 4.4 | 0.00 | 1.000 |
| 18 | SUB Square | 808/Sub | Note 36 | -4.51 | -18.8 | -18.8 | -22.6 | -22.5 | 3.8 | 0.00 | 1.000 |
| 19 | SUB Deep | 808/Sub | Note 36 | -1.07 | -15.0 | -15.0 | -20.9 | -22.5 | 5.9 | 0.00 | 1.000 |
| 20 | SUB Warm | 808/Sub | Note 36 | -8.47 | -18.0 | -18.0 | -22.4 | -22.5 | 4.4 | 0.00 | 1.000 |
| 21 | SUB Pump | 808/Sub | Note 36 | -2.96 | -17.3 | -17.3 | -22.5 | -22.5 | 5.2 | 0.00 | 1.000 |
| 22 | SUB Hollow | 808/Sub | Note 36 | -2.40 | -17.7 | -17.7 | -22.6 | -22.5 | 4.9 | 0.00 | 1.000 |
| 101 | 808 Classic Allround | 808/Sub | Note 36 | -8.29 | -18.1 | -18.1 | -23.0 | -22.5 | 4.9 | 0.00 | 1.000 |
| 102 | 808 Long Tail | 808/Sub | Note 36 | -8.64 | -18.9 | -18.9 | -23.0 | -22.5 | 4.1 | 0.00 | 1.000 |

### Saw/Dirty

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 23 | SAW Fat | Saw/Dirty | Note 36 | -1.51 | -11.4 | -11.4 | -24.2 | -22.5 | 12.9 | 0.36 | 0.990 |
| 24 | SAW Tight | Saw/Dirty | Note 36 | -0.86 | -13.1 | -13.0 | -24.1 | -22.5 | 11.1 | 0.00 | 1.000 |
| 25 | SAW Wide Stack | Saw/Dirty | Note 36 | -0.22 | -13.8 | -13.8 | -24.5 | -22.5 | 10.6 | 0.31 | 0.993 |
| 26 | SAW Dirty Hard | Saw/Dirty | Note 36 | -4.60 | -14.1 | -14.1 | -24.6 | -22.5 | 10.5 | 0.44 | 0.985 |
| 27 | SAW Fold Grit | Saw/Dirty | Note 36 | -6.52 | -14.9 | -14.8 | -24.7 | -22.5 | 9.8 | 0.47 | 0.974 |
| 28 | SAW Square Growl | Saw/Dirty | Note 36 | -3.11 | -14.3 | -14.3 | -24.6 | -22.5 | 10.4 | 0.33 | 1.000 |
| 29 | SAW Warp | Saw/Dirty | Note 36 | -0.88 | -10.1 | -10.1 | -24.4 | -22.5 | 14.3 | 0.33 | 0.994 |
| 30 | SAW Sync Bite | Saw/Dirty | Note 36 | -0.97 | -13.2 | -13.2 | -24.2 | -22.5 | 10.9 | 0.00 | 1.000 |
| 31 | SAW Ring Edge | Saw/Dirty | Note 36 | +0.14 | -10.5 | -10.5 | -24.3 | -22.5 | 13.8 | 0.35 | 0.993 |
| 32 | SAW Formant Talk | Saw/Dirty | Note 36 | -4.14 | -13.4 | -13.4 | -24.7 | -22.5 | 11.3 | 0.45 | 0.991 |
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +4.66 | -16.1 | -16.1 | -22.7 | -22.5 | 6.7 | 0.05 | 0.998 |
| 34 | SAW Mono Stab | Saw/Dirty | Note 36 | +8.23 | -7.9 | -7.9 | -26.0 | -22.5 | 18.1 | 0.37 | 0.990 |
| 35 | SAW Chorus Wide | Saw/Dirty | Note 36 | +0.06 | -11.1 | -11.1 | -24.5 | -22.5 | 13.4 | 0.38 | 0.992 |
| 36 | SAW Detune Beast | Saw/Dirty | Note 36 | -1.66 | -12.1 | -12.1 | -24.9 | -22.5 | 12.8 | 0.17 | 0.996 |
| 37 | SAW Rasp | Saw/Dirty | Note 36 | +2.39 | -15.0 | -15.0 | -24.1 | -22.5 | 9.1 | 0.12 | 0.995 |
| 38 | SAW Soft Round | Saw/Dirty | Note 36 | +1.88 | -12.1 | -12.1 | -24.2 | -22.5 | 12.1 | 0.16 | 0.994 |
| 103 | SAW Wide Core | Saw/Dirty | Note 36 | -1.70 | -13.5 | -13.5 | -24.4 | -22.5 | 10.9 | 0.17 | 0.996 |
| 104 | SAW Split 250 | Saw/Dirty | Note 36 | -1.61 | -13.6 | -13.6 | -24.4 | -22.5 | 10.8 | 0.10 | 1.000 |

### Reese

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 39 | RES Classic | Reese | Note 36 | -0.07 | -10.4 | -10.4 | -23.5 | -22.5 | 13.1 | 0.18 | 0.993 |
| 40 | RES Deep | Reese | Note 36 | -0.82 | -12.0 | -12.0 | -23.2 | -22.5 | 11.2 | 0.15 | 0.991 |
| 41 | RES Phase | Reese | Note 36 | -0.53 | -11.4 | -11.4 | -23.4 | -22.5 | 12.1 | 0.15 | 0.991 |
| 42 | RES Dark Drift | Reese | Note 36 | -0.35 | -10.0 | -10.0 | -23.6 | -22.5 | 13.6 | 0.19 | 0.991 |
| 43 | RES Moving | Reese | Note 36 | -0.59 | -11.4 | -11.4 | -24.2 | -22.5 | 12.8 | 0.17 | 0.990 |
| 44 | RES Wide Chorus | Reese | Note 36 | +1.36 | -10.8 | -10.8 | -23.0 | -22.5 | 12.3 | 0.34 | 0.988 |
| 45 | RES Growl | Reese | Note 36 | +4.93 | -12.9 | -12.9 | -20.7 | -22.5 | 7.8 | 0.06 | 0.999 |
| 46 | RES Sub Heavy | Reese | Note 36 | -0.50 | -10.1 | -10.1 | -22.2 | -22.5 | 12.1 | 0.20 | 0.992 |
| 47 | RES Fold | Reese | Note 36 | -6.20 | -14.8 | -14.8 | -25.0 | -22.5 | 10.1 | 0.29 | 0.977 |
| 48 | RES Hollow | Reese | Note 36 | +3.50 | -11.5 | -11.5 | -22.2 | -22.5 | 10.7 | 0.08 | 0.998 |
| 49 | RES Neuro Formant | Reese | Note 36 | -4.00 | -12.2 | -12.2 | -24.4 | -22.5 | 12.2 | 0.28 | 0.990 |
| 50 | RES Slow Swell | Reese | Note 36 | +0.40 | -10.0 | -10.0 | -23.4 | -22.5 | 13.5 | 0.16 | 0.995 |

### Acid

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 51 | ACD Classic | Acid | Note 36 | +0.40 | -12.3 | -12.3 | -24.5 | -22.5 | 12.2 | 0.00 | 1.000 |
| 52 | ACD Squelch | Acid | Note 36 | -5.73 | -18.9 | -18.9 | -25.4 | -22.5 | 6.5 | 0.00 | 1.000 |
| 53 | ACD Square | Acid | Note 36 | -4.88 | -16.3 | -16.3 | -24.5 | -22.5 | 8.3 | 0.00 | 1.000 |
| 54 | ACD Slide | Acid | Note 36 | -1.63 | -14.0 | -14.0 | -24.3 | -22.5 | 10.3 | 0.00 | 1.000 |
| 55 | ACD Ladder | Acid | Note 36 | +8.12 | -12.8 | -12.8 | -23.3 | -22.5 | 10.5 | 0.00 | 1.000 |
| 56 | ACD Sallen | Acid | Note 36 | +1.86 | -13.4 | -13.4 | -23.5 | -22.5 | 10.1 | 0.00 | 1.000 |
| 57 | ACD Dirty | Acid | Note 36 | -3.09 | -15.8 | -15.8 | -24.2 | -22.5 | 8.5 | 0.00 | 1.000 |
| 58 | ACD Deep | Acid | Note 36 | -2.24 | -14.9 | -14.9 | -23.9 | -22.5 | 9.0 | 0.00 | 1.000 |
| 59 | ACD Rubber | Acid | Note 36 | +0.42 | -12.3 | -12.3 | -24.5 | -22.5 | 12.2 | 0.00 | 1.000 |
| 60 | ACD Bite | Acid | Note 36 | +1.58 | -11.3 | -11.3 | -24.6 | -22.5 | 13.3 | 0.00 | 1.000 |

### Echo/Dub

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 61 | ECH Dub Roller | Echo/Dub | Note 36 | -0.12 | -13.2 | -13.2 | -26.4 | -22.5 | 13.1 | 0.00 | 1.000 |
| 62 | ECH Tape Slap | Echo/Dub | Note 36 | -0.18 | -13.3 | -13.3 | -26.3 | -22.5 | 13.0 | 0.00 | 1.000 |
| 63 | ECH Dotted Dub | Echo/Dub | Note 36 | -0.16 | -13.3 | -13.3 | -26.4 | -22.5 | 13.1 | 0.00 | 1.000 |
| 64 | ECH Wide Space | Echo/Dub | Note 36 | -0.36 | -14.5 | -14.5 | -29.7 | -22.5 | 15.2 | 0.12 | 0.998 |
| 65 | ECH Short | Echo/Dub | Note 36 | +3.18 | -11.2 | -11.2 | -26.2 | -22.5 | 15.0 | 0.00 | 1.000 |
| 66 | ECH Long Tail | Echo/Dub | Note 36 | +0.09 | -12.9 | -12.9 | -26.2 | -22.5 | 13.3 | 0.00 | 1.000 |
| 67 | ECH Sub Dub | Echo/Dub | Note 36 | -4.90 | -14.6 | -14.6 | -25.1 | -22.5 | 10.5 | 0.00 | 1.000 |
| 68 | ECH Skank | Echo/Dub | Note 36 | +7.04 | -5.0 | -5.0 | -43.5 | -24.7 | 38.4 | 0.00 | 1.000 |
| 69 | ECH Dark Drift | Echo/Dub | Note 36 | -1.00 | -14.3 | -14.3 | -28.5 | -22.5 | 14.2 | 0.00 | 1.000 |

### Sequenced

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 70 | SEQ Peak Pulse | Sequenced | Note 36 | +7.50 | -5.6 | -5.6 | -27.7 | -25.2 | 22.1 | 0.23 | 0.993 |
| 71 | SEQ Detroit Long | Sequenced | Note 36 | +1.85 | -9.6 | -9.6 | -23.3 | -22.5 | 13.7 | 0.21 | 0.993 |
| 72 | SEQ Acid Run | Sequenced | Note 36 | +1.69 | -12.5 | -12.4 | -23.7 | -22.5 | 11.3 | 0.00 | 1.000 |
| 73 | SEQ Hard Drone | Sequenced | Note 36 | -2.67 | -12.3 | -12.3 | -23.9 | -22.5 | 11.6 | 0.26 | 0.989 |
| 74 | SEQ Louis Drone | Sequenced | Note 36 | -0.85 | -11.0 | -11.0 | -23.4 | -22.5 | 12.4 | 0.22 | 0.992 |
| 75 | SEQ Melodic | Sequenced | Note 36 | +6.68 | -10.4 | -10.4 | -22.0 | -22.5 | 11.6 | 0.10 | 0.995 |
| 76 | SEQ Free | Sequenced | Note 36 | +4.46 | -9.5 | -9.5 | -22.9 | -22.5 | 13.5 | 0.22 | 0.994 |
| 77 | SEQ Rolling Offbeat | Sequenced | Note 36 | +7.86 | -6.9 | -6.9 | -55.7 | -32.5 | 48.8 | 0.22 | 0.968 |
| 78 | SEQ Deep Offbeat | Sequenced | Note 36 | +7.23 | -6.5 | -6.5 | -23.6 | -22.5 | 17.1 | 0.16 | 0.993 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +9.96 | -11.0 | -11.0 | -20.2 | -22.5 | 9.3 | 0.02 | 0.999 |
| 80 | SEQ Auto Build | Sequenced | Note 36 | +3.33 | -8.6 | -8.6 | -23.3 | -22.5 | 14.8 | 0.21 | 0.993 |
| 81 | SEQ Dub Long | Sequenced | Note 36 | +1.39 | -9.8 | -9.8 | -23.4 | -22.5 | 13.5 | 0.22 | 0.992 |

### Pluck/Perc

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 82 | PLK Short Saw | Pluck/Perc | Note 36 | +2.85 | -5.0 | -5.0 | -37.2 | -22.8 | 32.1 | 0.00 | 1.000 |
| 83 | PLK Square Pluck | Pluck/Perc | Note 36 | -2.14 | -8.0 | -8.0 | -32.3 | -22.5 | 24.3 | 0.00 | 1.000 |
| 84 | PLK PM Bell | Pluck/Perc | Note 36 | -4.21 | -9.2 | -9.2 | -27.9 | -22.5 | 18.7 | 0.00 | 1.000 |
| 85 | PLK Mallet | Pluck/Perc | Note 36 | -0.06 | -9.0 | -9.0 | -31.6 | -22.5 | 22.7 | 0.00 | 1.000 |
| 86 | PLK Perc Click | Pluck/Perc | Note 36 | -0.72 | -7.4 | -7.4 | -47.0 | -22.5 | 39.5 | 0.00 | 1.000 |
| 87 | PLK Rubber | Pluck/Perc | Note 36 | +2.37 | -5.1 | -5.0 | -34.9 | -24.0 | 29.8 | 0.00 | 1.000 |
| 88 | PLK Pizz | Pluck/Perc | Note 36 | +2.97 | -6.0 | -6.0 | -40.0 | -22.8 | 34.0 | 0.00 | 1.000 |

### Showcase

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 89 | PAD Warm Analog | Showcase | Note 36 | +12.17 | -17.5 | -17.5 | -29.8 | -22.5 | 12.3 | 0.16 | 0.974 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +12.17 | -9.7 | -9.7 | -22.3 | -19.1 | 12.6 | 1.23 | 0.636 |
| 90 | LED Stack Saw | Showcase | Note 36 | +0.00 | -14.7 | -14.7 | -26.5 | -22.5 | 11.7 | 0.36 | 0.983 |
| 91 | 808 Tight Punch | Showcase | Note 36 | -7.96 | -17.8 | -17.8 | -23.3 | -22.5 | 5.5 | 0.00 | 1.000 |
| 92 | ARP Crisp Pluck | Showcase | Note 36 | +10.73 | -5.5 | -5.5 | -37.4 | -25.4 | 31.9 | 0.18 | 0.994 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +8.01 | -13.5 | -13.5 | -26.0 | -22.5 | 12.6 | 1.37 | 0.829 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +8.01 | -6.0 | -6.0 | -17.7 | -13.8 | 11.7 | 1.46 | 0.586 |
| 94 | SAW Tight Core | Showcase | Note 36 | -1.58 | -13.9 | -13.9 | -24.5 | -22.5 | 10.6 | 0.08 | 0.998 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +8.51 | -14.8 | -14.8 | -26.4 | -22.5 | 11.6 | 2.20 | 0.213 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +8.51 | -4.9 | -4.9 | -17.0 | -13.3 | 12.1 | 1.96 | 0.236 |
| 96 | KEY Warm Tine | Showcase | Note 36 | -2.28 | -16.5 | -16.5 | -23.7 | -22.5 | 7.2 | 0.01 | 1.000 |
| 96 | KEY Warm Tine | Showcase | Akkord C3-E3-G3-B3 | -2.28 | -9.3 | -9.3 | -20.4 | -17.4 | 11.1 | 0.08 | 0.983 |
| 97 | ACD Ladder Pulse | Showcase | Note 36 | +9.44 | -13.0 | -13.0 | -23.2 | -22.5 | 10.2 | 0.00 | 1.000 |
| 98 | LED Mono Glide | Showcase | Note 36 | +2.79 | -17.7 | -17.7 | -25.4 | -22.5 | 7.7 | 0.01 | 0.999 |
| 99 | BEL Shimmer Chime | Showcase | Note 36 | +6.33 | -12.6 | -12.6 | -22.7 | -22.5 | 10.1 | 0.10 | 0.985 |
| 99 | BEL Shimmer Chime | Showcase | Akkord C3-E3-G3-B3 | +6.33 | -3.5 | -3.5 | -16.9 | -14.5 | 13.4 | 0.35 | 0.991 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +2.08 | -14.6 | -14.6 | -23.4 | -22.5 | 8.8 | 0.07 | 0.998 |

### Lead

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 105 | LED Hollow Square | Lead | Note 60 | -5.38 | -18.3 | -18.3 | -32.7 | -22.5 | 14.4 | 1.16 | 0.843 |
| 106 | LED Sync Fifth | Lead | Note 60 | +3.67 | -19.2 | -19.0 | -27.0 | -22.5 | 7.8 | 0.82 | 0.998 |
| 107 | LED PM Brass | Lead | Note 60 | -1.76 | -11.6 | -11.6 | -26.6 | -22.5 | 15.0 | 0.48 | 0.796 |

### Pad/Spacey

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +4.28 | -17.6 | -17.6 | -28.4 | -22.5 | 10.8 | 1.16 | 0.585 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +4.28 | -10.2 | -10.2 | -23.6 | -18.7 | 13.4 | 1.24 | 0.626 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +12.06 | -14.4 | -14.4 | -26.5 | -22.5 | 12.1 | 1.09 | 0.511 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.06 | -8.6 | -8.6 | -21.3 | -17.6 | 12.7 | 1.22 | 0.714 |
| 110 | PAD Tape Soft | Pad/Spacey | Note 60 | -4.86 | -15.5 | -15.5 | -27.2 | -22.5 | 11.8 | 0.57 | 0.723 |
| 110 | PAD Tape Soft | Pad/Spacey | Akkord C3-E3-G3-B3 | -4.86 | -11.8 | -11.8 | -22.9 | -20.7 | 11.1 | 0.49 | 0.820 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +12.27 | -14.7 | -14.7 | -30.7 | -22.5 | 16.0 | 1.54 | 0.433 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.27 | -7.8 | -7.8 | -21.9 | -16.4 | 14.1 | 0.62 | 0.717 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +5.83 | -16.2 | -16.2 | -25.1 | -22.5 | 8.9 | 0.32 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +5.83 | -5.9 | -5.9 | -17.5 | -14.9 | 11.5 | 0.18 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +6.29 | -14.1 | -14.1 | -28.2 | -22.5 | 14.2 | 2.40 | 0.430 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +6.29 | -5.9 | -5.9 | -18.9 | -15.4 | 13.1 | 2.00 | 0.474 |

### Arp/Keys/FX

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 114 | ARP Glass Bell | Arp/Keys/FX | Note 60 | +6.24 | -8.0 | -8.0 | -33.4 | -22.5 | 25.4 | 0.90 | 0.837 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +10.90 | -5.4 | -5.3 | -29.8 | -22.5 | 24.4 | 0.79 | 0.820 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +6.50 | -10.3 | -10.2 | -32.0 | -22.5 | 21.7 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +6.50 | -2.1 | -2.0 | -25.8 | -16.6 | 23.7 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Note 60 | -0.61 | -17.5 | -17.5 | -26.6 | -22.5 | 9.1 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Akkord C3-E3-G3-B3 | -0.61 | -7.7 | -7.7 | -20.4 | -17.0 | 12.6 | 0.00 | 1.000 |
| 118 | FX Laser Drop | Arp/Keys/FX | Note 60 | -5.51 | -13.2 | -13.2 | -29.4 | -22.5 | 16.2 | 0.70 | 0.486 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +2.06 | -13.0 | -13.0 | -27.2 | -22.5 | 14.2 | 2.21 | 0.402 |

## Würfel (Smart-Dice 30 Würfe, danach Mutate 15 Würfe je Klasse)

Klasse über `setDiceTarget`; Master −6 dB, `out_trim` wie vom Würfel gesetzt (Smart-Dice übernimmt den Trim des Archetyp-Presets, Mutate lässt ihn stehen). Arp aus. Das Würfeln ändert keine Pegel nach (kein Re-Leveling): die Streuung unten ist die der Würfe um den Archetyp.

**Jetzt (Pegel über `out_trim` des Archetyps):**

| Klasse | Material | n | Spitze max dBFS | True Peak max dBTP | TP Median | TP > -0,3 dBTP (Begrenzer greift) | Lautheit M-max LU min / Median / max | Mono-Verlust max dB | Anteil < 150 Hz median dB | Korr. < 150 Hz min (nur Würfe mit Anteil > -30 dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| Bass | Note 36 | 45 | -2.5 | -2.5 | -13.1 | 0 | -40.0 / -25.0 / -12.5 | 0.40 | -0.6 | 0.9787 |
| Lead | Note 60 | 45 | -2.4 | -2.4 | -14.2 | 0 | -41.5 / -21.5 / -8.0 | 1.24 | -7.7 | 0.7724 |
| Pad | Note 60 | 45 | -0.4 | -0.4 | -16.2 | 0 | -37.2 / -23.4 / -6.6 | 2.85 | -8.1 | -0.127 |
| Pad | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.3 | -11.0 | 3 | -32.5 / -19.5 / -3.4 | 1.82 | -3.6 | 0.4059 |
| Spacey | Note 60 | 45 | -0.3 | -0.3 | -7.7 | 0 | -33.0 / -15.9 / -4.2 | 3.11 | -6.4 | -0.081 |
| Spacey | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.2 | -0.5 | 12 | -29.2 / -9.1 / -2.4 | 2.52 | -1.9 | 0.2076 |
| Arp | Note 60 | 45 | -0.3 | -0.3 | -9.9 | 1 | -30.1 / -22.7 / -7.8 | 2.10 | -3.4 | 0.9554 |
| Keys | Note 60 | 45 | -0.6 | -0.6 | -10.6 | 0 | -40.2 / -27.1 / -15.4 | 1.44 | -10.3 | 0.8961 |
| Keys | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.2 | -5.7 | 1 | -34.4 / -21.5 / -11.4 | 1.21 | -6.1 | 0.9687 |
| FX | Note 60 | 45 | -2.8 | -2.8 | -12.4 | 0 | -48.3 / -18.6 / -9.2 | 2.09 | -7.5 | 0.3022 |

**Vorher-Pegel zum Vergleich** (Smart-Dice setzt den Trim so, dass der Gesamtgewinn dem alten Master des Archetyps entspricht, Master −6 dB + Trim = alter Master):

| Klasse | Material | n | Spitze max dBFS | True Peak max dBTP | TP Median | TP > -0,3 dBTP (Begrenzer greift) | Lautheit M-max LU min / Median / max | Mono-Verlust max dB | Anteil < 150 Hz median dB | Korr. < 150 Hz min (nur Würfe mit Anteil > -30 dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| Bass | Note 36 | 45 | -0.3 | -0.3 | -6.8 | 0 | -30.2 / -18.5 / -5.9 | 0.40 | -0.6 | 0.9787 |
| Lead | Note 60 | 45 | -0.3 | -0.3 | -6.0 | 3 | -28.8 / -12.8 / -1.9 | 1.24 | -7.7 | 0.7583 |
| Pad | Note 60 | 45 | -0.4 | -0.4 | -12.0 | 0 | -28.9 / -19.0 / -6.7 | 2.85 | -8.1 | -0.127 |
| Pad | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.3 | -5.0 | 3 | -24.2 / -14.3 / -3.5 | 1.82 | -3.6 | 0.4059 |
| Spacey | Note 60 | 45 | -0.3 | -0.3 | -5.3 | 0 | -29.2 / -13.2 / -3.6 | 3.11 | -6.4 | -0.081 |
| Spacey | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.2 | -0.3 | 16 | -25.5 / -7.9 / -0.7 | 2.52 | -1.9 | 0.2076 |
| Arp | Note 60 | 45 | -0.3 | -0.0 | -4.9 | 3 | -26.3 / -18.2 / -5.6 | 2.10 | -3.4 | 0.9554 |
| Keys | Note 60 | 45 | -0.3 | -0.1 | -9.6 | 1 | -41.6 / -25.8 / -10.5 | 1.44 | -10.3 | 0.8961 |
| Keys | Akkord C3-E3-G3-B3 | 45 | -0.3 | 0.5 | -4.9 | 4 | -35.7 / -20.3 / -6.4 | 1.21 | -6.1 | 0.9687 |
| FX | Note 60 | 45 | -0.3 | -0.1 | -4.5 | 1 | -42.4 / -11.9 / -3.3 | 2.09 | -7.5 | 0.3022 |
