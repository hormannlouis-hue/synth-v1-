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

## Verlust in Mono, alle 319 Presets
Gemessen mit `WTSynthMeasure <ordner> monoloss 0 319`: drei Töne je Preset (Bässe F1, C2, G2, sonst C3, C4, C5), je 3 s gehalten und 1 s Ausklang, Leistung der Mitte gegen den Mittelwert aus L und R.

- **Über den ganzen Ton gerechnet verliert kein Preset mehr als 6 dB.** Am meisten: SPC Sternstaub mit 3,2 dB.
- **Die Anzeige neben dem Mono-Knopf** (rund 1 s geglättet) geht bei zwei Presets kurz unter −6 dB und bei zwölf weiteren kurz unter −3 dB:

| Preset | tiefster Wert der Anzeige | schlechtester ganzer Ton |
|---|---|---|
| PAD Morgenrot | −11,5 dB (rot) | −0,9 dB |
| PAD Glaswolke | −9,9 dB (rot) | −0,7 dB |
| SPC Tiefenrausch | −5,8 dB (gelb) | −2,2 dB |
| PAD Crystal Glass | −5,5 dB (gelb) | −2,7 dB |
| SPC Sternstaub | −4,2 dB (gelb) | −3,2 dB |
| PAD Wolkenorgel | −3,7 dB (gelb) | −2,8 dB |
| LED Selbstlaut | −3,6 dB (gelb) | −0,7 dB |
| SPC Glass Horizon | −3,5 dB (gelb) | −2,6 dB |
| LED Brandung | −3,4 dB (gelb) | −0,8 dB |
| SPC Ether Halo | −3,3 dB (gelb) | −2,3 dB |
| FX Tension Riser | −3,3 dB (gelb) | −2,4 dB |
| LED Stahlseil | −3,3 dB (gelb) | −1,3 dB |
| LED Strahltriebwerk | −3,3 dB (gelb) | −2,1 dB |
| SPC Slow Evolution | −3,2 dB (gelb) | −2,5 dB |

Nur aufgelistet, nichts geändert. Gezählt sind auch leise Stellen bis 20 dB unter dem lautesten bisherigen Moment, bei weich einsetzenden Klängen also schon der Anfang. Bei PAD Morgenrot und PAD Glaswolke ist der ganze Ton fast ohne Verlust, der rote Wert dauert also nur kurz.

## Stufe 7, WT Synth FX
- **Anteil 0:** 0 Samples Unterschied zum Eingang, 38 Samples später. Geprüft mit der Voreinstellung, zehn Effekten auf Anteil 0, Mono, Mono auf Stereo, 11,6 dB über Vollaussteuerung und 44,1 kHz.
- **Vorlagen** gegen den Eingang: −2,2 bis +3,1 LU, höchste Spitze −0,4 dBFS.
- **Stille** bleibt bei allen Vorlagen unter −200 dBFS, nur „Schmutznebel“ rauscht mit −69 dBFS (Dither des Bitcrushers).
- **Anschlagsucher:** 16 von 16 Kicks, höchstens 0,2 ms spät. Kein Fehlalarm bei Tremolo-Bass und Rauschen.
- **Akkordhall:** Akkordtöne liegen 44 bis 80 dB über dem stärksten fremden Ton.

## Rechenzeit auf Windows
Workflow `tempo-vergleich`, Lauf 52201756784, Stand `757abdb` gegen die Basis `6ef71c0`, beide auf derselben Maschine abwechselnd gemessen. Angaben in Prozent der Zeit, die ein Block dauern darf.

**Die zwölf Presets „Welle 7“**, 16 Tasten, schwerster Block (Ziel höchstens 35 %):

| Preset | schwerster Block | Mittel |
|---|---|---|
| PLK Glasbruch | 18,9 % | 10,9 % |
| PAD Schneetreiben | 15,0 % | 8,3 % |
| PAD Randlicht | 13,6 % | 6,0 % |
| PLK Kammerflimmern | 10,1 % | 4,8 % |
| die übrigen acht | höchstens 6,1 % | höchstens 2,7 % |

**Alte Programme und Fälle** (13 Stück): im Mittel +1,4 % Zeit gegenüber der Basis. Ausreißer: ein Block je Sample (`cpu16-b1`) im Mittel +5,3 %, der schwerste Block bei 16 Stimmen (`cpu16`) von 11,9 auf 13,2 % der erlaubten Zeit (+10,8 %). Die Streuung zwischen zwei Runden desselben Standes lag bei 1,6 bis 3,4 %. Klang: Programme 0 bis 282 auf Windows bitgleich zur Basis.

