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
