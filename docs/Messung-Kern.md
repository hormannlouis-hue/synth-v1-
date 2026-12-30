# Messung Kern (Kern-Umbau, sechs Schritte)

Auftrag vom 22.12., Grundlage `docs/Neon_WT-Synth_Kern-Umbau.pdf` und `docs/Messung-Herz.md`. Alle Zahlen: 48 kHz, Linux/GCC, Motor ohne Effekte, wenn nichts anderes dasteht.
Tabellen erzeugt mit `WTSynthCoreTests measure <filter|osc2|tables|attack|drift|cpu>`. **Nichts davon ist gehört.**

## 1. Filter (Neon M1)

Neu: `f2_type` 3 = Ladder v2, 4 = Sallen-Key v2, dazu `svf_res_comp` für Filter 1 (0,5 = wie bisher). Typ 1 und 2 sind unverändert.

**Was sich gegenüber Neon und dem Prototyp geändert hat**
- *Ladder-Durchlass:* höchstens 0,8 dB unter dem linearen Filter (Ziel 1 dB). Neons „−1,0 dB“ ist auch linear nicht möglich (−1,5 dB).
- *Spitze bei Resonanz 1:* Ladder v2 25,6 dB über dem eigenen Durchlass, Sallen-Key v2 25,1 dB, bei 0,9 14,9 dB. Der Prototyp ist damit bestätigt.
- *Drive-Formel:* `pre^0,85` senkt eine Säge in normaler Lautstärke bei Drive 1 um 4,4 dB (Pegel gegen Drive 0: 0,0/−0,2/−1,5/−3,0/−4,4). Gebaut ist deshalb die an der Messung ausgerichtete Kurve `sqrt((1 + pre²/22,4)/(1 + 1/22,4)) / pre`: 1,4 dB (Ladder) bzw. 1,2 dB (Sallen-Key) Gesamtweg, also knapp ±1 dB. Bei halb so lautem Eingang steigt der Pegel um bis zu 2,7 dB; eine feste Kurve kann nicht beide Eingangspegel gleich halten.
- *H2 im Sallen-Key:* Vorspannung 0,15 vor der Sättigung, danach 10-Hz-Hochpass gegen den Gleichanteil. H2 −25 dB bei Drive 0,5 (Ziel ≥ −35), auch ohne Drive −36 dB.
- *Aliasing:* die Sättigung am Eingang läuft immer mit ADAA 1. Ordnung wie `pre_sat`. Bei Drive 1 C5 −56/−59 dB, C6 −50/−53 dB, rund 15 dB besser als Typ 1/2.
- *Hörpunkt:* Sallen-Key v2 schwingt bei Resonanz 1 mit rms 1,7, das ist rund 10 dB lauter als die Säge selbst. Bis 0,9 ist er zahm.

Saege C1 (rms 0,5), Cutoff 500 Hz, Drive 0. Durchlass = Mittel der Teiltoene 100-200 Hz, Spitze = lautester Teilton, dB gegen den Eingang; in Klammern linear (1/1000 Pegel).

| Filter | Res 0 | 0,3 | 0,6 | 0,9 | 1,0 |
|---|---|---|---|---|---|
| Ladder Durchlass | -6.5 (-1.5) | -8.7 (-6.0) | -12.0 (-9.8) | -14.7 (-12.6) | -15.5 (-13.4) |
| Ladder Spitze | -2.6 (-0.1) | -7.8 (-3.6) | -6.7 (-0.2) | 1.0 (12.0) | 7.0 (14.3) |
| Sallen-Key Durchlass | -3.5 (-0.8) | -2.9 (-0.0) | -2.5 (0.5) | -2.3 (0.8) | -2.3 (0.8) |
| Sallen-Key Spitze | -1.3 (-0.0) | -1.2 (0.0) | -1.2 (2.7) | -0.1 (14.0) | 0.8 (28.5) |
| Ladder v2 Durchlass | -2.3 (-1.5) | -6.6 (-6.1) | -10.4 (-9.9) | -13.2 (-12.6) | -13.9 (-13.5) |
| Ladder v2 Spitze | -0.4 (-0.1) | -4.4 (-3.6) | -1.0 (-0.1) | 10.9 (13.3) | 11.7 (16.8) |
| Sallen-Key v2 Durchlass | -1.4 (-0.9) | -0.6 (-0.2) | -0.1 (0.4) | 0.1 (0.6) | 0.2 (0.7) |
| Sallen-Key v2 Spitze | -0.8 (-0.4) | -0.6 (-0.2) | 2.2 (2.8) | 14.9 (15.9) | 25.1 (24.6) |

