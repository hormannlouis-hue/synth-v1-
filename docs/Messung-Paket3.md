# Messung Paket 3 (Modulation, Filter 2, Hall, Arpeggiator)

Alle Zahlen: **gemessen**, **ungehört**. Erzeugt mit `Tools/build_measure_docs.py` aus `WTSynthMeasure <dir> feat` (Funktion aus/an an drei Referenz-Presets) und `... presets` (alle Werks-Presets, die die Funktion benutzen). Methode und Spalten wie in `Messung-Paket4.md` (Master −6 dB, Trim des Presets, Velocity 110, 4 s gehalten, 48 kHz, voller Effektweg).

## Funktion aus gegen an (Referenz-Presets)

Zeile „aus (Preset)“ = Preset unverändert; die folgenden Zeilen schalten nur die genannten Regler zusätzlich ein. Fat Saw Bass: C2; PAD Warm Analog: Vierklang; KEY Warm Tine: C4. Arp: der Vierklang bzw. die Note wird gehalten, der Arp spielt sie nach.

| Funktion | Referenz | Material | Variante | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|
| Modulation | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Modulation | Fat Saw Bass | Note 36 | LFO 1 -> Cutoff, Tiefe 0,7 | -9.7 | -9.7 | -22.6 | -20.1 | 12.9 | 0.24 | 0.983 |
| Modulation | Fat Saw Bass | Note 36 | LFO 1 -> Welle, Tiefe 0,7 | -9.9 | -9.9 | -23.0 | -20.3 | 13.1 | 0.36 | 0.993 |
| Modulation | Fat Saw Bass | Note 36 | Makro Grit 1,0 -> Dist Drive 0,8 (Matrix) | -10.9 | -10.9 | -19.8 | -17.7 | 9.0 | 0.47 | 0.974 |
| Modulation | Fat Saw Bass | Note 36 | Makro Motion 1,0 -> WT-Position 0,6 (Matrix) | -10.2 | -10.2 | -20.4 | -18.3 | 10.3 | 0.41 | 0.987 |
| Modulation | Fat Saw Bass | Note 36 | LFO 2 -> Cutoff 0,5 (Matrix) | -11.0 | -11.0 | -24.0 | -19.2 | 13.0 | 0.30 | 0.984 |
| Modulation | Fat Saw Bass | Note 36 | Velocity > Cutoff +2 | -11.2 | -11.2 | -24.4 | -22.2 | 13.2 | 0.27 | 0.992 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -9.8 | -9.8 | -22.2 | -19.1 | 12.4 | 1.23 | 0.622 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | LFO 1 -> Cutoff, Tiefe 0,7 | -9.4 | -9.4 | -22.1 | -18.9 | 12.7 | 1.26 | 0.622 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | LFO 1 -> Welle, Tiefe 0,7 | -9.6 | -9.6 | -22.2 | -19.0 | 12.6 | 1.29 | 0.616 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Makro Grit 1,0 -> Dist Drive 0,8 (Matrix) | -0.3 | -0.3 | -6.7 | -3.8 | 6.4 | 1.29 | 0.608 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Makro Motion 1,0 -> WT-Position 0,6 (Matrix) | -9.6 | -9.6 | -22.4 | -19.2 | 12.8 | 1.22 | 0.620 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | LFO 2 -> Cutoff 0,5 (Matrix) | -9.7 | -9.7 | -22.2 | -19.1 | 12.5 | 1.23 | 0.622 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Velocity > Cutoff +2 | -9.7 | -9.7 | -22.3 | -19.2 | 12.6 | 1.22 | 0.622 |
| Modulation | KEY Warm Tine | Note 60 | aus (Preset) | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Modulation | KEY Warm Tine | Note 60 | LFO 1 -> Cutoff, Tiefe 0,7 | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Modulation | KEY Warm Tine | Note 60 | LFO 1 -> Welle, Tiefe 0,7 | -16.6 | -16.6 | -25.5 | -22.4 | 8.8 | 0.14 | 0.933 |
| Modulation | KEY Warm Tine | Note 60 | Makro Grit 1,0 -> Dist Drive 0,8 (Matrix) | -11.5 | -11.5 | -20.2 | -17.5 | 8.8 | 0.13 | 0.933 |
| Modulation | KEY Warm Tine | Note 60 | Makro Motion 1,0 -> WT-Position 0,6 (Matrix) | -15.8 | -15.8 | -26.3 | -23.0 | 10.5 | 0.15 | 0.929 |
| Modulation | KEY Warm Tine | Note 60 | LFO 2 -> Cutoff 0,5 (Matrix) | -14.7 | -14.7 | -24.8 | -21.6 | 10.1 | 0.15 | 0.929 |
| Modulation | KEY Warm Tine | Note 60 | Velocity > Cutoff +2 | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Filter 2 | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Ladder 1200 Hz, Res 0,5 | -18.9 | -18.9 | -27.0 | -26.4 | 8.1 | 0.08 | 0.999 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -13.2 | -13.2 | -23.9 | -22.4 | 10.8 | 0.23 | 0.994 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -18.0 | -18.0 | -27.1 | -26.5 | 9.0 | 0.03 | 0.999 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -9.8 | -9.8 | -22.2 | -19.1 | 12.4 | 1.23 | 0.622 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Ladder 1200 Hz, Res 0,5 | -13.0 | -13.0 | -25.6 | -22.5 | 12.6 | 1.29 | 0.623 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -4.6 | -4.6 | -17.2 | -14.1 | 12.6 | 1.24 | 0.621 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -15.5 | -15.5 | -27.0 | -24.2 | 11.5 | 1.48 | 0.611 |
| Filter 2 | KEY Warm Tine | Note 60 | aus (Preset) | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Ladder 1200 Hz, Res 0,5 | -26.7 | -26.7 | -35.8 | -32.7 | 9.1 | 0.15 | 0.929 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -17.9 | -17.9 | -27.5 | -24.4 | 9.7 | 0.15 | 0.929 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -32.0 | -32.0 | -38.3 | -35.2 | 6.3 | 0.14 | 0.929 |
| Hall | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,3, 2 s | -9.9 | -9.9 | -22.7 | -21.0 | 12.8 | 0.42 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,5, 6 s | -9.5 | -9.5 | -22.6 | -20.1 | 13.1 | 0.52 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,8, 12 s | -8.8 | -8.8 | -22.4 | -18.1 | 13.6 | 0.72 | 0.988 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -9.8 | -9.8 | -22.2 | -19.1 | 12.4 | 1.23 | 0.622 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,3, 2 s | -9.6 | -9.6 | -22.3 | -19.0 | 12.7 | 1.21 | 0.608 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,5, 6 s | -9.0 | -9.0 | -22.2 | -18.6 | 13.2 | 1.24 | 0.583 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,8, 12 s | -8.3 | -8.3 | -21.9 | -17.5 | 13.6 | 1.32 | 0.552 |
| Hall | KEY Warm Tine | Note 60 | aus (Preset) | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,3, 2 s | -15.3 | -15.3 | -24.9 | -21.7 | 9.6 | 0.15 | 0.925 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,5, 6 s | -15.3 | -15.3 | -24.7 | -21.6 | 9.4 | 0.20 | 0.872 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,8, 12 s | -15.3 | -15.2 | -24.3 | -21.5 | 9.0 | 0.33 | 0.716 |
| Arpeggiator | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Up 1/16, Gate 0,6 | -9.4 | -9.4 | -24.8 | -22.4 | 15.4 | 0.31 | 0.991 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Random 1/16, 2 Oktaven | -10.5 | -10.5 | -24.2 | -21.3 | 13.7 | 0.38 | 0.994 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Up-Down 1/32, 4 Oktaven | -9.6 | -9.6 | -22.9 | -18.9 | 13.2 | 0.47 | 0.996 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -9.8 | -9.8 | -22.2 | -19.1 | 12.4 | 1.23 | 0.622 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Up 1/16, Gate 0,6 | -23.1 | -23.1 | -37.5 | -33.8 | 14.4 | 0.98 | 0.623 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Random 1/16, 2 Oktaven | -23.2 | -23.2 | -36.4 | -31.3 | 13.1 | 1.87 | 0.380 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Up-Down 1/32, 4 Oktaven | -24.4 | -24.4 | -37.5 | -33.1 | 13.1 | 1.69 | 0.532 |
| Arpeggiator | KEY Warm Tine | Note 60 | aus (Preset) | -15.3 | -15.3 | -24.8 | -21.7 | 9.6 | 0.15 | 0.929 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Up 1/16, Gate 0,6 | -13.4 | -13.4 | -22.1 | -19.1 | 8.6 | 0.11 | 0.938 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Random 1/16, 2 Oktaven | -11.4 | -11.4 | -22.2 | -18.9 | 10.8 | 0.16 | 0.944 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Up-Down 1/32, 4 Oktaven | -10.5 | -10.5 | -21.8 | -17.7 | 11.3 | 0.16 | 0.940 |

