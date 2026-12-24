# Messung: Auftrag „Effekte“

Stand der Vorlage: `3762076`. Alle Zahlen am fertigen Plugin-Weg gemessen (Prozessor, 48 kHz, wenn nichts anderes dasteht), dieser Container, Linux/GCC. **Alles ungehört.**

## Stufe 0: Knackser im Anschlag von Aufnahmen
**Fehler.** Der Anschlagrest einer Aufnahme wird aus Fenstern zusammengesetzt. Bei hohen Tönen überlappten sie nicht, und an jeder Naht (alle 512 Proben = 10,7 ms) wurde durch fast null geteilt. Korrektur: `naht.patch` in `Source/SpectralModel.cpp`.

**Test 1, saubere Kunsttöne** (`WTSynthSpectralTests`, Abschnitt „attack of a clean high tone“; Knackser = 10 dB über der Umgebung):

| Ton (Hz) | ohne Korrektur | mit Korrektur |
|---|---|---|
| 440,0 | +55,7 dB | ≤ +1,0 dB |
| 493,9 | +49,3 dB | ≤ +1,0 dB |
| 523,2 | +41,4 dB | ≤ +1,0 dB |
| 1046,5 | +23,7 dB | ≤ +1,0 dB |
| die sechs anderen | unauffällig | ≤ +1,0 dB |

**Test 2, die 24 Werkklang-Presets über die Tastatur** (`WTSynthHostTests fx 0`: Tasten 36 bis 84, alle 49, je drei Stimmungen; gemessen wird, wie weit eine feste Stelle im 512er-Raster aus ihrer Umgebung herausragt; Knackser = 3 dB):

| Preset | alte Bibliothek | neue Bibliothek |
|---|---|---|
| PAD Beckenmeer | +39,5 dB | −1,5 dB |
| PLK Kammerton | +22,0 dB | −1,2 dB |
| LED Okarina | +19,9 dB | −2,7 dB |
| PAD Strandstimme | +16,6 dB | −1,8 dB |
| PAD Klosterhof | +16,3 dB | −1,6 dB |
| PLK Daumenglocke | +3,3 dB | −3,1 dB |
| die 18 anderen | ≤ +1,6 dB | ≤ −1,2 dB |

Es sind genau die fünf Presets aus dem Plan, dazu knapp Daumenglocke.

**Bibliothek** neu gerechnet (`holen.py`, `bauen.py`, dieselben 128 Quelldateien in denselben Ständen wie vorher; `docs/Klangquellen.md` unverändert).
**Pegel** nachgezogen: PLK Kammerton 3,55 → 3,53 dB, PLK Daumenglocke 3,01 → 3,06 dB. Bei der Messnote C2 waren es nur 0,05 dB (der Plan nennt 0,2 bis 0,3 LU, dort über mehrere Tasten).
**Hinweis bei älteren eigenen Aufnahmen.** Neue Aufnahmen tragen im Projekt die Kennung `an` = 2. Fehlt sie, zeigt der Reiter „Aufnahme“ „Neu laden für saubereren Anschlag“ (`WTSynthHostTests fx 1`).
**Programme.** 0 bis 210 bitgleich zum Stand `3762076`; geändert sind nur die Werkklang-Presets 211 bis 234 (21 davon, 212, 214 und 216 blieben gleich).

## Stufe 1: Kette
`Source/FxChain.h` (Reihenfolge, Umstecken, Send), `Source/FxParams.h` (eine Tabelle aller 122 neuen Regler). Tests: `WTSynthHostTests fx 2` bis `fx 6`.

| Messziel | Ergebnis |
|---|---|
| alle Programme bitgleich bei Standardbelegung | ja, 235 von 235 (gegen Stufe 0) |
| alte Regler an ihrem Platz | ja, 405 von 405; Bereiche, Startwerte und Listenlängen gleich, nur die 16 Ziellisten sind jetzt 128 lang |
| Projekt aus `3762076` mit belegten Modulations-Plätzen | alle Werte und alle 16 Ziele gleich |
| 720 Reihenfolgen, kein NaN | ja, 720 von 720 |
| 38 Samples Latenz in jeder Reihenfolge | ja, ein Klick kommt 1440-mal von 1440 nach genau 38 Samples (720 Reihenfolgen, mit und ohne Verzerrung in der Kette) |
| Umstecken bei laufendem Ton ohne Knackser | ja, 124 Wechsel (tauschen, an/aus, leeren, Send), schärfster Knick +5,6 dB über dem gehaltenen Akkord (Knackser = +6) |
| unabhängig von der Blockgröße, auch beim Umstecken | ja, Unterschied 0 bei 1, 17, 64, 480, 1000 und zufälligen Blöcken |

