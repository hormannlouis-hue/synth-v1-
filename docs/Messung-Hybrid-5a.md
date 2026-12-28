# Messung Hybrid 5a

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört.

## Alte Klänge
Grundlinie ist der Stand nach Stufe 0. Gegen `53666ba` sind dort nur die Vorlagen „Sequenzkanon“ und „Akkordfächer“ anders (bestellt). Alle 770 Prüfsummen (Programme 0 bis 330, Vorlagen, dazu derselbe Durchlauf mit 24 gehaltenen Noten) sind seitdem gleich geblieben.

## Rechenzeit
Befehle in `processBlock` (`callgrind`, jedes achte der 331 alten Programme) gegen den Stand nach Stufe 1: im Mittel +0,06 %, höchstens +0,23 % (Programm 224). Uhrzeit unter Windows gegen `53666ba` (Lauf 52331560886): im Mittel +0,7 % über 13 Fälle, alle Prüfsummen gleich, auch zwischen Visual Studio und Ninja.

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

## Presets „Welle 9“
| Preset | Spitze eines Tons | Mod-Rad ändert ein Band um | schwerster Block, Windows-CI |
|---|---|---|---|
| BAS Eisenherz | −14,3 dBFS | 8,0 dB | 5,0 % |
| BAS Dampfhammer | −14,9 dBFS | 5,7 dB | 6,5 % |
| BAS Kettenbiss | −9,8 dBFS | 6,9 dB | 4,1 % |
| LED Lichtbogen | −18,1 dBFS | 4,1 dB | 5,7 % |
| PAD Wandelgang | −14,7 dBFS | 7,7 dB | 22,7 % |
| PLK Zwillingssaite | −15,0 dBFS | 7,1 dB | 16,6 % |

Zeitmessung mit 16 Tasten in Blöcken zu 64 Samples (Lauf 52331560886), Grenze 35 %. Bässe und Lead sind einstimmig. PAD Wandelgang bekam danach seine Chaos-Bewegung auf andere Matrixplätze, der Wert stammt von vorher.

## Oberfläche
Das Bild einer Filterart rechnet höchstens 0,02 ms, ein Blick auf eine Seite höchstens 0,56 ms (`play` 43, Grenze 5 ms, die Seite „FM + Formen“ ist dabei).
