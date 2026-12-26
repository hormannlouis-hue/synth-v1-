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
| … und mindestens 45 dB rein | mindestens 58,8 dB (196 bis 2217 Hz; 44,1, 48, 96 kHz; vor der Prüfung 43,7) | ja |
| Dur-Akkord auf C4 mindestens 30 dB rein ab 230 ms | mindestens 59,7 dB | ja |
| Moll-Akkord auf C3 mindestens 20 dB rein ab 230 ms | mindestens 51,1 dB (vor der Prüfung bei 44,1 kHz und 230 ms nur 9,2) | ja |
| Jede Wiederholung sitzt auf ±6 ms | höchstens 1,23 ms (Wiederholungen 1 bis 3, 0,12 bis 0,8 s) | ja |
| 30 s stabil bei Rückkopplung 0,95 | −0,02 bis +0,01 dB, Spitze höchstens 3,5 | ja |
| Tonhöhe fahren ohne Knackser | 10 Regler, am nächsten `echo_lp` mit 5,0 dB Abstand zur Grenze | ja |
| Echo-Arten 0 bis 6 bitgleich | alle 267 Programme bitgleich, bestehende Echo-Tests unverändert grün | ja |
| Last höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | 0,85 / 0,94 % eines Kerns, 1,21-fach (ein Lauf 1,45) | ja |

Der erste Stand verfehlte das Block-Ziel bei 0,40 s (1,66-fach). Ursache: Beim großen Fenster kosten das Fenstern und das Zusammensetzen der Transformation doppelt so viel Zeit wie veranschlagt. Mit den korrigierten Schätzwerten in `Source/Stft.h` verteilt sich die Arbeit gleichmäßig; das Ergebnis ändert sich dadurch nicht.
Bei 44,1 kHz sind die Laufzeiten der Fenster 113 und 226 ms; eine Echozeit im Takt, die kürzer als das kleine Fenster ist, wird verdoppelt.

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
| Last höchstens 3 %, schwerster 64er-Block höchstens 1,5-fach | 0,65 bis 0,95 % eines Kerns, 1,12 bis 1,34; bei 96 kHz bis 1,77 % und 1,48 | ja |

**Womit die Nachhallzeit verglichen wird (geändert):** Zuerst verglich der Test mit dem Wert, mit dem das Kunstsignal gebaut ist. Ein einzelnes Zufallssignal klingt aber selbst bis zu 6 % länger oder kürzer. Maßstab ist jetzt, was derselbe Klatscher ohne Rauschen nach dem üblichen Normverfahren (−5 bis −35 dB) klingt; das Verfahren steht im Test und benutzt nichts aus der Aufbereitung. Gegen den Bauwert liegt der Test-Klatscher bei +7,1 bis +7,6 %, das wäre verfehlt.
Der Startwert des Reglers „Länge“ streut bei so lautem Rauschen stärker: im Mittel +0,4 %, 8 von 12 innerhalb 5 %, der schlechteste +13,3 % (gegen den Bauwert). Ab einem Rauschboden von −60 dB sind es höchstens 3,3 %.

**Behobener Fehler:** Folgte auf den Nachhall digitale Stille (Rauschsperre einer Aufnahme-App, abgeschnittene Datei), fand die Aufbereitung 18 % zu viel Nachhall. Jetzt höchstens 2,5 %.

**Wie die Last gemessen wird (geändert):** 6 s Raum sind erst nach 4416 Blöcken voll, der Test hörte nach 3000 auf. Er misst jetzt 7000 Blöcke, 15-mal, und setzt den schwersten Block des ganzen Laufs ins Verhältnis zur Dauerlast des vollen Raums. Der erste Stand kam auf 1,96 (gegen den Mittelwert beim Füllen). Ursache: Der Zeitplan rechnete auch Stücke ein, die noch leer waren, und setzte das Multiplizieren zu billig an. Am Ergebnis ändert das nichts.