**Gefunden beim Messen:** Ein Echo, das mitten im Ton eingeschaltet wird, wiederholte dessen harten Anfang nach einer Echozeit (+63 dB); die Verzerrung sprang um ihre 38 Samples. Ein neu eingeschaltetes Modul läuft deshalb zuerst etwa 7 ms ungehört und bekommt sein Eingangssignal eingeblendet.
**Umstecken** ist eine Lücke von etwa 11 ms (5 ab, 1 still, 5 auf). An/Aus blendet nur das Modul selbst, das trockene Signal läuft weiter. Ein Modul, das gerade abgeschaltet wurde, wird stückweise geleert und kann deshalb bis etwa 60 ms später wieder einsetzen.

## Stufe 2: Hall 2 mit Shimmer
`Source/Reverb2.h` (Hall), `Source/Octave.h` (Oktavstufe mit Phasenverdopplung). Tests: `WTSynthHostTests fx 7` bis `fx 10`, gemessen durch die ganze Kette.

| Messziel | Ergebnis | erreicht |
|---|---|---|
| Schalter „Werk-Presets mit Hall 2“: nass auf ±0,5 LU | Mitte aus 2 und 4 s gehaltenem Akkord: 0,29 LU (Test, 8 Presets, 120 BPM). Einzeln über alle 87 Presets mit Hall (140 BPM): 2 s im Mittel 0,33, höchstens 1,4 LU (23 Presets über 0,5); 4 s im Mittel 0,37, höchstens 1,8 LU (28 über 0,5); 0,5 s im Mittel 1,5, höchstens 6,8 LU (49 über 0,5) | nur in der Mitte, nicht für jede Tonlänge |
| Nachhall 2 s und 8 s auf ±2 % (44,1 / 48 / 96 kHz) | −0,04 bis −0,12 % | ja |
| Seitensignal gegen Mitte ±0,5 dB | Halle +0,06 dB, alle anderen ≤ 0,07 dB | ja |
| Resonanzspitzen ≤ 12 dB | Halle 9,2 dB; Raum 10,3; Platte 9,7; Wolke 9,0; Shimmer 9,2; **Feder 16,2** | Feder nein |
| Echodichte ≥ 0,80 bei 60 ms, ≥ 0,90 bei 120 ms | Halle 0,83 / 0,91; Raum 0,88 / 1,01; **Platte 0,76 / 0,95; Shimmer 0,69 / 0,85; Wolke 0,44 / 0,83; Feder 0,83 / 0,64** | Halle und Raum ja |
| Shimmer 440 Hz: Oktaven ≥ 40 dB über allem anderen | 45,8 / 44,9 / 47,8 dB (44,1 / 48 / 96 kHz) | ja |
| 60 s stabil bei vollem Shimmer | +0,12 dB zwischen 20 s und 55 s | ja |
| Freeze hält 60 s auf ±0,5 dB | −0,06 bis +0,04 dB | ja |
| Größe fahren ohne Knackser | schärfster Schritt −84 dB; 20 Regler hart bewegt, keiner knackst (am knappsten Shimmer, 3,3 dB unter der Grenze) | ja |
| unabhängig von der Blockgröße | Unterschied 0 | ja |
| Bass unter `fx_bass_hz` trocken und mono | 45 Hz: Pegel ±0,00 dB, Seite −69 dB | ja |
| Speicher im Audio-Thread | 0 Anforderungen (alle Module, alle Regler zufällig) | ja |

