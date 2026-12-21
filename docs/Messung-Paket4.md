# Messung Paket 4 (Presets und Würfel, True Peak, Pegel, Mono)

Alle Zahlen: **gemessen** (`WTSynthMeasure <dir> presets -6 <csv>` und `... dice`, 48 kHz, voller Effektweg), **ungehört**. Erzeugt mit `Tools/build_measure_docs.py`.

## Messmethode
- **Master in der Mitte** = −6 dB (Voreinstellung; die Reglermitte liegt bei etwa −7,1 dB). Der Pegel des Presets steckt in `out_trim` (fester Ausgangs-Trim hinter dem Master, Spalte 5), nicht mehr im Master.
- Einzelnote: Kategorien 0–8 C2 (36), Lead/Pad/Spacey/Arp/Keys/FX C4 (60); Velocity 110, 4 s gehalten (+ Attackzeit bei langsamen Pads), 6 s Gesamtlänge. Pads/Keys (Namen PAD, SPC, KEY, BEL): zusätzlich Vierklang C3-E3-G3-B3 (48, 52, 55, 59).
- **Spitze** = Sample-Maximum beider Kanäle. **True Peak** = 4× überabgetastet (gefenstertes Sinc, 3 Zwischenphasen), Maximum beider Kanäle. **RMS** = Mittel von L/R im Fenster 0,05–0,55 s nach der Attacke. **Crest** = Spitze − RMS. **Mono-Verlust** = −20·log10(RMS(L+R)/2 ÷ Mittel-RMS(L, R)) im selben Fenster. **Korrelation < 150 Hz** = Pearson-Korrelation von L und R nach einem Butterworth-Tiefpass 4. Ordnung bei 150 Hz, vom Attackende bis zum Ende der Haltezeit.
- **Lautheit** = größte Momentan-Lautheit (400-ms-Blöcke, 100 ms Schritt) nach ITU-R BS.1770 (K-Gewichtung, Koeffizienten für 48 kHz, ohne Gating), in LU re 1 LUFS-Skala. Ein Wert, kein Hörurteil: die K-Gewichtung unterschätzt tiefe Bassnoten gegenüber dem Gehör und bewertet sehr kurze Stabs (< 0,4 s) niedrig.
- Programme 0–2 sind die drei Legacy-Presets, nicht angefasst (Master wie gespeichert, kein Trim).

## Pegelabgleich (Entscheidung a: Master nicht über +6 dB, alle Werks-Presets innerhalb ±3 LU)

- Referenz −17 LU (Median der bisherigen Kalibrierung). **111 von 117 Werks-Presets** liegen jetzt innerhalb ±3 LU der Referenz (Master −6 dB, Einzelnote); Bereich -30.4 … -17.0 LU, Median -17.0.
- **Vorher** (alte Preset-Master, gleiche Messung): Median -16.9 LU, Bereich -30.0 … -9.0 LU, **39 von 117** außerhalb ±3 LU um den Median. Darunter PAD Warm Analog und ACD Ladder Pulse (Master bei +6 dB am Anschlag).
- Methode: `Tools/calc_trims.py` setzt `out_trim` = Referenz − gemessene Lautheit, begrenzt so, dass die Einzelnote höchstens −3 dBFS und der Vierklang höchstens −1 dBFS erreicht; danach wurde der Trim einiger Presets um den Rest gesenkt, den der HostTest-Spitzentest (C1/C2/C3 trocken, ≤ −3 dBFS) fand. Ergebnis in `Tools/preset_trim.txt`, `Tools/gen_presets.py` schreibt `master` = −6 und `out_trim`.
- **Ausnahmen, spitzenbegrenzt:** kurze Stabs, deren 400-ms-Lautheit bei −3 dBFS Spitze nicht an −17 LU heranreicht. Sie stehen im Test als Info-Zeilen und sind auf höchstens 14 LU Defizit begrenzt:

  - SEQ Rolling Offbeat: -13.4 LU, Spitze -4.2 dBFS

  - ARP Crisp Pluck: -6.5 LU, Spitze -3.1 dBFS

  - PLK Rubber: -6.0 LU, Spitze -3.1 dBFS

  - SEQ Peak Pulse: -6.0 LU, Spitze -3.1 dBFS

  - ECH Skank: -5.3 LU, Spitze -3.5 dBFS

  - PLK Short Saw: -5.0 LU, Spitze -3.2 dBFS

