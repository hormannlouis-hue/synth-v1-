# Messung Motor 2: Aufnahmen und Werkklänge

Alle Zahlen sind **gemessen** (Linux-Container, 48 kHz, ein Kern), nichts ist gehört. Vermutungen stehen gesammelt im letzten Abschnitt.
Spektraler Abstand: mittlerer Pegelunterschied in dB zwischen Aufnahme und Nachbau über Zeit und Frequenz (dieselbe Rechnung wie im Python-Prototyp). Kleiner ist besser. Zwei verschiedene Stücke *desselben* Rauschens liegen in diesem Maß schon 4,0 bis 4,1 dB auseinander.

## Etappe 0: Aufräumen

**Speicherfehler in pluginval („Fuzz parameters“).** Mit AddressSanitizer und UBSan, fester Zufallswert je Lauf:

| Prüfling | Läufe | Treffer |
|---|---|---|
| pluginval unverändert, Plugin ohne Motor 2 | 31 | 8, alle an derselben Stelle **im Prüfprogramm** |
| pluginval mit reparierter Stelle, Plugin ohne Motor 2 | 40 | 0 |
| pluginval mit reparierter Stelle, Plugin mit Motor 2 | 40 | 0 |
| ThreadSanitizer, Plugin ohne / mit Motor 2 | 14 / 12 | 0 / 0 |

Die Stelle: Der VST3-Host aus JUCE, den pluginval unter Linux benutzt, ruft nach dem Schließen eines Plugins noch eine Funktion auf dessen schon freigegebenem Ereignisverteiler auf (`RunLoop::registerEventHandler`). Das Plugin ist daran nicht beteiligt, Windows und FL haben diesen Code nicht. Es gibt deshalb nichts im Plugin zu beheben und keinen eigenen Test dafür. Beim ThreadSanitizer sind zwei Meldungsarten abgeschaltet, die nur JUCE-Sperren im Prüfprogramm betreffen; die Suche nach Datenrennen war an.
Auch die eigenen Tests für Laden, Speichern und gleichzeitigen Tabellenbau liefen unter beiden Werkzeugen ohne Fund. Einzige Abweichung dort: Das Abbrechen einer Analyse riss das Zeitlimit des Tests (1,9 und 4,0 s), weil die Werkzeuge alles stark verlangsamen; im normalen Build sind es 0,2 s.

**ARP Kolibri**, C4 gehalten, 120 BPM, Arpeggiator an: −19,5 LUFS (vorher −15,3), links 1,1 dB lauter (vorher 4,5); im Dreiklang −19,4 LUFS und 1,3 dB. Alle anderen Programme sind bitgleich (Prüfsummen, 210 von 211). Ein Host-Test misst jetzt alle Arps mit laufendem Arpeggiator.
Aufgefallen, **nicht geändert:** ARP Crisp Pluck (−17,4 LUFS, Dreiklang links 4,0 dB lauter), Pulse Saw (−17,9), Tide Steps (links +3,1 dB) und Spiegelsaal (links +2,5 dB).

## Etappe 1: Analyse und Klang (Kunstsignale)

| Ziel | verlangt | gemessen |
|---|---|---|
| Stimme, spektraler Abstand | ≤ 4 dB | 2,2 dB (harmonisches Modell; frei 5,2; Prototyp 3,1) |
| Glas | ≤ 2 dB | 0,05 dB (freies Modell; harmonisch 14,0) |
| C++ gegen Prototyp | höchstens 1 dB schlechter | beide besser oder gleich |
| Freeze 4 s, Pegel Sekunde 1 gegen 4 | ≤ 0,3 dB | 0,01 dB |
| gezupfte Saite | – | 1,6 dB, Anschlag der ersten 170 ms auf 0,9 dB genau |

Analysezeit: rund 0,3 s für eine Aufnahme von 3 s, 1,1 s für 10 s. Zusatzlatenz: keine.