**Last** (ein Kern dieses Containers, Mittel / schwerster einzelner 64er-Block): Halle 1,33 / 1,40 %, Feder 1,91 / 2,05 %, Shimmer 2,20 / 2,79 %. Die FFT ist über den Schritt verteilt, der schwerste Block kostet das 1,3-Fache des Mittels.
**Knackser** heißt hier und in allen folgenden Stufen: mehr als 6 dB schärfer als der gehaltene Klang **und** ein Schritt über −60 dB des lautesten Werts.
**Abweichungen.** Die Verzögerung im Shimmer-Weg ist 75 statt 64 ms, weil die verteilte FFT einen Schritt mehr braucht. Der Pegel des Schalters liegt in der Mitte zwischen einem 2 s und einem 4 s gehaltenen Akkord, bei 120 und 140 BPM: Der alte Hall baut sich langsamer auf als der neue, ein einziger Pegel kann nicht für jede Tonlänge passen. Bei kurzen Tönen ist Hall 2 darum bei etwa der Hälfte der Presets hörbar lauter als der alte. **Das Prüfmaß wurde dabei zweimal geändert** (erst 4 s allein, dann die mittlere von drei Tonlängen, jetzt die Mitte aus 2 und 4 s), die Grenze von 0,5 LU nicht; der Test druckt alle drei Tonlängen. Feder klingt mit Absicht nach Metall (Dispersion).
Programme: 235 von 235 bitgleich.

## Stufe 3: Echo 2
`Source/Echo2.h`, `Source/FxCrush.h` (Bitstufen für „Digital“). Tests: `WTSynthHostTests fx 11` und `fx 12`, gemessen durch die ganze Kette. Modus 7 „Tonhöhe“ ist reserviert und klingt wie Classic.

| Messziel | Band | Eimerkette | Digital | Diffus | Rückwärts | Mehrkopf |
|---|---|---|---|---|---|---|
| Gleichanteil im Ausklang < −70 dBFS | −104 | −121 | −108 | −124 | −130 | −78 |
| 30 s bei Rückkopplung 0,95: Spitze ≤ +1,0 dBFS | +0,0 | −7,0 | +0,5 | +0,8 | +0,4 | +0,6 |
| 12 Regler hart bewegt: Abstand zur Knackser-Grenze | 2,9 dB | 5,9 dB | 2,8 dB | 6,4 dB | 1,5 dB | 5,3 dB |
| Last, Mittel / schwerster 64er-Block | 0,90 / 0,98 % | 1,15 / 1,27 % | 0,52 / 0,57 % | 0,49 / 0,52 % | 0,68 / 0,76 % | 0,55 / 0,58 % |

Alle Ziele erreicht. Echozeit 250 ms: genau 250,00 ms, Eimerkette 250,23 bis 250,25 ms (Laufzeit ihrer Filter). Mehrkopf verliert in Mono 0,3 bis 0,4 dB. Blockgröße: Unterschied 0. 45 Hz bleiben trocken und mono.
**Abweichungen.** Bei Band und Eimerkette gleitet die Tonhöhe mit, wenn man die Echozeit fährt; das ist gewollt, der Test erlaubt dort 14,6 dB mehr Schärfe. „Digital“ klingt bei Rückkopplung 0,95 langsam aus (−31 dB in 27 s), die anderen fallen in derselben Zeit um 58 bis 79 dB.

## Stufe 4: Klangkörper, Akkordhall, Melodie-Echo
`Source/ModalFx.h`, `Source/MelodyEcho.h`. Tests: `WTSynthHostTests fx 13` und `fx 14` (Kette), `fx 15` bis `fx 20` (fertiges Plugin).

| Messziel | Ergebnis | erreicht |
|---|---|---|
| Klangkörper: nass gegen trocken höchstens +3 LU, Töne genau auf den Moden | 93 Töne genau auf den stärksten Moden aller 32 Werkklänge: höchstens +0,1 LU; Akkorde, Melodie und Rauschen: höchstens +1,6 LU; 48 gezupfte Töne: höchstens +1,5 LU (nach der Korrektur aus der unabhängigen Prüfung) | ja |
| Akkordhall: nass gegen trocken höchstens +3 LU | 36 gespielte Töne und Akkorde: höchstens −0,5 LU; in der Kette höchstens −0,9 LU; 48 gezupfte Töne: höchstens +2,7 LU (nach der Korrektur) | ja |
| Klangkörper wandert von A zu B | erste Mode 300 Hz (A), eine Sekunde im Ausklang 322 Hz, am Ende 375 Hz (B: 417 Hz) | ja |
| Klangkörper: Ausklang trifft den Regler | auf 2,1 % | ja |
| Melodie-Echo: Tonhöhe ±1 Cent | 0,006 Cent, Einsatz auf 0,4 ms genau (44,1 / 48 / 96 kHz) | ja |
| Akkorde | jedes Echo ist wieder ein Akkord der Tonleiter, falsche Töne mindestens 31 dB darunter | ja |
| Mono und Legato | zwei überlappende Tasten bekommen beide ihre Antworten | ja |
| Stopp, Sprung, Alle-Noten-aus leeren die Warteschlange | danach −240 dBFS; eine Schleife am Takt läuft weiter | ja |
| keine gespielte Stimme wird gestohlen | 16 gehaltene Töne plus schnelle Linie: gespielter Klang mit und ohne Echo identisch (Unterschied 0), höchstens 8 Antwort-Stimmen, im Sparmodus 4 | ja |
| Hochton-Ausschläge nur an Notenanfängen (< −60 dB) | dunkler Sinus −77 dB; PLK Kammerton −51 dB, PAD Atem neu −41 dB, dort hat der gespielte Klang selbst −45 und −32 dB | beim Sinus ja; die beiden anderen liegen unter ihrem eigenen Klang |
| Mix auf 0, Modul aus, umstecken, Stopp während Echos klingen | höchstens 2,9 dB schärfer als der Klang davor | ja |
| Speicher im Audio-Thread | 0 Anforderungen, auch bei Sprung und Stopp | ja |
| unabhängig von der Blockgröße | Unterschied 0 | ja |

