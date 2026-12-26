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

## 3. Was eingebaut ist

Jede Zeile ist ein eigener Commit. Die Instruktionszahlen sind mit callgrind gemessen (`processBlock` mit allem darunter, in Millionen),
jeweils nach dem Commit und alle davor.

| Commit | Was | cpu16 | fx136-3 | fx219-1 |
|---|---|---|---|---|
| (Basis `d16c490`) | | 6370 | 8410 | 9550 |
| `ce8dbc6`, `8fcbe83` | Vier Tabellen eines Lesevorgangs auf einmal (SSE2); Stimmen in Stufen, Werte je Raster nur einmal | 4020 | 6805 | |
| `19f3fd9` | Filterwerte für rechts übernehmen, Sättigungsterm merken (kein doppeltes `log`/`tan`) | 3948 | 6290 | |
| `5b424e9` | Filter mehrerer Stimmen paarweise (`Source/VoiceFilter.h`) | 3706 | 6125 | |
| `6d49987` | Oszillator 1 in Läufen von bis zu 16 Samples | 2448 | 5603 | |
| `6613e68`, `6041db8` | Oszillator 2/3 und Zusätze in Läufen; Ergebnisse behalten bei gleichem Eingang | 2390 | 4832 | |
| `aef01db`, `6ab06fc`, `a0d6d3b` | Aufnahme-Stimme (Rauschen, Teiltöne), Hall und Oktave zu viert bis acht | 2400 | 4449 | 6094 |

Danach, nur in der Zeitmessung sichtbar:
- Ein oder zwei Samples wieder einzeln lesen. Die Läufe hatten Blockgröße 1 und den Block mit den Notenstarts langsamer gemacht.
- Gestohlene Stimmen erst ab dem Beginn der neuen Note einzeln rechnen (`steal`, schwerster Block 6 %).
- Oberfläche: je sichtbarem Teil nur zeichnen, wenn sich sein Wert geändert hat (10 Commits, Test `Tests/UiRepaintTest.h`).
- CI: ein Lauf je Commit statt zweier, 133 Tests nebeneinander, LTO auf allen Kernen, Zwischenspeicher auf Linux.

**FMA.** Der CI-Rechner unter Linux (Ubuntu amd64v3, GCC 15.2) übersetzt für neuere Prozessoren und fasst `a*b+c` zu einem Befehl mit
anderer Rundung zusammen. Die neuen Vergleiche „vier gleichzeitig gegen einzeln“ schlugen dort fehl (299 von 20000). Nachgestellt in
Ubuntu 26.04 mit `-march=x86-64-v3` (dieselbe Zahl); `-ffp-contract=off` steht jetzt in `CMakeLists.txt`. Mit beidem zusammen sind alle
283 Programme wie im Bau für x86-64. Windows (MSVC, SSE2) war nicht betroffen. Dass auch der alte Stand auf diesem CI-Rechner mit FMA
übersetzt wurde, ist aus dem Nachbau geschlossen, nicht am alten Stand gemessen.

## 4. Ergebnis

**Zeit je Block**, in Prozent der erlaubten Zeit, Minimum über 25 Läufe, Basis und neuer Stand abwechselnd, allein auf der Maschine. Der Ton jeder Zeile ist gleich (Prüfsumme).

