# Messung: Hybrid 1 (Klangkern)

Alle Zahlen sind **gemessen**, wo nichts anderes steht, durch das fertige Plugin bei 48 kHz (Linux, ein Kern der Cloud-Maschine). Klanglich ist alles **ungehört**, außer den elf Beispielen des Prototyps.
Ziele stehen in `docs/Hybrid-Plan.md`. Nachmessen: `WTSynthHostTests hybrid <N>` (Prüfungen), `WTSynthMeasure <ordner> hybrid [läufe]` (Rechenzeit).

## Stufe 1: Parameter und Ziele
- Alle 283 Programme bitgleich zur Basis `4608c1e` (Blöcke 512, 17, 64; 48 und 96 kHz an Stichproben).
- Rechenzeit ohne neue Funktionen: Hier stand „+0,4 %, kein Unterschied nachweisbar“. Das galt nur für Stufe 1. Bis Stufe 7 kamen 2 bis 7 % dazu, siehe „Unabhängige Prüfung“.

## Stufe 2: Verformer
### Störtöne
Anteil bis 16 kHz, der kein Teilton der Note ist, Sägezahn, eine Stimme. Ziel ist der Wert aus Plan 4.1 plus höchstens 3 dB. Ohne Verformer misst derselbe Aufbau -88 dB, das ist seine Grenze.

| Verformer | C3 | C5 | C7 | Ziel (Plan 4.1) |
|---|---|---|---|---|
| Biegen zur Mitte, Stärke 0,8 | -87,7 | -87,4 | -82,5 | -101 / -82 / -62 |
| Biegen zum Rand, Stärke 0,8 | -89,3 | -81,7 | -61,9 | -101 / -82 / -62 |
| Schief, Stärke 0,83 | -56,0 | -49,3 | -40,6 | -56 / -49 / -41 |
| Sinusfalter, Faktor 5 | -88,7 | -88,8 | -88,2 | -70 / -63 / -54 |

Bei C3 liegt das Ziel für das Biegen (-101 dB) unter der Grenze des Aufbaus. Der Baustein allein erreicht dort -101,4 dB.
Umklappen und Phasentreppe sind absichtlich rau und vom Ziel ausgenommen. Alle übrigen bleiben bei Stärke 0,4 und 1,0 auf C4 und C7 unter -34,8 dB (schlechtester Fall: Pulsbreite).

### Lautheit
Ziel ±1 LU gegen die unverformte Welle, fünf Stärken, Sinus und Sägezahn, C2 bis C5.

| Art | Abweichung in LU |
|---|---|
| Sinusfalter | -0,24 bis +0,18 |
| Dreieckfalter | -0,29 bis +0,28 |
| Röhre | -0,20 bis +0,08 |
| Hart | -0,20 bis +0,17 |
| Falter und Röhre auf jeder siebten erzeugten Tabelle | -0,24 bis +0,20 |

### Rechenzeit
Zusätzlich je Stimme, 16 Stimmen, Blöcke zu 64. Ziel höchstens 0,35 %.

| Verformer | % je Stimme |
|---|---|
| doppelte Rate allein | 0,20 |
| Biegen | 0,20 |
| Pulsbreite, Schief, Umklappen, Phasentreppe | 0,14 |
| Spiegel | 0,22 |
| Sync mit Fenster | 0,18 |
| Umordnen | 0,20 |
| Sinusfalter, Röhre | 0,24 |
| Dreieckfalter, Hart | 0,20 bis 0,21 |
| Dunkler, Heller | 0,21 bis 0,23 |
| Biegen und Falten zusammen | 0,33 |
| Biegen und Falten auf Oszillator 2 | 0,28 |
| Biegen und Falten mit Unisono 7 | 1,59 |

Mit Unisono wächst die Zeit mit der Zahl der Stränge. Ausgeschaltet rechnet kein Verformer.
Die Tabellen brauchen beim Bauen länger, weil ihr Pegel hinter jeder Kennlinie gemessen wird: 370 statt 306 ms bei 64 Bildern, 22 statt 18 ms beim klassischen Satz (nicht im Audio-Thread).