**Last** (Mittel / schwerster 64er-Block): Klangkörper 0,72 / 0,79 %, Akkordhall 0,47 / 0,49 %.
**Abweichungen.** Klangkörper und Akkordhall kommen zum trockenen Klang dazu. Bei Mix 1 und einem Ton genau auf einer Mode wird die Summe darum bis zu 5,7 LU (Klangkörper) und 4,0 LU (Akkordhall) lauter als der trockene Klang allein. Der Klangkörper ist bei vollem Mix so laut wie der trockene Klang, nicht 1 LU lauter wie im Hörtest. Beim Fahren der Stimmung (`body_tune`) rutschen die Moden durch den Klang; der Test erlaubt dort mehr Schärfe (+30 dB bei Sinus, +10,5 dB bei Klang), weil das Rutschen selbst gewollt ist.

## Stufe 5: Druck, Klang, Schmutz
`Source/Dynamics.h` (Kompressor, 3-Band-Druck, Transienten, EQ), `Source/FxDirt.h` (Verzerrung 2, Multiband-Zerre), `Source/FxCrush.h` (Bitcrusher). Tests: `WTSynthHostTests`, Teile `pressure` und `dirt` in `Tests/FxModuleTest.cpp`.

| Messziel | Ergebnis | erreicht |
|---|---|---|
| 3-Band-Druck hebt Stille nicht an: bei −70 dBFS exakt 0 dB | 0,0000 dB bei −70, −80 und −100 dBFS | ja |
| 3-Band-Druck: Stärke 0 verändert nichts, Einschalten ohne Sprung | 0,0000 dB; höchstens 0,05 dB | ja |
| 3-Band-Druck klingt wie die gehörte Fassung (`proc.cpp`, Modus `druck`) | Unterschied −152 dB | ja |
| Kompressor: Kennlinie | auf 0,003 dB; Abfallzeit auf 5 %; links und rechts gleich viel; dritter Teilton bei 110 Hz −158 dB | ja |
| Transienten: unabhängig vom Pegel, neutral bei 0 | 0,00 dB; 0 | ja |
| EQ: Kurve wie gerechnet | 0,0000 dB | ja |
| Spiegeltöne Verzerrung 2 (Ziel mindestens 50 dB darunter), 44,1 / 48 / 96 kHz | Röhre 74,8 / 118 / 149, Band 91,8 / 96 / 145, Diode 72,4 / 80 / 107 dB | ja |
| Verzerrung 2: kein Gleichanteil | unter −77 dBFS | ja |
| Multiband-Zerre: neutral glatt | 0,0000 dB; Spiegeltöne bei 1,5 kHz 121 dB, bei 5 kHz 53 dB darunter; Gleichanteil −79 dBFS | ja |
| Bitcrusher: Spiegeltöne (Ziel 35 und 28 dB) | 40,7 und 39,1 dB | ja |
| Bitcrusher: in Pausen still, aus = unverändert | ja; 18 kHz +0,00 dB | ja |
| kein Knackser bei einer Reglerfahrt; Blockgröße egal | keiner; Unterschied 0 | ja |