Drive (Resonanz 0,3, Cutoff 2 kHz): Pegel einer Saege C2 in dB gegen Drive 0; Klirr mit Sinus 110 Hz, Spitze 0,5, Cutoff 1 kHz, Resonanz 0,5.

| Filter | Drive | Pegel | Pegel (halb so laut) | THD | H2 | H3 |
|---|---|---|---|---|---|---|
| Ladder | 0.00 | +0.0 | +0.0 | -33 | -240 | -33 |
| Ladder | 0.25 | +0.6 | +2.8 | -18 | -240 | -19 |
| Ladder | 0.50 | -0.5 | +3.0 | -13 | -240 | -13 |
| Ladder | 0.75 | -1.5 | +2.5 | -10 | -240 | -11 |
| Ladder | 1.00 | -2.3 | +1.9 | -8 | -240 | -10 |
| Sallen-Key | 0.00 | +0.0 | +0.0 | -29 | -240 | -29 |
| Sallen-Key | 0.25 | +0.6 | +2.7 | -18 | -240 | -18 |
| Sallen-Key | 0.50 | -0.3 | +2.9 | -13 | -240 | -14 |
| Sallen-Key | 0.75 | -1.3 | +2.5 | -11 | -240 | -12 |
| Sallen-Key | 1.00 | -2.1 | +2.0 | -10 | -240 | -11 |
| Ladder v2 | 0.00 | +0.0 | +0.0 | -46 | -240 | -46 |
| Ladder v2 | 0.25 | -0.4 | +0.6 | -29 | -240 | -29 |
| Ladder v2 | 0.50 | -0.9 | +1.4 | -21 | -240 | -21 |
| Ladder v2 | 0.75 | -1.2 | +2.0 | -17 | -240 | -17 |
| Ladder v2 | 1.00 | -1.4 | +2.5 | -14 | -240 | -14 |
| Sallen-Key v2 | 0.00 | +0.0 | +0.0 | -35 | -36 | -47 |
| Sallen-Key v2 | 0.25 | -0.4 | +0.7 | -26 | -28 | -30 |
| Sallen-Key v2 | 0.50 | -0.7 | +1.5 | -21 | -25 | -22 |
| Sallen-Key v2 | 0.75 | -1.0 | +2.2 | -17 | -25 | -18 |
| Sallen-Key v2 | 1.00 | -1.2 | +2.7 | -15 | -25 | -15 |

Aliasing: schlechtester Bin neben den Teiltoenen in dB gegen den staerksten Teilton (Saege, Cutoff 16 kHz, 48 kHz).

| Filter | Drive | C5 | C6 | C7 |
|---|---|---|---|---|
| Ladder | 0.0 | -66 | -59 | -54 |
| Ladder | 0.5 | -45 | -38 | -33 |
| Ladder | 1.0 | -41 | -35 | -30 |
| Sallen-Key | 0.0 | -59 | -52 | -48 |
| Sallen-Key | 0.5 | -48 | -41 | -36 |
| Sallen-Key | 1.0 | -45 | -38 | -33 |
| Ladder v2 | 0.0 | -97 | -91 | -86 |
| Ladder v2 | 0.5 | -65 | -59 | -55 |
| Ladder v2 | 1.0 | -56 | -50 | -45 |
| Sallen-Key v2 | 0.0 | -96 | -89 | -85 |
| Sallen-Key v2 | 0.5 | -67 | -60 | -57 |
| Sallen-Key v2 | 1.0 | -59 | -53 | -48 |

Selbstschwingung (Impuls, Resonanz 1, rms nach 1,5 s):

| Filter | 60 Hz | 500 Hz | 2 kHz | 8 kHz | 21,6 kHz |
|---|---|---|---|---|---|
| Ladder v2 | 0.06 | 0.17 | 0.17 | 0.16 | 0.10 |
| Sallen-Key v2 | 1.72 | 1.71 | 1.71 | 1.71 | 1.71 |