| Fall | schwerster Block vorher | nachher | Faktor | Mittel vorher | nachher | Faktor |
|---|---|---|---|---|---|---|
| cpu16 | 27,79 | 13,77 | 2,02 | 21,21 | 9,94 | 2,13 |
| cpu16-tog | 23,63 | 13,77 | 1,72 | 21,19 | 9,93 | 2,13 |
| fx136-3 | 44,54 | 24,08 | 1,85 | 31,18 | 17,26 | 1,81 |
| fx219-1 | 50,29 | 30,93 | 1,63 | 39,21 | 24,19 | 1,62 |
| fx219-1-tog | 45,16 | 28,47 | 1,59 | 39,14 | 23,97 | 1,63 |
| fx219-4 | 37,00 | 25,23 | 1,47 | 29,36 | 18,68 | 1,57 |
| dry136 | 26,06 | 14,49 | 1,80 | 17,41 | 8,61 | 2,02 |
| dry219 | 30,79 | 19,92 | 1,55 | 23,79 | 13,71 | 1,74 |
| steal | 37,08 | 23,29 | 1,59 | 23,77 | 13,68 | 1,74 |
| one-voice | 3,18 | 3,39 | 0,94 | 2,08 | 2,00 | 1,04 |
| one-uni7 | 3,82 | 3,68 | 1,04 | 2,73 | 2,20 | 1,24 |
| uni1-16 | 18,78 | 10,43 | 1,80 | 14,54 | 7,37 | 1,97 |
| uni2-16 | 13,37 | 8,71 | 1,54 | 8,67 | 5,50 | 1,58 |
| cpu16-96k | 54,89 | 27,39 | 2,00 | 42,28 | 19,71 | 2,15 |
| cpu16-b17 | 44,15 | 24,03 | 1,84 | 22,15 | 11,00 | 2,01 |
| cpu16-b1 | 212,39 | 221,57 | 0,96 | 45,23 | 22,86 | 1,98 |
| fx219-1-b1 | 1022,52 | 815,16 | 1,25 | 47,78 | 28,01 | 1,71 |
| idle | 1,28 | 1,26 | 1,02 | 1,25 | 1,24 | 1,01 |

Langsamer im schwersten Block: eine einzelne Stimme (rund 3 µs am Notenstart) und Blockgröße 1 (4 %, im Bereich des Rauschens). Im Mittel ist kein Fall langsamer.

**Alle 283 Programme** (5 Läufe je Stand, grobe Übersicht). Die acht schwersten dieses Durchgangs; PAD Gegenlicht lag beim Nachmessen vorher bei 45,0 statt 59,0:

| Preset (16 Noten, mit den Effekten des Presets) | schwerster Block vorher | nachher | Mittel vorher | nachher |
|---|---|---|---|---|
| SPC Ether Halo | 77,56 | 37,15 | 63,61 | 26,62 |
| LED Brandung | 66,08 | 32,74 | 50,37 | 22,55 |
| PAD Weitblick | 61,81 | 32,40 | 47,73 | 22,66 |
| PAD Gegenlicht | 59,03 | 25,32 | 36,62 | 17,89 |
| LED Sturmfront | 54,95 | 35,36 | 36,27 | 18,60 |
| PAD Nebelhorizont | 54,67 | 27,66 | 41,36 | 21,37 |
| BEL Turmuhr | 54,53 | 28,83 | 39,56 | 19,57 |
| PAD Akkorddom | 54,37 | 29,10 | 41,53 | 20,47 |

Diese Übersicht ist grob. Der erste Durchgang hatte nur 5 Läufe je Stand. Auf ruhiger Maschine mit 2 mal 15 Läufen nachgemessen sind im alten Stand die 18 Programme, die dort über 50 % lagen, und die 25 zwischen 30 und 35 %, im neuen Stand die 8 über 30 %. Gezählt wird der kleinste Wert aus allen Messungen, damit Störungen den alten Stand nicht schlechter machen, als er ist:

| Programme mit schwerstem Block über | vorher | nachher |
|---|---|---|
| 50 % | 14 (zuerst 18 gezählt) | 0 |
| 30 % | 77 | 4 (SPC Ether Halo, LED Sturmfront, LED Brandung, PAD Weitblick) |

Unter 50 % rutschten vier: Programme 193 (49,6), 194 (49,6), 276 (42,0) und 277 (45,0). Die Werte für die Programme zwischen 35 und 50 % sind nur einmal gemessen. Bei den 99 Programmen, deren schwerster Block vorher über 20 % lag, ist der Median des Gewinns 1,78 (schwerster Block) und 1,92 (Mittel). Belastbarer als diese Übersicht sind die mehrfach gemessenen Fälle oben.

