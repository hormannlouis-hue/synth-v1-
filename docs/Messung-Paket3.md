# Messung Paket 3 (Modulation, Filter 2, Hall, Arpeggiator)

Alle Zahlen: **gemessen**, **ungehört**. Erzeugt mit `Tools/build_measure_docs.py` aus `WTSynthMeasure <dir> feat` (Funktion aus/an an drei Referenz-Presets) und `... presets` (alle Werks-Presets, die die Funktion benutzen). Methode und Spalten wie in `Messung-Paket4.md` (Master −6 dB, Trim des Presets, Velocity 110, 4 s gehalten, 48 kHz, voller Effektweg).

## Funktion aus gegen an (Referenz-Presets)

Zeile „aus (Preset)“ = Preset unverändert; die folgenden Zeilen schalten nur die genannten Regler zusätzlich ein. Fat Saw Bass: C2; PAD Warm Analog: Vierklang; KEY Warm Tine: C4. Arp: der Vierklang bzw. die Note wird gehalten, der Arp spielt sie nach.

| Funktion | Referenz | Material | Variante | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|
| Modulation | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Modulation | Fat Saw Bass | Note 36 | LFO 1 -> Cutoff, Tiefe 0,7 | -9.6 | -9.6 | -22.9 | -20.0 | 13.3 | 0.32 | 0.983 |
| Modulation | Fat Saw Bass | Note 36 | LFO 1 -> Welle, Tiefe 0,7 | -9.9 | -9.9 | -22.9 | -20.2 | 13.0 | 0.34 | 0.993 |
| Modulation | Fat Saw Bass | Note 36 | Makro Grit 1,0 | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Modulation | Fat Saw Bass | Note 36 | Makro Motion 1,0 | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Modulation | Fat Saw Bass | Note 36 | Velocity > Cutoff +2 | -11.2 | -11.2 | -24.4 | -22.2 | 13.2 | 0.27 | 0.992 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | LFO 1 -> Cutoff, Tiefe 0,7 | -4.0 | -4.0 | -16.6 | -13.5 | 12.6 | 1.24 | 0.609 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | LFO 1 -> Welle, Tiefe 0,7 | -4.6 | -4.6 | -16.7 | -13.6 | 12.1 | 1.26 | 0.602 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Makro Grit 1,0 | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Makro Motion 1,0 | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Modulation | PAD Warm Analog | Akkord C3-E3-G3-B3 | Velocity > Cutoff +2 | -4.3 | -4.3 | -16.8 | -13.7 | 12.5 | 1.22 | 0.608 |
| Modulation | KEY Warm Tine | Note 60 | aus (Preset) | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Modulation | KEY Warm Tine | Note 60 | LFO 1 -> Cutoff, Tiefe 0,7 | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Modulation | KEY Warm Tine | Note 60 | LFO 1 -> Welle, Tiefe 0,7 | -9.8 | -9.8 | -20.3 | -17.2 | 10.5 | 0.14 | 0.934 |
| Modulation | KEY Warm Tine | Note 60 | Makro Grit 1,0 | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Modulation | KEY Warm Tine | Note 60 | Makro Motion 1,0 | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Modulation | KEY Warm Tine | Note 60 | Velocity > Cutoff +2 | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Filter 2 | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Ladder 1200 Hz, Res 0,5 | -19.0 | -19.0 | -27.0 | -26.6 | 8.0 | 0.08 | 0.999 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -13.2 | -13.2 | -23.9 | -22.4 | 10.8 | 0.23 | 0.994 |
| Filter 2 | Fat Saw Bass | Note 36 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -20.2 | -20.2 | -27.1 | -26.6 | 6.9 | 0.03 | 0.999 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Ladder 1200 Hz, Res 0,5 | -7.5 | -7.5 | -20.1 | -17.1 | 12.6 | 1.28 | 0.610 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -0.4 | -0.4 | -11.7 | -8.6 | 11.2 | 1.23 | 0.608 |
| Filter 2 | PAD Warm Analog | Akkord C3-E3-G3-B3 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -9.7 | -9.7 | -21.4 | -18.6 | 11.7 | 1.48 | 0.598 |
| Filter 2 | KEY Warm Tine | Note 60 | aus (Preset) | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Ladder 1200 Hz, Res 0,5 | -21.2 | -21.2 | -30.6 | -27.4 | 9.4 | 0.15 | 0.930 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Sallen-Key 1200 Hz, Res 0,5 | -12.4 | -12.4 | -22.4 | -19.2 | 10.0 | 0.14 | 0.930 |
| Filter 2 | KEY Warm Tine | Note 60 | Filter 2 Ladder 400 Hz, Res 0,8, Drive 0,5 | -24.8 | -24.8 | -33.1 | -29.9 | 8.3 | 0.14 | 0.930 |
| Hall | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,3, 2 s | -9.9 | -9.9 | -22.7 | -21.0 | 12.8 | 0.42 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,5, 6 s | -9.5 | -9.5 | -22.6 | -20.1 | 13.1 | 0.52 | 0.990 |
| Hall | Fat Saw Bass | Note 36 | Hall Mix 0,8, 12 s | -8.8 | -8.8 | -22.4 | -18.1 | 13.6 | 0.72 | 0.988 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,3, 2 s | -4.2 | -4.2 | -16.8 | -13.6 | 12.6 | 1.21 | 0.593 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,5, 6 s | -3.8 | -3.8 | -16.7 | -13.2 | 12.9 | 1.25 | 0.568 |
| Hall | PAD Warm Analog | Akkord C3-E3-G3-B3 | Hall Mix 0,8, 12 s | -2.8 | -2.8 | -16.4 | -12.0 | 13.5 | 1.34 | 0.538 |
| Hall | KEY Warm Tine | Note 60 | aus (Preset) | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,3, 2 s | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.15 | 0.925 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,5, 6 s | -9.6 | -9.6 | -19.5 | -16.4 | 9.9 | 0.21 | 0.867 |
| Hall | KEY Warm Tine | Note 60 | Hall Mix 0,8, 12 s | -9.6 | -9.6 | -19.1 | -16.2 | 9.5 | 0.35 | 0.706 |
| Arpeggiator | Fat Saw Bass | Note 36 | aus (Preset) | -9.9 | -9.9 | -22.7 | -21.0 | 12.9 | 0.36 | 0.990 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Up 1/16, Gate 0,6 | -9.4 | -9.4 | -24.8 | -22.4 | 15.4 | 0.31 | 0.991 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Random 1/16, 2 Oktaven | -10.8 | -10.8 | -24.2 | -21.3 | 13.4 | 0.38 | 0.994 |
| Arpeggiator | Fat Saw Bass | Note 36 | Arp Up-Down 1/32, 4 Oktaven | -9.6 | -9.6 | -22.9 | -18.9 | 13.2 | 0.47 | 0.996 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | aus (Preset) | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Up 1/16, Gate 0,6 | -17.6 | -17.6 | -32.0 | -28.4 | 14.4 | 0.96 | 0.611 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Random 1/16, 2 Oktaven | -16.8 | -16.8 | -30.6 | -25.6 | 13.8 | 1.80 | 0.401 |
| Arpeggiator | PAD Warm Analog | Akkord C3-E3-G3-B3 | Arp Up-Down 1/32, 4 Oktaven | -19.1 | -19.1 | -31.9 | -27.5 | 12.8 | 1.56 | 0.532 |
| Arpeggiator | KEY Warm Tine | Note 60 | aus (Preset) | -9.6 | -9.6 | -19.7 | -16.5 | 10.1 | 0.14 | 0.931 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Up 1/16, Gate 0,6 | -8.0 | -8.0 | -16.8 | -13.6 | 8.8 | 0.12 | 0.938 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Random 1/16, 2 Oktaven | -6.1 | -6.1 | -16.9 | -13.6 | 10.8 | 0.18 | 0.943 |
| Arpeggiator | KEY Warm Tine | Note 60 | Arp Up-Down 1/32, 4 Oktaven | -5.0 | -5.0 | -16.4 | -12.3 | 11.4 | 0.18 | 0.945 |