Filter 1, svf_res_comp: Pegel (rms) einer Saege C2, Cutoff 400 Hz, in dB gegen Resonanz 0.

| svf_res_comp | Res 0,3 | 0,6 | 0,9 |
|---|---|---|---|
| 0.0 | +1.6 | +4.0 | +8.7 |
| 0.5 | -1.0 | -1.0 | +1.2 |
| 1.0 | -3.5 | -6.0 | -6.3 |

## 2. Zweiter Oszillator (Neon M6, Option B)

Ein Oszillator je Stimme, ohne eigenes Unisono, vor Filter 1. Er liest aus einem `WavetableSet` (eigenes Paar, nur gebaut, wenn er gebraucht wird; Puls und „Classic“ teilen sich eine gemeinsame Tabelle). Der Puls ist die Differenz zweier um die Pulsbreite versetzter Sägen.

- *Pegel 0 ist bitgleich* zu vorher, auf jedem Weg und bei jeder anderen Einstellung (Test).
- *Mix:* gleich laut wie Oszillator 1 bei Pegel 1, mittig, hinter der Unisono-Summe. Mix braucht kein Oversampling.
- *PM:* Hub 0,35 Zyklen effektiv bei Pegel 1 und Sinus. Als Modulator wird er zwei Oktaven dunkler gelesen.
- *Ring:* blendet von Osz. 1 auf das Produkt über.
- *Sync:* Osz. 2 wird von Osz. 1 zurückgesetzt und dazugemischt, mit Stufenkorrektur. Nur Osz. 2 rechnet dabei mit 2×; mit Osz. 1 im 2×-Weg kostete derselbe Klang bei Unisono 7 662 statt 181 ms/s.
- *Modulationsziele* 22–25: Pegel, Tonhöhe (12 Halbtöne), Position (0,5), Pulsbreite (0,45) bei Tiefe 1.
- *Hörpunkt:* PM mit einem Puls als Modulator bleibt rau (C4/C5 −53 dB auch mit 2×), mit Sinus ist PM sauber.

Aliasing: schlechtester Bin neben den Teiltoenen in dB gegen den staerksten (44,1 kHz, Osz. 1 = Saege, Filter offen, Osz. 2 = Puls 50 %, Level 1).

| Weg | Osz. 2 | osc_os | C4 | C5 | C6 |
|---|---|---|---|---|---|
| Mix | Puls +12 | - | -97 | -93 | -98 |
| PM | Sinus 0 | aus | -87 | -71 | -52 |
| PM | Sinus 0 | 2x | -93 | -83 | -66 |
| PM | Sinus +12 | aus | -65 | -54 | -65 |
| PM | Sinus +12 | 2x | -79 | -66 | -78 |
| PM | Puls 0 | aus | -37 | -37 | -44 |
| PM | Puls 0 | 2x | -53 | -53 | -58 |
| Ring | Sinus +12 | aus | -93 | -97 | -93 |
| Ring | Sinus +12 | 2x | -93 | -97 | -93 |
| Ring | Puls +12 | aus | -71 | -63 | -54 |
| Ring | Puls +12 | 2x | -84 | -76 | -68 |
| Sync | Puls +7 | aus | -59 | -53 | -46 |
| Sync | Puls +7 | 2x | -76 | -71 | -65 |
| Sync | Saege +7 | aus | -60 | -54 | -47 |
| Sync | Saege +7 | 2x | -77 | -72 | -66 |

CPU (nur Motor, 16 Stimmen, ms je s Audio, bester von 3; Richtwert dieses Containers).

| Unisono | ohne | Mix | PM | Ring | Sync |
|---|---|---|---|---|---|
| 1 | 38 | 77 | 155 | 139 | 117 |
| 7 | 143 | 141 | 374 | 320 | 220 |

## 3. Wavetables: Bank „Core“ (Neon M5)

22 Tabellen, in `wt_table` und `osc2_table` hinten angehängt („Core …“, Index 31–52 in `wt_table`). Die alten Tabellen sind unverändert.