**CPU für 16 Stimmen, nur der neue Motor** (Prozent eines Kerns): C2 mit 192 Teiltönen 12,0; Sparmodus 5,9; C3 7,1; C4 5,9; C4 mit voller Breite 8,6; zwei Klänge mit allen Reglern verbogen 22,3; Glas 2,2.
**Im ganzen Synthesizer:** nur Osz 1 5,5; Aufnahme allein C2 13,7, C4 8,9; Sparmodus C2 10,4; A und B verbogen 21,7. Motor aus: kein Aufwand und bitgleiche Ausgabe.

## Etappen 2 bis 4: im Plugin

- Jeder Regler ist mit 0 gegen 1 gemessen, ebenso als Modulationsziel, und gleich bei allen Blockgrößen (1 bis 4096 Samples).
- Voreinstellung auf der aufgenommenen Tonhöhe: 2,2 dB von der Aufnahme.
- Laden, während der Synth spielt: 736 Blöcke, der längste 0,5 ms. Abbruch nach 0,2 s wirksam.
- Stille: aus 8,5 s Datei mit 3 s Ton bleiben 3,07 s.
- **Größe:** ein Projekt mit einer Aufnahme von 3 s hat 95 KB (ohne Aufnahme 14 KB) und klingt ohne die Originaldatei bitgleich.
- 60 beschädigte Projekte, 60 beschädigte Bibliotheksdateien und 400 beschädigte Datenblöcke: kein Absturz.
- Hinweis „mehrere Töne“: erkennt alle 6 künstlichen und 32 von 42 aus echten Tönen gemischten Akkorden, schlägt bei 7 von 120 echten Einzelklängen fälschlich an (Becken, Gong, Wasserblasen, knurrendes Sax).
- Lautheit der sechs Starts mit derselben Kunststimme: −23,0 bis −25,7 LUFS.

## Etappe 5: 40 Werkklänge

„Liste“ ist der Wert aus dem Python-Prototyp, „hier“ der C++-Kern über die ersten 4 s, jeweils der mittlere Wert der Tonhöhen. H = harmonisches, F = freies Modell je Tonhöhe. Wo die Liste schwache Tonhöhen hatte, stehen jetzt andere aus derselben Bibliothek darin; „hier“ und „Liste“ vergleichen dort also nicht dieselben Dateien.