- Trim-Bereich der Werks-Presets: -3.17 … +18.38 dB (Regler −12 … +24 dB). Der Master-Regler bleibt −48 … +6 dB.

## True Peak über alle Presets

- Höchster True Peak: -1.1 dBTP (PAD Vowel Choir, Vierklang); 0 von 133 Messungen über −0,3 dBTP (dort greift der Sicherheits-Begrenzer).

## Alle Presets nach Kategorie

### Legacy

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Fat Saw Bass | Legacy | Note 36 | +0.00 | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| 1 | Echo Bass | Legacy | Note 36 | +0.00 | -10.4 | -10.4 | -24.4 | -19.2 | 14.0 | 0.00 | 1.000 |
| 2 | Sub 808 | Legacy | Note 36 | +0.00 | -9.8 | -9.8 | -16.0 | -14.7 | 6.2 | 0.00 | 1.000 |

### Init

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 3 | INIT Saw | Init | Note 36 | +6.74 | -9.5 | -9.5 | -18.2 | -17.0 | 8.7 | 0.00 | 1.000 |
| 4 | INIT Sine | Init | Note 36 | +4.06 | -13.8 | -13.8 | -16.8 | -17.0 | 3.0 | 0.00 | 1.000 |
| 5 | INIT Square | Init | Note 36 | +2.55 | -12.6 | -12.6 | -17.6 | -17.0 | 5.0 | 0.00 | 1.000 |
| 6 | INIT Triangle | Init | Note 36 | +5.77 | -12.4 | -12.4 | -16.9 | -17.0 | 4.5 | 0.00 | 1.000 |
| 7 | INIT Table | Init | Note 36 | +6.84 | -12.6 | -12.6 | -17.5 | -17.0 | 4.9 | 0.00 | 1.000 |

### 808/Sub

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 | 808 Classic | 808/Sub | Note 36 | -2.32 | -12.2 | -12.1 | -18.3 | -17.0 | 6.2 | 0.00 | 1.000 |
| 9 | 808 Long | 808/Sub | Note 36 | -2.97 | -12.8 | -12.8 | -17.8 | -17.0 | 5.0 | 0.00 | 1.000 |
| 10 | 808 Short Punch | 808/Sub | Note 36 | +2.72 | -7.2 | -7.2 | -21.6 | -17.0 | 14.4 | 0.00 | 1.000 |
| 11 | 808 Dirty | 808/Sub | Note 36 | -2.35 | -11.7 | -11.7 | -18.1 | -17.0 | 6.4 | 0.00 | 1.000 |
| 12 | 808 Glide | 808/Sub | Note 36 | -2.54 | -12.3 | -12.3 | -18.0 | -17.0 | 5.7 | 0.00 | 1.000 |
| 13 | 808 Fold | 808/Sub | Note 36 | -2.08 | -11.2 | -11.2 | -17.9 | -17.0 | 6.7 | 0.00 | 1.000 |
| 14 | 808 Click | 808/Sub | Note 36 | -1.31 | -11.2 | -11.2 | -19.0 | -17.0 | 7.8 | 0.00 | 1.000 |
| 15 | 808 Boom | 808/Sub | Note 36 | +0.42 | -10.2 | -10.2 | -18.0 | -17.0 | 7.8 | 0.00 | 1.000 |
| 16 | SUB Pure | 808/Sub | Note 36 | +0.49 | -13.0 | -13.0 | -16.9 | -17.0 | 3.9 | 0.00 | 1.000 |
| 17 | SUB Round | 808/Sub | Note 36 | +0.14 | -13.1 | -13.1 | -16.9 | -17.0 | 3.7 | 0.00 | 1.000 |
| 18 | SUB Square | 808/Sub | Note 36 | +1.05 | -13.9 | -13.9 | -17.0 | -17.0 | 3.1 | 0.00 | 1.000 |
| 19 | SUB Deep | 808/Sub | Note 36 | +4.48 | -9.5 | -9.5 | -15.4 | -17.0 | 5.9 | 0.00 | 1.000 |
| 20 | SUB Warm | 808/Sub | Note 36 | -2.94 | -13.1 | -13.1 | -16.9 | -17.0 | 3.7 | 0.00 | 1.000 |
| 21 | SUB Pump | 808/Sub | Note 36 | +2.60 | -12.4 | -12.4 | -16.9 | -17.0 | 4.5 | 0.00 | 1.000 |
| 22 | SUB Hollow | 808/Sub | Note 36 | +3.14 | -12.1 | -12.1 | -17.1 | -17.0 | 5.0 | 0.00 | 1.000 |
| 101 | 808 Classic Allround | 808/Sub | Note 36 | -2.78 | -12.4 | -12.4 | -17.5 | -17.0 | 5.1 | 0.00 | 1.000 |
| 102 | 808 Long Tail | 808/Sub | Note 36 | -3.17 | -13.0 | -13.0 | -17.5 | -17.0 | 4.5 | 0.00 | 1.000 |

