# Messung Ausgangslage (Paket 0, Stand vor Paket 1)

Werkzeug: `WTSynthMeasure` (`Tests/MeasureBench.cpp`, eigener CMake-Target, kein ctest, keine Pass/Fail-Schwellen).
Es rendert Presets **offline durch den echten `WTSynthProcessor`** (48 kHz, Note-on Velocity 110, 2,0 s gehalten, 3,0 s gerendert,
Blockgröße 512; zusätzlich Kontrolle Block 64/512/1024 bitgleich) und schreibt WAVs (24 Bit stereo) plus diese Tabellen.
Aufruf: `./build/WTSynthMeasure <wav-ordner> docs/Messung-Ausgangslage.tabellen.md [fast]` (`fast` = Aliasing-Sweep in Sechserschritten).
Die WAVs liegen nicht im Repo (6,7 MB); sie entstehen bei jedem Lauf.

**Status:** gebaut, lokal gemessen (Linux GCC). Alles unten sind Messwerte, **kein Hörurteil**. Korridore sind die Richtwerte aus
`docs/Neon_Bass-…pdf` (dort ausdrücklich „abgeleitete QA-Richtwerte“, keine Normen) und `docs/Sound-Plan.md`.

## Metriken (Definitionen, damit die Zahlen reproduzierbar lesbar sind)
- **f0-Drift:** Spitzenfrequenz (parabolisch, FFT 2^15, Hann) im Fenster 0,30–0,98 s gegen 1,00–1,68 s, in Cent. **f0-Pegel B−A:** Pegeländerung desselben f0-Bins (bei abklingenden Klängen = Abklingen, nicht Instabilität).
- **H2/H3:** höchster Bin im Band ±3 % um 2·f0 bzw. 3·f0, dB relativ zum f0-Bin, Fenster A (0,30–0,98 s). Korridor Neon: −20…−6 dB.
- **Spitze / True Peak:** Spitze über beide Kanäle; True Peak = 4× gefenstertes Sinc (nur Zwischenphasen nahe Spitzen). Korridor: Preset-Spitze ≤ −5 dBFS, TP ≤ −0,3 dBTP.
- **RMS / Crest Sustain:** Fenster 0,5–1,5 s, Stereo-Leistung; Crest = Spitze/RMS im selben Fenster (Korridor Bass 3–8 dB; bei abklingenden 808 nicht aussagekräftig).
- **LDR (unbewertet):** schnellstes 50-ms-RMS (erste 0,6 s) gegen RMS über 0–2 s. Nicht K-bewertet (Neon warnt vor K-Gewichtung bei Subs).
- **Korrelation < 150 Hz:** Pearson L/R nach LR-artigem Butterworth-Tiefpass 4. Ordnung 150 Hz, 0,1–1,5 s (Korridor ≥ +0,95); **breitbandig** analog (Korridor Gesamtpatch ≥ +0,3). **Mono-Verlust:** Leistung von (L+R)/2 gegen mittlere Kanalleistung (Korridor < 0,5 dB).
- **DC:** Mittelwert beider Kanäle über 1,0–2,0 s (Korridor < −80 dBFS). Achtung: enthält auch sub-Hz-Schwebungen, ist also nicht rein „Gleichanteil“.
- **Schwerpunkt:** Spektralschwerpunkt (Mono, 8192-Fenster) bei 0,05/0,4/1,0/1,8 s; **max/min** als grobes Maß für Bewegung (Spectral Flux).
- **Bandenergie:** Anteil je Band (Mono, Fenster A); **Seite/Mitte:** Leistungsverhältnis S/M je Band (S = (L−R)/2, M = (L+R)/2).
- **Pegelverlauf:** 50-ms-RMS (Mono) relativ zum Maximum bei 0,1…2,0 s.
- **Frequenz-Spur:** Abstand aufeinanderfolgender steigender Nulldurchgänge (interpoliert); nur bei Sinus-Bass sinnvoll.
- **Aliasing:** chromatisch C1–C5, **stationär** gerendert (Filter-Hüllkurve und Pitch-Drop aus, Amp-Sustain 1, sonst stehen Hüllkurven-Seitenbänder im Ergebnis), schlechtester Bin > 1 kHz, der nicht auf einem Vielfachen von f0/2 liegt (±4 Bins), in dBFS. Mit Unisono 7 ist der Wert **nicht** als Aliasing lesbar (verstimmte Stimmen erzeugen legitime nicht-harmonische Teiltöne); deshalb zusätzlich Fat Saw mit Unisono 1 (Breite 0).

