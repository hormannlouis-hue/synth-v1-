# Messung Neon-Review Teil C (808) und Teil D (Fat Saw)

Erzeugt mit `WTSynthMeasure <dir> 808` (mit `WT_CLEAN=1`: ohne Glide und ohne Verzerrer, trennt Hüllkurve und Tonhöhengesetz vom Shaper) und `WTSynthMeasure <dir> fat`. Offline durch den Prozessor, 48 kHz, Block 512, Velocity 110, Presets wie ausgeliefert. **Nur gemessen, nichts gehört.**

## Teil C: 808 auf E1 (28), A1 (33), C1 (24), C2 (36)

Spalten: Preset | Note | f0 | Pitch-Drop Halbtöne / ms | amp_d s | Spitze dBFS | RMS 0,3–0,98 s dBFS | H2 / H3 re H1 dB | Tonhöhen-Einschwingzeit ms (letzter Zyklus außerhalb ±0,3 Halbton) | Versatz bei t = τ (Halbtöne, erwartet amt/e) | Zeit bis −20 dB nach dem Spitzenfenster → T60-Schätzung

### Wie ausgeliefert (mit Glide und Verzerrer)
```
preset | note | f0 | pitch_env amt st / ms | amp_d s | peak dBFS | rms 0.3-0.98 dBFS | H2 / H3 re H1 dB | pitch settle ms (+-0.3 st) | offset at t=tau st (expected amt/e) | t-20dB s -> T60 est s
Sub 808 | 28 | 41.2 | 12 / 40 | 2.40 | -9.8 | -21.3 | -23.2 / -34.4 | 160 | +3.05 (4.41) | 1.00 -> 3.00
Sub 808 | 33 | 55.0 | 12 / 40 | 2.40 | -9.8 | -21.1 | -22.0 / -33.3 | 149 | +3.16 (4.41) | 1.06 -> 3.18
Sub 808 | 24 | 32.7 | 12 / 40 | 2.40 | -9.8 | -21.5 | -23.0 / -31.7 | 149 | +2.00 (4.41) | 1.02 -> 3.06
Sub 808 | 36 | 65.4 | 12 / 40 | 2.40 | -9.8 | -21.1 | -22.9 / -33.2 | 151 | +2.98 (4.41) | 1.06 -> 3.18
808 Classic Allround | 28 | 41.2 | 12 / 25 | 4.00 | -9.3 | -16.2 | -17.2 / -23.5 | 100 | +2.50 (4.41) | 1.80 -> 5.40
808 Classic Allround | 33 | 55.0 | 12 / 25 | 4.00 | -9.3 | -16.1 | -15.9 / -22.4 | 89 | +2.15 (4.41) | 1.74 -> 5.22
808 Classic Allround | 24 | 32.7 | 12 / 25 | 4.00 | -9.2 | -16.4 | -16.9 / -22.3 | 100 | +1.56 (4.41) | 1.72 -> 5.16
808 Classic Allround | 36 | 65.4 | 12 / 25 | 4.00 | -9.3 | -16.1 | -16.9 / -22.2 | 102 | +2.97 (4.41) | 1.74 -> 5.22
808 Tight Punch | 28 | 41.2 | 10 / 18 | 3.00 | -11.5 | -22.5 | -19.1 / -28.2 | 60 | +0.88 (3.68) | 1.32 -> 3.96
808 Tight Punch | 33 | 55.0 | 10 / 18 | 3.00 | -11.1 | -22.4 | -17.9 / -27.1 | 61 | +1.69 (3.68) | 1.34 -> 4.02
808 Tight Punch | 24 | 32.7 | 10 / 18 | 3.00 | -11.9 | -22.7 | -18.9 / -27.1 | 78 | +2.01 (3.68) | 1.30 -> 3.90
808 Tight Punch | 36 | 65.4 | 10 / 18 | 3.00 | -10.9 | -22.4 | -18.8 / -27.0 | 65 | +2.30 (3.68) | 1.30 -> 3.90
808 Long Tail | 28 | 41.2 | 16 / 40 | 6.00 | -9.6 | -14.9 | -18.3 / -19.5 | 172 | +4.95 (5.89) | not within 2.4 s
808 Long Tail | 33 | 55.0 | 16 / 40 | 6.00 | -9.6 | -14.8 | -17.0 / -18.6 | 172 | +5.13 (5.89) | not within 2.4 s
808 Long Tail | 24 | 32.7 | 16 / 40 | 6.00 | -9.5 | -15.0 | -18.0 / -18.2 | 166 | +3.36 (5.89) | not within 2.4 s
808 Long Tail | 36 | 65.4 | 16 / 40 | 6.00 | -9.6 | -14.8 | -17.9 / -18.7 | 168 | +4.89 (5.89) | not within 2.4 s
```