- *Bauweise:* Jede Tabelle besteht aus Teiltonpegeln über **einem** Phasensatz, der in allen ihren Frames gleich ist. Beim Überblenden kann sich dadurch kein Teilton auslöschen. Der Phasensatz wird je Tabelle auf eine niedrige Spitze gesucht (Clip-Iteration, eigene Umsetzung).
- *Pegel:* RMS 0,50 in jedem Frame, Spitze höchstens 1,0 auf jeder Mip-Stufe. Wo beides zusammen nicht geht (Crest über 6 dB), gilt die Spitze: Vocal, Wavefold, Glass, PM und Formant A-O gehen bis 0,43–0,47, Phase Dispersed Saw am Anfang bis 0,28.
- *Aussortiert:* „Grit 2“. Ohne die Zufallsphasen, die man bei einem ruhenden Klang nicht hört, war es mit 0,3 dB Abstand ein Zwilling von „Tilt Open“. Deshalb 22 statt 23 Tabellen. Kleinster Abstand jetzt 3,6 dB.
- *Phase Dispersed Saw:* 64 Frames und π/800. Tiefste Senke beim Überblenden −1,6 dB (erlaubt −3). Crest-Weg 5,0 bis 10,8 dB, die Pegel der Teiltöne bleiben gleich.
- *Abweichungen von Neons Zielen:* Weg erster zu letzter Frame unter 16 dB bei Vocal (7,0), Comb Glide (8,0), Wavefold (13,5), PM 1-2 (11,7) und den Formanten (10–11). Bei wandernden Gipfeln sagt dieser Wert wenig, weil Anfang und Ende sich ähneln; die Summe aller Schritte steht daneben. Größter Einzelschritt 9,1 dB (Pulse Narrowing, vorher 26,2), sonst höchstens 4,7. Basic Shapes hat nur 4 Frames und springt deshalb mehr.
- *Weitere Änderungen an Neons Rezepten:* Comb Glide mit Boden 0,05 statt 0,15; Dreieck in Basic Shapes mit gleichphasigen Teiltönen (gleicher Klang, andere Wellenform), sonst löscht der Übergang zur Säge jeden zweiten ungeraden Teilton.
- *Laden:* rund 0,3 s beim ersten Aufruf einer Tabelle (Message-Thread), danach etwa 0,1 s.

Teiltöne 1–64, Boden 80 dB unter dem stärksten, Paarabstand wie in `Messung-Herz.md` (jeder 4. Frame, Mittel beider Richtungen).