**Nachgemessen.** In diesem Durchgang mit nur 5 Läufen je Stand fielen einige Presets heraus. Auf ruhiger Maschine wiederholt (4 Durchgänge zu 15 Läufen, abwechselnd) war das eine Störung der Messung:

| Preset | schwerster Block vorher | nachher | Faktor | Mittel vorher | nachher | Faktor | Faktor im ersten Durchgang |
|---|---|---|---|---|---|---|---|
| PLK Kaffeehaus | 35,76 | 24,15 | 1,48 | 28,06 | 17,27 | 1,62 | 1,01 |
| PLK Tropfstein | 39,26 | 26,03 | 1,51 | 31,66 | 19,71 | 1,61 | 1,24 |
| ARP Akkordregen | 21,79 | 13,17 | 1,65 | 14,38 | 8,53 | 1,69 | 1,13 |

Ebenso erschienen einige leichte Presets langsamer, am stärksten BAS Schlagschatten. Nachgemessen (Programme 2, 10 und 267 bis 274, zweimal 15 Läufe) bestätigte sich auch das nicht: Der schwerste Block schwankte in beide Richtungen.

**Zweite Maschine** (Messung von Louis, `03078a3` gegen `d16c490`, je zwei Durchgänge im Wechsel): PLK Kaffeehaus schwerster Block 48,2 auf 30,9, Mittel 38,2 auf 23,1 (Faktor 1,6). Prüfsummen gleich: alle 283 Programme bei Block 512 und Block 17 (48 kHz), Programme 0 bis 59 bei Block 64 und 44,1 kHz. Langsamer im schwersten Block: eine einzelne Stimme 3,67 auf 4,06, Blockgröße 1 228 auf 247.

**Oberfläche**, Prozessorzeit des offenen Fensters in Prozent eines Kerns (Linux, Software-Zeichnen):

| Seite | vorher (Ruhe / Note) | nachher |
|---|---|---|
| Klavier | 19,9 / 22,0 | 1,8 / 1,7 |
| Melodie | 27,3 / 27,2 | 1,6 / 1,5 |
| Klang | 33,3 / 33,3 | 1,5 / 1,4 |
| Details | 30,6 / 31,5 | 1,6 / 1,9 |
| Aufnahme | 39,0 / 41,4 | 1,7 / 2,3 |
| Effekte | 34,3 / 38,7 | 1,7 / 1,6 |
| Melodie läuft | 28,1 | 7,4 |

**Windows** (CI-Lauf 51851414265, Visual Studio, beide Stände im selben Job, abwechselnd, Minimum aus 4 Runden zu 15 Läufen). Der Ton ist in jedem Fall gleich, ebenso die Prüfsummen aller 283 Programme bei Block 512 und der ersten 40 bei Block 17 und bei 96 kHz. Auch Visual Studio und Ninja liefern dieselben Bits.

| Fall | schwerster Block vorher | nachher | Faktor | Mittel vorher | nachher | Faktor |
|---|---|---|---|---|---|---|
| cpu16 | 25,09 | 11,99 | 2,09 | 19,25 | 7,91 | 2,43 |
| fx136-3 | 40,21 | 20,14 | 2,00 | 27,96 | 14,63 | 1,91 |
| fx219-1 | 44,34 | 27,04 | 1,64 | 35,01 | 21,33 | 1,64 |
| fx219-4 | 32,17 | 21,68 | 1,48 | 26,02 | 16,19 | 1,61 |
| cpu16-tog | 23,75 | 11,11 | 2,14 | 19,22 | 7,90 | 2,43 |
| steal | 32,64 | 20,30 | 1,61 | 21,43 | 12,34 | 1,74 |
| one-voice | 2,43 | 2,73 | 0,89 | 1,57 | 1,51 | 1,04 |
| one-uni7 | 3,54 | 3,13 | 1,13 | 2,19 | 1,68 | 1,30 |
| uni1-16 | 16,14 | 9,01 | 1,79 | 12,19 | 6,14 | 1,99 |
| uni2-16 | 11,57 | 7,18 | 1,61 | 7,41 | 4,45 | 1,67 |
| cpu16-96k | 49,62 | 26,20 | 1,89 | 38,30 | 15,70 | 2,44 |
| cpu16-b17 | 41,62 | 21,60 | 1,93 | 20,52 | 8,68 | 2,36 |
| cpu16-b1 | 182,40 | 194,40 | 0,94 | 41,62 | 19,91 | 2,09 |