## Ergebnis-Tabellen (Roh)

| Preset | Note | f0 Hz | f0-Drift 0,3→1,0 s (ct) | f0-Pegel B−A (dB) | H2 (dB) | H3 (dB) | Spitze dBFS | True Peak dBTP | RMS dBFS (0,5–1,5 s) | Crest Sustain dB | LDR dB |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Fat Saw Bass | C1 | 32.7 | -31.9 | 4.5 | -1.9 | 11.4 | -7.7 | -7.7 | -21.0 | 13.2 | 1.2 |
| Fat Saw Bass | C2 | 65.4 | 33.5 | -3.9 | -2.3 | 2.8 | -7.2 | -7.2 | -19.2 | 12.0 | 2.1 |
| Fat Saw Bass | C3 | 130.8 | -26.5 | 19.0 | 11.2 | 5.8 | -6.2 | -6.2 | -16.5 | 10.3 | 3.1 |
| Sub 808 | E1 | 41.2 | 2.4 | -43.8 | -86.6 | -82.0 | -9.5 | -9.5 | -46.4 | 13.3 | 11.7 |
| Sub 808 | A1 | 55.0 | -1.3 | -43.1 | -92.6 | -81.3 | -9.3 | -9.3 | -46.6 | 13.6 | 12.1 |
| Sub 808 | C1 | 32.7 | 4.1 | -43.4 | -80.6 | -82.8 | -9.4 | -9.4 | -46.4 | 13.2 | 12.2 |
| Sub 808 | C2 | 65.4 | -0.3 | -43.5 | -97.7 | -81.8 | -9.3 | -9.3 | -46.9 | 13.5 | 12.0 |
| Fat Saw Bass Unison 1 | C2 | 65.4 | 0.0 | 0.0 | -5.9 | -8.3 | -7.6 | -7.6 | -17.3 | 9.2 | 0.5 |

| Preset | Note | Korrelation < 150 Hz | Korrelation breitbandig | Mono-Verlust gesamt dB | Mono-Verlust < 150 Hz dB | DC dBFS | Schwerpunkt 0,05/0,4/1,0/1,8 s (Hz) | Schwerpunkt max/min | Anteil < 150 Hz | Anteil > 2·f0 (0–85 ms) | Anteil > 2·f0 (Fenster A) | Block 64/512/1024 bitgleich |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Fat Saw Bass | C1 | 0.99 | 0.88 | -0.26 | -0.03 | -69.0 | 238 / 300 / 249 / 116 | 2.6 | 0.40 | 0.48 | 0.86 | ja |
| Fat Saw Bass | C2 | 0.97 | 0.85 | -0.35 | -0.06 | -73.6 | 354 / 259 / 215 / 307 | 1.6 | 0.16 | 0.61 | 0.87 | ja |
| Fat Saw Bass | C3 | 0.97 | 0.84 | -0.36 | -0.07 | -75.1 | 432 / 324 / 299 / 466 | 1.6 | 0.08 | 0.73 | 0.88 | ja |
| Sub 808 | E1 | 1.00 | 1.00 | 0.00 | 0.00 | -105.5 | 43 / 41 / 41 / 6 | 6.7 | 1.00 | 0.00 | 0.00 | ja |
| Sub 808 | A1 | 1.00 | 1.00 | 0.00 | 0.00 | -129.5 | 57 / 55 / 55 / 6 | 9.0 | 1.00 | 0.00 | 0.00 | ja |
| Sub 808 | C1 | 1.00 | 1.00 | 0.00 | 0.00 | -119.9 | 34 / 33 / 33 / 6 | 5.4 | 1.00 | 0.00 | 0.00 | ja |
| Sub 808 | C2 | 1.00 | 1.00 | 0.00 | 0.00 | -110.3 | 68 / 65 / 65 / 6 | 10.7 | 1.00 | 0.00 | 0.00 | ja |
| Fat Saw Bass Unison 1 | C2 | 1.00 | 1.00 | 0.00 | 0.00 | -79.0 | 200 / 197 / 197 / 197 | 1.0 | 0.60 | 0.33 | 0.51 | ja |