### Saw/Dirty

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 23 | SAW Fat | Saw/Dirty | Note 36 | +4.00 | -5.9 | -5.9 | -18.7 | -17.0 | 12.9 | 0.36 | 0.990 |
| 24 | SAW Tight | Saw/Dirty | Note 36 | +4.64 | -7.4 | -7.4 | -18.6 | -17.0 | 11.2 | 0.00 | 1.000 |
| 25 | SAW Wide Stack | Saw/Dirty | Note 36 | +5.14 | -8.4 | -8.4 | -19.3 | -17.0 | 10.9 | 0.31 | 0.993 |
| 26 | SAW Dirty Hard | Saw/Dirty | Note 36 | +0.90 | -8.6 | -8.6 | -19.1 | -17.0 | 10.5 | 0.44 | 0.985 |
| 27 | SAW Fold Grit | Saw/Dirty | Note 36 | -1.02 | -9.4 | -9.3 | -19.2 | -17.0 | 9.8 | 0.47 | 0.974 |
| 28 | SAW Square Growl | Saw/Dirty | Note 36 | +2.34 | -9.3 | -9.3 | -19.1 | -17.0 | 9.8 | 0.36 | 1.000 |
| 29 | SAW Warp | Saw/Dirty | Note 36 | +4.62 | -4.6 | -4.6 | -18.9 | -17.0 | 14.3 | 0.33 | 0.994 |
| 30 | SAW Sync Bite | Saw/Dirty | Note 36 | +4.53 | -7.7 | -7.7 | -18.7 | -17.0 | 10.9 | 0.00 | 1.000 |
| 31 | SAW Ring Edge | Saw/Dirty | Note 36 | +5.64 | -5.0 | -5.0 | -18.8 | -17.0 | 13.8 | 0.35 | 0.993 |
| 32 | SAW Formant Talk | Saw/Dirty | Note 36 | +1.33 | -7.8 | -7.8 | -19.2 | -17.0 | 11.4 | 0.42 | 0.991 |
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +10.19 | -10.6 | -10.6 | -17.2 | -17.0 | 6.7 | 0.05 | 0.999 |
| 34 | SAW Mono Stab | Saw/Dirty | Note 36 | +11.22 | -4.7 | -4.7 | -23.0 | -19.7 | 18.3 | 0.37 | 0.990 |
| 35 | SAW Chorus Wide | Saw/Dirty | Note 36 | +5.60 | -5.5 | -5.5 | -18.9 | -17.0 | 13.4 | 0.37 | 0.992 |
| 36 | SAW Detune Beast | Saw/Dirty | Note 36 | +3.84 | -6.6 | -6.6 | -19.4 | -17.0 | 12.8 | 0.18 | 0.996 |
| 37 | SAW Rasp | Saw/Dirty | Note 36 | +7.89 | -9.5 | -9.5 | -18.6 | -17.0 | 9.1 | 0.12 | 0.995 |
| 38 | SAW Soft Round | Saw/Dirty | Note 36 | +7.38 | -6.6 | -6.6 | -18.7 | -17.0 | 12.1 | 0.16 | 0.994 |
| 103 | SAW Wide Core | Saw/Dirty | Note 36 | +3.77 | -8.0 | -8.0 | -18.9 | -17.0 | 11.0 | 0.17 | 0.996 |
| 104 | SAW Split 250 | Saw/Dirty | Note 36 | +3.86 | -8.2 | -8.2 | -18.9 | -17.0 | 10.7 | 0.10 | 1.000 |