Langsamer im schwersten Block sind wie unter Linux eine einzelne Stimme (2,43 auf 2,73, rund 4 µs) und Blockgröße 1 (182 auf 194; dort überschritt schon die Basis die erlaubte Zeit).

**Endstand mit der Korrektur** (Lauf 51879467852, ein langsamerer Rechner): `cpu16` schwerster Block 46,00 auf 19,75 (Faktor 2,33), Mittel 36,46 auf 14,27; `fx136-3` 72,78 auf 35,47 (2,05); `fx219-1` 80,97 auf 46,53 (1,74), Mittel 64,62 auf 37,86. Eine Stimme 3,31 auf 3,41, Blockgröße 1 hier schneller (238 auf 212). Alle Prüfsummen wieder gleich.

Oberfläche auf dem Windows-Rechner der CI: vorher 157 bis 259 % eines Kerns, nachher unter 1 %. Der Rechner hat vermutlich keine Grafikkarte und zeichnet alles mit dem Prozessor. Die hohen Zahlen vorher sind deshalb nicht auf einen normalen PC übertragbar.

**CI**, gemessene Laufzeiten: Linux vorher 35 bis 47 min, Windows 29 bis 50 min, und das zweimal je Commit. Nachher einmal je Commit: Linux 17 min (mit gefülltem Zwischenspeicher, sonst 30 min), Windows 21 bis 36 min. 133 von 133 Tests und pluginval Stufe 10 auf beiden Systemen bestanden (Lauf 51851419477).

## 5. Probiert, lohnt nicht (unter 3 % am Ganzen, nicht eingebaut)

| Versuch | gemessen |
|---|---|
| Stumme Teiltongruppen in `bankOf` überspringen | −0,08 % Instruktionen (fx219-1) |
| Zwischenspeicher für Rotor und `BodyReverb`, `FxSplit` links/rechts gemeinsam | zusammen −2,1 % (fx219-1), −0,8 % (fx136-3) |
| MultiDrive-Weichen paarweise | 657 statt 666 Takte |
| Halbbandfilter gepaart | kein Gewinn |
| `Lr4` gepaart | Akkord-Effekt 12 bis 18 % langsamer |
| `1/sqrt(g)` merken; weißes Rauschen zu viert | je unter 0,5 % (geschätzt) |
| Oberfläche: Texte außerhalb des Ausschnitts früh überspringen | nicht vom Rauschen zu trennen |
| Windows-CI mit Ninja und Zwischenspeicher | nicht eingebaut: hier nicht prüfbar, beträfe das ausgelieferte Plugin |

**Würde Bits ändern, deshalb nur als Vorschlag:** eigene Näherung für `log1p`/`exp` in MultiDrive und Rotor. Geschätzt höchstens 2 bis 3 %
bei fx219-1; die Abweichung in dB ist nicht gemessen.