**Last** (Mittel, Prozent eines Kerns): Kompressor 0,18, 3-Band-Druck 0,55, Transienten 0,18, EQ 0,16, Verzerrung 2 1,43, Multiband-Zerre 1,60, Bitcrusher 0,32.
**Abweichungen.** Kompressor und Transienten schauen auf die Spitze der letzten Millisekunde, sonst verzerren tiefe Töne. Die Multiband-Zerre rechnet mit doppelter Rate und kurzen Filtern. Gemeldet werden weiter 38 Samples, ihre Filter verzögern aber auch den trockenen Anteil: Die Spitze eines Klicks kommt 6 Samples später (44 statt 38), bei 3 kHz sind es knapp 11. Ihr Pegel gegen trocken hängt von der Lautstärke ab: +5,7 / +3,0 / −0,9 LU bei Rauschen mit −30 / −18 / −9 dBFS. Der weiche Begrenzer im 3-Band-Druck beginnt bei +3 dBFS und lässt nie mehr als +6 durch.

## Stufe 6: Bewegung
`Source/FxMotion.h`. Tests: Teile `motion` und `motionMoves` in `Tests/FxModuleTest.cpp`, Takt-Sync durch das fertige Plugin in `songSync` (`Tests/FxTest.cpp`).

| Messziel | Ergebnis | erreicht |
|---|---|---|
| Phaser: Kerben mindestens 40 dB tief | mindestens 66 dB | ja |
| Phaser: stabil bei Rückkopplung 0,9 | 20 s Rauschen, höchstens +4,0 dB | ja |
| Flanger „Durch Null“: Auslöschung mindestens 35 dB | 46,1 dB | ja |
| Flanger: Pegel ±1 dB | −0,72 bis +0,96 dB | ja |
| Chorus 2: Verlust in Mono höchstens 2,5 dB | 0,2 (Quadratur), 1,3 dB (Ensemble 2) | ja |
| Chorus 2: Pegel ±0,8 dB | höchstens 0,20 und 0,29 dB | ja |
| Rotor: Tonhöhe ±35,6 Cent (±1) | −36,1 bis +35,4 Cent | ja |
| Rotor: Bass bleibt mono (Gleichlauf ab 0,98) | 0,9996 | ja |
| Rotor: Pegel ±1 dB | −0,37 bis −0,55 dB | ja |
| Frequenzschieber: Spiegelton mindestens 42 dB darunter, 44,1 / 48 / 96 kHz | 47,9 / 46,8 / 44,8 dB (geprüft von 100 Hz bis 19 kHz) | ja |
| Tremolo: gleich laut auf 0,5 dB | bei Tiefe 0,5: 0,15 dB; bei Tiefe 1: 0,87 dB | bei Tiefe 0,5 ja |
| Tremolo hart: kein Knacken | −153 dB über 6 kHz | ja |
| Takt-Sync, auch nach einem Sprung im Lied | höchstens 0,001 Schläge Abweichung (0,248 vor und 0,248 nach dem Sprung) | ja |
| kein Knackser bei einer Reglerfahrt; Blockgröße egal | keiner; Unterschied 0 | ja |
| Bass unter `fx_bass_hz` mono und trocken | 45 Hz unverändert in allen sechs | ja |

**Last** (Mittel, Prozent eines Kerns): Phaser 0,56, Flanger 0,52, Chorus 2 0,44 / 0,41, Rotor 1,00 bis 1,44, Frequenzschieber 0,48, Tremolo 0,44; schwerster 64er-Block höchstens 1,87.
**Abweichungen.** Der Bass bleibt bei Rotor und Tremolo trocken (Regel des Auftrags), Neon lässt ihn mitschwanken. Das Tremolo gleicht die Lautstärke genau aus statt mit Neons Näherung 0,5·d². Der Phaser verliert mit Rückkopplung Pegel: −3,5 / −4,1 / −9,8 dB für einen Akkord bei 0 / 0,5 / −0,9. Den Spiegelton des Frequenzschiebers misst der Test ab 100 Hz statt 50 Hz, weil darunter die Bass-Weiche trocken lässt.

## Stufe 7: Bedienung, Modulation, Presets
`Source/FxTemplates.h`, `Source/PluginEditorFx.h`, `Tools/gen_presets.py`. Tests: `WTSynthHostTests`, Teile `fx 9` bis `fx 12`; Messbank `presets`, `leftright`, `fxload`.