### Reese

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 39 | RES Classic | Reese | Note 36 | +5.53 | -4.8 | -4.8 | -17.8 | -17.0 | 13.0 | 0.18 | 0.993 |
| 40 | RES Deep | Reese | Note 36 | +4.61 | -6.5 | -6.5 | -17.7 | -17.0 | 11.2 | 0.15 | 0.992 |
| 41 | RES Phase | Reese | Note 36 | +5.02 | -5.9 | -5.9 | -18.1 | -17.0 | 12.3 | 0.16 | 0.992 |
| 42 | RES Dark Drift | Reese | Note 36 | +5.35 | -4.4 | -4.4 | -17.8 | -17.0 | 13.5 | 0.18 | 0.991 |
| 43 | RES Moving | Reese | Note 36 | +5.30 | -5.4 | -5.4 | -18.4 | -17.0 | 13.0 | 0.17 | 0.990 |
| 44 | RES Wide Chorus | Reese | Note 36 | +6.95 | -5.1 | -5.1 | -17.4 | -17.0 | 12.3 | 0.33 | 0.988 |
| 45 | RES Growl | Reese | Note 36 | +10.45 | -7.4 | -7.4 | -15.2 | -17.0 | 7.8 | 0.07 | 0.999 |
| 46 | RES Sub Heavy | Reese | Note 36 | +5.15 | -4.4 | -4.4 | -16.6 | -17.0 | 12.2 | 0.20 | 0.992 |
| 47 | RES Fold | Reese | Note 36 | -0.76 | -9.4 | -9.4 | -19.4 | -17.0 | 10.1 | 0.30 | 0.977 |
| 48 | RES Hollow | Reese | Note 36 | +9.11 | -5.9 | -5.9 | -16.5 | -17.0 | 10.7 | 0.08 | 0.998 |
| 49 | RES Neuro Formant | Reese | Note 36 | +1.24 | -7.1 | -7.1 | -19.3 | -17.0 | 12.2 | 0.28 | 0.991 |
| 50 | RES Slow Swell | Reese | Note 36 | +5.94 | -4.4 | -4.4 | -17.9 | -17.0 | 13.4 | 0.16 | 0.995 |

### Acid

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 51 | ACD Classic | Acid | Note 36 | +5.97 | -6.7 | -6.7 | -19.0 | -17.0 | 12.2 | 0.00 | 1.000 |
| 52 | ACD Squelch | Acid | Note 36 | -0.23 | -13.4 | -13.4 | -19.9 | -17.0 | 6.4 | 0.00 | 1.000 |
| 53 | ACD Square | Acid | Note 36 | +0.62 | -11.5 | -11.5 | -19.0 | -17.0 | 7.6 | 0.00 | 1.000 |
| 54 | ACD Slide | Acid | Note 36 | +3.92 | -8.4 | -8.4 | -18.8 | -17.0 | 10.4 | 0.00 | 1.000 |
| 55 | ACD Ladder | Acid | Note 36 | +13.69 | -7.3 | -7.3 | -17.7 | -17.0 | 10.4 | 0.00 | 1.000 |
| 56 | ACD Sallen | Acid | Note 36 | +7.41 | -7.9 | -7.9 | -18.0 | -17.0 | 10.1 | 0.00 | 1.000 |
| 57 | ACD Dirty | Acid | Note 36 | +2.44 | -10.0 | -10.0 | -18.7 | -17.0 | 8.7 | 0.00 | 1.000 |
| 58 | ACD Deep | Acid | Note 36 | +3.26 | -9.3 | -9.3 | -18.4 | -17.0 | 9.1 | 0.00 | 1.000 |
| 59 | ACD Rubber | Acid | Note 36 | +5.95 | -6.7 | -6.7 | -18.9 | -17.0 | 12.2 | 0.00 | 1.000 |
| 60 | ACD Bite | Acid | Note 36 | +7.09 | -5.8 | -5.8 | -19.1 | -17.0 | 13.3 | 0.00 | 1.000 |

