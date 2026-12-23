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