## Werks-Presets, die die Funktion benutzen

### Modulation (52 Presets)

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 21 | SUB Pump | 808/Sub | Note 36 | +2.60 | -12.4 | -12.4 | -16.9 | -17.0 | 4.5 | 0.00 | 1.000 |
| 26 | SAW Dirty Hard | Saw/Dirty | Note 36 | +0.90 | -8.6 | -8.6 | -19.1 | -17.0 | 10.5 | 0.44 | 0.985 |
| 27 | SAW Fold Grit | Saw/Dirty | Note 36 | -1.02 | -9.4 | -9.3 | -19.2 | -17.0 | 9.8 | 0.47 | 0.974 |
| 28 | SAW Square Growl | Saw/Dirty | Note 36 | +2.34 | -9.3 | -9.3 | -19.1 | -17.0 | 9.8 | 0.36 | 1.000 |
| 29 | SAW Warp | Saw/Dirty | Note 36 | +4.62 | -4.6 | -4.6 | -18.9 | -17.0 | 14.3 | 0.33 | 0.994 |
| 30 | SAW Sync Bite | Saw/Dirty | Note 36 | +4.53 | -7.7 | -7.7 | -18.7 | -17.0 | 10.9 | 0.00 | 1.000 |
| 31 | SAW Ring Edge | Saw/Dirty | Note 36 | +5.64 | -5.0 | -5.0 | -18.8 | -17.0 | 13.8 | 0.35 | 0.993 |
| 32 | SAW Formant Talk | Saw/Dirty | Note 36 | +1.33 | -7.8 | -7.8 | -19.2 | -17.0 | 11.4 | 0.42 | 0.991 |
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +10.19 | -10.6 | -10.6 | -17.2 | -17.0 | 6.7 | 0.05 | 0.999 |
| 37 | SAW Rasp | Saw/Dirty | Note 36 | +7.89 | -9.5 | -9.5 | -18.6 | -17.0 | 9.1 | 0.12 | 0.995 |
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
| 59 | ACD Rubber | Acid | Note 36 | +5.95 | -6.7 | -6.7 | -18.9 | -17.0 | 12.2 | 0.00 | 1.000 |
| 60 | ACD Bite | Acid | Note 36 | +7.09 | -5.8 | -5.8 | -19.1 | -17.0 | 13.3 | 0.00 | 1.000 |
| 69 | ECH Dark Drift | Echo/Dub | Note 36 | +4.51 | -8.7 | -8.7 | -22.9 | -17.0 | 14.2 | 0.00 | 1.000 |
| 74 | SEQ Louis Drone | Sequenced | Note 36 | +4.65 | -5.5 | -5.5 | -17.9 | -17.0 | 12.4 | 0.22 | 0.992 |
| 76 | SEQ Free | Sequenced | Note 36 | +9.26 | -4.6 | -4.6 | -18.1 | -17.7 | 13.5 | 0.21 | 0.994 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +15.53 | -5.4 | -5.4 | -14.6 | -17.0 | 9.3 | 0.02 | 0.999 |
| 80 | SEQ Auto Build | Sequenced | Note 36 | +8.83 | -3.0 | -3.0 | -17.8 | -17.0 | 14.8 | 0.21 | 0.993 |
| 87 | PLK Rubber | Pluck/Perc | Note 36 | +3.97 | -3.1 | -3.1 | -33.9 | -23.0 | 30.8 | 0.00 | 1.000 |
| 89 | PAD Warm Analog | Showcase | Note 36 | +17.65 | -12.0 | -12.0 | -24.2 | -17.0 | 12.2 | 0.17 | 0.976 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +17.65 | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| 90 | LED Stack Saw | Showcase | Note 36 | +5.51 | -9.0 | -9.0 | -20.9 | -17.0 | 11.8 | 0.38 | 0.984 |
| 92 | ARP Crisp Pluck | Showcase | Note 36 | +13.19 | -3.1 | -3.1 | -35.2 | -23.5 | 32.1 | 0.17 | 0.994 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +12.95 | -9.1 | -9.1 | -20.5 | -17.6 | 11.4 | 1.26 | 0.838 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +12.95 | -1.1 | -1.1 | -12.7 | -9.3 | 11.5 | 1.47 | 0.561 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +11.39 | -12.5 | -12.5 | -23.3 | -19.4 | 10.8 | 2.15 | 0.219 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +11.39 | -1.1 | -1.1 | -14.2 | -10.4 | 13.1 | 2.10 | 0.253 |
| 96 | KEY Warm Tine | Showcase | Note 36 | +3.20 | -11.0 | -11.0 | -18.2 | -17.0 | 7.2 | 0.01 | 1.000 |
| 96 | KEY Warm Tine | Showcase | Akkord C3-E3-G3-B3 | +3.20 | -4.6 | -4.6 | -14.9 | -11.9 | 10.4 | 0.08 | 0.981 |
| 98 | LED Mono Glide | Showcase | Note 36 | +8.28 | -12.2 | -12.2 | -19.9 | -17.0 | 7.7 | 0.01 | 0.999 |
| 99 | BEL Shimmer Chime | Showcase | Note 36 | +9.04 | -9.8 | -9.8 | -20.0 | -20.0 | 10.2 | 0.10 | 0.985 |
| 99 | BEL Shimmer Chime | Showcase | Akkord C3-E3-G3-B3 | +9.04 | -1.1 | -1.1 | -14.2 | -12.0 | 13.0 | 0.34 | 0.991 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +7.60 | -9.1 | -9.1 | -17.9 | -17.0 | 8.8 | 0.07 | 0.998 |
| 105 | LED Hollow Square | Lead | Note 60 | +0.17 | -12.8 | -12.8 | -27.2 | -17.0 | 14.4 | 1.16 | 0.847 |
| 106 | LED Sync Fifth | Lead | Note 60 | +9.51 | -13.1 | -13.1 | -21.2 | -17.0 | 8.1 | 0.84 | 0.998 |
| 107 | LED PM Brass | Lead | Note 60 | +3.58 | -5.6 | -5.6 | -21.4 | -17.0 | 15.8 | 0.41 | 0.792 |
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +10.63 | -10.7 | -10.6 | -22.6 | -17.0 | 12.0 | 1.09 | 0.581 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.63 | -3.6 | -3.6 | -17.3 | -12.3 | 13.7 | 1.44 | 0.689 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +17.40 | -9.3 | -9.3 | -21.3 | -17.0 | 12.0 | 1.11 | 0.509 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +17.40 | -3.1 | -3.1 | -16.1 | -12.1 | 13.0 | 1.06 | 0.719 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +18.38 | -9.7 | -9.7 | -23.7 | -17.0 | 14.0 | 1.61 | 0.454 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +18.38 | -1.9 | -1.9 | -15.8 | -10.7 | 13.9 | 0.66 | 0.722 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +10.73 | -11.0 | -11.0 | -20.1 | -17.5 | 9.0 | 0.30 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.73 | -1.1 | -1.1 | -12.6 | -10.2 | 11.5 | 0.19 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +11.30 | -7.9 | -7.9 | -22.6 | -17.4 | 14.7 | 1.89 | 0.402 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +11.30 | -1.1 | -1.1 | -14.0 | -10.5 | 12.9 | 1.90 | 0.503 |
| 114 | ARP Glass Bell | Arp/Keys/FX | Note 60 | +9.72 | -3.0 | -3.0 | -30.1 | -19.2 | 27.1 | 0.80 | 0.786 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +14.37 | -3.0 | -2.8 | -26.4 | -19.4 | 23.4 | 0.74 | 0.825 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +9.83 | -7.4 | -7.4 | -28.7 | -19.7 | 21.3 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +9.83 | -1.1 | -1.1 | -22.5 | -13.8 | 21.3 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Note 60 | +5.03 | -12.6 | -12.6 | -21.0 | -17.0 | 8.4 | 0.00 | 1.000 |
| 117 | BEL Pure FM | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +5.03 | -2.1 | -2.1 | -14.7 | -11.4 | 12.6 | 0.00 | 1.000 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +7.52 | -7.6 | -7.6 | -22.0 | -17.0 | 14.4 | 2.27 | 0.380 |

