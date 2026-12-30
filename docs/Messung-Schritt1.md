# Messung Roadmap Schritt 1 (Motor, vorher / nachher)

Quelle: `WTSynthMeasure` (Details: `docs/Messung-Ausgangslage.md`), 48 kHz, Velocity 110, gemessen, **ungehört**. Vollständige Tabellen: `docs/Messung-Schritt1.tabellen.md`.

## CPU (Messbank-Modus `cpu`, Wanduhr in diesem Container, Richtwert)
Unisono 7, Filter 2, Verzerrung, Echo, Chorus, Disperser, Block 512, bester von 3 Läufen.

| gehaltene Noten | vorher (8 Stimmen) ms/s Audio | nachher (16 Stimmen) ms/s Audio | Anteil eines Kerns nachher |
|---|---|---|---|
| 1 | 42,1 | 42,0 | 4,2 % |
| 4 | 87,3 | 86,0 | 8,6 % |
| 8 | 146,6 | 148,6 | 14,9 % |
| 12 | 149,9 (gedeckelt) | 205,5 | 20,5 % |
| 16 | 148,4 (gedeckelt) | 265,9 | 26,6 % |

## Klangkennzahlen (unverändert erwartet)
| Kennzahl | vorher (Paket 2) | nachher |
|---|---|---|
| Fat Saw C2 Spitze / RMS / Crest | −6,2 / −19,1 dBFS / 8,6 dB | −6,2 / −19,1 / 8,6 |
| Fat Saw C2 H2 / H3 | −3,3 / −13,5 dB | −3,3 / −13,5 |
| Sub 808 H2 / H3 (E1/A1/C1/C2) | −23 / −34 | −23,1…−21,9 / −34,0…−32,8 |
| Sub 808 Spitze | −9,8 dBFS | −9,7…−9,8 |

Neue Tests: 16 Stimmen, Stimmenklau, `accMem` pro Stimme, `keyVal` > C5, Bend-Bereiche, neue Ziele (Blockgrößen 1/17/64/512), Aftertouch, Slot-Umhängen ohne Sprung, S-Kurve, Velocity, LFO 2 pro Stimme, `side_mono_hz`, Master-Linearität ohne Vorab-Softclip.