## Werks-Presets, die die Funktion benutzen

### Modulation (52 Presets)

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 21 | SUB Pump | 808/Sub | Note 36 | -2.96 | -17.3 | -17.3 | -22.5 | -22.5 | 5.2 | 0.00 | 1.000 |
| 26 | SAW Dirty Hard | Saw/Dirty | Note 36 | -4.60 | -14.1 | -14.1 | -24.6 | -22.5 | 10.5 | 0.44 | 0.985 |
| 27 | SAW Fold Grit | Saw/Dirty | Note 36 | -6.52 | -14.9 | -14.8 | -24.7 | -22.5 | 9.8 | 0.47 | 0.974 |
| 28 | SAW Square Growl | Saw/Dirty | Note 36 | -3.11 | -14.3 | -14.3 | -24.6 | -22.5 | 10.4 | 0.33 | 1.000 |
| 29 | SAW Warp | Saw/Dirty | Note 36 | -0.88 | -10.1 | -10.1 | -24.4 | -22.5 | 14.3 | 0.33 | 0.994 |
| 30 | SAW Sync Bite | Saw/Dirty | Note 36 | -0.97 | -13.2 | -13.2 | -24.2 | -22.5 | 10.9 | 0.00 | 1.000 |
| 31 | SAW Ring Edge | Saw/Dirty | Note 36 | +0.14 | -10.5 | -10.5 | -24.3 | -22.5 | 13.8 | 0.35 | 0.993 |
| 32 | SAW Formant Talk | Saw/Dirty | Note 36 | -4.14 | -13.4 | -13.4 | -24.7 | -22.5 | 11.3 | 0.45 | 0.991 |
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +4.66 | -16.1 | -16.1 | -22.7 | -22.5 | 6.7 | 0.05 | 0.998 |
| 37 | SAW Rasp | Saw/Dirty | Note 36 | +2.39 | -15.0 | -15.0 | -24.1 | -22.5 | 9.1 | 0.12 | 0.995 |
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
| 59 | ACD Rubber | Acid | Note 36 | +0.42 | -12.3 | -12.3 | -24.5 | -22.5 | 12.2 | 0.00 | 1.000 |
| 60 | ACD Bite | Acid | Note 36 | +1.58 | -11.3 | -11.3 | -24.6 | -22.5 | 13.3 | 0.00 | 1.000 |
| 69 | ECH Dark Drift | Echo/Dub | Note 36 | -1.00 | -14.3 | -14.3 | -28.5 | -22.5 | 14.2 | 0.00 | 1.000 |
| 74 | SEQ Louis Drone | Sequenced | Note 36 | -0.85 | -11.0 | -11.0 | -23.4 | -22.5 | 12.4 | 0.22 | 0.992 |
| 76 | SEQ Free | Sequenced | Note 36 | +4.46 | -9.5 | -9.5 | -22.9 | -22.5 | 13.5 | 0.22 | 0.994 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +9.96 | -11.0 | -11.0 | -20.2 | -22.5 | 9.3 | 0.02 | 0.999 |
| 80 | SEQ Auto Build | Sequenced | Note 36 | +3.33 | -8.6 | -8.6 | -23.3 | -22.5 | 14.8 | 0.21 | 0.993 |
| 87 | PLK Rubber | Pluck/Perc | Note 36 | +2.37 | -5.1 | -5.0 | -34.9 | -24.0 | 29.8 | 0.00 | 1.000 |
| 89 | PAD Warm Analog | Showcase | Note 36 | +12.17 | -17.5 | -17.5 | -29.8 | -22.5 | 12.3 | 0.16 | 0.974 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +12.17 | -9.7 | -9.7 | -22.3 | -19.1 | 12.6 | 1.23 | 0.636 |
| 90 | LED Stack Saw | Showcase | Note 36 | +0.00 | -14.7 | -14.7 | -26.5 | -22.5 | 11.7 | 0.36 | 0.983 |
| 92 | ARP Crisp Pluck | Showcase | Note 36 | +10.73 | -5.5 | -5.5 | -37.4 | -25.4 | 31.9 | 0.18 | 0.994 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +8.01 | -13.5 | -13.5 | -26.0 | -22.5 | 12.6 | 1.37 | 0.829 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +8.01 | -6.0 | -6.0 | -17.7 | -13.8 | 11.7 | 1.46 | 0.586 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +8.51 | -14.8 | -14.8 | -26.4 | -22.5 | 11.6 | 2.20 | 0.213 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +8.51 | -4.9 | -4.9 | -17.0 | -13.3 | 12.1 | 1.96 | 0.236 |
| 96 | KEY Warm Tine | Showcase | Note 36 | -2.28 | -16.5 | -16.5 | -23.7 | -22.5 | 7.2 | 0.01 | 1.000 |
| 96 | KEY Warm Tine | Showcase | Akkord C3-E3-G3-B3 | -2.28 | -9.3 | -9.3 | -20.4 | -17.4 | 11.1 | 0.08 | 0.983 |
| 98 | LED Mono Glide | Showcase | Note 36 | +2.79 | -17.7 | -17.7 | -25.4 | -22.5 | 7.7 | 0.01 | 0.999 |
| 99 | BEL Shimmer Chime | Showcase | Note 36 | +6.33 | -12.6 | -12.6 | -22.7 | -22.5 | 10.1 | 0.10 | 0.985 |
| 99 | BEL Shimmer Chime | Showcase | Akkord C3-E3-G3-B3 | +6.33 | -3.5 | -3.5 | -16.9 | -14.5 | 13.4 | 0.35 | 0.991 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +2.08 | -14.6 | -14.6 | -23.4 | -22.5 | 8.8 | 0.07 | 0.998 |
| 105 | LED Hollow Square | Lead | Note 60 | -5.38 | -18.3 | -18.3 | -32.7 | -22.5 | 14.4 | 1.16 | 0.843 |
| 106 | LED Sync Fifth | Lead | Note 60 | +3.67 | -19.2 | -19.0 | -27.0 | -22.5 | 7.8 | 0.82 | 0.998 |
| 107 | LED PM Brass | Lead | Note 60 | -1.76 | -11.6 | -11.6 | -26.6 | -22.5 | 15.0 | 0.48 | 0.796 |
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +4.28 | -17.6 | -17.6 | -28.4 | -22.5 | 10.8 | 1.16 | 0.585 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +4.28 | -10.2 | -10.2 | -23.6 | -18.7 | 13.4 | 1.24 | 0.626 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +12.06 | -14.4 | -14.4 | -26.5 | -22.5 | 12.1 | 1.09 | 0.511 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.06 | -8.6 | -8.6 | -21.3 | -17.6 | 12.7 | 1.22 | 0.714 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +12.27 | -14.7 | -14.7 | -30.7 | -22.5 | 16.0 | 1.54 | 0.433 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.27 | -7.8 | -7.8 | -21.9 | -16.4 | 14.1 | 0.62 | 0.717 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +5.83 | -16.2 | -16.2 | -25.1 | -22.5 | 8.9 | 0.32 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +5.83 | -5.9 | -5.9 | -17.5 | -14.9 | 11.5 | 0.18 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +6.29 | -14.1 | -14.1 | -28.2 | -22.5 | 14.2 | 2.40 | 0.430 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +6.29 | -5.9 | -5.9 | -18.9 | -15.4 | 13.1 | 2.00 | 0.474 |
| 114 | ARP Glass Bell | Arp/Keys/FX | Note 60 | +6.24 | -8.0 | -8.0 | -33.4 | -22.5 | 25.4 | 0.90 | 0.837 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +10.90 | -5.4 | -5.3 | -29.8 | -22.5 | 24.4 | 0.79 | 0.820 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +6.50 | -10.3 | -10.2 | -32.0 | -22.5 | 21.7 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +6.50 | -2.1 | -2.0 | -25.8 | -16.6 | 23.7 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Note 60 | -0.61 | -17.5 | -17.5 | -26.6 | -22.5 | 9.1 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Akkord C3-E3-G3-B3 | -0.61 | -7.7 | -7.7 | -20.4 | -17.0 | 12.6 | 0.00 | 1.000 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +2.06 | -13.0 | -13.0 | -27.2 | -22.5 | 14.2 | 2.21 | 0.402 |