### Echo/Dub

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 61 | ECH Dub Roller | Echo/Dub | Note 36 | +5.38 | -7.7 | -7.7 | -20.9 | -17.0 | 13.2 | 0.00 | 1.000 |
| 62 | ECH Tape Slap | Echo/Dub | Note 36 | +5.33 | -7.7 | -7.7 | -20.8 | -17.0 | 13.1 | 0.00 | 1.000 |
| 63 | ECH Dotted Dub | Echo/Dub | Note 36 | +5.34 | -7.7 | -7.7 | -20.9 | -17.0 | 13.2 | 0.00 | 1.000 |
| 64 | ECH Wide Space | Echo/Dub | Note 36 | +5.14 | -9.0 | -9.0 | -24.2 | -17.0 | 15.2 | 0.12 | 0.998 |
| 65 | ECH Short | Echo/Dub | Note 36 | +8.68 | -5.7 | -5.7 | -20.7 | -17.0 | 15.0 | 0.00 | 1.000 |
| 66 | ECH Long Tail | Echo/Dub | Note 36 | +5.59 | -7.4 | -7.4 | -20.7 | -17.0 | 13.3 | 0.00 | 1.000 |
| 67 | ECH Sub Dub | Echo/Dub | Note 36 | +0.75 | -9.7 | -9.7 | -19.5 | -17.0 | 9.8 | 0.00 | 1.000 |
| 68 | ECH Skank | Echo/Dub | Note 36 | +10.93 | -3.5 | -3.4 | -40.5 | -22.3 | 37.1 | 0.00 | 1.000 |
| 69 | ECH Dark Drift | Echo/Dub | Note 36 | +4.51 | -8.7 | -8.7 | -22.9 | -17.0 | 14.2 | 0.00 | 1.000 |

### Sequenced

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 70 | SEQ Peak Pulse | Sequenced | Note 36 | +9.86 | -3.1 | -3.1 | -25.3 | -23.0 | 22.1 | 0.23 | 0.993 |
| 71 | SEQ Detroit Long | Sequenced | Note 36 | +7.37 | -4.0 | -4.0 | -17.8 | -17.0 | 13.8 | 0.20 | 0.993 |
| 72 | SEQ Acid Run | Sequenced | Note 36 | +7.17 | -7.0 | -7.0 | -18.2 | -17.0 | 11.2 | 0.00 | 1.000 |
| 73 | SEQ Hard Drone | Sequenced | Note 36 | +2.83 | -6.8 | -6.8 | -18.4 | -17.0 | 11.6 | 0.26 | 0.989 |
| 74 | SEQ Louis Drone | Sequenced | Note 36 | +4.65 | -5.5 | -5.5 | -17.9 | -17.0 | 12.4 | 0.22 | 0.992 |
| 75 | SEQ Melodic | Sequenced | Note 36 | +12.18 | -5.0 | -5.0 | -16.5 | -17.0 | 11.5 | 0.10 | 0.995 |
| 76 | SEQ Free | Sequenced | Note 36 | +9.26 | -4.6 | -4.6 | -18.1 | -17.7 | 13.5 | 0.21 | 0.994 |
| 77 | SEQ Rolling Offbeat | Sequenced | Note 36 | +10.51 | -4.2 | -4.2 | -53.1 | -30.4 | 48.9 | 0.22 | 0.968 |
| 78 | SEQ Deep Offbeat | Sequenced | Note 36 | +10.17 | -3.3 | -3.3 | -20.6 | -19.7 | 17.3 | 0.16 | 0.993 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +15.53 | -5.4 | -5.4 | -14.6 | -17.0 | 9.3 | 0.02 | 0.999 |
| 80 | SEQ Auto Build | Sequenced | Note 36 | +8.83 | -3.0 | -3.0 | -17.8 | -17.0 | 14.8 | 0.21 | 0.993 |
| 81 | SEQ Dub Long | Sequenced | Note 36 | +6.88 | -4.4 | -4.4 | -17.9 | -17.0 | 13.5 | 0.22 | 0.992 |

### Pluck/Perc

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 82 | PLK Short Saw | Pluck/Perc | Note 36 | +4.54 | -3.2 | -3.2 | -35.5 | -22.0 | 32.3 | 0.00 | 1.000 |
| 83 | PLK Square Pluck | Pluck/Perc | Note 36 | +3.08 | -3.3 | -3.3 | -27.1 | -18.0 | 23.8 | 0.00 | 1.000 |
| 84 | PLK PM Bell | Pluck/Perc | Note 36 | +1.72 | -4.5 | -4.5 | -22.0 | -17.0 | 17.5 | 0.00 | 1.000 |
| 85 | PLK Mallet | Pluck/Perc | Note 36 | +5.90 | -3.0 | -3.0 | -25.7 | -17.1 | 22.7 | 0.00 | 1.000 |
| 86 | PLK Perc Click | Pluck/Perc | Note 36 | +5.75 | -3.0 | -3.0 | -40.5 | -17.9 | 37.5 | 0.00 | 1.000 |
| 87 | PLK Rubber | Pluck/Perc | Note 36 | +3.97 | -3.1 | -3.1 | -33.9 | -23.0 | 30.8 | 0.00 | 1.000 |
| 88 | PLK Pizz | Pluck/Perc | Note 36 | +7.76 | -3.3 | -3.3 | -35.1 | -19.8 | 31.8 | 0.00 | 1.000 |