| Messziel | Ergebnis | erreicht |
|---|---|---|
| alle 235 älteren Programme bitgleich | 235 von 235 | ja |
| 26 Vorlagen laden nur die Effekte | 104-mal geladen: 0 fremde Regler verändert, 104-mal ganz zurückgenommen | ja |
| Vorlage laden, Effekt wählen oder umstecken, Rückgängig, Zustand laden bei liegendem Akkord: kein Knackser | 72 Wechsel, höchstens +1,0 dB über dem Klang davor und danach (Grenze +6) | ja |
| 32 Presets, 8 je Gruppe, mindestens 4 je eigenem Effekt | Klangkörper 6, Akkordhall 4, Melodie-Echo 4 | ja |
| Pegel −22,5 LU | alle 32 auf 0,01 LU | ja |
| Spitze höchstens −5 dBFS (eine Note) | höchstens −6,7 dBFS (ARP Pixelpfad) | ja |
| links gegen rechts höchstens 1,5 dB | höchstens 1,40 dB | ja, siehe unten |
| Effekte hört man sofort | mindestens −9,3 dB gegen den Klang selbst (PLK Tropfstein) | ja |

**Grenzen der Messung.** Links gegen rechts ist mit einer Note (C4, Bass C2) und festen Startphasen gemessen; andere Noten und Anfänge kommen bis etwa 2 dB. Ohne Sicherheits-Limiter erreichen vier Tasten oder das laufende Arpeggio bis −0,2 dBFS (ARP Pixelpfad); der Limiter ist ab Werk an.
**Lautstärke der Vorlagen** gegen den nackten Klang, Mittel aus drei Klängen: −1,2 bis +3,8 LU, einzelne Klänge bis +5,5 LU (Schmutznebel). Eine Vorlage pegelt den Klang nicht nach. „Durch-Null-Jet“ und „Eimer-Dub“ stehen bei einem einzelnen Klang im Mittel bis 5,5 und 3,5 dB schief.
**Fund: Vorlagen knackten.** Ein neuer Test zeigte beim Laden im laufenden Ton bis +65 dB: Zwanzig Regler sprangen nacheinander unter dem Ton. Jetzt rechnet die Kette mit den alten Werten weiter, blendet in 5 ms aus, fängt in der Stille neu an und blendet wieder ein. Zwischen Programmen, die nur die alten Effekte nutzen, bleibt alles wie bisher. Biegungen unter −60 dBFS zählen im Test nicht als Knackser: So leise Töne biegt schon die Blende selbst mehr als der Ton.
**Bässe bleiben ohne Hall** (alte Regel): BAS Echolot und BAS Zwiesprache hatten erst einen, er ist wieder draußen. Zwei alte Tests kennen jetzt den Hall auf dem Send-Weg und die Planwerte von Wolke und Shimmer (bis 8 s, Anteil bis 0,5).
**Akkordhall.** Ein langer Ton stand bis 5,6 dB schief, weil seine Teiltöne fest links oder rechts lagen. Das Bild dreht sich jetzt einmal in 4 s, danach 0,6 dB.

**Last einer vollen Kette**, 16 Stimmen, 64er-Blöcke, 48 kHz, Anteil an der Zeit eines Blocks, drei Läufe. Der Container teilt sich den Rechner mit anderen. Einzelne Blöcke dauern hier auch ohne Effekte zu lang (längster 257 %), deshalb ist nur der Mittelwert brauchbar. **Ob es in FL ohne Aussetzer läuft, ist ungeprüft.**

| Klang | Kette | Mittel | 99,9 % der Blöcke unter |
|---|---|---|---|
| Programm 136 | ohne Effekte | 25 bis 33 % | 53 bis 61 % |
| Programm 136 | Hall 2 mit Shimmer, Klangkörper, Akkordhall, Melodie-Echo, Rotor, Multiband-Zerre | 52 bis 65 % | 94 bis 122 % |
| Programm 136 | Röhre, Band-Echo, Phaser, Frequenzschieber, 3-Band-Druck, Hall 2 | 31 bis 45 % | 65 bis 71 % |
| Programm 219 | ohne Effekte | 38 bis 55 % | 66 bis 103 % |
| Programm 219 | Hall 2 mit Shimmer, Klangkörper, Akkordhall, Melodie-Echo, Rotor, Multiband-Zerre | 63 bis 74 % | 100 bis 147 % |
| Programm 219 | Röhre, Band-Echo, Phaser, Frequenzschieber, 3-Band-Druck, Hall 2 | 35 bis 38 % | 56 bis 123 % |