### Abweichungen vom Plan
- **Reihenfolge:** Die Phasenarten kommen hinter `osc_warp` und PM, die Formarten vor Ring. So springt beim Einschalten nichts.
- **Pegel:** Statt einer festen Tabelle je Art wird der Pegel je Tabellenbild und Tonhöhe gemessen. Die feste Tabelle lag bis 2,3 LU daneben.
- **Hohe Noten:** Pulsbreite, Schief und Sync mit Fenster enden dort, wo die Kurve einen Viertelzyklus je Sample steil wird. Sonst lagen die Störtöne bei C7 zwischen -9 und -31 dB.

## Stufe 3: Zerre je Note
### Mischtöne im Akkord
Dreiklang C3, Es3, G3 gegen die Summe der drei Einzelnoten. Ziel unter -70 dB.

| | Faktor 6 | Faktor 24 |
|---|---|---|
| ohne Zerre (Grenze des Aufbaus) | -137,9 dB | |
| Röhre | -137,8 | -138,0 |
| Band | -138,0 | -138,1 |
| Diode | -137,8 | -137,9 |
| Hart | -138,0 | -138,0 |
| zum Vergleich: Zerre hinter der Summe | -5,1 | |

### Störtöne
Sägezahn C5, Faktor 24, ungefiltert: Röhre -55,4 dB (Plan -58, erlaubt -55), Hart -54,7 dB (Plan -56, erlaubt -53). Hinter einem Filter bei 3 kHz mit Faktor 6 bleiben alle vier Arten von C3 bis C6 bei höchstens -70,0 dB.

### Lautheit, Gleichanteil, Laufzeit
- Lautheit gegen das unverzerrte Signal, Faktor 1 bis 24, Schieflage 0 und 0,7, C2 bis C5, Ziel ±1 LU: Röhre -0,85 bis +0,79, Band -0,85 bis +0,73, Diode -0,86 bis +0,85, Hart -0,85 bis +0,86.
- Gleichanteil bei voller Schieflage: -95,4 dB gegen den Klang.
- Gemeldete Latenz: unverändert 38 Samples. Sub, Rauschen und Klick laufen um dieselben 15 Samples später wie die Zerre.
- Hochpass bei 110 Hz: höchstens 0,03 dB neben der Rechnung. Der Sub geht außen herum.

### Rechenzeit
Zusätzlich je Stimme: Röhre 0,21 %, Band 0,14 %, Diode 0,28 %, Hart 0,16 %, Röhre in Stereo 0,34 %, Hochpass allein 0,06 %.

### Entscheidungen
- **Hochpass:** sitzt immer ganz hinten und wirkt auch ohne Zerre. So springt nichts, wenn die Zerre den Ort wechselt.

## Stufe 4: Filterarten und Filterbild
### Genauigkeit
- **Kamm:** A1 bis C7 bei offener Dämpfung höchstens 0,25 Cent neben der Note (Ziel 2 Cent). Mit Dämpfung siehe „Unabhängige Prüfung“. Gleichanteil -124,9 dB.
- **Diffusor:** lässt den Pegel jeder Frequenz stehen, höchstens 0,020 dB daneben.
- **Diode:** singt ab Resonanz 0,83. Bei voller Resonanz bleibt ohne Eingang ein Ton von 880 Hz mit -48,6 dB stehen.
- **Filterbild gegen Klang:** 0,00 dB Unterschied bei den linearen Arten.

### Umschalten und Reißen
- Wechsel zwischen zwei Arten im klingenden Ton: höchstens so viel Knick wie im ruhigen Klang (-0,0 dB). Beim ersten Versuch waren es +6 bis +29 dB.
- Ecke und Var gerissen: höchstens 3 dB mehr Knick als beim alten Tiefpass unter demselben Riss. Der alte Tiefpass selbst knickt dabei mit bis zu +27,6 dB.
- **Ausnahme Diffusor:** +11,5 dB. Bei tiefer Ecke hält er rund 160 ms Klang fest und gibt sie beim Reißen als Zirpen frei. Eigene Grenze im neuen Test (12 dB).

### Rechenzeit
Zusätzlich je Stimme in Prozent eines Kerns:

