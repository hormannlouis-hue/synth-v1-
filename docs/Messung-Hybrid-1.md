# Messung: Hybrid 1 (Klangkern)

Alle Zahlen sind **gemessen**, wo nichts anderes steht, durch das fertige Plugin bei 48 kHz (Linux, ein Kern der Cloud-Maschine). Klanglich ist alles **ungehört**, außer den elf Beispielen des Prototyps.
Ziele stehen in `docs/Hybrid-Plan.md`. Nachmessen: `WTSynthHostTests hybrid <N>` (Prüfungen), `WTSynthMeasure <ordner> hybrid [läufe]` (Rechenzeit).

## Stufe 1: Parameter und Ziele
- Alle 283 Programme bitgleich zur Basis `4608c1e` (Blöcke 512, 17, 64; 48 und 96 kHz an Stichproben).
- Rechenzeit ohne neue Funktionen: +0,4 % im Mittel über fünf Fälle, bei bis zu 3,3 % Streuung zwischen zwei Runden. Kein Unterschied nachweisbar.

## Stufe 2: Verformer
### Störtöne
Anteil bis 16 kHz, der kein Teilton der Note ist, Sägezahn, eine Stimme. Ziel ist der Wert aus Plan 4.1 plus höchstens 3 dB. Ohne Verformer misst derselbe Aufbau -88 dB, das ist seine Grenze.

| Verformer | C3 | C5 | C7 | Ziel (Plan 4.1) |
|---|---|---|---|---|
| Biegen zur Mitte, Stärke 0,8 | -87,7 | -87,4 | -82,5 | -101 / -82 / -62 |
| Biegen zum Rand, Stärke 0,8 | -89,3 | -81,7 | -61,9 | -101 / -82 / -62 |
| Schief, Stärke 0,83 | -56,0 | -49,3 | -40,6 | -56 / -49 / -41 |
| Sinusfalter, Faktor 5 | -88,7 | -88,8 | -88,2 | -70 / -63 / -54 |

Bei C3 liegt das Ziel für das Biegen (-101 dB) unter der Grenze des Aufbaus. Der Baustein allein erreicht dort -101,4 dB.
Umklappen und Phasentreppe sind absichtlich rau und vom Ziel ausgenommen. Alle übrigen bleiben bei Stärke 0,4 und 1,0 auf C4 und C7 unter -34,8 dB (schlechtester Fall: Pulsbreite).

### Lautheit
Ziel ±1 LU gegen die unverformte Welle, fünf Stärken, Sinus und Sägezahn, C2 bis C5.

| Art | Abweichung in LU |
|---|---|
| Sinusfalter | -0,24 bis +0,18 |
| Dreieckfalter | -0,29 bis +0,28 |
| Röhre | -0,20 bis +0,08 |
| Hart | -0,20 bis +0,17 |
| Falter und Röhre auf jeder siebten erzeugten Tabelle | -0,24 bis +0,20 |

### Rechenzeit
Zusätzlich je Stimme, 16 Stimmen, Blöcke zu 64. Ziel höchstens 0,35 %.

| Verformer | % je Stimme |
|---|---|
| doppelte Rate allein | 0,20 |
| Biegen | 0,20 |
| Pulsbreite, Schief, Umklappen, Phasentreppe | 0,14 |
| Spiegel | 0,22 |
| Sync mit Fenster | 0,18 |
| Umordnen | 0,20 |
| Sinusfalter, Röhre | 0,24 |
| Dreieckfalter, Hart | 0,20 bis 0,21 |
| Dunkler, Heller | 0,21 bis 0,23 |
| Biegen und Falten zusammen | 0,33 |
| Biegen und Falten auf Oszillator 2 | 0,28 |
| Biegen und Falten mit Unisono 7 | 1,59 |

Mit Unisono wächst die Zeit mit der Zahl der Stränge. Ausgeschaltet rechnet kein Verformer.
Die Tabellen brauchen beim Bauen länger, weil ihr Pegel hinter jeder Kennlinie gemessen wird: 370 statt 306 ms bei 64 Bildern, 22 statt 18 ms beim klassischen Satz (nicht im Audio-Thread).

### Abweichungen vom Plan
- **Reihenfolge:** Die Phasenarten kommen hinter `osc_warp` und PM, die Formarten vor Ring. So springt beim Einschalten nichts.
- **Pegel:** Statt einer festen Tabelle je Art wird der Pegel je Tabellenbild und Tonhöhe gemessen. Die feste Tabelle lag bis 2,3 LU daneben.
- **Hohe Noten:** Pulsbreite, Schief und Sync mit Fenster enden dort, wo die Kurve einen Viertelzyklus je Sample steil wird. Sonst lagen die Störtöne bei C7 zwischen -9 und -31 dB.