## 6. Unabhängige Prüfung
Ein Agent, der den Bau nicht kannte, hat `d16c490` und `03078a3` selbst gebaut und versucht, die Gewinne zu widerlegen.
- **Gewinne bestätigt**, eigene Messung (2 mal 15 Läufe, abwechselnd), schwerster Block / Mittel: `cpu16` Faktor 2,01 / 2,18, `fx136-3` 1,86 / 1,78, `fx219-1` 1,63 / 1,65, `cpu16-96k` 1,99 / 2,14, PLK Kaffeehaus 1,47 / 1,62. Auch ohne Hilfe der gemerkten Werte bleibt der Gewinn: vier Regler in jedem Block neu 1,74 / 2,06, 16 Notenstarts in jedem Block 1,57 / 1,93.
- **Fund, behoben:** Nach einem Wechsel der Abtastrate konnte ein gemerkter Wert der Breite stehen bleiben (`imageKept` fehlte in `forgetKept()`). Es brauchte einen eigenen Klang mit Breite und ohne Drift, dazu die doppelte Rate und genau eine Oktave höher; dann wich die Note um −18,8 dB vom richtigen Klang ab. Kein Werksprogramm war betroffen. Alle anderen gemerkten Werte sind daraufhin noch einmal auf die Abtastrate durchgesehen. Der Kerntest „width alone: nothing stale after another sample rate“ deckt das ab: ohne die Korrektur schlägt er fehl, mit ihr besteht er.
- **Gegenprüfung der Korrektur** (`03323b2`): 600 weitere Zufallssitzungen mit Ratenwechseln und Oktavsprüngen ohne Unterschied zur Basis; der Stand davor wich im selben Test in 193 Sitzungen ab. Alle 283 Programme mit erzwungener Breite über den Ratenwechsel gleich (vorher 113 verschieden). Keine weiteren Fälle dieser Art gefunden.
- **Bitgleich:** alle 283 Programme bei acht Kombinationen aus Blockgröße (1 bis 511) und Rate (22,05 bis 192 kHz), dazu 600 Zufallssitzungen durch den ganzen Prozessor ohne Unterschied.
- **Langsamer, nur im schwersten Block (Notenstart), im Mittel nicht:** eine Stimme bei Block 64 3,24 auf 3,51, Block 16 6,59 auf 8,00, Block 17 6,29 auf 7,94, Block 1 69,9 auf 109,9; 16 Stimmen ohne Unisono bei Block 17 14,5 auf 16,4 und Block 1 130 auf 181; volle Last mit Automation bei Block 1 180 auf 201. Nicht behoben, auf Wunsch von Louis nur vermerkt.
- **Tests:** 1409 Prüfungen vorher, 1462 nachher, keine fehlt, keine Grenze gelockert. ASan und UBSan ohne Befund. Stapelbedarf von `processBlock` unverändert (22,6 KB).
- **Nicht geprüft:** FL Studio, Hörtest, ARM und 32 Bit. Ohne SSE2 entstehen andere Bits als mit SSE2; das war schon vorher so.

## 7. Wofür die Luft reicht (nur Vorschläge, nichts gebaut, nichts gehört)
Maßstab: LED Erhu Abend mit voller Effektkette und 16 Noten liegt im schwersten Block bei 31 %, vorher 50 %. Rund 20 Punkte sind also frei, bis der alte Stand wieder erreicht ist. Die Kosten sind aus den Messungen oben hochgerechnet, nicht gemessen.

| Idee | Was man hören soll | Kosten bei 16 Noten (geschätzt) | Passt? |
|---|---|---|---|
| **Ensemble:** jede Note bekommt einen zweiten, leicht anderen Körper (eigene Schwebung, eigener Einsatz, links und rechts verteilt) | eine Gruppe statt einer einzelnen Quelle | Werkklang rund 14 bis 20 Punkte, Wavetable rund 10 bis 14 (so viel kosten die Stimmen heute) | ja, einmal; verbraucht fast die ganze Luft. Ein dritter Körper nur bis etwa 8 Noten |
| **Weicher Tabellenwechsel** in der Note, auch als Wanderung zwischen zwei Tabellen | der Klang verwandelt sich, statt umzuspringen | 2 bis 3 Punkte (Oszillatoren doppelt lesen) | ja, billig |
| **Mitschwingen:** gehaltene Noten regen einander an wie die Saiten eines Flügels | Akkorde wachsen zusammen, der Ausklang lebt | nicht abzuschätzen, erst ein Prototyp | offen |
| **Vierfache Überabtastung** für Sync, Warp, Ring und harte Verzerrung | sauberere, seidigere Höhen bei hohen, zerrenden Tönen | nicht gemessen; ändert den Klang alter Presets, deshalb nur als Schalter | offen |

Reihenfolge als Vorschlag: erst der weiche Tabellenwechsel (billig), dann das Ensemble als Schalter, Voreinstellung aus.
