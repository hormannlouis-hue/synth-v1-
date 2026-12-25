# Messung „Tempo“ (25.12.)

Auftrag: gleicher Klang, weniger Rechenzeit. Basis `d16c490`. „Gemessen“ heißt hier selbst gemessen, „geschätzt“ heißt vermutet.

## 1. Ausgangslage

**Wie gemessen wurde.** Cloud-Container, Xeon 2,3 GHz, 4 Kerne, GCC 13, Release. Messungen laufen allein auf der Maschine.
- `WTSynthMeasure <ordner> tempo 25`: Zeit je Block als Minimum über 25 identische Läufe. So fällt die Störung weg und der wirklich schwerste Block
  bleibt. Angabe in Prozent der Zeit, die ein Block dauern darf. Jede Zeile trägt eine Prüfsumme des Tons.
- `callgrind` für die Zahl der Instruktionen, `perf` für die Verteilung (Flamegraphs: `docs/tempo/`).
- `WTSynthMeasure <ordner> ui <seite> <0|1>`: Prozessorzeit des offenen Fensters, das niemand anfasst (Linux, `xvfb-run`).
- Prüfsummen aller 283 Programme: `hash` (Block 512), `hashat` für andere Blockgrößen und Raten. Gesamtsumme der Basis (MD5 der Liste): `96bcba3b`.

| Fall (16 Noten, Block 64, 48 kHz, wenn nichts anderes steht) | schwerster Block % | 99 % der Blöcke unter % | Mittel % |
|---|---|---|---|
| cpu16 (Unisono 7, Leiterfilter, Zerre, Echo, Chorus) | 27,82 | 21,42 | 21,22 |
| cpu16-tog (alle Noten im selben Sample) | 24,24 | 21,29 | 21,15 |
| fx136-3 (Programm 136 mit Effektkette 3) | 44,96 | 35,58 | 31,31 |
| fx219-1 (Programm 219 mit Effektkette 1) | 51,05 | 44,90 | 39,75 |
| fx219-1-tog | 45,10 | 44,30 | 39,27 |
| fx219-4 (Effektkette 4) | 36,72 | 32,18 | 29,01 |
| dry136, dry219 (ohne Effekte) | 27,28 / 31,05 | 19,73 / 26,11 | 17,87 / 23,73 |
| steal (alle 16 Stimmen werden gestohlen) | 37,59 | 26,28 | 23,75 |
| one-voice, one-uni7 (eine Stimme) | 3,20 / 3,99 | 2,22 / 2,84 | 2,08 / 2,73 |
| uni1-16, uni2-16 | 18,94 / 13,43 | 14,64 / 8,76 | 14,49 / 8,62 |
| cpu16-96k | 54,69 | 42,44 | 42,05 |
| cpu16-b17 (Block 17) | 46,48 | 23,48 | 22,62 |
| cpu16-b1 (Block 1) | 240,35 | 59,70 | 45,29 |

**Der schwerste Block ist fast überall der mit den Notenstarts** (Block 843, der zweite Anschlag des Akkords). Jede Note an einer eigenen Stelle zerschneidet
den Block, und die Vorbereitung `setupTick` rechnet dann für alle Stimmen von vorn.

**Anteile am `processBlock`** (perf, mit allem, was darunter hängt):

| | `cpu` | `fxload` |
|---|---|---|
| `voiceLoop` | 87 % | 77 % |
| davon Wavetable lesen | rund 46 % | rund 10 % |
| davon `Filter2::process` | 20 % | 32 % |
| davon `spec::Voice::chunk` (Aufnahme) | – | 15 % |
| `setFilter` | 2 % | 7 % |
| Effektkette | 6 % | 16 % |
| `log` | unter 1 % | 3,6 % |
| `tan` | 0,5 % | 3,6 % |

**Wer ruft `log` und `tan`?** (callgrind, Aufrufer gelesen)
- `log`: fast alles aus `Filter2::driveV2`, zwei Aufrufe je Sample und Kanal. Der zweite rechnet den Wert des vorigen Samples noch einmal, also mit unverändertem Eingang.
- `tan`: aus `setFilter`, vier Aufrufe je Stimme und Raster. Links und rechts bekommen dieselbe Eingabe, die Hälfte ist also doppelt.

**Oberfläche in Ruhe** (Linux, Software-Zeichnen; Windows zeichnet anders, dort nicht gemessen): Klavier-Seite 26 %, Melodie 30 %, Klang 34 %, Details 37 %,
Aufnahme 52 %, Effekte 34 % eines Kerns.

**CI** (Zeiten aus `gh`, vier Läufe vom 24.12.): Jeder Commit läuft doppelt (push und pull_request), je 36 bis 50 min. Linux: Bauen 13 bis 18 min, Tests 20 bis 29 min.
Windows: Einrichten 1,5 bis 2,4 min, Bauen 12 bis 21 min, Tests 15 bis 26 min. Vom Testlauf entfallen 763 von 903 s (Windows) und 1100 von 1303 s (Linux) auf den einen Test `host_contract`.

## 2. Rangliste (vor der ersten Änderung, Gewinne geschätzt)

| # | Punkt | Anteil | möglicher Gewinn am Ganzen | Risiko |
|---|---|---|---|---|
| 1 | Wavetable lesen: vier Werte auf einmal (SSE2) | 46 % / 10 % | 25–30 % / 5–8 % | mittel |
| 2 | Filter: links/rechts und mehrere Stimmen gemeinsam | 20 % / 32 % | 10 % / 15–20 % | mittel |
| 3 | `setupTick` nur einmal je Raster statt bei jedem Notenstart | 5–10 %, im schwersten Block mehr | schwerster Block 10–20 % | mittel (Zustand) |
| 4 | Aufnahme-Stimme `spec::Voice::chunk` | – / 15 % | – / 5 % | gering |
| 5 | Doppelte `log` und `tan` | 1 % / 7 % | – / 4 % | gering |
| 6 | Effektkette (Hall 2, Raum, Zerre) | 6 % / 16 % | 1 % / 3–5 % | gering |
| 7 | Oberfläche nur zeichnen, wenn sich etwas ändert | 26–52 % eines Kerns | fast alles davon | gering |
| 8 | CI: einfach statt doppelt, Tests in Teilen, JUCE und Objekte im Zwischenspeicher | 36–50 min | Hälfte | gering |