| Nr. | Tabelle | Frames | Weg (dB) | Summe aller Schritte (dB) | groesster Schritt (dB) | bei Frame | Crest min-max (dB) | RMS min-max | Ueberblendung, tiefste Senke (dB) | naechste Tabelle | Paarabstand (dB) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | Basic Shapes | 4 | 25.0 | 75 | 37.7 | 2 | 0.1-4.8 | 0.50-0.50 | 0.0 | Saw to Square | 7.9 |
| 1 | Tilt Open | 32 | 31.3 | 31 | 1.1 | 31 | 3.3-3.8 | 0.50-0.50 | -0.0 | Phase Dispersed Saw | 5.8 |
| 2 | Formant A-O | 32 | 10.9 | 17 | 0.8 | 1 | 5.0-6.5 | 0.46-0.50 | -0.0 | Formant E-I | 5.4 |
| 3 | Formant E-I | 32 | 10.2 | 17 | 0.6 | 31 | 4.3-5.5 | 0.50-0.50 | -0.0 | Formant A-O | 5.4 |
| 4 | Saw to Square | 32 | 25.5 | 25 | 1.0 | 21 | 0.1-4.8 | 0.50-0.50 | 0.0 | Pulse Narrowing | 4.5 |
| 5 | Square to Hollow | 32 | 25.2 | 25 | 1.0 | 23 | 0.1-2.8 | 0.50-0.50 | 0.0 | Saw to Square | 9.8 |
| 6 | Pulse Narrowing | 32 | 30.4 | 195 | 9.1 | 6 | 3.8-6.1 | 0.49-0.50 | -0.0 | Saw to Square | 4.5 |
| 7 | PM 1-2 | 32 | 11.7 | 27 | 1.7 | 13 | 3.0-6.4 | 0.47-0.50 | -0.0 | Wavefold Smooth | 6.0 |
| 8 | PM 2-3 | 32 | 23.0 | 31 | 2.8 | 1 | 3.0-6.6 | 0.46-0.50 | -0.0 | Wavefold Smooth | 7.3 |
| 9 | Comb 2 | 32 | 27.1 | 27 | 0.9 | 1 | 2.5-4.8 | 0.50-0.50 | 0.0 | Phase Dispersed Saw | 6.6 |
| 10 | Comb 4 | 32 | 38.0 | 38 | 1.3 | 12 | 4.0-5.4 | 0.50-0.50 | -0.0 | Comb 2 | 7.6 |
| 11 | Morph B | 32 | 20.1 | 64 | 2.5 | 12 | 4.3-5.7 | 0.50-0.50 | -0.0 | Spectral Glass | 12.0 |
| 12 | Phase Dispersed Saw | 64 | 0.0 | 0 | 0.0 | 26 | 5.0-10.8 | 0.28-0.50 | -1.6 | Comb Glide | 3.6 |
| 13 | Analog Warmth | 32 | 22.3 | 25 | 1.8 | 31 | 1.9-2.6 | 0.50-0.50 | 0.0 | Wavefold Smooth | 4.4 |
| 14 | Vocal A-E-I-O-U | 32 | 7.0 | 49 | 3.9 | 18 | 5.5-7.2 | 0.43-0.50 | -0.0 | Reed Nasal | 10.3 |
| 15 | Wavefold Smooth | 32 | 13.5 | 33 | 3.7 | 28 | 2.6-6.8 | 0.45-0.50 | -0.0 | Analog Warmth | 4.4 |
| 16 | Comb Glide | 32 | 8.0 | 97 | 4.7 | 6 | 4.8-4.9 | 0.50-0.50 | 0.0 | Phase Dispersed Saw | 3.6 |
| 17 | Harmonic Stack | 32 | 45.3 | 48 | 2.7 | 19 | 3.0-5.1 | 0.50-0.50 | 0.0 | Analog Warmth | 7.5 |
| 18 | Metallic Bell | 32 | 27.9 | 42 | 2.1 | 1 | 3.2-5.3 | 0.50-0.50 | -0.0 | Analog Warmth | 5.3 |
| 19 | Reed Nasal | 32 | 23.6 | 25 | 1.1 | 13 | 3.3-3.8 | 0.50-0.50 | -0.0 | Analog Warmth | 6.4 |
| 20 | Bowed String | 32 | 20.9 | 90 | 3.3 | 13 | 3.2-3.5 | 0.50-0.50 | -0.0 | Spectral Glass | 7.8 |
| 21 | Spectral Glass | 64 | 30.6 | 113 | 4.3 | 15 | 3.0-6.8 | 0.45-0.50 | -0.0 | Formant A-O | 7.0 |

## 4. Anschlag (Neon M3)

- *Filterhüllkurve feiner nachführen:* bringt messbar etwas. Bei 1 ms Attack und +5 Oktaven liegt der Fehler des 16er-Rasters nur 9–13 dB unter dem Signal, mit Nachführung alle 2 Samples bei −31 bis −35 dB. Der Anschlag wird dabei etwas dunkler und glatter (Schwerpunkt der ersten 4 ms 179 → 159 Hz bei C2), weil die Stufen selbst Höhen erzeugen. Gebaut als Schalter `flt_env_fine` (Standard aus, sonst wären alte Presets nicht mehr bitgleich). Eine ruhende Hüllkurve kostet nichts.
- *`flt_attack_curve`:* wie Amp / Analog / S-Kurve.
- *`env_decay_shape`* (−1 bis +1, beide Hüllkurven, nur Decay): −1 fällt schneller, 0 ist die bisherige Kurve, etwa +0,6 ist linear, +1 hält und fällt spät.
- *`phase_mode`:* wie bisher / Reset mit Winkel (`phase_angle`) / Zufall / frei laufend. „Frei laufend“ rechnet die Phase aus der Zeit seit dem Start, ist also bei jeder Blockgröße gleich.

Filterhuellkurve: Fehler gegen Nachfuehrung in jedem Sample (dB re Signal), Cutoff 100 Hz, +5 Oktaven, Saege.

| Anstieg | Note | Fenster | alle 16 (heute) | alle 8 | alle 4 | alle 2 |
|---|---|---|---|---|---|---|
| 1 ms | 36 | 0-10 ms | -8.9 | -15.0 | -22.0 | -31.5 |
| 1 ms | 60 | 0-10 ms | -13.0 | -18.8 | -25.8 | -35.2 |
| 3 ms | 36 | 0-10 ms | -11.2 | -18.3 | -25.5 | -35.0 |
| 3 ms | 60 | 0-10 ms | -15.5 | -22.4 | -29.6 | -39.1 |
| 10 ms | 36 | 0-10 ms | -16.0 | -23.5 | -30.8 | -40.4 |
| 10 ms | 60 | 0-10 ms | -16.2 | -24.3 | -31.7 | -41.3 |