| Preset | Note | f0 Hz | Frequenz bei 10 / 20 / 40 / 80 / 150 / 300 / 600 ms (Hz, Nulldurchgänge) | ab ms dauerhaft ±3 % um f0 |
|---|---|---|---|---|
| Sub 808 | E1 | 41.2 | 60 / 53 / 49 / 44 / 42 / 41 / 41 | 139 |
| Sub 808 | A1 | 55.0 | 85 / 76 / 65 / 60 / 56 / 55 / 55 | 133 |
| Sub 808 | C1 | 32.7 | 45 / 40 / 40 / 34 / 33 / 33 / 33 | 122 |
| Sub 808 | C2 | 65.4 | 94 / 86 / 81 / 69 / 66 / 65 / 65 | 123 |

| Preset | Note | Energie <45 Hz | 45–90 | 90–150 | 150–500 | 500–2k | >2k (dB rel. Gesamt, Mono, Fenster A) | Seite/Mitte 150–500 | 500–2k | >2k Hz (dB) | Pegel-Verlauf rel. Spitze bei 0,1 / 0,25 / 0,5 / 1,0 / 1,5 / 2,0 s (dB) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Fat Saw Bass | C1 | -8.4 | -18.8 | -5.5 | -3.0 | -12.1 | -51.6 | -9.3 | -8.3 | -7.1 | -3.4 / -2.3 / -4.0 / -3.0 / -4.6 / -5.5 |
| Fat Saw Bass | C2 | -10.0 | -13.3 | -14.5 | -1.7 | -8.7 | -49.6 | -9.2 | -8.3 | -7.1 | -3.1 / -3.0 / -6.8 / -0.2 / -6.7 / -13.4 |
| Fat Saw Bass | C3 | -37.0 | -11.7 | -15.7 | -1.4 | -7.3 | -48.5 | -9.4 | -7.8 | -6.7 | -9.6 / -7.1 / -3.2 / -10.4 / -3.1 / -7.9 |
| Sub 808 | E1 | -0.0 | -29.6 | -79.2 | -102.6 | -131.4 | -136.4 | -300.0 | -300.0 | -300.0 | -4.3 / -11.4 / -24.1 / -49.0 / -149.0 / -275.8 |
| Sub 808 | A1 | -52.6 | -0.0 | -78.9 | -80.2 | -130.2 | -135.5 | -300.0 | -300.0 | -300.0 | -3.9 / -11.4 / -23.9 / -48.9 / -150.2 / -277.1 |
| Sub 808 | C1 | -0.0 | -55.8 | -79.8 | -104.9 | -133.3 | -136.4 | -300.0 | -300.0 | -300.0 | -4.2 / -11.5 / -24.5 / -49.0 / -146.0 / -272.8 |
| Sub 808 | C2 | -67.9 | -0.0 | -71.4 | -80.4 | -130.4 | -135.5 | -300.0 | -300.0 | -300.0 | -4.3 / -11.8 / -24.2 / -49.1 / -157.8 / -284.8 |
| Fat Saw Bass Unison 1 | C2 | -13.3 | -3.5 | -9.6 | -4.5 | -13.7 | -56.1 | -300.0 | -300.0 | -300.0 | -1.0 / -1.1 / -0.8 / -0.6 / -0.3 / -6.0 |