| Art | Zusatz |
|---|---|
| Abtaster | 0,041 |
| Kerbe | 0,064 |
| Wandler | 0,066 |
| Glocke | 0,075 |
| Vokal | 0,077 |
| Ring | 0,096 |
| Tiefpass 24 | 0,104 |
| Kamm | 0,133 |
| Phaser | 0,179 |
| Diode | 0,251 |
| Diffusor, 28 Stufen | 0,276 |

Hochpass 24 und Bandpass 24 sind nicht einzeln gemessen. Sie rechnen mit derselben Struktur wie Tiefpass 24.

## Stufe 5: Wege durch die Filter
- **Pegel:** elf Wege durch beide Filter, jeder höchstens 0,004 dB neben der Rechnung. „Nur Modulator“ ist stumm (-294 dB).
- **An geschlossenen Filtern vorbei:** „Direkt“ kommt gleich laut an wie der Klang ohne Filter.
- **Wie bisher:** Der alte Weg unter seinem neuen Namen klingt bitgleich. Über den neuen Mischweg gerechnet weicht er um -144,0 dB ab.
- **Umschalten** im klingenden Ton: 12 ms Gleiten, kein Knick über dem ruhigen Klang (0,0 dB).
- **Rechenzeit** zusätzlich je Stimme: nebeneinander 0,048 %, eine Quelle an den Filtern vorbei 0,035 %, drei Quellen auf drei Wegen 0,031 %.

### Entscheidungen
- **In Reihe** heißt „Filter 1“: dort eintreten und weiter durch Filter 2, also dasselbe wie „Beide“. „Filter 2“ überspringt Filter 1.
- **Direkt** geht auch an der Zerre und am Hochpass vorbei und wird um deren 15 Samples Laufzeit verzögert.
- **Zerre „Zwischen den Filtern“** wirkt bei zwei Filtern nebeneinander wie „Hinter Filter 2“, denn ein Dazwischen gibt es dort nicht.

## Stufe 6: Ergänzungen
- **Sub-Formen** (C4, Anteil neben den Teiltönen): Dreieck -72,6 dB, weiches Rechteck -77,5 dB, Säge -45,7 dB, Puls -46,4 dB. Der Pegel liegt höchstens 0,07 dB neben dem Sinus.
- **Unisono-Stapel:** Intervalle stimmen, die Lautheit liegt zwischen -0,25 und +0,41 LU neben dem einfachen Unisono. Ohne Ausgleich waren es bis +4,25 LU.
- **Tabelle A wird B:** zehn Paare, der Pegel sinkt unterwegs um 0,00 dB unter die Verbindungslinie (Ziel höchstens 1 dB). Beide Enden klingen wie die Tabelle allein (0,00 dB).
- **Ziel „Rauschpegel“** wirkt auf das Rauschen jeder Stimme.
- **Rechenzeit** zusätzlich je Stimme: A wird B 0,039 %, mit sieben Unisono-Stimmen 0,235 %, Sub Dreieck 0,025 %.

## Nachtrag: „Grundton weg“ (`o_fund`)
- **Grundton:** mindestens 91,2 dB schwächer als vorher (sechs Wellen, A1 bis C7). Die Teiltöne 2 bis 10 ändern sich um höchstens 0,002 dB.
- **Neben dem Sub** (A1): Der Grundton liegt 0,00 dB neben dem Sub allein (Ziel höchstens 1 dB), im Growl 0,04 dB.
- **Notenstart:** Ab der ersten Umdrehung ist der Grundton mindestens 26 dB schwächer.
- **Umschalten** im klingenden Ton: kein Knick über dem ruhigen Klang (0,0 dB).
- **Gerissene Verformer:** 0,2 dB weniger Knick als ohne `o_fund`.

Growl mit Sub, Spitze minus Lautheit:

| | Hochpass, hier | `o_fund`, hier | Hochpass, Prototyp | `o_fund`, Prototyp |
|---|---|---|---|---|
| gehaltenes A1 | 12,0 dB | 10,6 dB | 12,5 dB | 10,6 dB |
| Basslinie | 12,5 dB | 11,0 dB | 13,3 dB | 11,9 dB |