| Klang | Tonhöhen | Liste (dB) | hier (dB) | Unterschied | Modell | KB in der Datei |
|---|---|---|---|---|---|---|
| Sopranchor I | 3 | 5,1 | 4,4 | -0,7 | F/H/H | 99 |
| Altchor I | 3 | 5,8 | 4,3 | -1,5 | H/H/H | 110 |
| Tenorchor A | 3 | 5,8 | 4,2 | -1,6 | H/H/H | 161 |
| Basschor A | 3 | 5,7 | 4,5 | -1,2 | H/H/H | 176 |
| Erhu, gestrichen | 4 | 4,7 | 4,2 | -0,5 | H/H/F/F | 82 |
| Tagelharpa, gezupft | 4 | 4,5 | 4,2 | -0,4 | H/F/F/F | 49 |
| Psalter, gestrichen | 4 | 4,5 | 4,1 | -0,4 | H/F/F/H | 111 |
| Psalter, gezupft | 4 | 4,9 | 4,3 | -0,6 | H/H/F/F | 63 |
| Didgeridoo | 1 | 2,9 | 2,2 | -0,7 | H | 96 |
| Bordunlaute | 4 | 3,4 | 3,6 | +0,2 | H/H/F/F | 79 |
| Banjogitarre | 4 | 5,1 | 4,0 | -1,1 | H/H/H/H | 60 |
| Mbira | 4 | 5,6 | 5,7 | +0,1 | H/H/H/F | 78 |
| Okarina | 4 | 5,0 | 4,3 | -0,7 | H/H/H/F | 122 |
| Vibrafon, gestrichen | 4 | 1,7 | 2,0 | +0,3 | H/H/H/H | 134 |
| Becken, gestrichen | 3 | 4,0 | 4,0 | +0,0 | F/F/F | 163 |
| Baritonsax, gehaucht | 3 | 1,8 | 2,0 | +0,2 | H/H/H | 177 |
| Baritonsax, knurrend | 3 | 4,5 | 3,8 | -0,7 | H/H/H | 93 |
| Horn, gestopft | 3 | 1,7 | 1,5 | -0,2 | H/H/H | 114 |
| Trompete, gedämpft | 3 | 3,9 | 4,1 | +0,2 | H/H/H | 113 |
| Zinksaite | 3 | 3,0 | 1,8 | -1,2 | H/H/H | 102 |
| Cellogruppe, Tremolo | 4 | 4,7 | 4,3 | -0,4 | H/H/F/F | 252 |
| Weinglas, gerieben | 3 | 5,6 | 2,9 | -2,7 | H/H/H | 91 |
| Handglocken | 4 | 3,6 | 1,9 | -1,7 | F/H/F/H | 52 |
| Gong | 2 | 4,9 | 3,8 | -1,1 | F/H | 133 |
| Meerestrommel | 3 | 5,3 | 6,0 | +0,7 | F/F/F | 149 |
| Wasserblasen | 3 | 5,5 | 5,5 | -0,0 | F/F/F | 73 |
| Eisenkette | 1 | 5,6 | 6,0 | +0,4 | F | 40 |
| Cellogruppe, Vibrato | 4 | 3,8 | 3,3 | -0,5 | H/H/H/H | 244 |
| Kontrabass, gestrichen | 3 | 2,1 | 1,7 | -0,4 | H/H/H | 91 |
| Kriegstuba | 3 | 1,8 | 1,7 | -0,1 | H/H/H | 197 |
| Altsaxofon | 3 | 1,5 | 1,2 | -0,3 | H/F/H | 92 |
| Querflöte | 3 | 2,2 | 2,0 | -0,2 | H/F/F | 82 |
| Klarinette | 3 | 3,2 | 2,8 | -0,4 | H/F/H | 100 |
| E-Kontrabass, gezupft | 4 | 3,9 | 1,9 | -2,0 | H/H/H/H | 175 |
| Knurriger E-Bass | 3 | 1,8 | 1,7 | -0,1 | H/H/H | 127 |
| Weicher E-Bass | 3 | 2,2 | 1,5 | -0,7 | F/H/F | 117 |
| Transistororgel | 3 | 1,1 | 0,7 | -0,5 | H/F/H | 52 |
| E-Piano, weich | 3 | 1,6 | 1,2 | -0,4 | F/H/H | 75 |
| E-Piano, rau | 3 | 1,6 | 1,5 | -0,1 | F/H/F | 45 |
| Pfeifenorgel | 3 | 4,3 | 4,3 | -0,0 | H/H/H | 167 |

- **Kein Klang ist mehr als 1 dB schlechter als die Liste** (schlechtester Fall +0,7 dB), 32 von 40 sind besser oder gleich.
- **Über 6 dB: Meerestrommel (6,02) und Eisenkette (6,03).** Begründung fürs Behalten: Beide sind reines Geräusch, und schon zwei Stücke desselben Rauschens liegen 4 dB auseinander, es bleiben also rund 2 dB echter Fehler. Ein Modell nur aus Rauschbändern war schlechter (8 bis 9 dB). Die Kette nutzt nur noch die beste ihrer drei Aufnahmen.
- **Weniger als drei Tonhöhen:** Didgeridoo und Gong (die Bibliothek hat nur eine bzw. zwei verschiedene), Eisenkette (keine Tonhöhe).
- **Chor:** Mehrere leicht verstimmte Stimmen je Ton machen den Abstand größer (3 Stimmen +0,5 bis +2,0 dB, 5 Stimmen noch mehr). Eine feinere Zeitauflösung hilft: im Mittel 4,4 statt 5,6 dB. Die Analyse probiert jetzt zwei bis drei Zeitfenster und behält das beste, auch bei eigenen Aufnahmen.

**Bibliotheksdatei**

| | 40 Klänge (gemessen) | 150 Klänge (hochgerechnet) |
|---|---|---|
| Dateigröße | 4,4 MB | 17 MB |
| Inhaltsverzeichnis lesen | 0,1 ms | 0,5 ms |
| einen Klang laden | im Mittel 4 ms, höchstens 12 ms | gleich |
| Speicher je geladenem Klang | im Mittel 174 KB, höchstens 377 KB | gleich |
| alle auf einmal im Speicher | 6,8 MB | 26 MB |