| Anstieg 1 ms, Note | Helligkeit (Schwerpunkt 0-4 ms) alle 16 | alle 4 | jedes Sample |
|---|---|---|---|
| 36 | 179 Hz | 162 Hz | 159 Hz |
| 48 | 241 Hz | 212 Hz | 206 Hz |
| 60 | 400 Hz | 363 Hz | 354 Hz |

| Abfall-Form (Decay 400 ms, Sustain 0) | -6 dB nach | -12 dB nach | -40 dB nach |
|---|---|---|---|
| -1.0 | 16 ms | 32 ms | 103 ms |
| -0.5 | 23 ms | 45 ms | 149 ms |
| +0.0 | 41 ms | 81 ms | 267 ms |
| +0.5 | 135 ms | 238 ms | 391 ms |
| +1.0 | 334 ms | 373 ms | 399 ms |

| Startphase | Korrelation wiederholter Anschlaege (10 ms, C3-Saege, 12 Noten) |
|---|---|
| wie bisher | 1.00 |
| Reset | 1.00 |
| Zufall | 0.09 |
| frei laufend | -0.04 |

CPU (16 Stimmen, Unisono 1, ms je s Audio)

| alle 16 | alle 4 | jedes Sample |
|---|---|---|
| 52 | 53 | 58 |

## 5. Lebendiger Einzelton (Neon M4): `timbre_drift`

Vier langsame, nicht periodische Zufallsläufe je Stimme (zwei Einpol-Tiefpässe, 0,4 und 1,6 Hz, laufen über Noten hinweg weiter, Start deterministisch):

1. *Wavetable-Position:* höchstens ±0,05 (Effektivwert), je Tabelle und Stelle so skaliert, dass sie bis zu 60 % der gewünschten Bewegung liefert. Wie stark die Teiltöne dort auf die Position antworten, misst `WavetableSet` beim Bauen der Tabelle (`motionAt`).
2. *Pegelkräuselung:* den Rest liefert ein zweiter, leiser Lesezugriff, 0,21 Perioden versetzt. Er hebt einige Teiltöne an und senkt andere, unabhängig von der Tabelle. Das ist der Ersatz für `osc_warp`, das von 0 aus nicht negativ werden kann.
3. *Sättigungs-Vorspannung:* ±0,06 höchstens, vor `pre_sat` und vor den Filtertypen 3 und 4, der Gleichanteil wird wieder abgezogen. Wirkt nur, wenn dort gesättigt wird.
4. *Tonhöhe:* höchstens ±1,5 Cent.

Ziel war 0,4–0,6 dB bei 0,5 und 0,8–1,2 dB bei 1,0 (Teiltöne 1–12, 200-ms-Fenster, 4 s, C3). **Im Mittel über die Noten halten das alle 22 Core-Tabellen und die alte Säge ein.** Ein einzelner Ton streut stärker (Klammern): In 4 Sekunden kommt ein langsamer Zufallslauf mal weiter und mal weniger weit. Gemessen wird bei Position 0,5, an anderen Positionen kann der Wert abweichen.

Mittel aus 8 Noten (kleinster-groesster Einzelton), C3, 4 s, 200-ms-Fenster, Teiltoene 1-12, dB

