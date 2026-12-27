# Messung: Hybrid 2 (Quellen)

Alle Zahlen sind **gemessen**, wo nichts anderes steht, durch das fertige Plugin bei 48 kHz (Linux, ein Kern der Cloud-Maschine), nur mit Kunstsignalen oder Werkklängen.
Im Prototyp gehört sind Körner (Chor, Glas) und Tabellen aus Klängen (Baritonsax, Didgeridoo). **Band, Scheiben, Formeln und Handzeichnung sind ungehört.**
Ziele stehen in `docs/Hybrid-Plan.md`, Abschnitt 5 mit den Nachträgen 5.5. Nachmessen: `WTSynthHostTests korn <N>` und `table <N>`.

## Rohklang lesen
Störabstand im schlechtesten Fall, Töne von 1 bis 12 kHz, −12 bis +12 Halbtöne. Ziel: 60 dB.

| Verfahren | Störabstand | Kosten je Wert |
|---|---|---|
| 48 kHz, 4 Stützstellen (Hermite, wie im Prototyp) | 23,5 dB | nicht gemessen |
| doppelte Rate, 4 Stützstellen | 37,9 dB | 1,38 ns |
| doppelte Rate, 6 Stützstellen | 49,0 dB | 1,82 ns |
| **doppelte Rate, 8 Stützstellen, 512 Phasen (gewählt)** | **61,0 dB** | **1,82 ns** |
| dasselbe mit 1024 Phasen | 61,8 dB | 1,82 ns |
| 64 Phasen, dazwischen linear | 61,7 dB | 3,22 ns |
| Ablage mit 16 Bit statt Gleitkomma | gleich | 2,26 bis 2,29 ns |

- Gewählt ist die billigste Lösung, die 60 dB hält. Kaiser-Fenster mit Beta 7, Grenze 0,8.
- Hoch gespielt (eigene Fassung je Oktave): −63,4 dB. Anteile, die sich falten würden: −98 dB.
- Originale kommen bitgenau aus dem Projekt zurück und brauchen gepackt 61 % (Kunstsignal).

## Körner, Band, Scheiben
- **Blockgröße 1, 17, 64, 512:** 87 Reglersprünge im klingenden Ton und 36 zufällige Kombinationen, keine Abweichung.
- **Hängende Noten:** 72 Fälle (Preset, Art, Quelle und Stimmenart im gehaltenen Ton gewechselt), keiner klingt weiter.
- **Zahl der Körner:** höchstens 32 je Stimme, im dichtesten Versuch 224 gleichzeitig (Grenze 256). Ist das Maß voll, fällt das neue Korn weg.
- **Im Takt:** Körner beginnen höchstens 12 Samples neben dem Raster von 12000.
- **Pegel** über Dichte und Größe: −23,6 bis −22,5 dB.
- **Band** am eigenen Grundton gegen das Original: Übereinstimmung 0,9990.
- **Anschläge finden:** 8 von 8 im Kunstloop, höchstens 1,0 ms daneben.
- **Rechenzeit, 8 Stimmen:** 42 Körner 5,2 %, 210 Körner 13,4 % eines Kerns.
- **Alte Projekte:** Eine Aufnahme ohne Original nimmt das Teiltonmodell und ist gleich laut.
- **Notennamen in Dateien:** 16 von 16 Schreibweisen erkannt. Sie zählen nur bei unsicherer Messung und nur als Tonname.

## Eigene Tabellen
- **Phasen:** Zwischen zwei Bildern verliert kein Teilton Pegel (1744 Teiltöne, 0,0000 dB).
- **Pegelstufen:** 0,4 dB je Stufe. Die drei Pflichtformeln treffen ihre Sollwerte auf höchstens 0,39 dB.
- **Null durch null:** Das erste Bild von `atan(y*sin(2*pi*w)/(1 - y*cos(2*pi*w)))/(2*y)` ist ein Sinus, die übrigen Teiltöne liegen unter der Messgrenze.
- **Kaputte Formeln:** 60000 zufällige Texte und 27 gezielte (Klammertürme, Potenztürme, 100000 Zeichen): keine Hänger, keine ungültigen Werte, jeder Fehler mit Meldung. Die teuerste Formel braucht 0,02 s.
- **Aus einem Klang:** künstlicher Ton mit Vibrato, der sich öffnet: Sicherheit 0,87, Teiltöne 2 bis 12 auf höchstens 1,08 dB. Rauschen: Sicherheit 0,07, die Seite zeigt den Hinweis.
- **Einfrieren** gegen die Oszillatoren mit Verformern: höchstens 0,36 dB auf Note 27, dort wird eingefroren. Auf A2 weichen Teiltöne unterhalb von −35 dB bis 1,7 dB ab, weil Verformer je Tonhöhe etwas anders klingen.
- **Blockgröße und hängende Noten:** acht Wechsel der Tabellen im gehaltenen Akkord, bei 1, 17, 64 und 512 bitgleich, danach still.
- **Projekt:** speichern und laden bitgleich, 40 von 40 beschädigten Fassungen laden und spielen.
- **Hintergrund:** Ein Block, während eine Tabelle entsteht, braucht 0,06 ms. Export und Speichern warten auf die Tabelle.

## Alte Programme
- Alle 295 Programme bitgleich zur Basis `41a366a` (Prüfsummen, Linux).
- **Befehle je Block** gegen die Basis, 18 Fälle: im Mittel +0,11 %, größter Ausreißer +0,54 % (zwei Unisono-Stränge, 16 Stimmen). Gemessen nach Stufe 3.

## Presets „Welle 6“
**Nachbauten gegen den Prototyp**, am fertigen Preset gemessen, Terzbänder von 100 Hz bis 8 kHz nach Pegelausgleich (`Tools/koerner_messen.py`). Ziel: im Mittel höchstens 2 dB.

| Preset | Klang | im Mittel | größte Abweichung |
|---|---|---|---|
| PAD Chorwolke | chor-sopran-ee | 0,66 dB | 2,5 dB bei 157 Hz |
| PAD Glaswolke | weinglas-gerieben | 1,17 dB | 3,8 dB bei 4 kHz |
| PLK Raubsax | baritonsax-growl | 0,44 dB | 1,6 dB bei 250 Hz |
| PLK Steppenrohr | didgeridoo | 0,71 dB | 2,1 dB bei 99 Hz |

- **Körner sind über fünf Durchläufe gemittelt (45 Akkorde).** Jede Note beginnt an einer anderen Stelle der Aufnahme. Beim Weinglas liegen neun Akkorde des Prototyps schon 2,6 bis 3,6 dB neben neun anderen Akkorden desselben Prototyps, beim Chor 0,5 bis 0,9 dB. Über nur neun Akkorde gemessen liegt PAD Glaswolke 3,96 dB daneben, PAD Chorwolke 0,95 dB.
- Der Prototyp las eine einzige Aufnahme. Welche, ist nicht überliefert. Verglichen wird mit der Aufnahme, die das Plugin für die Note nimmt.
- Alle 12 Presets mit zwei Reglersprüngen im Ton: bei 1, 17, 64 und 512 bitgleich. Presetwechsel unter gehaltenen Noten: 36 Fälle, nichts klingt weiter.
- **Mod-Rad 0 auf 1**, mittlere Änderung der Teiltöne 1 bis 16: 1,4 bis 14 dB, bei PAD Glaswolke nur 0,7 dB (das Glas hat dort kaum Obertöne). In der ersten Fassung waren es bei sieben Presets unter 0,6 dB, weil das Rad ein ohnehin offenes Filter weiter öffnete.