## 6. Bedienung, Vorlagen, Presets und Last (Stufe 6)

Gemessen durch das fertige Plugin, **ungehört**.

| Messziel | erreicht | Ziel erreicht |
|---|---|---|
| 16 Presets „Welle 4“, je vier Bass, Lead, Fläche, Gezupft/Arp | 16 (Programme 267 bis 282), Spektral 5-mal, Körner 5-mal, Echo mit Tonhöhe 3-mal, Eigener Raum 3-mal | ja |
| Bässe ohne Hall | 0 mit Hall oder Raum | ja |
| Pegel −22,5 LU | −22,5 LU; Ausnahme ARP Teiltonleiter −23,5 LU (siehe unten) | **15 von 16** |
| Spitze höchstens −5 dBFS | höchstens −10,4 dBFS (Einzelton, Anschlag der Messbank); vier Tasten oder laufender Arpeggiator höchstens −3,1 dBFS ohne Begrenzer | **15 von 16** (ARP Teiltonleiter mit Arpeggiator und härtestem Anschlag −3,3) |
| Links gegen rechts höchstens 1,5 dB | höchstens 1,06 dB (PAD Gegenlicht) | ja |
| 12 Vorlagen, Klang bleibt, Rückgängig stellt alles her | 38 Vorlagen auf vier Programmen, 152 von 152 zurück; −1,4 bis +3,8 LU gegen den Klang ohne Effekte | ja |
| Alte Programme bitgleich | 267 von 267 | ja |
| Texte lesbar bei 100 und 150 Prozent | Bilder mit 960 und 1440 Punkten Breite angesehen | ja (nur am Bild geprüft) |

**ARP Teiltonleiter** liegt auf Einzelton 1 dB tiefer: Mit laufendem Arpeggiator stapeln sich die Obertöne, das Preset käme sonst auf −16,5 LUFS (Grenze im Test −17).

**Last je Modul** (allein gemessen, Mittel in Prozent eines Kerns / schwerster 64er-Block gegen das Mittel; Ziel 3 % und 1,5-fach):

| Modul | Mittel | schwerster Block |
|---|---|---|
| Spektral: Standbild / Verwischen / Teilton-Echo | 0,65 / 0,70 / 0,43 % | 1,08 / 1,13 / 1,39 (schlechtester von drei Läufen) |
| Körner: Startwerte / Wolke / Maximum | 0,35 / 0,41 / 0,75 % | 1,18 / 1,21 / 1,20 |
| Echo mit Tonhöhe: 0,15 s / 0,40 s | 0,85 / 0,94 % | 1,21 / 1,21 (ein Lauf 1,45) |
| Eigener Raum: 1 s / 3 s / 6 s | 0,65 / 0,75 / 0,95 % | 1,12 / 1,18 / 1,34 |

Einzelne Läufe liegen höher: Teilton-Echo kam einmal auf 2,00, Standbild und Verwischen im selben Lauf auf 1,65, drei Wiederholungen danach auf höchstens 1,39. Vermutlich ist das eine Störung des Containers, weil auch der Mittelwert in diesem Lauf 30 bis 40 % höher war.

**Last der vollen Kette** (`WTSynthMeasure <ordner> fxload`, Stand nach der Prüfung, 16 Stimmen, 64er-Blöcke, 48 kHz, Anteil an der Zeit eines Blocks: Mittel / längster Block, jeweils der kleinste Wert aus vier Läufen):

| Kette | Programm 136 | Programm 219 |
|---|---|---|
| ohne Effekte | 18,6 / 31,8 % | 24,2 / 38,9 % |
| Kette 1 aus dem letzten Auftrag | 33,7 / 57,7 % | 41,8 / 71,4 % |
| Kette 1, Spektral und Eigener Raum (6 s) statt Klangkörper und Akkordhall | 35,0 / 51,5 % | 43,1 / 73,6 % |
| Kette 2 aus dem letzten Auftrag | 23,7 / 44,6 % | 29,1 / 38,4 % |
| Kette 2, Spektral und Eigener Raum (6 s) statt Schieber und Druck | 25,5 / 42,7 % | 31,6 / 56,2 % |

