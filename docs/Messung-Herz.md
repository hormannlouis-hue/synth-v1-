# Messung Herz: Rohklang des WT Synth (Stand 16a1f15, 22.12.2026)

Gerendert mit der echten Engine (48 kHz, Block 64), alle Effekte, Sub, Drift und Hüllkurven-Modulation aus, sofern nicht genannt. Nichts davon ist ein Hörurteil.

## 1. Aufbau
- Eine einzige Hauptquelle: ein Wavetable-Oszillator (mit Unisono 1-7), dazu Sub, Rauschen, Ring- und PM-Anteil. Es gibt keinen zweiten Wavetable-Oszillator.
- 131 Presets: 103 benutzen die Tabelle "Classic" (4 Frames: Sinus, Dreieck, Säge, Rechteck), 28 eine der 30 erzeugten Tabellen.
- 15 der 30 erzeugten Tabellen kommen in keinem Preset vor: Formant Wide, Formant Narrow, Pulse Soft, Skew Ramp, Fold Sine, Fold Saw, Fold Tri Bias, PM 1-1, Comb 3, Morph A, C, D, E, F, Grit 4.

## 2. Wavetables (Teiltöne 1-64, je Tabelle 32 Frames)
Abstand = mittlerer Pegelunterschied der Teiltöne in dB. Paarabstand = zum jeweils nächsten Frame der anderen Tabelle.
- Kleinste Paarabstände: Tilt Open/Tilt Close 1,1 dB (Close ist Open rückwärts), Grit 1/Tilt Open 1,7, Grit 2/Tilt Close 1,8, Grit 3/Grit 4 1,9, Grit 1/Grit 2 1,9, Grit 2/Grit 3 2,1, Comb 2/Comb 4 2,9.
- Wenig Weg vom ersten zum letzten Frame: Fold Saw 2,9 dB, Grit 4 5,8, Formant Wide 8,2, Formant E-I 8,6 (zum Vergleich Tilt Open 28,4, Comb 4 26,5).
- Größter Einzelschritt zwischen zwei Nachbar-Frames: Pulse Narrowing 20,3 dB, Fold Tri Bias 13,0, Pulse Soft 11,6, Fold Saw 9,6, Fold Sine 9,2.
- Alle Frames sind einzyklisch und statisch. Es gibt keine Tabelle aus aufgenommenem oder resynthetisiertem Material.

## 3. Lebendigkeit eines gehaltenen Tons (C3, Säge)
Schwankung der Teiltonpegel 1-12 über 4 s (Standardabweichung, 200-ms-Fenster):

| Einstellung | dB |
|---|---|
| 1 Stimme, nackt | 0,00 |
| 1 Stimme, Drift 5 ct | 0,02 |
| 1 Stimme, freier Drift, Varianz 0,5 | 0,02 |
| Unisono 3, 12 ct | 2,79 |
| Unisono 7, 20 ct | 6,54 |

Drift ändert die Tonhöhe, aber nicht die Klangfarbe: Ein einzelner Ton ist spektral völlig starr, Bewegung entsteht nur durch Unisono oder Modulation.

## 4. Filter (Säge C1, Cutoff 500 Hz, ohne Kompensation)

| Filter | Resonanz | Pegel 100-200 Hz | Spitze über Durchlass | bei 2 kHz |
|---|---|---|---|---|
| SVF | 0 / 0,3 / 0,6 / 0,9 / 1 | 0,0 / -1,6 / -4,0 / -6,5 / -7,4 dB | -0,3 / 6,3 / 16,0 / 23,9 / 25,5 dB | -24 bis -25 dB |
| Ladder | 0 / 0,3 / 0,6 / 0,9 / 1 | -6,6 / -8,6 / -11,9 / -14,5 / -15,4 dB | -2,1 / 0,3 / 5,4 / 15,7 / 22,6 dB | -53 bis -39 dB |
| Sallen-Key | 0 / 0,3 / 0,6 / 0,9 / 1 | -3,5 / -2,9 / -2,4 / -2,1 / -2,1 dB | -1,1 / -0,4 / 0,4 / 2,2 / 3,1 dB | -27 bis -18 dB |

Auffällig:
- Ladder und Sallen-Key verlieren schon bei Resonanz 0 Pegel (-6,6 und -3,5 dB). Vermutung: Eingangssättigung bei normalem Spielpegel.
- Die Resonanz des Sallen-Key ist bei diesem Spielpegel kaum da (höchstens 3 dB Spitze).

Klirr eines Sinus A2 (Cutoff 1 kHz, Resonanz 0,5): SVF -146 dB (völlig linear), Ladder mit Drive 0 schon -22 dB, Ladder mit Drive 1 -6 dB, Sallen-Key mit Drive 1 -8 dB.

## 5. Anschlag
Anstieg 10-90 % (Sinus A3): amp_a 1 ms = 0,8 ms, 5 ms = 4,8 ms, 20 ms = 15,7 ms. Kein nennenswertes Überschwingen.

## Grenzen
Eine Tonhöhe je Messung, ein Spielpegel, keine Vergleichsmessung an fremden Synths.