### `WT_CLEAN=1` (kein Glide, kein Shaper), mit Anpassung der Pitch-Kurve
```
preset | note | f0 | pitch_env amt st / ms | amp_d s | peak dBFS | rms 0.3-0.98 dBFS | H2 / H3 re H1 dB | pitch settle ms (+-0.3 st) | offset at t=tau st (expected amt/e) | t-20dB s -> T60 est s
   fit: A 12.6 st, tau 40.8 ms (set 12 st / 40 ms, 5 cycles)
Sub 808 | 28 | 41.2 | 12 / 40 | 2.40 | -13.5 | -29.5 | -70.8 / -97.7 | 160 | +3.04 (4.41) | 0.84 -> 2.52
   fit: A 12.4 st, tau 40.7 ms (set 12 st / 40 ms, 7 cycles)
Sub 808 | 33 | 55.0 | 12 / 40 | 2.40 | -13.4 | -29.4 | -75.3 / -102.0 | 149 | +3.15 (4.41) | 0.80 -> 2.40
   fit: A 12.8 st, tau 41.0 ms (set 12 st / 40 ms, 5 cycles)
Sub 808 | 24 | 32.7 | 12 / 40 | 2.40 | -13.7 | -29.8 | -63.0 / -89.5 | 149 | +1.98 (4.41) | 0.76 -> 2.28
   fit: A 12.3 st, tau 40.7 ms (set 12 st / 40 ms, 9 cycles)
Sub 808 | 36 | 65.4 | 12 / 40 | 2.40 | -13.5 | -29.3 | -80.9 / -107.4 | 151 | +2.97 (4.41) | 0.80 -> 2.40
   fit: A 13.3 st, tau 25.6 ms (set 12 st / 25 ms, 4 cycles)
808 Classic Allround | 28 | 41.2 | 12 / 25 | 4.00 | -12.4 | -23.7 | -74.8 / -101.7 | 100 | +2.50 (4.41) | 1.30 -> 3.90
   fit: A 12.7 st, tau 25.6 ms (set 12 st / 25 ms, 5 cycles)
808 Classic Allround | 33 | 55.0 | 12 / 25 | 4.00 | -12.3 | -23.5 | -77.2 / -103.9 | 89 | +2.14 (4.41) | 1.30 -> 3.90
   fit: A 14.0 st, tau 25.6 ms (set 12 st / 25 ms, 3 cycles)
808 Classic Allround | 24 | 32.7 | 12 / 25 | 4.00 | -12.6 | -23.9 | -65.3 / -91.9 | 100 | +1.56 (4.41) | 1.24 -> 3.72
   fit: A 12.4 st, tau 25.8 ms (set 12 st / 25 ms, 5 cycles)
808 Classic Allround | 36 | 65.4 | 12 / 25 | 4.00 | -12.3 | -23.5 | -83.1 / -110.2 | 102 | +2.95 (4.41) | 1.34 -> 4.02
   fit: A 12.0 st, tau 18.3 ms (set 10 st / 18 ms, 3 cycles)
808 Tight Punch | 28 | 41.2 | 10 / 18 | 3.00 | -15.7 | -30.7 | -72.7 / -99.9 | 60 | +0.85 (3.68) | 1.00 -> 3.00
   fit: A 11.1 st, tau 18.4 ms (set 10 st / 18 ms, 4 cycles)
808 Tight Punch | 33 | 55.0 | 10 / 18 | 3.00 | -15.5 | -30.5 | -76.3 / -102.9 | 61 | +1.67 (3.68) | 1.00 -> 3.00
   fit: A 0.0 st, tau 0.0 ms (set 10 st / 18 ms, 2 cycles)
808 Tight Punch | 24 | 32.7 | 10 / 18 | 3.00 | -16.3 | -30.9 | -64.1 / -90.1 | 78 | +2.00 (3.68) | 0.98 -> 2.94
   fit: A 10.8 st, tau 18.5 ms (set 10 st / 18 ms, 4 cycles)
808 Tight Punch | 36 | 65.4 | 10 / 18 | 3.00 | -15.5 | -30.5 | -82.1 / -109.0 | 65 | +2.28 (3.68) | 1.02 -> 3.06
   fit: A 15.8 st, tau 42.4 ms (set 16 st / 40 ms, 6 cycles)
808 Long Tail | 28 | 41.2 | 16 / 40 | 6.00 | -12.6 | -21.4 | -77.0 / -103.9 | 172 | +4.96 (5.89) | 1.92 -> 5.76
   fit: A 15.6 st, tau 42.4 ms (set 16 st / 40 ms, 8 cycles)
808 Long Tail | 33 | 55.0 | 16 / 40 | 6.00 | -12.8 | -21.4 | -77.9 / -104.9 | 172 | +5.13 (5.89) | 1.96 -> 5.88
   fit: A 15.9 st, tau 43.2 ms (set 16 st / 40 ms, 4 cycles)
808 Long Tail | 24 | 32.7 | 16 / 40 | 6.00 | -12.7 | -21.6 | -66.1 / -92.2 | 166 | +3.40 (5.89) | 1.90 -> 5.70
   fit: A 15.6 st, tau 42.2 ms (set 16 st / 40 ms, 10 cycles)
808 Long Tail | 36 | 65.4 | 16 / 40 | 6.00 | -13.0 | -21.6 | -83.8 / -110.3 | 168 | +4.89 (5.89) | 1.96 -> 5.88
```