### Showcase

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 89 | PAD Warm Analog | Showcase | Note 36 | +17.65 | -12.0 | -12.0 | -24.2 | -17.0 | 12.2 | 0.17 | 0.976 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +17.65 | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| 90 | LED Stack Saw | Showcase | Note 36 | +5.51 | -9.0 | -9.0 | -20.9 | -17.0 | 11.8 | 0.38 | 0.984 |
| 91 | 808 Tight Punch | Showcase | Note 36 | -2.44 | -12.2 | -12.2 | -17.7 | -17.0 | 5.5 | 0.00 | 1.000 |
| 92 | ARP Crisp Pluck | Showcase | Note 36 | +13.19 | -3.1 | -3.1 | -35.2 | -23.5 | 32.1 | 0.17 | 0.994 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +12.95 | -9.1 | -9.1 | -20.5 | -17.6 | 11.4 | 1.26 | 0.838 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +12.95 | -1.1 | -1.1 | -12.7 | -9.3 | 11.5 | 1.47 | 0.561 |
| 94 | SAW Tight Core | Showcase | Note 36 | +3.92 | -8.9 | -8.9 | -19.0 | -17.0 | 10.1 | 0.08 | 0.998 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +11.39 | -12.5 | -12.5 | -23.3 | -19.4 | 10.8 | 2.15 | 0.219 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +11.39 | -1.1 | -1.1 | -14.2 | -10.4 | 13.1 | 2.10 | 0.253 |
| 96 | KEY Warm Tine | Showcase | Note 36 | +3.20 | -11.0 | -11.0 | -18.2 | -17.0 | 7.2 | 0.01 | 1.000 |
| 96 | KEY Warm Tine | Showcase | Akkord C3-E3-G3-B3 | +3.20 | -4.6 | -4.6 | -14.9 | -11.9 | 10.4 | 0.08 | 0.981 |
| 97 | ACD Ladder Pulse | Showcase | Note 36 | +15.02 | -7.5 | -7.5 | -17.7 | -17.0 | 10.2 | 0.00 | 1.000 |
| 98 | LED Mono Glide | Showcase | Note 36 | +8.28 | -12.2 | -12.2 | -19.9 | -17.0 | 7.7 | 0.01 | 0.999 |
| 99 | BEL Shimmer Chime | Showcase | Note 36 | +9.04 | -9.8 | -9.8 | -20.0 | -20.0 | 10.2 | 0.10 | 0.985 |
| 99 | BEL Shimmer Chime | Showcase | Akkord C3-E3-G3-B3 | +9.04 | -1.1 | -1.1 | -14.2 | -12.0 | 13.0 | 0.34 | 0.991 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +7.60 | -9.1 | -9.1 | -17.9 | -17.0 | 8.8 | 0.07 | 0.998 |

### Lead

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 105 | LED Hollow Square | Lead | Note 60 | +0.17 | -12.8 | -12.8 | -27.2 | -17.0 | 14.4 | 1.16 | 0.847 |
| 106 | LED Sync Fifth | Lead | Note 60 | +9.51 | -13.1 | -13.1 | -21.2 | -17.0 | 8.1 | 0.84 | 0.998 |
| 107 | LED PM Brass | Lead | Note 60 | +3.58 | -5.6 | -5.6 | -21.4 | -17.0 | 15.8 | 0.41 | 0.792 |