| Tabelle | Position | 0 | 0,5 | 1,0 |
|---|---|---|---|---|
| Classic (Saege) | 0.67 | 0.00 | 0.44 (0.35-0.60) | 0.89 (0.70-1.20) |
| Basic Shapes | 0.50 | 0.00 | 0.46 (0.37-0.60) | 0.91 (0.72-1.19) |
| Tilt Open | 0.50 | 0.00 | 0.55 (0.45-0.67) | 1.10 (0.89-1.35) |
| Formant A-O | 0.50 | 0.00 | 0.54 (0.44-0.67) | 1.08 (0.87-1.33) |
| Formant E-I | 0.50 | 0.00 | 0.54 (0.45-0.67) | 1.07 (0.90-1.35) |
| Saw to Square | 0.50 | 0.00 | 0.54 (0.45-0.67) | 1.09 (0.91-1.33) |
| Square to Hollow | 0.50 | 0.00 | 0.52 (0.44-0.65) | 1.04 (0.87-1.30) |
| Pulse Narrowing | 0.50 | 0.00 | 0.47 (0.38-0.62) | 0.94 (0.75-1.24) |
| PM 1-2 | 0.50 | 0.00 | 0.50 (0.42-0.65) | 1.01 (0.86-1.31) |
| PM 2-3 | 0.50 | 0.00 | 0.47 (0.37-0.61) | 0.93 (0.73-1.23) |
| Comb 2 | 0.50 | 0.00 | 0.53 (0.43-0.66) | 1.06 (0.87-1.31) |
| Comb 4 | 0.50 | 0.00 | 0.55 (0.45-0.68) | 1.09 (0.90-1.34) |
| Morph B | 0.50 | 0.00 | 0.54 (0.45-0.67) | 1.06 (0.90-1.34) |
| Phase Dispersed Saw | 0.50 | 0.00 | 0.56 (0.45-0.69) | 1.13 (0.90-1.39) |
| Analog Warmth | 0.50 | 0.00 | 0.54 (0.46-0.66) | 1.07 (0.91-1.31) |
| Vocal A-E-I-O-U | 0.50 | 0.00 | 0.44 (0.36-0.59) | 0.88 (0.71-1.18) |
| Wavefold Smooth | 0.50 | 0.00 | 0.47 (0.38-0.60) | 0.93 (0.75-1.19) |
| Comb Glide | 0.50 | 0.00 | 0.51 (0.41-0.64) | 1.01 (0.82-1.29) |
| Harmonic Stack | 0.50 | 0.00 | 0.50 (0.42-0.62) | 0.97 (0.78-1.19) |
| Metallic Bell | 0.50 | 0.00 | 0.52 (0.44-0.66) | 1.04 (0.87-1.31) |
| Reed Nasal | 0.50 | 0.00 | 0.53 (0.45-0.66) | 1.06 (0.90-1.30) |
| Bowed String | 0.50 | 0.00 | 0.52 (0.44-0.65) | 1.03 (0.87-1.33) |
| Spectral Glass | 0.50 | 0.00 | 0.54 (0.43-0.67) | 1.07 (0.85-1.33) |

## 6. Presets „Kern“, Paare, CPU

- *20 Presets* (Programme 134–153, Reiter „Kern“): 12 Klänge und 4 Paare „alt“/„neu“. Alle ohne Hall, Echo, Chorus, Disperser, Verzerrung und Arpeggiator (Test). Jeder der 12 nutzt mindestens zwei der neuen Bausteine (Test).
- *Pegel:* alle 20 auf −22,5 LU, Spitzen höchstens −9,3 dBFS (Akkord). Bässe bei C2 gemessen, der Rest bei C4.
- *Paare:* „alt“ und „neu“ unterscheiden sich nur in dem, was sie vergleichen (Test). So gespielt, wie sie gehört werden sollen, sind sie auf 0,1 LU gleich laut. Beide Ladder-Versionen haben „Bass halten“ auf 0,75, weil sie der alte Ladder in den Presets auch hat; ohne sie wäre „neu“ bei gleichen Reglern knapp 7 LU leiser.
- *Würfel:* `wt_table` und `f2_type` reichen jetzt bis zu den neuen Einträgen. „BAS“ zählt als Bass. Paare sind wie bisher nie Vorbild.
- *Geänderte Prüfung (bitte lesen):* Der Test „Würfel-Nachpegeln auf 0,5 LU genau“ fiel, weil derselbe Startwert durch die neuen Presets jetzt „PAD Crystal Glass“ trifft. Dieser Klang hat Zufallsphasen und liegt bei acht gleichen Noten bis zu 5 LU auseinander. Der Test schätzte diese Streuung aus zwei Noten, jetzt in solchen Fällen aus acht. Klänge ohne Zufall sind weiter an 0,5 LU gebunden. **Folge für dich:** bei solchen Klängen kann auch der Würfel selbst um 2–3 LU danebenliegen, weil er nur eine Note misst.