### Lesart
- **`pitch_env_ms` ist eine Zeitkonstante** (e-Faltung des Halbton-Versatzes: Versatz(t) = `pitch_env_amt` · exp(−t/τ)). Bestätigt durch die Anpassung ln(Versatz) über den Zyklen zwischen 0,2 τ und 3 τ: τ_fit 40,7…41,0 ms bei gesetzten 40 ms, 25,6…25,8 bei 25, 18,3…18,5 bei 18, 42,2…43,2 bei 40 (Long Tail); die Anfangsamplitude liegt 3–10 % über dem gesetzten Wert (Zyklusmittelung der Nulldurchgänge). Die Spalte „Versatz bei t = τ“ ist eine schlechte Kenngröße (ein Zyklus bei 33–65 Hz ist 15–30 ms lang und mittelt über den Abfall); sie liegt deshalb unter amt/e.
- **Einschwingzeit der Tonhöhe** ≈ τ · ln(amt / 0,3 st): Sub 808 (12 st, 40 ms) 149–160 ms (Formel 148), Classic Allround (12/25) 89–102 (92), Tight Punch (10/18) 60–78 (63), Long Tail (16/40) 166–172 (160). Glide (0,05–0,06 s im Legato) ändert das nur im Bereich weniger Millisekunden (ohne Glide dieselben Zeiten).
- **`amp_d` ist T60** (−60 dB): Der Zeit-bis-−20-dB-Wert mal 3 ergibt ohne Shaper 2,3–2,5 s (Sub 808, gesetzt 2,4), 3,7–4,0 (Classic Allround, 4,0), 2,9–3,1 (Tight Punch, 3,0), 5,7–5,9 (Long Tail, 6,0). Mit Shaper und Auto-Gain ist die Hülle scheinbar 20–30 % länger (Sättigung komprimiert den Abfall): Sub 808 3,0–3,2 s, Classic Allround 5,2–5,4 s, Tight Punch 3,9–4,0 s; Long Tail mit Shaper nicht innerhalb 2,4 s auf −20 dB. Das ist eine Eigenschaft der Verzerrung, nicht der Hüllkurve.
- **H2/H3** (nur mit Shaper): Sub 808 −22…−23 / −32…−34 dB, Classic Allround −16…−17 / −22…−23, Tight Punch −18…−19 / −27…−28, Long Tail −17…−18 / −18…−19 (H3 fast gleich H2: Fold/Asymmetrie-Mischung); ohne Shaper −63…−84 / −89…−110 dB (also stammen alle Obertöne vom Shaper).
- **Pegel:** Sub 808 −21 dBFS RMS (Spitze −9,8), Classic Allround −16 (−9,3), Tight Punch −22,5 (−11,5…−11,9), Long Tail −15 (−9,6). Spitze unterscheidet sich zwischen den vier Noten höchstens um 1 dB; RMS höchstens 0,4 dB.
- **Kein Befund, der eine Änderung braucht**; Zahlen sind für die Hörentscheidung (Checkliste 18c).

