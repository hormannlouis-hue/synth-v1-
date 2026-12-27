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
- **Bauzeit:** rund 0,36 s je Tabelle (Linux, ein Kern, unbelastet). Fast alles davon sind die bandbegrenzten Stufen aller 64 Bilder. Bis dahin spielt die alte Tabelle weiter. Zuerst rechnete der Oberflächen-Thread die Stufen und stand dabei 357 ms, jetzt rechnet sie ein eigener Thread, längster Takt der Oberfläche unter 1 ms.

## Alte Programme
- Alle 295 Programme bitgleich zur Basis `41a366a` (Prüfsummen, Linux).
- **Befehle je Block** gegen die Basis, 18 Fälle: im Mittel +0,06 %, größter Ausreißer +0,47 % (zwei Unisono-Stränge, 16 Stimmen). Gemessen nach den Behebungen der Prüfung.
- **Zeit auf Windows**, derselbe Lauf, 13 Fälle abwechselnd gemessen: im Mittel -0,3 %. Prüfsummen der Programme 0 bis 282 dort ebenfalls gleich, 283 bis 294 nur auf Linux verglichen.

## Presets „Welle 6“
**Nachbauten gegen den Prototyp**, am fertigen Preset gemessen, Terzbänder von 100 Hz bis 8 kHz nach Pegelausgleich (`Tools/koerner_messen.py`). Ziel: im Mittel höchstens 2 dB.

| Preset | Klang | im Mittel | größte Abweichung |
|---|---|---|---|
| PAD Chorwolke | chor-sopran-ee | 0,66 dB | 2,4 dB bei 157 Hz |
| PAD Glaswolke | weinglas-gerieben | 1,23 dB | 4,0 dB bei 4 kHz |
| PLK Raubsax | baritonsax-growl | 0,44 dB | 1,6 dB bei 250 Hz |
| PLK Steppenrohr | didgeridoo | 0,71 dB | 2,1 dB bei 99 Hz |

- **Körner sind über fünf Durchläufe gemittelt (45 Akkorde).** Jede Note beginnt an einer anderen Stelle der Aufnahme. Beim Weinglas liegen neun Akkorde des Prototyps schon 2,6 bis 3,6 dB neben neun anderen Akkorden desselben Prototyps, beim Chor 0,5 bis 0,9 dB. Über nur neun Akkorde gemessen liegt PAD Glaswolke 3,96 dB daneben, PAD Chorwolke 0,95 dB (noch ohne Hall).
- Der Prototyp las eine einzige Aufnahme. Welche, ist nicht überliefert. Verglichen wird mit der Aufnahme, die das Plugin für die Note nimmt.
- Alle 12 Presets mit zwei Reglersprüngen im Ton: bei 1, 17, 64 und 512 bitgleich. Presetwechsel unter gehaltenen Noten: 36 Fälle, nichts klingt weiter.
- **Rechenzeit auf Windows** (`tempo-vergleich`, Lauf 52148822127, Stand `c8717da`), 16 Tasten, 64 Samples, schwerster Block: PAD Tenorfenster 24,1 %, alle anderen höchstens 14,8 % (PAD Erhuschleier). Ziel 35 %. Die Ergänzung danach (Stufen im Hintergrund) ändert am Motor nichts.
- **Mod-Rad 0 auf 1**, mittlere Änderung der Teiltöne 1 bis 16: 1,4 bis 14 dB, bei PAD Glaswolke nur 0,7 dB (das Glas hat dort kaum Obertöne). In der ersten Fassung waren es bei sieben Presets unter 0,6 dB, weil das Rad ein ohnehin offenes Filter weiter öffnete.

## Unabhängige Prüfung
Ein frischer Agent hat 50 Minuten lang gesucht, was die Tests nicht abdecken. Basis war `a3377d4`.

**Gehalten hat:**
- Blockgröße: 226 Zufallsläufe bei 44,1, 48 und 96 kHz, mit Unisono, Mono, Arpeggiator, Haltepedal und Stimmenraub. Keine Abweichung.
- Hängende Noten: 120 Läufe, keine.
- Alte Projekte: 60 gespeicherte Zustände der Basis klingen bitgleich. 60 beschädigte Projekte: kein Absturz.
- Rechenzeit alter Presets: 18 Fälle, im Mittel -0,02 % Befehle, einzeln -0,34 bis +0,28 %.
- Datenrennen: ThreadSanitizer über rund 44.000 Blöcke, keine Meldung.
- Formeln: 40.000 zufällige gegen numpy, gleiche Ergebnisse.
- Rohklang durch das Plugin: mindestens 61 dB. Auf dem Weg durch das Filter 45 bis 46 dB bei 9 kHz und +12 Halbtönen, vermutlich weil das Filter den Ton selbst absenkt.

**Nicht gehalten hat:**

| Fund | Folge | Behebung | Test, vorher rot |
|---|---|---|---|
| Körnerquelle im Ton auf einen leeren Klangplatz umgestellt | hörbarer Klick (bis 33 dB mehr Knick) | was noch klingt, läuft zu Ende | `korn 37`: +23,5 dB, jetzt 0,0 dB |
| Zwei Testteile rot (`host_30`, `host_38_0`) | nichts Hörbares | 12 % Hall in zwei Presets, Liste der Kategorien, `menv_a` in PAD Zahlenreihe im Bereich | dieselben |
| Zwei Tabellenplätze in unter 0,45 s gefüllt | „Rückgängig“ nahm beide zurück, „Wieder“ nur einen | nur reine Reglerschritte werden zusammengelegt | `table 6` |
| Schnitte von Hand mit sechs Stellen gespeichert | nach dem Laden winzig verschoben | zwölf Stellen | `korn 3`: 218 von 232 anders, jetzt 0 |
| Dezimalzahlen in Formeln ungenau | ein falscher Wert von 2048 bei `w < 0.75` | genaue Umrechnung | `table 0`: 736 von 999, jetzt 0 |

Dazu aus seinen Beobachtungen behoben: `sin(x)/x` fiel an einem einzigen Punkt auf 0. Eine einzelne Lücke bekommt jetzt die Mitte ihrer Nachbarn.