| Preset | stationär gerendert (Filter-Env, Pitch-Env aus, Amp-Sustain 1): schlechtester Nicht-Harmonischer > 1 kHz, C1–C5 (dBFS) | bei Note | bei Hz |
|---|---|---|---|
| Fat Saw Bass (Unison 7) | -30.5 | 65 | 1049 |
| Fat Saw Bass (Unison 1) | -83.3 | 65 | 1042 |
| Sub 808 | -147.2 | 65 | 1042 |


*Zeile „Fat Saw Bass Unison 1“ = dasselbe Preset mit Unisono 1 und Breite 0 (Vergleich; keine eigene Voreinstellung).*

## Befund Sub 808 („Boing“)
Gemessen an E1/A1/C1 (und C2 zum Vergleich):
1. **Kein Oberton-Gerüst.** H2/H3 liegen bei −81…−98 dB relativ zu f0 (Korridor −20…−6 dB), Energieanteil über 2·f0 in den ersten 85 ms: 0,00; ≥ 99,99 % der Energie unter 150 Hz. Der Klang ist ein reiner Sinus. Auf Geräten, die unter ~80–100 Hz abfallen, fehlt dann jede hörbare Spur des Grundtons (Neon: „Missing Fundamental“, braucht 2./3. Harmonische).
2. **Hörbar bleibt der Pitch-Drop.** Frequenzspur A1 (55 Hz): 85 / 76 / 65 / 60 / 56 / 55 Hz bei 10/20/40/80/150/300 ms; E1: 60 → 41 Hz; C2: 94 → 65 Hz. Der Drop verläuft in Halbtönen exponentiell (Soll 12 st, τ = 40 ms), liegt aber erst nach **122–139 ms** dauerhaft innerhalb ±3 % von f0. Ohne Obertöne und ohne Klick ist das, was ein kleiner Lautsprecher übrig lässt, genau diese Gleitbewegung.
3. **Der Körper stirbt schnell.** Pegel relativ zur Spitze: −4 dB (0,1 s), −11 (0,25 s), **−24 (0,5 s), −49 (1,0 s)**, danach unhörbar (< −145 dB), obwohl `amp_d` = 1,2 s eingestellt ist. Der Sound ist nach ca. 0,5–0,7 s weg (Plan: Trap-Decay 1,5–3 s). Zusammen mit dem Drop wirkt das wie eine Tom, nicht wie ein 808-Sustain. LDR 11,7–12,2 dB (Attack-Kontrast da).
4. **Ausgeschlossen durch Messung:** Tonhöhen-Drift (±4 ct), DC (−105…−130 dBFS), Spitzenpegel (−9,4 dBFS), Aliasing (< −140 dBFS), Blockgrößen-Abhängigkeit (bitgleich).

**Wahrscheinlichste Ursache des „Boing“ (Hypothese aus den Zahlen, ungehört):** reiner Sinus ohne 2./3. Harmonische plus ein 120–140 ms langer, oktavgroßer Pitch-Drop und ein sehr kurzer Pegelverlauf. Dass Louis „hell“ hört, deckt sich nicht mit dem Spektrum (Schwerpunkt = f0, 33–68 Hz): „hell“ entsteht wohl erst über Wiedergabe, die den Grundton abschneidet und nur den Drop-Anfang (85–130 Hz) hörbar lässt. Das ist eine Deutung, kein Messwert.