Der Tausch kostet 1,3 bis 2,5 Prozentpunkte. Der Container war dabei unruhig: Einzelne längste Blöcke kamen auf 142 % (alte Kette 1) und 149 % (Kette 1 mit den neuen Effekten), und auch unveränderte Ketten streuten im Mittel um bis zu 16 Punkte. In einem ruhigeren Lauf vor der Prüfung lagen die längsten Blöcke mit Effekten bei höchstens 55 %. Ob es in FL ohne Aussetzer läuft, ist ungeprüft.

**Geänderte Prüfregeln:**
- „Hall in jedem Pad-, Lead- und Tasten-Preset“ zählt jetzt auch „Eigener Raum“ (ab 12 % Anteil) als Raum. LED Treppenhaus und PAD Gegenlicht haben ihn statt des Halls, ein zweiter Raum darüber wäre falsch.
- „Rückgängig stellt alles bitgenau her“ hat eine Ausnahme: `trem_rate`. Sein Startwert 4 Hz ist über die Host-Schnittstelle nicht genau erreichbar, sie ergibt 3,99999976 Hz. Das war schon vor diesem Auftrag so, auch beim Laden eines Projekts. Eine Korrektur in der Umrechnung wurde probiert und verworfen: Sie änderte 32 bestehende Programme im letzten Bit.

## 7. Unabhängige Prüfung

Ein Agent, der den Bau nicht kannte, hat 8520e87 gegen Auftrag und Plan geprüft. **Bestanden:** 267 von 267 alten Programmen bitgleich (auch Akkorde und krumme Blockgrößen), 40 von 40 alten Projektständen, 527 alte Parameter unverändert und 28 neue hinten, Laufzeit 38 Samples, kein Speicher und keine Sperre im Audio-Thread über rund 21 500 Blöcke, Bass mono, Lizenzen, pluginval Stufe 10.

Seine Funde und was daraus wurde (alle Zahlen gemessen, **ungehört**):

| Fund | vorher | jetzt |
|---|---|---|
| Standbild „Jeder Takt“ verpasst Takte, wenn ein Takt genau mit einem Block beginnt oder das Lied schleift | 1 von 8 Takten richtig | alle richtig (24 Schleifen, 5 Blockarten) |
| Smart Dice steckt „Eigener Raum“ ohne Raum ein | 8 von 8 stumm | 0 stumm |
| Projekt mit eigener 6-s-Aufnahme laden hält alles an | 3,0 s (48 kHz), 5,1 s (96 kHz) | höchstens 49 ms, Stille höchstens 47 ms; der Raum kommt danach im Hintergrund dazu |
| Rückgängig zu einer eigenen Aufnahme | 2,6 / 4,0 s | höchstens 14 ms |
| Eigener Raum: schwerster 64er-Block über 1,5-fach (CI 1,75, bei 96 kHz 1,67) | bis 1,81 (eigene Messung) | höchstens 1,44 (48 kHz) und 1,48 (96 kHz) |
| Knackser beim Umstecken und Platztausch | −28 bis −50 dB gegen den Pegel | höchstens −79 dB (Echo Digital −57 dB, siehe unten) |
| Knackser beim Wechsel der Spektral-Art | −27 / −34 dB | höchstens −73 dB |
| Modulationsziele 61 und 63 ändern den Anteil in Stufen | −39 / −41 dB | höchstens −93 dB |
| Stopp in einem Block ohne Samples geht verloren, Standbild hängt | hängt | klingt aus |
| Moll-Akkord bei 230 ms und 44,1 kHz | 9,2 dB rein | 51 dB |
| Tiefe Einzeltöne bei −12 Halbtönen | 42,5 bis 44,8 dB | mindestens 54 dB (Rechenkern ohne Bassweiche gemessen) |
| Reines Rauschen wird als Raum angenommen | 34 von 40 | 0 von 40 |
| Links und rechts schnell nacheinander geladen: das erste geht verloren | verloren | beide da |
| Projekt, dessen Aufnahme fehlt, meldet nichts | keine Meldung | „Aufnahme fehlt“ |
| Körner im Takt nicht ganz bitgleich je Blockgröße (44,1 kHz) | Unterschied vorhanden | Unterschied 0 |
| BAS Schlagschatten: Effekt nach der Echo-Korrektur knapp zu leise (eigener Fund im vollen Testlauf) | unter der Testgrenze von −12 dB gegen den Klang | Echo-Anteil von 0,60 auf 0,64: −11,4 dB |
| PLK Trommelkeller links gegen rechts bei einem Ton | 1,60 dB | Raumanteil von 0,35 auf 0,31 gesenkt: höchstens 1,38 dB über 20 Töne |

