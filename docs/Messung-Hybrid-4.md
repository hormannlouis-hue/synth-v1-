# Messung Hybrid 4

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört, außer wo „Prototyp gehört“ steht.

## Alte Klänge
Prüfsummen aller 319 Programme und 54 Vorlagen gegen `e1a34a9`: Bitgleich sind 318 und 53. Anders sind nur LED Geisterzug (Programm 312) und die Vorlage „Geister-Weg“ (Nummer 42), beide aus Stufe 0 und so bestellt.

## Stufe 0
**Würfel** (`host_38_4`): Am Stand vor Hybrid 3 (`3afafb6`) liegt der höchste Median aus acht gleichen Tönen bei 21 Würfen bei −7,23 dBFS. Die Grenze ist deshalb −7,2 dBFS.
Daran scheiterte ein Wurf (Klasse 4, Wurf 0): Median −3,21 dBFS. Ursache: Die Sonde setzt die Zufallsfolge vor jedem Ton zurück und maß damit immer denselben, hier leisen Ton. Sie spielt jetzt nahe der Spitzengrenze bis zu fünf verschiedene Töne und stellt ihren Median auf höchstens −7,5 dBFS. Klänge ohne Zufall behalten die alte Regel.

## Stufe 2
**Chaos gegen den gehörten Prototyp** (600 s, je Note, geglättet wie dort, außerhalb des Synths gerechnet):

| | Prototyp | PAD Wetterleuchten |
|---|---|---|
| Umläufe je Sekunde | 0,717 | 0,708 |
| Filter, Streuung | 0,70 Oktaven | 0,70 Oktaven |
| Filter, Bereich | −1,6 bis +1,7 Oktaven | −1,7 bis +1,6 Oktaven |
| Tabellenlage, Streuung | 0,050 | 0,046 |
| Sägen gegeneinander, Streuung | 8,1 ct | 7,3 ct |

Das Tempo 0,9 des Prototyps zählt anders: Es rechnet 0,75 Zeiteinheiten je Umlauf, wirklich sind es 0,96. Gehört hat Louis also rund 0,7 Umläufe je Sekunde, das Preset steht auf 0,703.
Der Prototyp nahm für „Y“ die dritte Größe, (z − 24)/17. Im Synth ist Y nach dem Auftrag y/26,5. Dessen Ausschlag ist kleiner, deshalb stehen die beiden Tiefen im Preset höher (0,27 und 0,43).

- Umläufe je verlangtem Umlauf: Lorenz 1,012, Rössler 1,025.
- Bereich: Lorenz X −0,97 bis 1,00, Y −0,98 bis 1,00; Rössler −0,98 bis 0,98.
- Gezeichneter Weg: gleichmäßig auf allen sieben geprüften Linien.

## Stufe 3
- Halten 0,3 s macht einen kurzen Ton 0,300 s länger. Hüllkurvenrate 2 und 0,5: 0,48- und 2,04-mal so lang.
- Klangkarten: bei voller Stärke liegen die Stimmen 7,1 ct auseinander.
- Kurvenpunkte: 4000 zufällige Bewegungen weit über die Ränder, immer in Reihenfolge und im Bereich.

## Stufe 4
- Werkmuster „Vierzehn“ gegen den Prototyp über vier Takte: 63 von 63 Noten, höchstens 0,019 ms Abstand.

## Umschalten im klingenden Ton
Größter Knick der Welle gegen den ruhigen Klang: bei allen 24 geprüften Schaltern und Rissen höchstens +0,5 dB (erlaubt +3, bei Bewegungen +4,5).

## Stufe 6
Alle zwölf Presets, Taste C4 (FL C5), Anschlag 110. Ziel in Klammern:
- Spitze −9 dBFS oder leiser (höchstens −5). Links und rechts höchstens 1,2 dB auseinander (1,5).
- Mod-Rad: bewegt überall ein Band um mindestens 4,7 dB (3,3).
- „Aktive Stimmen“ in den Flächen: Sieben Tasten sind höchstens 1,3 dB lauter als drei (2), ohne die Verbindung 3,2 bis 4,4 dB.

## Rechenzeit alter Presets
Befehle gezählt mit `callgrind` an 40 der 319 alten Programme (jedes achte), gegen die Basis: im Mittel −0,1 %, höchster Wert +0,6 % (Programm 49), niedrigster Wert −2,6 % (Programm 1). Vor den Kürzungen waren es im Mittel +3,2 % (13 Programme), erlaubt sind 2 %.
Nach den Behebungen der Prüfung (`52c6d67`, dieselben 40 Programme): im Mittel −0,1 %, höchstens +0,3 % (Programm 216).
