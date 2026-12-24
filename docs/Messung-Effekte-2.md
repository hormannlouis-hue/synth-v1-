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

## 4. Echo mit Tonhöhe (Stufe 4)

`Source/PitchEcho.h` (Echo-Art 7, Spektralgipfel verschieben), gemessen durch das fertige Plugin, **ungehört**.

| Messziel | erreicht | Ziel erreicht |
|---|---|---|
| Einzelton auf 1 Cent genau bei −12, +3, +5, +7, +12 | höchstens 0,01 Cent | ja |
| … und mindestens 45 dB rein | mindestens 47,4 dB (196 bis 2217 Hz; 44,1, 48, 96 kHz) | ja |
| Dur-Akkord auf C4 mindestens 30 dB rein ab 230 ms | mindestens 49,4 dB | ja |
| Moll-Akkord auf C3 mindestens 20 dB rein ab 230 ms | mindestens 45,3 dB | ja |
| Jede Wiederholung sitzt auf ±6 ms | höchstens 1,00 ms (Wiederholungen 1 bis 3, 0,12 bis 0,8 s) | ja |
| 30 s stabil bei Rückkopplung 0,95 | −0,02 bis +0,01 dB, Spitze höchstens 3,5 | ja |
| Tonhöhe fahren ohne Knackser | 10 Regler, am nächsten `echo_lp` mit 5,0 dB Abstand zur Grenze | ja |
| Echo-Arten 0 bis 6 bitgleich | alle 267 Programme bitgleich, bestehende Echo-Tests unverändert grün | ja |
| Last höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | 0,79 bis 0,86 % eines Kerns, 1,20 bis 1,21 | ja |

Der erste Stand verfehlte das Block-Ziel bei 0,40 s (1,66-fach). Ursache: Beim großen Fenster kosten das Fenstern und das Zusammensetzen der Transformation doppelt so viel Zeit wie veranschlagt. Mit den korrigierten Schätzwerten in `Source/Stft.h` verteilt sich die Arbeit gleichmäßig; das Ergebnis ändert sich dadurch nicht.
Bei 44,1 kHz sind die Laufzeiten der Fenster 116 und 232 ms; eine Echozeit im Takt, die kürzer ist, wird verdoppelt.

## 5. Eigener Raum (Stufe 5)

`Source/RoomReverb.h` (Faltung in zwei Stufen), `Source/RoomResponse.cpp` (Aufbereitung), `Source/RoomBuilder.h` (Hintergrund), gemessen durch das fertige Plugin, **ungehört**.

| Messziel | erreicht | Ziel erreicht |
|---|---|---|
| Künstlicher Klatscher mit Rauschboden bei −35 dB: Nachhall auf 5 % genau | Test-Klatscher +2,7 bis +3,2 %; über zwölf Klatscher 11 innerhalb 5 %, der schlechteste +8,8 % | **nicht bei jedem Klatscher** |
| … kein stehendes Rauschen | 2 s nach dem Klatscher −242 dB und tiefer | ja |
| Gegen direkte Faltung −90 dB | −130 dB (0,1 bis 6 s; 44,1, 48, 96 kHz, auch über einen Raumwechsel) | ja |
| Nass gegen trocken höchstens +3 LU, auch auf den Eigentönen von acht Werkklängen | höchstens 0,0 LU auf Eigentönen, −0,5 bis −3,1 LU mit Rauschen | ja |
| Quellenwechsel und Reglerfahrten ohne Knackser | 3 Regler, am nächsten `fx_bass_hz` mit 25,4 dB Abstand; sechs Wechsel unter einem Akkord ohne Knackser | ja |
| Rückwärts im Takt endet auf ±3 ms auf dem Schlag | 0,8 ms zu früh (44,1, 48, 96 kHz) | ja |
| Projekt mit eigener Aufnahme speichern und laden: identisch | Unterschied 0, auch wenn das Projekt vor dem Ton geladen wird (100 KB) | ja |
| Fehlt die Bibliothek, läuft alles andere, und die Kachel sagt es | ja, und der Raum ist nach dem Speichern wieder da, sobald die Datei da ist | ja |
| Leer, zu kurz, übersteuert: klare Meldung | je eine deutsche Meldung | ja |
| Bass unter `fx_bass_hz` mono und trocken | Pegel −0,03 dB, Seitenanteil −46 dB | ja |
| Last höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | 0,63 bis 0,95 % eines Kerns, 1,18 bis 1,33 (vier Läufe) | ja |

**Womit die Nachhallzeit verglichen wird (geändert):** Zuerst verglich der Test mit dem Wert, mit dem das Kunstsignal gebaut ist. Ein einzelnes Zufallssignal klingt aber selbst bis zu 6 % länger oder kürzer. Maßstab ist jetzt, was derselbe Klatscher ohne Rauschen nach dem üblichen Normverfahren (−5 bis −35 dB) klingt; das Verfahren steht im Test und benutzt nichts aus der Aufbereitung. Gegen den Bauwert liegt der Test-Klatscher bei +7,1 bis +7,6 %, das wäre verfehlt.
Der Startwert des Reglers „Länge“ streut bei so lautem Rauschen stärker: im Mittel +0,4 %, 8 von 12 innerhalb 5 %, der schlechteste +13,3 % (gegen den Bauwert). Ab einem Rauschboden von −60 dB sind es höchstens 3,3 %.

**Behobener Fehler:** Folgte auf den Nachhall digitale Stille (Rauschsperre einer Aufnahme-App, abgeschnittene Datei), fand die Aufbereitung 18 % zu viel Nachhall. Jetzt höchstens 2,5 %.

**Wie die Last gemessen wird (geändert):** 6 s Raum sind erst nach 4416 Blöcken voll, der Test hörte nach 3000 auf. Er misst jetzt 7000 Blöcke, 15-mal, und setzt den schwersten Block des ganzen Laufs ins Verhältnis zur Dauerlast des vollen Raums. Der erste Stand kam auf 1,96 (gegen den Mittelwert beim Füllen). Ursache: Der Zeitplan rechnete auch Stücke ein, die noch leer waren, und setzte das Multiplizieren zu billig an. Am Ergebnis ändert das nichts.