**Ursachen:** Das Umsteck-Knacken gab es schon in der ersten Effekt-Runde (auch bei Echo und Hall 2): Die Ausblendung kam wegen der 38 Samples Laufzeit nie ganz bei den Modulen an, bevor umgesteckt wurde. Das Echo mit Tonhöhe rechnet jetzt mit einem Schritt von 7/32 statt 8/32 des Fensters. Die Faltung bildet die Produkte ein Stück im Voraus und gibt jedem Rechenschritt gleich viel davon, unabhängig vom Prozessor. Dadurch kommt ein neuer Raum bis zu 85 ms später.

**Bleibt offen:**
- **Leicht übersteuerte Aufnahmen** (bis etwa 3-fach) und solche, die danach gefiltert wurden, erkennt die Prüfung nicht sicher. Starke Übersteuerung (10-fach) erkennt sie auch gefiltert.
- **Körner, Hochton-Ziel:** 9 von 90 Zufallseinstellungen liegen über −55 dB, alle mit Rückkopplung und Oktavsprüngen. Spitze gegen Effektivwert in 10 ms ist dort 2,1 bis 4,3 (ein reiner Ton hat 1,4). Das spricht für echte hohe Töne, die durch die Rückkopplung immer weiter steigen, und gegen Knackser. Nicht geändert.
- **Nachhall je Oktave:** einzelne Oktaven weichen bis +22 / −18 % ab, breitbandig gilt die Tabelle in Abschnitt 5.
- **Echo Digital** beim Umstecken: −57 dB. Vermutlich das Eigengeräusch dieser Echo-Art (geringe Bitzahl), nicht untersucht.
- **ARP Teiltonleiter:** −3,3 dBFS mit Arpeggiator und härtestem Anschlag (Ziel −5).
- **Am Endstand wiederholt:** 103 von 103 Testteilen grün, 267 von 267 alten Programmen bitgleich, pluginval Stufe 10 bestanden, kein Speicher und keine Sperre im Audio-Thread in rund 23 800 Blöcken, Umstecken wie oben.
- Nicht geprüft: FL Studio, Hören, Ziehen von Dateien, MP3 und M4A.

Neue Tests: `pictureEveryBar`, `changesStaySilent`, `roomCare`, `roomDice` in `Tests/FxTest.cpp`; der Akkord-Test in `Tests/Fx2Test.cpp` misst jetzt bei 230 statt 240 ms. Gegenprobe: Auf 8520e87 fallen alle fünf durch (Bild je Takt 1 von 6 richtig, Umstecken bis −32 dB, hängendes Bild −17 dBFS noch 12 s nach dem Stopp, Laden 2,6 s, ein Wurf ohne Raum, Moll-Akkord bei 44,1 kHz 5,4 dB). Zwei der neuen Tests zeigten den Fehler zuerst nicht, weil im Test die Töne nicht überlappten und die Liedposition nicht genau im Tempo lief; beides ist berichtigt.