Gemessen an den fertigen Presets BAS Raubtier und BAS Raubtier Tiefgang, nachstellbar mit `Tools/ofund_messen.py`. Vorher standen hier 9,4 und 9,6 dB. Sie stammten von einer Einstellung, die es nicht als Preset gab. Ganz ohne Hochpass und ohne `o_fund` sind es 10,4 und 10,5 dB, der Grundton liegt dann aber 0,33 statt 0,08 dB neben dem Sub.

- **Rechenzeit** zusätzlich je Stimme: 0,30 % beim nackten Oszillator (davon rund 0,13 %, weil er den schnellen Weg verlässt), 0,18 % neben zwei Verformern.
- **Wo es wirkt:** hinter den Verformern und vor der Zerre „Vor den Filtern“. Oszillator 2 nur, wenn er selbst zu hören ist, nicht als Modulator.

## Stufe 7: Presets „Welle 5“

### Nachbauten gegen den Prototyp
Verglichen ist das fertige Preset, wie es im Plugin lädt, mit den Noten der Hörprobe (`Tools/hybrid_vergleich.py`). Terzbänder 100 Hz bis 8 kHz nach Pegelausgleich, Ziel höchstens 2 dB mittlere Abweichung.

| Preset | Prototyp | Terzbänder im Mittel | größte Abweichung | Spitze minus Lautheit, Preset / Prototyp |
|---|---|---|---|---|
| PLK Stromschlag | Zerre je Note | 0,50 dB | 2,6 dB | 14,7 / 14,5 dB |
| PLK Papierschwalbe | Falter | 1,16 dB | 6,9 dB (5 kHz) | 10,2 / 9,2 dB |
| BAS Raubtier | Growl, `vs_hp` | 0,90 dB | 3,4 dB | 12,5 / 11,9 dB |
| BAS Raubtier Tiefgang | Growl, `o_fund` | 1,35 dB | 4,7 dB | 11,0 / 11,9 dB |
| BAS Zapfenstreich | Diffusor | 0,87 dB | 1,9 dB | 15,5 / 15,5 dB |
| PLK Drahtseilakt | Saiten-Kamm | 0,93 dB | 2,7 dB | 13,0 / 12,2 dB |
| LED Selbstlaut | Vokalfilter | 0,39 dB | 1,3 dB | 12,5 / 12,3 dB |

- **Lautheit:** Das Ziel „höchstens 1 LU neben dem Prototyp“ ist **nicht erfüllt**. Die Prototypen selbst liegen zwischen -5,1 und -19,4 LUFS. Die Presets sind auf das gemeinsame Niveau aller Presets gestellt (-22,5 LU) und liegen damit 1,0 bis 18,5 LU leiser. Gleich laut wie der Prototyp hieße: Presets untereinander bis 14 LU verschieden. Louis hat das bestätigt (27.12.), die Abweichung steht in Plan 12.
- **LED Selbstlaut** ist schmaler als der Prototyp und hat 12 % Hall. Die alten Regeln für alle Leads verlangen Hall und mindestens 85 % Pegel in Mono (vorher 82 %).
- **Falter:** Im Prototyp faltet ein Verformer die Summe aus Dreieck und Sinus darunter. Hier faltet jeder Oszillator für sich.
- **Growl:** Der Prototyp hat drei Bausteine hintereinander (Biegen, Sync, Falter), hier gibt es zwei Verformer. Den dritten ersetzt eine leichte Diode je Note vor dem Filter.

### Rechenzeit
**Windows-CI** (dort gilt das Ziel von 35 %): schwerster Block höchstens **17,7 %** (PAD Doppelbelichtung), im Lauf davor höchstens 27,6 % (PLK Papierschwalbe).

Schwerster Block mit 16 Tasten, 64 Samples, 48 kHz, auf der Maschine hier, Stand Stufe 7:

| Preset | schwerster Block | Mittel |
|---|---|---|
| PLK Papierschwalbe | 25,1 % | 14,2 % |
| PAD Doppelbelichtung | 24,4 % | 12,9 % |
| PAD Wandelstern | 23,5 % | 13,4 % |
| PLK Stromschlag | 20,0 % | 10,1 % |
| BAS Zapfenstreich | 16,6 % | 10,0 % |
| PLK Drahtseilakt | 13,9 % | 7,5 % |
| die übrigen sechs, einstimmig | höchstens 9,2 % | höchstens 4,0 % |

Die beiden Flächen lagen zuerst bei 41,0 % und 34,5 %. Sie haben jetzt zwei statt drei Unisono-Kopien und keinen Klangfarben-Drift.

## Unabhängige Prüfung
Ein frischer Agent hat versucht, die Ergebnisse zu widerlegen: 440 zufällige Einstellungen, 700 verstellte alte Programme, 120 Läufe mit Speicherprüfung (ASan, UBSan), eigene Messungen.

**Gehalten hat:** alte Programme bitgleich, Parameterliste, Latenz 38 Samples, Aus gleich Aus, Störtöne, Mischtöne (-104 dB, Ziel unter -70 dB), Stabilität, Lizenztext.

**Nicht gehalten haben fünf Aussagen.** Zu 1, 4 und 5 gibt es neue Tests, die am alten Stand rot sind.

| Fund | vorher | jetzt |
|---|---|---|
| 1. Ausgabe hing von der Blockgröße ab (Bias bewegt sich, Zerre geht an, Filter unter Hüllkurve) | bis 1,2e-4 Unterschied | bitgleich in 114 Fällen (Blöcke 1, 17, 64, 512) |
| 2. Alte Presets langsamer, Windows-CI, Mittel über 13 Fälle | +3,6 % | **+1,2 %** (Ziel höchstens 2 %) |
| 3. BAS Raubtier Tiefgang: Spitze minus Lautheit A1 / Basslinie (Ziel 10,6 / 11,9 dB) | 12,3 / 12,1 dB | 10,6 / 11,0 dB |
| 4. Sync mit Fenster: Störtöne im schlechtesten Fall, Stärke 0,005 bis 0,5, C4 und C5 | -34,0 dB (bei 0,005) | -49,5 dB (bei 0,5) |
| 5. Kamm mit Dämpfung 1 bis 20 kHz, A1 bis C7 (Ziel 2 Cent) | bis 26,2 Cent | höchstens 1,05 Cent |

- **Zu 2:** Kleine Funktionen, die neuer Code mitbenutzt, bettete der Compiler nicht mehr ein (`WTS_INLINE` erzwingt es). Dazu kamen genullte Zwischenspeicher und Schritte für ausgeschaltete Regler.
- **Einzelne Fälle liegen über 2 %** (Windows-CI, Lauf 52118100456, Streuung zwischen zwei Runden 2 bis 6 %): Stimmenraub +6,0 %, 96 kHz +3,3 %, 16 Stimmen ohne Unisono +3,2 %, Blockgröße 17 +2,4 %. Beim Stimmenraub sind es auf Linux nur 0,4 % mehr Befehle. Woher der Rest kommt, ist offen.
- **Zu 5:** gilt, wo der Kamm mindestens 10 ms nachklingt (171 von 180 Fällen). Darunter ist es ein Klopfen ohne Tonhöhe.
- **Zu 4:** gilt für die Tabelle „Classic“. Auf anderen Tabellen sind die Störtöne zum Teil lauter (28 von 72 geprüften Stellen, „Morph C“ bis -25,5 dB).
- **Nachprüfung:** auf Wunsch von Louis verkürzt. Bestätigt sind Blockgröße (alle neuen Funktionen), alte Klänge (283 Programme, 720 verstellte, 150 gespeicherte Zustände bitgleich), BAS Raubtier Tiefgang (10,58 / 11,04 dB mit eigener Messung) und der Kamm (gerechnet höchstens 1,04 Cent). Dabei fiel ein älterer Fehler auf, hängende Noten beim Wechsel auf ein einstimmiges Preset. Er ist behoben.
- **Vom Prüfer nicht geschafft:** Rückgängig, Zahleneingabe und Feineinstellung von Hand bedienen, Quelltextvergleich gegen GPL-Projekte.