### Pad/Spacey

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +10.63 | -10.7 | -10.6 | -22.6 | -17.0 | 12.0 | 1.09 | 0.581 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.63 | -3.6 | -3.6 | -17.3 | -12.3 | 13.7 | 1.44 | 0.689 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +17.40 | -9.3 | -9.3 | -21.3 | -17.0 | 12.0 | 1.11 | 0.509 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +17.40 | -3.1 | -3.1 | -16.1 | -12.1 | 13.0 | 1.06 | 0.719 |
| 110 | PAD Tape Soft | Pad/Spacey | Note 60 | +0.30 | -9.5 | -9.5 | -21.2 | -17.0 | 11.7 | 0.47 | 0.673 |
| 110 | PAD Tape Soft | Pad/Spacey | Akkord C3-E3-G3-B3 | +0.30 | -6.4 | -6.4 | -17.6 | -15.4 | 11.3 | 0.49 | 0.819 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +18.38 | -9.7 | -9.7 | -23.7 | -17.0 | 14.0 | 1.61 | 0.454 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +18.38 | -1.9 | -1.9 | -15.8 | -10.7 | 13.9 | 0.66 | 0.722 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +10.73 | -11.0 | -11.0 | -20.1 | -17.5 | 9.0 | 0.30 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.73 | -1.1 | -1.1 | -12.6 | -10.2 | 11.5 | 0.19 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +11.30 | -7.9 | -7.9 | -22.6 | -17.4 | 14.7 | 1.89 | 0.402 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +11.30 | -1.1 | -1.1 | -14.0 | -10.5 | 12.9 | 1.90 | 0.503 |

### Arp/Keys/FX

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 114 | ARP Glass Bell | Arp/Keys/FX | Note 60 | +9.72 | -3.0 | -3.0 | -30.1 | -19.2 | 27.1 | 0.80 | 0.786 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +14.37 | -3.0 | -2.8 | -26.4 | -19.4 | 23.4 | 0.74 | 0.825 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +9.83 | -7.4 | -7.4 | -28.7 | -19.7 | 21.3 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +9.83 | -1.1 | -1.1 | -22.5 | -13.8 | 21.3 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Note 60 | +5.03 | -12.6 | -12.6 | -21.0 | -17.0 | 8.4 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +5.03 | -2.1 | -2.1 | -14.7 | -11.4 | 12.6 | 0.00 | 1.000 |
| 118 | FX Laser Drop | Arp/Keys/FX | Note 60 | +0.25 | -8.5 | -8.5 | -23.7 | -17.0 | 15.2 | 0.70 | 0.472 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +7.52 | -7.6 | -7.6 | -22.0 | -17.0 | 14.4 | 2.27 | 0.380 |

## Würfel (Smart-Dice 30 Würfe, danach Mutate 15 Würfe je Klasse)

Klasse über `setDiceTarget`; Master −6 dB, `out_trim` wie vom Würfel gesetzt (Smart-Dice übernimmt den Trim des Archetyp-Presets, Mutate lässt ihn stehen). Arp aus. Das Würfeln ändert keine Pegel nach (kein Re-Leveling): die Streuung unten ist die der Würfe um den Archetyp.

| Klasse | Material | n | Spitze max dBFS | True Peak max dBTP | TP Median | TP > -0,3 dBTP (Begrenzer greift) | Lautheit M-max LU min / Median / max | Mono-Verlust max dB | Korr. < 150 Hz min |
|---|---|---|---|---|---|---|---|---|---|
| Bass | Note 36 | 45 | -0.3 | -0.3 | -7.0 | 0 | -32.9 / -19.5 / -7.0 | 0.42 | 0.980 |
| Lead | Note 60 | 45 | -0.3 | -0.3 | -8.7 | 0 | -32.2 / -16.1 / -3.0 | 1.22 | 0.701 |
| Pad | Note 60 | 45 | -0.3 | -0.3 | -11.0 | 1 | -28.9 / -17.5 / -2.1 | 2.02 | 0.173 |
| Pad | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.2 | -5.3 | 5 | -24.9 / -14.0 / -0.3 | 2.21 | 0.409 |
| Spacey | Note 60 | 45 | -0.3 | -0.2 | -1.9 | 10 | -25.9 / -10.5 / -0.3 | 3.55 | -0.263 |
| Spacey | Akkord C3-E3-G3-B3 | 45 | -0.3 | 0.2 | -0.3 | 25 | -21.2 / -4.5 / -0.3 | 2.06 | 0.283 |
| Arp | Note 60 | 45 | -0.3 | 0.2 | -4.2 | 4 | -27.1 / -18.0 / -5.0 | 1.79 | 0.964 |
| Keys | Note 60 | 45 | -0.3 | -0.3 | -5.4 | 0 | -38.5 / -22.1 / -10.0 | 1.40 | 0.932 |
| Keys | Akkord C3-E3-G3-B3 | 45 | -0.3 | -0.3 | -1.8 | 5 | -33.3 / -17.3 / -6.1 | 1.15 | 0.967 |
| FX | Note 60 | 45 | -0.3 | -0.3 | -6.1 | 0 | -38.2 / -13.2 / -3.8 | 1.91 | 0.304 |
