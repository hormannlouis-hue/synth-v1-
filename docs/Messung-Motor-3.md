# Messung Motor 3

Auftrag vom 23.12. (Stand davor: f421be5). Alles hier ist gemessen, nichts ist gehört.

## 1. Breite und Oszillator 2

**Neue Regler** (alle neutral voreingestellt, Reiter „Osz 2“): `osc2_unison` (1–5), `osc2_detune` (0–100 ct), `osc2_spread`, `osc2_pan`, `voice_width` („Breite“), `voice_spread` („Akkord auffächern“).

**Wie die Breite arbeitet.** Oszillator 1 und 2 drehen gegenläufig nach links und rechts, der leisere weiter als der lautere, damit die Mitte in der Mitte bleibt. Dazu liest Osz. 1 die Tabelle etwas weiter oben, Osz. 2 etwas weiter unten (±0,06, beim Puls die Pulsbreite). Was dann noch bis zum Ziel fehlt, kommt aus einem Allpass, der mit der Note mitläuft und nur ins Seitensignal geht: Die Mono-Summe behält ihr Spektrum. Ist ein Klang durch sein Unisono schon breit, wird nur der Rest aufgefüllt.

**Bass bleibt mono.** Der Seiten-Hochpass `side_mono_hz` (150 Hz) sitzt dahinter und gilt für alles. Er nimmt grundtonlastigen Klängen mehr Seite weg als hellen. Deshalb misst der Tabellenbau jetzt den Grundtonanteil je Tabellenplatz mit, und die Breite gleicht den Verlust aus (höchstens Faktor 1,5).

### Werks-Presets ohne Effekte, Breite 1

Vorher (Breite 0) sind LED Nachtzug, Zwielicht und Quinthorn exakt mono. Gehaltene Note, 1 bis 5 s nach dem Anschlag. Zielwerte: Seite/Mitte −8 bis −4 dB, Mono-Verlust höchstens 2 dB, Korrelation unter 150 Hz mindestens 0,9.

| Preset | Seite/Mitte C2 | C3 | C4 | C5 | größter Mono-Verlust dB | kleinste Korrelation < 150 Hz |
|---|---|---|---|---|---|---|
| LED Nachtzug | −10,4 | −8,8 | −6,9 | −6,7 | 0,84 | 0,991 |
| LED Zwielicht | −5,5 | −5,0 | −4,7 | −5,5 | 1,27 | 0,968 |
| LED Quinthorn | −11,7 | −8,4 | −7,3 | −6,5 | 0,88 | 0,960 |
| INIT Kern | −13,4 | −9,3 | −6,5 | −6,2 | 0,94 | 0,989 |
| PAD Moosgrund (0: −15,4 / −10,2 / −7,2 / −6,8) | −10,6 | −6,5 | −5,8 | −5,6 | 1,06 | 0,940 |
| LED Rohrblatt | −6,1 | −4,8 | −4,5 | −6,5 | 1,32 | 0,995 |

- **Ziel erreicht** ab C4 bei allen sechs, bei C3 bei drei von sechs.
- **Abweichung:** Bei C3 und tiefer bleiben dunkle Klänge darunter (C3 bis −9,3 dB). Der Grundton von C3 (131 Hz) liegt unter der Ecke des Bass-Mono-Filters; mehr Breite dort hieße, den Bass aus der Mitte zu nehmen.
- **Links/rechts** ungleich laut um höchstens 2,5 dB (Zwielicht bei C2: 3,6 dB), weil die beiden Oszillatoren verschieden hell sind und auf verschiedenen Seiten stehen.
- **Pegel:** Breite 1 macht tiefe Noten (C2) bis 1,7 dB leiser, ab C4 höchstens 1,5 dB Unterschied.

Zwölf Testklänge (ein Oszillator, Paare, Puls, PM, Sync, Unisono, „Lebendig“ mit Leiter v2) bei vier Noten stehen im Test `WTSynthCoreTests part image`. Die Teiltöne der beiden Seiten unterscheiden sich im Mittel um 4,7 dB und mehr, es ist also nicht nur ein Pegelunterschied.

### Jeder Regler, 0 gegen 1

| Regler | Änderung |
|---|---|
| Osz. 2 Unisono 1 → 5 | 0,7 dB (Mix), 2,8 (PM), 3,8 (Ring), −12,5 (Sync), bezogen auf den Klang selbst |
| Osz. 2 Verstimmung 0 → 25 ct | 0,0 dB (also so groß wie der Klang selbst) |
| Osz. 2 Unisono-Breite 1 | Seite/Mitte −8,6 dB statt mono |
| Osz. 2 Panorama ±1 | ±3,6 dB links gegen rechts |
| Akkord auffächern 0 → 1, fünf Töne | Seite/Mitte mono → −6,9 dB, Mono-Verlust 0,8 dB; eine einzelne Note bleibt bitgleich |

Bei Sync ist das Unisono am schwächsten: Alle Kopien werden vom selben Oszillator 1 zurückgesetzt und behalten dieselbe Tonhöhe, nur die Klangfarbe streut.

**Bitgleich:** alle 179 Programme (Prüfsummen gegen f421be5).