### Filter 2 (21 Presets)

| # | Preset | Kategorie | Material | out_trim dB | Spitze dBFS | True Peak dBTP | RMS dBFS | Lautheit M-max LU | Crest dB | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 33 | SAW Neuro Bite | Saw/Dirty | Note 36 | +10.19 | -10.6 | -10.6 | -17.2 | -17.0 | 6.7 | 0.05 | 0.999 |
| 45 | RES Growl | Reese | Note 36 | +10.45 | -7.4 | -7.4 | -15.2 | -17.0 | 7.8 | 0.07 | 0.999 |
| 55 | ACD Ladder | Acid | Note 36 | +13.69 | -7.3 | -7.3 | -17.7 | -17.0 | 10.4 | 0.00 | 1.000 |
| 56 | ACD Sallen | Acid | Note 36 | +7.41 | -7.9 | -7.9 | -18.0 | -17.0 | 10.1 | 0.00 | 1.000 |
| 79 | SEQ Growl Drone | Sequenced | Note 36 | +15.53 | -5.4 | -5.4 | -14.6 | -17.0 | 9.3 | 0.02 | 0.999 |
| 89 | PAD Warm Analog | Showcase | Note 36 | +17.65 | -12.0 | -12.0 | -24.2 | -17.0 | 12.2 | 0.17 | 0.976 |
| 89 | PAD Warm Analog | Showcase | Akkord C3-E3-G3-B3 | +17.65 | -4.4 | -4.4 | -16.7 | -13.7 | 12.3 | 1.22 | 0.608 |
| 90 | LED Stack Saw | Showcase | Note 36 | +5.51 | -9.0 | -9.0 | -20.9 | -17.0 | 11.8 | 0.38 | 0.984 |
| 93 | PAD Vowel Choir | Showcase | Note 36 | +12.95 | -9.1 | -9.1 | -20.5 | -17.6 | 11.4 | 1.26 | 0.838 |
| 93 | PAD Vowel Choir | Showcase | Akkord C3-E3-G3-B3 | +12.95 | -1.1 | -1.1 | -12.7 | -9.3 | 11.5 | 1.47 | 0.561 |
| 95 | SPC Ether Halo | Showcase | Note 36 | +11.39 | -12.5 | -12.5 | -23.3 | -19.4 | 10.8 | 2.15 | 0.219 |
| 95 | SPC Ether Halo | Showcase | Akkord C3-E3-G3-B3 | +11.39 | -1.1 | -1.1 | -14.2 | -10.4 | 13.1 | 2.10 | 0.253 |
| 97 | ACD Ladder Pulse | Showcase | Note 36 | +15.02 | -7.5 | -7.5 | -17.7 | -17.0 | 10.2 | 0.00 | 1.000 |
| 98 | LED Mono Glide | Showcase | Note 36 | +8.28 | -12.2 | -12.2 | -19.9 | -17.0 | 7.7 | 0.01 | 0.999 |
| 100 | RES Dark Drift Fold | Showcase | Note 36 | +7.60 | -9.1 | -9.1 | -17.9 | -17.0 | 8.8 | 0.07 | 0.998 |
| 106 | LED Sync Fifth | Lead | Note 60 | +9.51 | -13.1 | -13.1 | -21.2 | -17.0 | 8.1 | 0.84 | 0.998 |
| 108 | PAD Crystal Glass | Pad/Spacey | Note 60 | +10.63 | -10.7 | -10.6 | -22.6 | -17.0 | 12.0 | 1.09 | 0.581 |
| 108 | PAD Crystal Glass | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.63 | -3.6 | -3.6 | -17.3 | -12.3 | 13.7 | 1.44 | 0.689 |
| 109 | PAD Bowed Strings | Pad/Spacey | Note 60 | +17.40 | -9.3 | -9.3 | -21.3 | -17.0 | 12.0 | 1.11 | 0.509 |
| 109 | PAD Bowed Strings | Pad/Spacey | Akkord C3-E3-G3-B3 | +17.40 | -3.1 | -3.1 | -16.1 | -12.1 | 13.0 | 1.06 | 0.719 |
| 111 | SPC Slow Evolution | Pad/Spacey | Note 60 | +18.38 | -9.7 | -9.7 | -23.7 | -17.0 | 14.0 | 1.61 | 0.454 |
| 111 | SPC Slow Evolution | Pad/Spacey | Akkord C3-E3-G3-B3 | +18.38 | -1.9 | -1.9 | -15.8 | -10.7 | 13.9 | 0.66 | 0.722 |
| 112 | SPC Deep Drone | Pad/Spacey | Note 60 | +10.73 | -11.0 | -11.0 | -20.1 | -17.5 | 9.0 | 0.30 | 0.936 |
| 112 | SPC Deep Drone | Pad/Spacey | Akkord C3-E3-G3-B3 | +10.73 | -1.1 | -1.1 | -12.6 | -10.2 | 11.5 | 0.19 | 0.990 |
| 113 | SPC Glass Horizon | Pad/Spacey | Note 60 | +11.30 | -7.9 | -7.9 | -22.6 | -17.4 | 14.7 | 1.89 | 0.402 |
| 113 | SPC Glass Horizon | Pad/Spacey | Akkord C3-E3-G3-B3 | +11.30 | -1.1 | -1.1 | -14.0 | -10.5 | 12.9 | 1.90 | 0.503 |
| 115 | ARP Pulse Saw | Arp/Keys/FX | Note 60 | +14.37 | -3.0 | -2.8 | -26.4 | -19.4 | 23.4 | 0.74 | 0.825 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Note 60 | +9.83 | -7.4 | -7.4 | -28.7 | -19.7 | 21.3 | 0.00 | 1.000 |
| 116 | KEY Clav Snap | Arp/Keys/FX | Akkord C3-E3-G3-B3 | +9.83 | -1.1 | -1.1 | -22.5 | -13.8 | 21.3 | 0.00 | 1.000 |
| 119 | FX Tension Riser | Arp/Keys/FX | Note 60 | +7.52 | -7.6 | -7.6 | -22.0 | -17.0 | 14.4 | 2.27 | 0.380 |

### Hall (0 Presets)

Kein Werks-Preset nutzt diese Funktion.

### Arpeggiator (0 Presets)

Kein Werks-Preset nutzt diese Funktion.