Geladen wird nur, was benutzt wird. Start des Plugins mit Bibliothek: 38 ms.

**24 Presets** (Kategorie „Werkklang“, Programme 211 bis 234), Einzelnote bei Master −6 dB, Lautheit Ziel −22,5 LU, Spitze höchstens −5 dBFS:

| Preset | Trim (dB) | Lautheit (LU) | Spitze (dBFS) | Verlust in Mono (dB) |
|---|---|---|---|---|
| PAD Klosterhof | 5,3 | -22,5 | -16,7 | 0,2 |
| PAD Polarchor | 1,4 | -22,5 | -16,3 | 0,3 |
| PAD Bogenlicht | -2,5 | -22,5 | -15,3 | 1,7 |
| PAD Cellonebel | -2,2 | -22,5 | -16,1 | 1,0 |
| PAD Strandstimme | -3,6 | -22,5 | -15,1 | 1,2 |
| PAD Zinkhimmel | -2,1 | -22,5 | -15,4 | 2,3 |
| PAD Beckenmeer | 0,5 | -22,5 | -15,3 | 0,5 |
| PAD Atemzug | -1,7 | -22,5 | -13,9 | 1,3 |
| LED Erhu Abend | -0,2 | -22,5 | -15,4 | 0,2 |
| LED Holzwind | 0,9 | -22,5 | -14,6 | 0,1 |
| LED Okarina | 0,8 | -22,5 | -16,6 | 0,1 |
| LED Blechschatten | 0,7 | -22,5 | -17,3 | 0,1 |
| LED Saxkehle | -1,0 | -22,5 | -16,1 | 0,2 |
| LED Orgeldraht | -1,2 | -22,5 | -18,1 | 0,1 |
| PLK Harfenbogen | 0,4 | -22,5 | -13,5 | 0,5 |
| PLK Daumenglocke | 3,0 | -22,5 | -11,8 | 0,3 |
| PLK Bordunlaute | 3,6 | -22,5 | -12,2 | 0,1 |
| PLK Kammerton | 3,5 | -22,5 | -16,1 | 0,1 |
| PLK Runenharfe | 2,2 | -22,5 | -13,5 | 0,3 |
| BAS Darmsaite | 3,4 | -22,5 | -11,2 | 0,0 |
| BAS Knurrhahn | 2,6 | -22,5 | -15,7 | 0,0 |
| BAS Weichsaite | 0,7 | -22,5 | -15,0 | 0,0 |
| BAS Erdhorn | 4,6 | -22,5 | -12,5 | 0,0 |
| BAS Tiefstrich | 2,2 | -22,5 | -15,1 | 0,0 |

Endstand: alle eigenen Tests und pluginval (Strictness 10) bestanden. Dabei gefunden und behoben: „Zurück“ stellte einen Regler um das letzte Bit falsch wieder her (unhörbar).

Alle 16 Presets mit zwei Klängen gehen beim Halten einer Note von selbst messbar vom einen in den anderen über (verlangt: 10). Mod-Rad und „Motion“ verändern jeden Klang um mindestens 1 dB. Fünf Noten mit voller Stärke berühren den Begrenzer in höchstens 1,3 % der Zeit.

## Vermutet, nicht gemessen

- Dass der kleinere Abstand auch natürlicher **klingt**, besonders beim Chor und beim Lead.
- Dass Ziehen aus dem Explorer, M4A und MP3 in FL unter Windows gehen. Die CI übersetzt den Code und liest dort Testdateien, FL selbst ist nicht geprüft.
- Dass die Übergänge der Presets im passenden Tempo laufen und die Seite „Aufnahme“ ohne Anleitung verständlich ist.
- Dass der frühere seltene Absturz in „Fuzz parameters“ derselbe Fehler war wie der gefundene. Dafür spricht: gleiches Programm, beschädigter Speicher, und nach der Reparatur kein Treffer mehr. Beobachtet habe ich ihn beim Öffnen des Plugins, nicht beim Fuzzen selbst.
- CPU-Werte auf Louis’ Rechner.
