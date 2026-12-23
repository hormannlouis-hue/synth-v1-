# Messung: Auftrag „Effekte“

Stand der Vorlage: `3762076`. Alle Zahlen am fertigen Plugin-Weg gemessen (Prozessor, 48 kHz, wenn nichts anderes dasteht), dieser Container, Linux/GCC. **Alles ungehört.**

## Stufe 0: Knackser im Anschlag von Aufnahmen
**Fehler.** Der Anschlagrest einer Aufnahme wird aus Fenstern zusammengesetzt. Bei hohen Tönen überlappten sie nicht, und an jeder Naht (alle 512 Proben = 10,7 ms) wurde durch fast null geteilt. Korrektur: `naht.patch` in `Source/SpectralModel.cpp`.

**Test 1, saubere Kunsttöne** (`WTSynthSpectralTests`, Abschnitt „attack of a clean high tone“; Knackser = 10 dB über der Umgebung):

| Ton (Hz) | ohne Korrektur | mit Korrektur |
|---|---|---|
| 440,0 | +55,7 dB | ≤ +1,0 dB |
| 493,9 | +49,3 dB | ≤ +1,0 dB |
| 523,2 | +41,4 dB | ≤ +1,0 dB |
| 1046,5 | +23,7 dB | ≤ +1,0 dB |
| die sechs anderen | unauffällig | ≤ +1,0 dB |

**Test 2, die 24 Werkklang-Presets über die Tastatur** (`WTSynthHostTests fx 0`: Tasten 36 bis 84, alle 49, je drei Stimmungen; gemessen wird, wie weit eine feste Stelle im 512er-Raster aus ihrer Umgebung herausragt; Knackser = 3 dB):

| Preset | alte Bibliothek | neue Bibliothek |
|---|---|---|
| PAD Beckenmeer | +39,5 dB | −1,5 dB |
| PLK Kammerton | +22,0 dB | −1,2 dB |
| LED Okarina | +19,9 dB | −2,7 dB |
| PAD Strandstimme | +16,6 dB | −1,8 dB |
| PAD Klosterhof | +16,3 dB | −1,6 dB |
| PLK Daumenglocke | +3,3 dB | −3,1 dB |
| die 18 anderen | ≤ +1,6 dB | ≤ −1,2 dB |

Es sind genau die fünf Presets aus dem Plan, dazu knapp Daumenglocke.

**Bibliothek** neu gerechnet (`holen.py`, `bauen.py`, dieselben 128 Quelldateien in denselben Ständen wie vorher; `docs/Klangquellen.md` unverändert).
**Pegel** nachgezogen: PLK Kammerton 3,55 → 3,53 dB, PLK Daumenglocke 3,01 → 3,06 dB. Bei der Messnote C2 waren es nur 0,05 dB (der Plan nennt 0,2 bis 0,3 LU, dort über mehrere Tasten).
**Hinweis bei älteren eigenen Aufnahmen.** Neue Aufnahmen tragen im Projekt die Kennung `an` = 2. Fehlt sie, zeigt der Reiter „Aufnahme“ „Neu laden für saubereren Anschlag“ (`WTSynthHostTests fx 1`).
**Programme.** 0 bis 210 bitgleich zum Stand `3762076`; geändert sind nur die Werkklang-Presets 211 bis 234 (21 davon, 212, 214 und 216 blieben gleich).

## Stufe 1: Kette
`Source/FxChain.h` (Reihenfolge, Umstecken, Send), `Source/FxParams.h` (eine Tabelle aller 122 neuen Regler). Tests: `WTSynthHostTests fx 2` bis `fx 6`.

| Messziel | Ergebnis |
|---|---|
| alle Programme bitgleich bei Standardbelegung | ja, 235 von 235 (gegen Stufe 0) |
| alte Regler an ihrem Platz | ja, 405 von 405; Bereiche, Startwerte und Listenlängen gleich, nur die 16 Ziellisten sind jetzt 128 lang |
| Projekt aus `3762076` mit belegten Modulations-Plätzen | alle Werte und alle 16 Ziele gleich |
| 720 Reihenfolgen, kein NaN | ja, 720 von 720 |
| 38 Samples Latenz in jeder Reihenfolge | ja, ein Klick kommt 1440-mal von 1440 nach genau 38 Samples (720 Reihenfolgen, mit und ohne Verzerrung in der Kette) |
| Umstecken bei laufendem Ton ohne Knackser | ja, 124 Wechsel (tauschen, an/aus, leeren, Send), schärfster Knick +5,6 dB über dem gehaltenen Akkord (Knackser = +6) |
| unabhängig von der Blockgröße, auch beim Umstecken | ja, Unterschied 0 bei 1, 17, 64, 480, 1000 und zufälligen Blöcken |

**Gefunden beim Messen:** Ein Echo, das mitten im Ton eingeschaltet wird, wiederholte dessen harten Anfang nach einer Echozeit (+63 dB); die Verzerrung sprang um ihre 38 Samples. Ein neu eingeschaltetes Modul läuft deshalb zuerst etwa 7 ms ungehört und bekommt sein Eingangssignal eingeblendet.
**Umstecken** ist eine Lücke von etwa 11 ms (5 ab, 1 still, 5 auf). An/Aus blendet nur das Modul selbst, das trockene Signal läuft weiter. Ein Modul, das gerade abgeschaltet wurde, wird stückweise geleert und kann deshalb bis etwa 60 ms später wieder einsetzen.