## Teil D: Fat-Saw-Familie auf C2 (36) und C3 (48)

Spalten: Preset | Note | Crest dB | Spitze dBFS | H2 / H3 re H1 (Mitte) | Energieanteile < 150 / 150–600 / 600–2k / 2k–8k Hz (%) | Seite/Mitte je Band dB | L/R-Korrelation unter 150 Hz (spektral, 20–150 Hz) | Mono-Verlust dB
```
preset | note | crest dB | peak dBFS | H2 / H3 re H1 dB (mid) | energy share <150/150-600/600-2k/2k-8k % | side/mid dB per band | corr <150 Hz | mono loss dB
Fat Saw Bass | 36 | 8.6 | -10.5 | -3.1 / -6.8 | 44.5/54.6/0.9/0.0 | -28.0/-8.3/-8.0/-7.8 | 1.00 | -0.36
Fat Saw Bass | 48 | 9.3 | -8.6 | -7.7 / -2.4 | 27.4/70.1/2.4/0.0 | -40.2/-6.9/-7.8/-7.4 | 1.00 | -0.44
SAW Wide Core | 36 | 8.0 | -10.6 | -21.4 / -7.8 | 64.2/35.0/0.8/0.0 | -29.2/-7.9/-9.5/-8.4 | 1.00 | -0.18
SAW Wide Core | 48 | 9.2 | -8.0 | -10.1 / -1.4 | 49.5/49.1/1.4/0.0 | -51.0/-8.0/-8.3/-8.3 | 1.00 | -0.24
SAW Tight Core | 36 | 7.0 | -11.3 | -23.9 / -5.7 | 56.6/42.5/0.9/0.0 | -31.6/-13.7/-13.9/-12.5 | 1.00 | -0.08
SAW Tight Core | 48 | 6.8 | -10.0 | -3.5 / -1.9 | 42.0/56.1/2.0/0.0 | -57.4/-11.6/-15.0/-12.6 | 1.00 | -0.10
SAW Split 250 | 36 | 8.2 | -10.4 | -21.4 / -7.7 | 65.6/33.6/0.8/0.0 | -43.5/-10.0/-9.5/-8.4 | 1.00 | -0.11
SAW Split 250 | 48 | 8.8 | -8.4 | -9.9 / -1.4 | 50.8/47.8/1.4/0.0 | -51.1/-10.2/-8.3/-8.3 | 1.00 | -0.17
SAW Wide Stack | 36 | 10.6 | -8.4 | -18.8 / -5.3 | 43.1/46.7/10.3/0.0 | -27.0/-7.9/-9.5/-7.4 | 1.00 | -0.30
SAW Wide Stack | 48 | 9.6 | -8.6 | -9.0 / -1.6 | 30.3/48.6/21.2/0.0 | -29.1/-6.3/-7.6/-7.4 | 1.00 | -0.43
```

### Lesart
- **Korrelation unter 150 Hz = 1,00** bei allen fünf Presets und beiden Noten: der Bass ist mono (LR4-Weiche der Engine bei 150 Hz bzw. 250 Hz bei SAW Split 250). Seite/Mitte im Band 20–150 Hz −27…−57 dB.
- **Seite/Mitte oberhalb:** Fat Saw Bass −8…−6 dB (breit), Wide Core −8…−9,5, Tight Core −11…−15 (schmaler gewollt), Wide Stack −6…−9,5; **SAW Split 250** hat bei C2 im Band 150–600 Hz −10,0 dB gegen −7,9 bei Wide Core (also 2 dB schmaler in diesem Band) und −43,5 gegen −29,2 dB unter 150 Hz.
- **Crest** 6,8…10,6 dB (Tight Core am geringsten, Wide Stack am höchsten); Spitzen −8,0…−11,3 dBFS bei Einzelnoten.
- **H2/H3** im Mitten-Signal: stark vom Preset abhängig (Fat Saw Bass C2 −3,1/−6,8 dB: kräftige Verzerrung; Core-Varianten C2 −21…−24 dB für H2, weil die Grundwelle durch `fund_remove` und den sauberen Sub getrennt ist).
- **Mono-Verlust** −0,1…−0,4 dB, kein Einbruch.
- Keine Änderung nötig; Hörfragen stehen in Checkliste 18f.