## Unabhängige Prüfung
Ein Agent, der den Bau nicht kannte, hat den Stand 7936d97 mit eigenen Messprogrammen gegen Auftrag und Plan geprüft: bitgleiche Presets, Parameter, Laufzeit, Speicher und Sperren im Audio-Thread, Knackser (3886 Reglerbewegungen), Blockgrößen, pluginval, Last, Stabilität. Rechte Spalte: dieselbe Messung nach der Korrektur.

| Fund | vorher | nachher |
|---|---|---|
| Bitcrusher: Spitzen, sobald sich die Bitzahl bewegt (Regler, LFO, auch im Preset ARP Pixelpfad) | bis +56,7 dBFS; Pixelpfad +0,8 dBFS | höchstens −9,4 dBFS; Pixelpfad −5,4 dBFS |
| Echo-Ducking auf 0 bei gehaltener Taste | Sprung, bis +33,7 dB im Hochton | kein Fund mehr |
| Klangkörper gegen trocken bei gezupften Werkklängen (höchstens +3 LU) | bis +8,5 LU | höchstens +1,7 LU (888 Töne je Nachhallzeit) |
| Akkordhall gegen trocken, ebenso | bis +8,1 LU | höchstens +2,7 LU |
| Phaser und Tremolo im Takt: Blockgrößen | bis −156 dBFS Unterschied | 0 |
| Tempo-Wert von zwei Threads ohne Schutz gelesen (schon vor diesem Auftrag) | ja | atomar |
| Links gegen rechts, Messnote, 12 Startzeitpunkte (höchstens 1,5 dB) | 5 Presets darüber, bis 2,70 dB | 1 Preset darüber: ARP Trommelreigen 1,66 dB |

**Bleibt, mit Zahl:**
- **Multiband-Zerre:** Gemeldet werden 38 Samples, die Spitze kommt mit ihr nach 44 (0,13 ms später). Ein trockener Weg ohne Filter daneben würde beim Mischen Löcher in den Klang reißen; der Plan lässt für diesen Fall die Zahl zu.
- **Andere Tasten und Anfänge:** Eine Quinte höher stehen einzelne Presets bis 2,8 dB schief (PLK Banjonebel), das kommt aus Hall, Akkordhall und Auto-Pan. Startet eine Note später, schwankt die Lautheit je nach Stand der langsamen Schwinger, am meisten bei PAD Gegenstrom (−24,3 bis −21,8 LU).
- **Melodie-Echo in Schleifen:** Es läuft über das Schleifenende weiter, wenn die Schleife aus ganzen Takten besteht. Schleifen von einem oder zwei Schlägen leeren es bei jedem Umlauf. In FL ungeprüft.
- **Nahe an der Grenze, kein Knackser:** Die Fahrt der Bitcrusher-Rate ist 2,4 dB schärfer als der schärfste stehende Wert. Werte unter −50 dBFS: Sprung der Körper-Stimmung +11,9 dB, Phaser-Frequenz +11,2 dB, Echozeit beim Band +10,4 dB (die Tonhöhe rutscht mit Absicht).
- PLK Runenharfe hat im Anschlag einzelner Tasten bis +7,9 dB Hochton, mit alter und neuer Bibliothek gleich; der Plan nennt die Stelle in der Aufnahme.

**Last einer vollen Kette, sauberer gemessen** (kleinster Wert je Block aus fünf gleichen Läufen, damit Störungen des Containers herausfallen; 16 Stimmen, 64er-Blöcke, 48 kHz):

| Kette | Programm 136: Mittel / längster Block | Programm 219: Mittel / längster Block |
|---|---|---|
| ohne Effekte | 21 / 28 % | 28 / 32 % |
| Melodie-Echo, Multiband, Rotor, Klangkörper, Akkordhall, Hall 2 mit Shimmer | 38 / 44 % | 48 / 52 % |
| Röhre, Band-Echo, Phaser, Frequenzschieber, 3-Band-Druck, Hall 2 | 27 / 38 % | 33 / 37 % |

Die Blöcke über 100 % in der Tabelle bei Stufe 7 waren also sehr wahrscheinlich Störungen des Containers. In FL bleibt es ungeprüft.