## Befund Fat Saw Bass („zu weich, zu breit“)
Gemessen an C2 (65,4 Hz), zur Einordnung C1/C3:
1. **Weich – Pegel/Dichte:** Spitze −7,2 dBFS, RMS −19,2 dBFS, Crest im Sustain 12,0 dB (Korridor 3–8 dB; C1 13,2, C3 10,3). Das Signal ist spitz, aber im Mittel leise; kein Auto-Gain nach der Verzerrung. LDR nur 1,2–3,1 dB: kein Attack-Kontrast.
2. **Weich – Grundton schwach:** bei C2 steht f0 im Spektrum unter H2 (−2,3 dB) und H3 (+2,8 dB relativ zu f0, d. h. H3 ist 2,8 dB lauter als der Grundton). Energie: 45–90 Hz −13,3 dB, 90–150 Hz −14,5 dB, 150–500 Hz **−1,7 dB** (rund zwei Drittel der Energie), < 45 Hz (Sub −1 Okt. = 32,7 Hz) −10,0 dB. Der Sub liegt damit unter 40 Hz, wo kleine Systeme nichts abstrahlen; das Gewicht sitzt in 150–500 Hz.
3. **Weich – Pegelschwankung durch Unisono:** 50-ms-RMS relativ zur Spitze bei 0,1/0,25/0,5/1,0/1,5/2,0 s: −3,1 / −3,0 / **−6,8** / −0,2 / **−6,7** / −13,4 dB (der letzte Wert liegt im Release nach dem Note-off bei 2,0 s und zählt nicht). Sieben Stimmen mit je 22 ct Verstimmung schweben bei 65 Hz im Sekundentakt, der Pegel schwankt um bis ~7 dB im Sustain (C3: −3…−10 dB). Der Vergleich ohne Unisono (Unison 1) liegt zwischen 0,1 und 1,5 s bei −3,2…−1,3 dB, d. h. stabil. Die Schwebung ist ein plausibler Grund für „wabbelig/weich“ statt „satt“.
4. **Pegel-Konstanz Unisono:** Unisono 7 gegen 1 bei gleichem Master: RMS −19,2 vs −17,3 dBFS = **1,9 dB** Unterschied (Plan-Korridor ±0,5 dB, nicht erfüllt).
5. **Breit:** Korrelation < 150 Hz 0,97 (C2; Korridor ≥ 0,95 erfüllt), Mono-Verlust gesamt −0,35 dB (Korridor < 0,5 erfüllt), breitbandige Korrelation 0,85 (≥ 0,3 erfüllt). Seite/Mitte ist aber in **allen** Bändern ≥ 150 Hz hoch: −9,2 dB (150–500 Hz), −8,3 (500–2 kHz), −7,1 dB (> 2 kHz). Die Mono-Kompatibilität ist also formal in Ordnung; „zu breit“ ist bei Breite 0,85 und 7 Stimmen über den gesamten Mittenbereich ein Verhältnis von Seite zu Mitte, das die Kriterien des Berichts nicht erfassen (Hörentscheid, siehe Hör-Checkliste).
6. **Weitere Korridor-Abweichungen:** DC −69…−75 dBFS (Korridor < −80; der Wert enthält sub-Hz-Schwebung des Unisono, Unison 1: −79,0), Aliasing Unison 1 > 1 kHz: −83 dBFS (Korridor < −65 erfüllt).

**Wahrscheinlichste Ursache „zu weich“ (ungehört):** zu wenig Grundton-/Körperenergie im Bereich 45–150 Hz bei gleichzeitig hoher Spitze (Crest 12 dB), dazu pegelmodulierende Unisono-Schwebung; der Sub (−1 Okt.) landet bei C2 auf 32,7 Hz. **„Zu breit“:** Seite/Mitte um −9…−7 dB im gesamten Bereich ≥ 150 Hz bei Breite 0,85 (nicht die Mono-Summe, die ist unauffällig).

## Folgerung für die Pakete
Paket 1 greift direkt: Sub/Grundton unter dem Crossover (Phase, Fundament), Pegelkonstanz Unisono, Auto-Gain, exponentielle Hüllkurven (808-Decay), Ausgangssicherung. Für den 808 fehlen **Oberton-Sättigung am Sub** (Plan §2) und ein **Klick**, beides Teil von Paket 1/2. Messbank bleibt nach jedem Paket derselbe Aufruf; vorher/nachher-Tabellen kommen in die Berichte.