| Preset | Material | out_trim | Spitze dBFS | RMS dBFS | Lautheit LU | Crest dB | Mono-Verlust dB |
|---|---|---|---|---|---|---|---|
| BAS Leiter Tief | Note 36 | +6.0 | -14.0 | -22.9 | -22.5 | 8.9 | 0.00 |
| BAS Knurr | Note 36 | +3.4 | -15.8 | -23.3 | -22.5 | 7.5 | 0.00 |
| BAS Holzrohr | Note 36 | +8.7 | -15.4 | -23.0 | -22.5 | 7.6 | 0.00 |
| BAS Stahlseil | Note 36 | +4.7 | -15.2 | -25.6 | -22.5 | 10.4 | 0.00 |
| LED Stimme | Note 60 | +3.9 | -18.5 | -26.7 | -22.5 | 8.2 | 0.00 |
| LED Zungenschlag | Note 60 | +0.5 | -19.4 | -25.3 | -22.5 | 6.0 | 0.00 |
| LED Rohrblatt | Note 60 | +5.2 | -19.4 | -27.0 | -22.5 | 7.6 | 0.00 |
| LED Glasdraht | Note 60 | +2.9 | -16.2 | -26.5 | -22.5 | 10.3 | 0.00 |
| PAD Streicher Nah | Note 60 | +3.1 | -18.1 | -26.0 | -22.5 | 7.9 | 0.30 |
| PAD Streicher Nah | Akkord C3-E3-G3-B3 | +3.1 | -9.3 | -20.3 | -16.5 | 11.0 | 0.25 |
| PAD Dunst | Note 60 | -0.4 | -18.9 | -27.0 | -22.5 | 8.1 | 0.37 |
| PAD Dunst | Akkord C3-E3-G3-B3 | -0.4 | -9.6 | -19.8 | -17.4 | 10.2 | 0.21 |
| PLK Zupfdraht | Note 60 | +13.4 | -13.1 | -29.7 | -22.5 | 16.7 | 0.00 |
| PLK Metallstab | Note 60 | +7.2 | -14.4 | -29.5 | -22.5 | 15.2 | 0.00 |
| BAS Paar Ladder alt | Note 36 | +7.6 | -15.3 | -23.0 | -22.5 | 7.7 | 0.00 |
| BAS Paar Ladder neu | Note 36 | +5.4 | -12.2 | -23.6 | -22.5 | 11.3 | 0.00 |
| BAS Paar Sallen-Key alt | Note 36 | +5.6 | -14.8 | -23.1 | -22.5 | 8.3 | 0.00 |
| BAS Paar Sallen-Key neu | Note 36 | +4.3 | -12.1 | -23.5 | -22.5 | 11.3 | 0.00 |
| LED Paar Einzelton alt | Note 60 | +4.2 | -21.2 | -24.9 | -22.5 | 3.7 | 0.00 |
| LED Paar Einzelton neu | Note 60 | +4.1 | -20.8 | -25.0 | -22.5 | 4.1 | 0.00 |
| LED Paar Osz alt | Note 60 | +4.2 | -20.5 | -24.9 | -22.5 | 4.4 | 0.00 |
| LED Paar Osz neu | Note 60 | +2.9 | -19.5 | -25.9 | -22.5 | 6.4 | 0.00 |

**CPU.** Nur der Motor, Block 512, 48 kHz, Millisekunden je Sekunde Audio (10 ms = 1 % eines Kerns). Kleinster Wert aus vier Durchläufen; der Container schwankt um rund ±25 %, einzelne Unterschiede unter 20 % sagen nichts. Richtwerte, nicht auf deinem Rechner gemessen.

| Stimmen | Unisono | alles Neue aus | alter Filter 2 (Ladder) an | alles Neue an, Osz. 2 gemischt | alles Neue an, Osz. 2 als PM (2x) | nur Ladder v2 | nur Osz. 2 (Mix) | nur timbre_drift |
|---|---|---|---|---|---|---|---|---|
| 8 | 1 | 27 | 38 | 77 | 113 | 57 | 43 | 39 |
| 8 | 7 | 75 | 89 | 177 | 324 | 103 | 86 | 115 |
| 16 | 1 | 52 | 75 | 151 | 221 | 89 | 75 | 61 |
| 16 | 7 | 134 | 178 | 337 | 647 | 204 | 166 | 222 |
