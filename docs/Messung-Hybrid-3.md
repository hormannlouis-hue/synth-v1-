# Messung Hybrid 3

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört.

## Alte Klänge
Prüfsummen aller 307 Programme und 38 Effekt-Vorlagen gegen `3afafb6`:

| Stand | Programme | Vorlagen |
|---|---|---|
| nach Stufe 1 | bitgleich | bitgleich |
| nach Stufe 2 | bitgleich | bitgleich |
| nach Stufe 3 | bitgleich | bitgleich |
| nach Stufe 4 | bitgleich | bitgleich |
| nach Stufe 5 | bitgleich | bitgleich |
| nach Stufe 6 (307 alte Programme, 38 alte Vorlagen) | bitgleich | bitgleich |

## Stufe 2
**Filter-FM, volle Tiefe (±3 Oktaven), eine Säge als Klang.** Anteil von allem unter 16 kHz, was kein Teilton der Note ist, in dB. Die Messung selbst reicht bis etwa −90 dB, so tief liegt sie auch ohne Filter-FM.

| Art | Sinus, Ecke 1 kHz (C3, C5, C6) | Sinus, 4 kHz | Säge als Quelle, 1 kHz |
|---|---|---|---|
| Tiefpass | −89, −89, −90 | −89, −89, −90 | −88, −88, −91 |
| Hochpass | −90, −90, −89 | −88, −90, −90 | −89, −90, −90 |
| Bandpass | −90, −90, −90 | −90, −90, −90 | −89, −89, −91 |

Ziel war −70 dB bis C6. Außerhalb des Synths gerechnet bleiben über 16 kHz bei C6 Reste (Sinus bei 4 kHz −57 dB, Säge als Quelle −42 dB), und ein schmaler Puls als Quelle verfehlt das Ziel auch darunter (−62 dB bei C6).

Hub gemessen: 800 Hz geht von 100 bis 6095 Hz (3,00 Oktaven abwärts, 2,93 aufwärts, weil die Ecke weich gegen 20 kHz läuft).

**„Oktave“**, Dreieck, Säge, Rechteck und Puls (25 %) bei A1, A2, C4, C6, Stärke 0, 0,5, 1: Grundton mindestens 20,1 dB unter der Oktave (Puls bei C4 am knappsten, Ziel 15). Störtöne bei C4 höchstens −86,8 dB. Lautheit gegen das Original −1,8 bis +2,4 LU.

**„Unten schmaler“** bei 1: 20 Cent bei A1 klingen wie 4,2 Cent (Unterschied zu fest eingestellten 4,2 Cent −44 dB). Die erste Auslöschung kommt 5,0-mal später (gerechnet 4,8).

## Stufe 3
- Impuls bei Sample 500: Ausgang bei 538 im Hauptweg, auf Weg A und auf Weg B, mit der Verzerrung auf jedem der drei Wege.
- Jede Quelle allein auf Weg A, auch mit Zerre je Note und Filter-FM: Versatz 0, kein messbarer Unterschied zum Klang ohne Filter.
- Ausklang gegen gemeldete Zeit, Anteil 0 auf Weg A: Hall 3 s −106 dB, Echo −82 dB, Klangkörper −135 dB.

## Stufe 4
- Alle Module mit Anteil knapp über 0, auf Höhen, Tiefen, Mitte und Seiten, Trennung 120, 200 und 2000 Hz: 20 Hz bis 16 kHz auf 0,04 dB glatt.
- Sauberer Sub plus gleicher Ton im Hauptweg, E1 bis A2: höchstens 0,18 dB Unterschied (Ziel 0,5).
- Verzerrung, Trennung 1 kHz: 100 Hz auf „Nur Höhen“ −120 dB Verzerrung, 4 kHz auf „Nur Tiefen“ −126 dB. „Nur Seiten“ in Mono −161 dB.
- Hall 2 auf Weg A, „Nur Tiefen“ unter 150 Hz: G1 −29 dB, G5 −84 dB (ohne Band −59 und −31).

## Stufe 5
- **Zerre 2**, Stärke 0,7: C-Moll mit Schieflage 0,7, alles unter 60 Hz gegen das Ganze: Röhre −65, Band −65, Diode −69, Hart −69 dB. Störtöne bei einem Sinus auf C7: −90, −89, −62, −57 dB.
- **Eigene Kennlinie:** Eine Gerade macht nur lauter (Verzerrung 1: +20,00 dB), hinzu kommt nichts über −98 dB.
- **Filter:** Kamm C2 bis C6 auf 3 Cent genau, halber Antrieb hält den Pegel (+0,4 dB).
- **Mono-Anzeige:** 4,70 dB bei zwei um 1,9 rad verschobenen Seiten (gerechnet 4,71).

## Stufe 6
- **LED Geisterzug:** Der Weg liegt 5,0 dB unter dem Kern, der Kern ist LED Nachtzug ohne Hall und Echo (Unterschied 0).
- **Kicks mit Rumble** (Tunnelbau, Walzwerk): Rumble unter dem Schlag −16,5 und −14,4 dB gegen den Kick, danach 7,4 und 6,0 dB lauter als unter dem Schlag. Seiten −38 und −33 dB.
- **Alle zwölf Presets:** Spitze höchstens −5,2 dBFS bei einem Ton, −3,4 dBFS beim Vierklang. Links gegen rechts höchstens 1,3 dB. Mod-Rad: stärkste Änderung eines von 24 Bändern mindestens 3,3 dB.

**Rechenzeit alter Presets**, Befehle in `processBlock` gegen die Basis (`callgrind`, 16 Stimmen, Blöcke von 64), 42 Programme über die ganze Liste verteilt: im Mittel −0,1 %, mittlerer Wert +0,8 %, höchstens +1,5 % (Programm 120), am besten −10 % (Programme 8 und 12, Presets mit Asymmetrie in der Verzerrung). Vor der Kürzung waren es im Mittel +2,8 %.
