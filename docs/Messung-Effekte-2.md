# Messung „Effekte 2“

Auftrag „Effekte 2“, Plan `docs/Effekte-2-Plan.md`. Gemessen im Cloud-Container (Linux, 4 Kerne), Kunstsignale, 48 kHz, wo nichts anderes steht.
**Alles hier ist gemessen, nichts davon hat Louis gehört.** Verhalten in FL Studio: ungeprüft.

## 1. Grundlage (Stufe 1)
| Ziel | erreicht | |
|---|---|---|
| Alle 267 Programme bitgleich zu 7936d97 (`WTSynthMeasure <ordner> hash`) | 267 von 267 | ja |
| Unverändertes Spektrum gibt das Signal auf −90 dB genau zurück | −116 bis −139 dB (44,1 / 48 / 96 kHz, Fenster 2048 bis 8192) | ja |
| Projekt aus 7936d97 lädt mit denselben Werten | ja, alle Regler; ebenso eine gespeicherte Vorlage (Test `firstRound`) | ja |
| Bestehende Regler: Reihenfolge, Bereich, Startwert, Listenlänge | unverändert, 28 neue hinten angehängt | ja |

Das Kurzzeitspektrum (`Source/Stft.h`) nimmt für die drei festen Schrittweiten 1/4 und 1/8 des Fensters. Krumme Schrittweiten (gebraucht vom Teilton-Echo, damit die Wiederholungen auf dem Raster sitzen) geben das Signal nur auf −79 bis −82 dB genau zurück.

## 2. Spektral (Stufe 2)
Gemessen durch die fertige Effektkette (`Tests/Fx2Test.cpp`) und durch das ganze Plugin (`secondPlayed` in `Tests/FxTest.cpp`), 44,1 / 48 / 96 kHz.

| Ziel | erreicht | |
|---|---|---|
| Standbild, Leben 0, hält 10 s auf ±0,1 dB | 0,003 bis 0,036 dB | ja |
| … und bleibt mindestens 50 dB rein | 62 bis 67 dB (Ton 220 Hz) | ja |
| Leben 1 höchstens 1,5 dB leiser | +0,14 bis +0,33 dB (also nicht leiser) | ja |
| Bildwechsel ohne Knackser | wie ein Sprung von −81 dB (Grenze −60) | ja |
| Verwischen, Tilt −1 / +1: mindestens 12 dB Unterschied Ton gegen Rauschen im Ausklang | −83,9 dB / +21,8 dB gegen den Klang selbst | ja |
| Teilton-Echo: Abstand der Wiederholungen auf ±6 ms | höchstens 1,08 ms, die dritte Wiederholung 1,73 ms neben dem Raster | ja |
| … auch nach Tempowechsel und Sprung | höchstens 3,54 ms je Wiederholung | ja |
| 30 s stabil bei Rückkopplung 0,85 | ja (−0,06 dB, Spitze 3,2) | ja |
| Stopp, Sprung, alle Noten aus: klingt aus, nichts hängt | im Plugin mit Arpeggiator und Sequenzer: 11 s danach unter −80 dBFS | ja |
| Last je Modul höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | Standbild 0,66 % (1,11), Verwischen 0,70 % (1,07), Teilton-Echo 0,43 % (1,26) | ja |
| Ergebnis bei jeder Blockgröße gleich | Unterschied 0 | ja |

Dazu: „Jeder Anschlag“ nimmt mit dem Arpeggiator wirklich jede gespielte Note (Test `stillFollowsArp`). Stopp und Sprung lassen auch ein Bild „von Hand“ ausklingen.
Das Teilton-Echo arbeitet mit veränderlicher Schrittweite, damit die Wiederholungen auf dem Raster sitzen. Nach einem Tempowechsel behalten schon klingende Echos ihre Schrittweite, daher die bis zu 3,54 ms.

## 3. Körner (Stufe 3)

`Source/Grains.h`, gemessen durch das fertige Plugin (`WTSynthHostTests`), **ungehört**.

| Messziel | erreicht | Ziel erreicht |
|---|---|---|
| Sinus 220 Hz, Hochton-Spitze (über 8 kHz) mindestens 55 dB unter dem Pegel, jede Einstellung und jede Reglerfahrt | 98 dB und mehr, bei Fahrten 97 dB | ja |
| Pegel über Dichte und Größe ±1,5 dB ab Überlappung 1 | −1,05 bis +0,16 dB gegen den Eingang | ja |
| Im Takt beginnt jedes Korn auf ±1 ms genau | höchstens 0,02 ms (44,1, 48, 96 kHz) | ja |
| Gleiche Eingabe gibt gleiches Ergebnis, bei jeder Blockgröße | Unterschied 0 | ja |
| Bass unter `fx_bass_hz` mono und trocken | Pegel ±0,00 dB, Seitenanteil −77 dB | ja |
| Reglerfahrten ohne Knackser | 10 Regler, am nächsten `gran_oct` mit 16,6 dB Abstand zur Grenze | ja |
| Last höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | 0,34 bis 0,75 % eines Kerns (1,17 bis 1,23) | ja |

Der Pegelfaktor eines Korns steht beim Start des Korns fest (Plan 4: fester Faktor statt Neons Wurzel).