### Filter 2 (21 Presets)

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +4.66 | -16.1 | -16.1 | -22.7 | -22.5 | 6.7 | 0.05 | 0.998 |
| 45 | RES Growl | Reese | Note 36 | +4.93 | -12.9 | -12.9 | -20.7 | -22.5 | 7.8 | 0.06 | 0.999 |
| 55 | ACD Ladder | Acid | Note 36 | +8.12 | -12.8 | -12.8 | -23.3 | -22.5 | 10.5 | 0.00 | 1.000 |
| 56 | ACD Sallen | Acid | Note 36 | +1.86 | -13.4 | -13.4 | -23.5 | -22.5 | 10.1 | 0.00 | 1.000 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +9.96 | -11.0 | -11.0 | -20.2 | -22.5 | 9.3 | 0.02 | 0.999 |
| 89 | PAD Warm Analog | Showcase | Note 36 | +12.17 | -17.5 | -17.5 | -29.8 | -22.5 | 12.3 | 0.16 | 0.974 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +12.17 | -9.7 | -9.7 | -22.3 | -19.1 | 12.6 | 1.23 | 0.636 |
| 90 | LED Stack Saw | Showcase | Note 36 | +0.00 | -14.7 | -14.7 | -26.5 | -22.5 | 11.7 | 0.36 | 0.983 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +8.01 | -13.5 | -13.5 | -26.0 | -22.5 | 12.6 | 1.37 | 0.829 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +8.01 | -6.0 | -6.0 | -17.7 | -13.8 | 11.7 | 1.46 | 0.586 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +8.51 | -14.8 | -14.8 | -26.4 | -22.5 | 11.6 | 2.20 | 0.213 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +8.51 | -4.9 | -4.9 | -17.0 | -13.3 | 12.1 | 1.96 | 0.236 |
| 97 | ACD Ladder Pulse | Showcase | Note 36 | +9.44 | -13.0 | -13.0 | -23.2 | -22.5 | 10.2 | 0.00 | 1.000 |
| 98 | LED Mono Glide | Showcase | Note 36 | +2.79 | -17.7 | -17.7 | -25.4 | -22.5 | 7.7 | 0.01 | 0.999 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +2.08 | -14.6 | -14.6 | -23.4 | -22.5 | 8.8 | 0.07 | 0.998 |
| 106 | LED Sync Fifth | Lead | Note 60 | +3.67 | -19.2 | -19.0 | -27.0 | -22.5 | 7.8 | 0.82 | 0.998 |
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +4.28 | -17.6 | -17.6 | -28.4 | -22.5 | 10.8 | 1.16 | 0.585 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +4.28 | -10.2 | -10.2 | -23.6 | -18.7 | 13.4 | 1.24 | 0.626 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +12.06 | -14.4 | -14.4 | -26.5 | -22.5 | 12.1 | 1.09 | 0.511 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.06 | -8.6 | -8.6 | -21.3 | -17.6 | 12.7 | 1.22 | 0.714 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +12.27 | -14.7 | -14.7 | -30.7 | -22.5 | 16.0 | 1.54 | 0.433 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +12.27 | -7.8 | -7.8 | -21.9 | -16.4 | 14.1 | 0.62 | 0.717 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +5.83 | -16.2 | -16.2 | -25.1 | -22.5 | 8.9 | 0.32 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +5.83 | -5.9 | -5.9 | -17.5 | -14.9 | 11.5 | 0.18 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +6.29 | -14.1 | -14.1 | -28.2 | -22.5 | 14.2 | 2.40 | 0.430 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +6.29 | -5.9 | -5.9 | -18.9 | -15.4 | 13.1 | 2.00 | 0.474 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +10.90 | -5.4 | -5.3 | -29.8 | -22.5 | 24.4 | 0.79 | 0.820 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +6.50 | -10.3 | -10.2 | -32.0 | -22.5 | 21.7 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +6.50 | -2.1 | -2.0 | -25.8 | -16.6 | 23.7 | 0.00 | 1.000 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +2.06 | -13.0 | -13.0 | -27.2 | -22.5 | 14.2 | 2.21 | 0.402 |

### Hall (0 Presets)

Kein Werks-Preset nutzt diese Funktion.

### Arpeggiator (0 Presets)

Kein Werks-Preset nutzt diese Funktion.
