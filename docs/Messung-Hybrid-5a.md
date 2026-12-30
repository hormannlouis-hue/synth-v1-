# Messung Hybrid 5a

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört.

## Alte Klänge
Grundlinie ist der Stand nach Stufe 0. Gegen `53666ba` sind dort nur die Vorlagen „Sequenzkanon“ und „Akkordfächer“ anders (bestellt). Alle 770 Prüfsummen (Programme 0 bis 330, Vorlagen, dazu derselbe Durchlauf mit 24 gehaltenen Noten) sind seitdem gleich geblieben.

## Rechenzeit
Befehle in `processBlock` (`callgrind`, jedes achte der 331 alten Programme) gegen den Stand nach Stufe 1: im Mittel +0,31 %, höchstens +0,68 % (Programm 328), Stand `8876d47`. Uhrzeit unter Windows gegen `53666ba` (Lauf 52353695886): im Mittel +1,0 % über 13 Fälle, höchstens +2,4 % (16 Noten, Block 1), alle Prüfsummen gleich, auch zwischen Visual Studio und Ninja.

## Frequenzmodulation (`core2` 2 bis 23)
- Tonhöhe bei ganzzahligem Verhältnis: höchstens 2 Cent daneben (Ziel 2).
- Störtöne neben den Obertönen bis C6 und 16 kHz, Tiefe 0,02 bis 1: höchstens −86,2 dB („Geklemmt“), die anderen Arten höchstens −88 dB. Ziel −70 dB.
- „Geklemmt“ hatte zuerst −58 dB, weil die Kennlinie knickt. Sie wird jetzt über jeden Rechenschritt gemittelt.

## Rückkopplung (`core2` 24 bis 35)
- Tiefe 0,3, Resonanz bis 1: mindestens 98,1 % der Energie auf den Obertönen (Ziel 90), höchstens 0,04 Cent daneben. Bei Resonanz 0,5 waren es zuerst 55 %. Seitdem zieht die Schleife einen Teil dessen ab, was die Resonanz anhebt.
- Störtöne bis Tiefe 0,3: höchstens −87,7 dB. Zuerst −54 dB: Mit Rückkopplung lief der Phasenschritt durch die Glättung des Sync-Sprungs, obwohl Sync aus war.

## Filterarten (`core2` 36 bis 49)
| Art | Gemessen | Ziel |
|---|---|---|
| Leiter genau | höchstens 0,00007 neben der auskonvergierten Lösung (Ecke 20 kHz) | 0,0005 |
| Leiter sauber | lauter Ton 0,05 dB leiser als ein leiser, „Leiter genau“ 6,7 dB | |
| Formwandler | höchster Punkt aller Flächen +5,85 dB (Satz „Schlucht“) | 6 |
| Farbe | in der Mitte bitgleich zum Eingang | bitgleich |
| Inverter | klingt 0,262 s nach, Filter 1 0,244 s; 48 gegen 96 kHz höchstens 0,23 dB bis 4 kHz | 0,5 dB |
| Doppelkamm | beide Töne höchstens 2,0 Cent daneben, bei offener Ecke | 2 |

Zwei Einschränkungen:
- **Inverter:** Für Töne bei 8 kHz sind es zwischen 48 und 96 kHz rund 1,2 dB. Das ist die Stauchung der Frequenzachse, die Filter 1 auch hat. Der Test misst bis 4 kHz.
- **Doppelkamm:** Liegt die Ecke nahe am Ton oder darunter (4 kHz bei 3520 oder 7040 Hz), rückt die Spitze um 10 bis 38 Cent. Fällt der zweite Ton dicht neben einen Oberton des ersten, ohne ihn zu treffen, verschmelzen beide (Abstand 0,79: 4 Cent). Der Test nimmt solche Abstände nicht.

## Nach der Prüfung (`core2` 51 bis 61)
| Fund | Vorher | Jetzt | Grenze |
|---|---|---|---|
| Knick der Welle, wenn FM von Osz 1 auf null geht und Osz 2 per Sync daran hängt | +51,9 dB | 0,0 dB | +3 |
| Energie auf den Obertönen, Rückkopplung 0,3 durch Hochpass 24 / Bandpass 24 / Diffusor | 28 / 20 / 75 % | je 100 % | 90 |
| dasselbe mit voller FM (Tiefpass 24, 2,5 kHz) | 43 % | 100 % | 90 |
| Störtöne bis C6: Osz 2 moduliert und wird moduliert | −29,2 dB | −70,1 dB | −70 |
| Puls als Quelle | −25,9 dB | −82,7 dB | −70 |
| Rechteck-Sub als Quelle | −64,9 dB | −73,3 dB | −70 |
| mit Sync-Verhältnis 2 | −50,1 dB | −86,0 dB | −70 |
| mit Verformer „Biegen“ | −52,9 dB | −71,5 dB | −70 |
| „Geklemmt“ mit Tabelle als Quelle, bis C6 | 4,76 Cent | 0,25 Cent | 2 |
| Leiter genau, Rauschen, Ecke 20 kHz, 44,1 kHz | 165 von 57600 Werten daneben, bis 1,63 | keiner | 0,0005 |
| Doppelkamm im Effekt-Modul bis 192 kHz | 629 Cent | 4 Cent | 10 (Messraster 5) |
| Ausklang des Moduls „Filter“ gegen die gemeldete Zeit | 18,2 s länger | 0,9 s kürzer | 0 |

Preis dafür:
- Hinter Hochpass- und Bandpass-Arten und dem Diffusor liegt in der Schleife ein Tiefpass, der der Note folgt. Je tiefer die FM, desto weniger wirkt die Rückkopplung.
- „Biegen“ wird bei hohen Noten mit starker FM flacher.
- Der Test des Umschaltens von Tief- auf Hochpass in der Schleife (`core2` 34) vergleicht jetzt mit demselben Umschalten ohne Rückkopplung. Dort war es seit jeher ein Sprung (+12,5 dB gegen den ruhenden Klang). Vorher verdeckte ihn das Dauergeräusch der Rückkopplung.

## Presets „Welle 9“
| Preset | Spitze eines Tons | Mod-Rad ändert ein Band um | schwerster Block, Windows-CI |
|---|---|---|---|
| BAS Eisenherz | −14,3 dBFS | 8,0 dB | 4,9 % |
| BAS Dampfhammer | −15,7 dBFS | 8,0 dB | 6,4 % |
| BAS Kettenbiss | −9,8 dBFS | 6,9 dB | 3,9 % |
| LED Lichtbogen | −18,1 dBFS | 4,1 dB | 5,3 % |
| PAD Wandelgang | −14,7 dBFS | 7,7 dB | 18,6 % |
| PLK Zwillingssaite | −15,0 dBFS | 7,1 dB | 13,8 % |

Zeitmessung mit 16 Tasten in Blöcken zu 64 Samples (Lauf 52353695886, Stand `8876d47`), Grenze 35 %. Bässe und Lead sind einstimmig.

## Oberfläche
Das Bild einer Filterart rechnet höchstens 0,02 ms, ein Blick auf eine Seite höchstens 0,56 ms (`play` 43, Grenze 5 ms, die Seite „FM + Formen“ ist dabei).
