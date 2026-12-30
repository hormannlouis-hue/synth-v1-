# Hör-Checkliste für FL Studio (WT Synth), Stand Auftrag „Hybrid 5b“

Alle Wellen in einer Liste, das Wichtigste zuerst. Du musst nicht alles schaffen: Teil A lohnt sich auch allein.
Alles ist nur gemessen. Gehört hast du davon einzelne Prototypen, sie sind genannt. In FL ist nichts ausprobiert.

Vorbereitung: `docs/Anleitung-Installation.md` (Plugin **und** Bibliotheksdatei), 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

## A. Zuerst: Was deine Projekte und Auftritte stören könnte

- [ ] **1. Altes Projekt:** mehrere Projekte aus verschiedenen Zeiten öffnen, eins mit eigener Aufnahme, eins mit Melodie-Echo, eins mit Automationen. Klingt alles wie vorher, bleiben die Automationen auf ihren Reglern? Anders klingen dürfen nur dichte Noten mit Melodie-Echo (seit Hybrid 5a), LED Geisterzug und eigene Klänge mit „Doppelkamm“, deren Ton vorher danebenlag (Hybrid 5b).
- [ ] **2. Beide Plugins in einem Projekt:** WT Synth in einen Kanal, WT Synth FX auf die Mixerspur dahinter, speichern, FL neu starten, Projekt öffnen. Sind beide da und klingen wie vorher?
- [ ] **3. Tempo-Automation:** Preset mit Arpeggiator, Akkord halten, das Tempo in FL von 120 auf 130 und zurück automatisieren. Keine hängenden, doppelten oder fehlenden Noten?
- [ ] **4. Volle Akkorde:** SPC Ether Halo (vorher das schwerste Preset), 16 Noten mit Haltepedal übereinander, bei deiner üblichen Puffergröße. Knackt es noch? Was zeigt die CPU-Anzeige in FL, mit altem und neuem Plugin?
- [ ] **5. Volle Effektkette und Stimmenraub:** LED Erhu Abend, Details > Effekte > „Vorlagen“ > Shimmer-Kathedrale, Akkord halten und darüber mehr als 16 schnelle Noten spielen. Knackser beim Notenstart?
- [ ] **6. Rechenlast in FL:** Klangkörper, Akkordhall, Melodie-Echo und Hall 2 zusammen, 16 Stimmen. Steigt die Anzeige in FL kritisch?
- [ ] **7. Rechenlast:** Spektral und Eigener Raum (6 s) zusammen, 16 Stimmen: Anzeige in FL?
- [ ] **8. Umstecken bei laufender Musik:** Details > Effekte. Kacheln ziehen, Effekte tauschen, An/Aus klicken, während ein Akkord liegt. Knackt es irgendwo? Zieht das Ziehen in FL richtig mit?
- [ ] **9. Rückgängig:** Regler drehen, würfeln, Effekt wählen, dreimal „Zurück“. Dabei läuft eine Automation: Bleibt sie unberührt?
- [ ] **10. Suche und Lieblinge:** „koerner“ suchen, einen Stern setzen, Projekt speichern und FL neu starten. Ist der Stern noch da?

## B. Neu in Hybrid 5b: fünf Handgriffe

Gehört hat davon noch niemand etwas, auch keinen Prototyp.

- [ ] **11. Unisono formen:** LED Weitwinkel spielen, Mod-Rad hoch. Dann Details > „Unisono“: alle sechs Verteilungen durchgehen, „Seiten ausgeglichen“ an und aus, mit Kopfhörer. Welche klingt breit, ohne zu zerfasern? Ist „Zufall“ bei jeder Note angenehm anders?
- [ ] **12. Spirale:** PAD Schneckenhaus einen Akkord halten und loslassen. Steigt es endlos, verklingt es schön oder nervt es? Danach die Vorlagen „Spirale aufwärts“ und „Spirale abwärts“ auf einen eigenen Klang legen, in WT Synth FX auch auf Vocals.
- [ ] **13. Aufnahme als „Original“:** einen gehaltenen Ton laden, Seite „Tabelle“, erst „Aus Klang A“, dann „Original A“. Welches trifft die Aufnahme besser? Dazu LED Zinkruf und PAD Stopfhorn. Dann „WAV sichern“, die Datei in einem anderen Synth öffnen und eine fremde Wavetable laden.
- [ ] **14. Hohl und eckig:** BAS Hohlkehle, Mod-Rad langsam hoch. Danach in einem eigenen Klang Details > „Verformer“: „Nur ungerade“, „Nur gerade“, „Pegelstufen“ und „Umformen“ mit gezeichneter Kurve. „Pegelstufen“ rauscht, das ist so gedacht. Brauchbar oder weg?
- [ ] **15. Raum „Vorn“:** Details > Effekte > „Eigener Raum“, einen Klatscher oder Werkklang laden, „Vorn“ an und aus. Rückt der Klang näher? Der Wechsel kommt nach etwa einer Sekunde. Lange Räume (6 s) brauchen beim Öffnen des Projekts mehrere Sekunden: Stört das?

## C. Klangentscheidungen, die weitere Arbeit bestimmen

- [ ] **16. Alter Hall gegen neuen Hall:** „Werk-Presets mit Hall 2“ aus, ein Preset mit Hall laden, dann einschalten und dasselbe Preset neu laden. Gleiche Länge, gleiche Lautstärke: Welcher klingt besser? Davon hängt ab, ob Hall 2 überall Standard wird.
- [ ] **17. Geister-Weg noch einmal:** LED Geisterzug spielen. Das Ping-Pong ist jetzt direkt zu hören, der Hall liegt nur dazu, wie in der Hörprobe. Stimmt es? Der Schalter heißt „Original mitgeben“ (Details > Effekte, Effekt auf Weg A oder B antippen).
- [ ] **18. Chaos:** PAD Wetterleuchten, einen Akkord 20 Sekunden halten. Bewegt es sich wie in der Hörprobe? (Neu ist nur ein Hauch Hall, 12 %, die Probe war trocken.) Danach Details > „Chaos + LFO“, Tempo drehen, Lorenz gegen Rössler.
- [ ] **19. FM bleibt in der Stimmung:** BAS Eisenherz und LED Lichtbogen neben einem anderen Instrument spielen, Mod-Rad langsam hoch. Wird es schärfer, ohne dass die Tonhöhe wandert? Danach in einem eigenen Klang Details > „Filter“ > „FM + Formen“, alle vier Arten bei halber Tiefe durchgehen, dann „Verhältnis“ auf 1,5: Das darf schräg klingen.
- [ ] **20. Das Filter beißt zurück:** BAS Kettenbiss, Mod-Rad langsam hoch. Unten sauber, oben rau. Ab wo ist es zu viel? Regler: „Filter 1 → Oszillator 1“ auf derselben Seite, auch ins Negative drehen.
- [ ] **21. Sechs neue Filterarten:** ein Preset mit Säge laden, Details > „Filter“ > „Filterarten“ > „Filter 1: Art“ nacheinander auf „Leiter genau“, „Leiter sauber“, „Formwandler“, „Farbe“, „Inverter“ und „Doppelkamm“, jeweils Frequenz und Resonanz drehen. Welche behältst du, welche klingen überflüssig?
- [ ] **22. Filter durchklicken:** Details > Filter > „Filterarten“, zu einem eigenen Klang alle Arten durchgehen, bei Kamm und Vokal auch „Var“ drehen. Was ist brauchbar, was weg?
- [ ] **23. Akkord verzerren:** PLK Stromschlag laden, C-Moll-Dreiklang spielen. Dann Details > Filter > „Zerre + Wege“, „Stärke“ langsam hochdrehen. Bleibt jeder Ton klar?
- [ ] **24. Growl vergleichen:** BAS Raubtier (wie im Prototyp) gegen BAS Raubtier Tiefgang (ohne Grundton neben dem Sub). Welcher sitzt besser im Mix?
- [ ] **25. Kick mit Rumble:** BAS Kick Tunnelbau als Viertel bei deinem Tempo laufen lassen, einmal in Mono (Knopf oben). Steht der Kick frei, kommt der Rumble dazwischen hoch, matscht unten nichts?
- [ ] **26. Filter schreit:** BAS Flusspferd, Mod-Rad langsam hoch. Danach in einem eigenen Klang Filter, Seite „Zerre + Wege“, „Filter-FM“ aufdrehen, Quelle und Verhältnis wechseln.
- [ ] **27. Körnerwolke spielen:** PAD Chorwolke und PAD Glaswolke laden, einen Akkord 10 Sekunden halten. Klingt es wie im Prototyp? Dann Details > Quellen > „Körner“: „Korngröße“ und „Streuung“ im gehaltenen Akkord drehen.
- [ ] **28. Eigene Aufnahme als Wavetable:** Details > Quellen > „Aufnahme“, einen gehaltenen Ton laden, dann „Tabelle“ > „Aus Klang A“. Bleibt der Klang der Aufnahme erkennbar, wenn du „Position“ von Osz 1 drehst?
- [ ] **29. Formwandler:** PAD Wandelgang, einen Akkord halten, „Filter 1: Y“ und den Regler der Filterart drehen, danach die acht Sätze durchgehen. Hört man Vokale?
- [ ] **30. In der Tonleiter spielen:** Details > „Stimmung“, einschalten, auf der Melodie-Seite Tonart und Skala wählen, auf weißen und schwarzen Tasten spielen. Dann eine Taste halten und die Skala wechseln: Hängt etwas? Steht Tonart oder Skala auf „Auto“, gilt der gewählte Melodie-Platz, auch bei stehendem Song.

## D. Presets: bleibt, ändern oder weg

Ein Kreuz je Zeile genügt, bei „ändern“ gern ein Wort dazu. Bei den Flächen auf dichte Akkorde achten: Sieben Tasten sollen kaum lauter sein als drei.
Bei PAD Morgenrot und PAD Glaswolke wird die Mono-Anzeige kurz rot, über einen ganzen Ton verlieren sie weniger als 6 dB.

**Welle 9 (Hybrid 5a und 5b)**

| Preset | Was es ist | bleibt | ändern | weg |
|---|---|---|---|---|
| LED Weitwinkel | sieben Sägen, in der Mitte dicht, Seiten ausgeglichen, ungehört | | | |
| BAS Hohlkehle | hohl wie ein Rohr, das Mod-Rad holt die geraden Teiltöne zurück, ungehört | | | |
| LED Zinkruf | echte Wellen des Cyborg Zink, ungehört | | | |
| PAD Stopfhorn | echte Wellen des gestopften Horns, ungehört | | | |
| PAD Weichzeichner | eine Formel, langsam durchwandert mit weichen Bildern, ungehört | | | |
| PAD Schneckenhaus | jeder Akkord steigt auf seiner eigenen endlosen Treppe, ungehört | | | |
| BAS Eisenherz | ein Sinus, der durch null moduliert wird, hart im Anschlag, ungehört | | | |
| BAS Dampfhammer | Oszillator 2 drückt Oszillator 1, neue Leiter, Achtel, ungehört | | | |
| BAS Kettenbiss | das Filter wirkt auf seinen Oszillator zurück, ungehört | | | |
| LED Lichtbogen | exponentielle FM eine Oktave höher, bleibt gestimmt, ungehört | | | |
| PAD Wandelgang | Chaos wandert zwischen vier Vokalen, ungehört | | | |
| PLK Zwillingssaite | zwei Kämme im Abstand einer Quinte, ungehört | | | |

**Welle 8 (Hybrid 4)**

| Preset | Was es ist | bleibt | ändern | weg |
|---|---|---|---|---|
| PAD Wetterleuchten | Chaos auf Filter, Tabelle und Stimmung, Bewegung aus der Hörprobe | | | |
| PAD Quallenlicht | Vokale, die langsam umeinander treiben, ungehört | | | |
| PAD Formelnebel | der LFO spielt eine Formel, jede Runde ein anderes Bild, ungehört | | | |
| PAD Trampelpfad | eine gezeichnete Linie bewegt den Klang, ungehört | | | |
| ARP Vierzehnender | 14 Schritte gegen den Takt, Muster aus der Hörprobe | | | |
| ARP Zugvogel | Triolen über zwei Oktaven, ungehört | | | |
| ARP Pfuetzenregen | einzelne Tropfen fallen aus, ungehört | | | |
| ARP Akkordpresse | ganze Akkorde im Muster, ungehört | | | |
| KEY Tag und Nacht | links dunkel, rechts hell, geteilt bei C5, ungehört | | | |
| KEY Samtpfote | je fester der Anschlag, desto mehr Schichten, ungehört | | | |
| KEY Chor im Keller | unten Streicher, oben Chor aus Körnern, rein gestimmt, ungehört | | | |
| KEY Blechglocke | jede Stimme klingt etwas anders, Echo neben dem Klang, ungehört | | | |

**Welle 7 (Hybrid 3)**

| Preset | Was es ist | bleibt | ändern | weg |
|---|---|---|---|---|
| BAS Kick Tunnelbau | Kick trocken, daneben rollender Hall nur auf den Tiefen, Schritte geben den Kick frei, ungehört | | | |
| BAS Kick Walzwerk | dasselbe rauer, eine Hüllkurve gibt den Kick frei, ungehört | | | |
| BAS Flusspferd | Growl, Oszillator bewegt das Filter, ungehört | | | |
| BAS Keilerei | Growl mit Biss, breiter in den Höhen, ungehört | | | |
| BAS Breitwand | breiter Bass mit „Unten schmaler“, Tiefen mono, ungehört | | | |
| LED Geisterzug | LED Nachtzug trocken, daneben der Geister-Weg aus der Hörprobe | | | |
| LED Oktavbrand | Lead mit „Oktave“, Band-Echo und Platte auf eigenen Wegen, ungehört | | | |
| PAD Randlicht | Hall nur auf den Seiten, Mitte bleibt trocken, ungehört | | | |
| PAD Schneetreiben | gefilterter Weg mit Spektral-Unschärfe, Wolke auf Weg B, ungehört | | | |
| PLK Kammerflimmern | Kammfilter, Echo und Tremolo neben dem Zupfer, ungehört | | | |
| PLK Glasbruch | Bitcrusher nur auf den Höhen, ungehört | | | |
| ARP Regentanz | Körner im Takt neben dem Arpeggio, ungehört | | | |

**Welle 6 (Hybrid 2)**

| Preset | Was es ist | bleibt | ändern | weg |
|---|---|---|---|---|
| PAD Chorwolke | Körner aus dem Sopranchor, aus der Hörprobe | | | |
| PAD Glaswolke | Körner aus dem Weinglas, eine Oktave höher, aus der Hörprobe | | | |
| PAD Nebelchor | Celli und Altstimmen in einer Wolke, ungehört | | | |
| PAD Erhuschleier | Körner der Erhu über einer Streichertabelle, ungehört | | | |
| ARP Hagelschauer | Mbira-Körner in Zweiunddreißigsteln, ungehört | | | |
| ARP Glasperlenspiel | Handglocken und Psalter in Sechzehnteln, ungehört | | | |
| PLK Raubsax | Baritonsax als Wavetable, aus der Hörprobe | | | |
| PLK Steppenrohr | Didgeridoo als Wavetable, aus der Hörprobe | | | |
| BAS Kehlgesang | Didgeridoo-Tabelle in Triolen, sauberer Sub, ungehört | | | |
| PAD Tenorfenster | Tenöre als Wavetable, jede Stimme an anderer Stelle, ungehört | | | |
| LED Formelflug | Tabelle aus einer Formel, ungehört | | | |
| PAD Zahlenreihe | Formel: Ein Teilton nach dem anderen kommt dazu, ungehört | | | |

**Welle 5 (Hybrid 1)**

| Preset | Was es ist | bleibt | ändern | weg |
|---|---|---|---|---|
| BAS Raubtier | Growl aus der Hörprobe | | | |
| BAS Raubtier Tiefgang | derselbe mit „Grundton weg“ | | | |
| BAS Zahnriemen | Reese, zwei Verformer in Triolen, ungehört | | | |
| BAS Zapfenstreich | Diffusor aus der Hörprobe | | | |
| LED Selbstlaut | Vokalfilter aus der Hörprobe | | | |
| LED Klingentanz | Sync mit Fenster und Oktave darüber, ungehört | | | |
| LED Doppelzunge | zwei Oszillatoren, jeder mit eigenem Filter, ungehört | | | |
| PLK Stromschlag | Zerre je Note aus der Hörprobe | | | |
| PLK Papierschwalbe | Falter aus der Hörprobe | | | |
| PLK Drahtseilakt | Saiten-Kamm aus der Hörprobe | | | |
| PAD Wandelstern | eine Tabelle wird zur anderen, ungehört | | | |
| PAD Doppelbelichtung | zwei Klänge durch zwei Filter nebeneinander, ungehört | | | |

**Welle 4 (Effekte 2)**, ungehört

| Preset | bleibt | ändern | weg |
|---|---|---|---|
| BAS Kiesgrube | | | |
| BAS Schlagschatten | | | |
| BAS Frostkante | | | |
| BAS Sandsturm | | | |
| LED Quintenecho | | | |
| LED Kristallbahn | | | |
| LED Treppenhaus | | | |
| LED Eisorgel | | | |
| PAD Standbild | | | |
| PAD Nebelmeer | | | |
| PAD Gegenlicht | | | |
| PAD Staubwolke | | | |
| PLK Frostperle | | | |
| PLK Trommelkeller | | | |
| ARP Korntakt | | | |
| ARP Teiltonleiter | | | |

**Welle 3 (Effekte)**, ungehört

| Preset | bleibt | ändern | weg |
|---|---|---|---|
| BAS Kettenhund | | | |
| BAS Grubenlampe | | | |
| BAS Torfstecher | | | |
| BAS Rollbahn | | | |
| BAS Knirschkies | | | |
| BAS Echolot | | | |
| BAS Schmiede | | | |
| BAS Zwiesprache | | | |
| LED Stadionfeuer | | | |
| LED Gletscherhorn | | | |
| LED Himmelsleiter | | | |
| LED Drehorgel | | | |
| LED Spiegelkanon | | | |
| LED Strahltriebwerk | | | |
| LED Glasatem | | | |
| LED Geisterfunk | | | |
| PAD Wolkenorgel | | | |
| PAD Glockengrund | | | |
| PAD Akkorddom | | | |
| PAD Zitterlicht | | | |
| PAD Gegenstrom | | | |
| PAD Nebelhorizont | | | |
| PAD Bandsalat | | | |
| PAD Gongtempel | | | |
| PLK Banjonebel | | | |
| PLK Tropfstein | | | |
| PLK Kettenglied | | | |
| PLK Kaffeehaus | | | |
| ARP Laufmasche | | | |
| ARP Akkordregen | | | |
| ARP Pixelpfad | | | |
| ARP Trommelreigen | | | |

## E. Einzelne Funktionen, wenn du sie brauchst

- [ ] **31. Arp-Muster zeichnen:** ARP Vierzehnender im Song laufen lassen, Details > „Arp“, einen Ton anklicken und verschieben. Projekt speichern, FL neu starten: Ist dein Muster noch da? Dann Tempo automatisieren und einen Loop setzen: Bleibt es im Takt, hängt nichts?
- [ ] **32. Linie zeichnen:** Details > „Weg“, einen Punkt ziehen, die Linie biegen, unten „Weg X“ auf einen Regler ziehen. Versteht man die Seite ohne Anleitung?
- [ ] **33. Geister-Weg:** LED Geisterzug gegen LED Nachtzug spielen. Klingt der Weg wie in der Hörprobe? (In Hybrid 4 geändert, siehe oben.) Dann im Synth Details > Effekte > „Wege“, Pegel von Weg A drehen.
- [ ] **34. WT Synth FX auf Vocals und einem Beat:** Vorlagen durchgehen, Akkordhall einmal mit der Tonart im Fenster und einmal mit MIDI-Noten aus einem Kanal. Kommen die Noten in FL an (Wrapper: MIDI-Eingang gleiche Portnummer)?
- [ ] **35. Formel:** auf derselben Seite die Beispiele antippen, danach eine fremde Formel einfügen und „Rechnen“ drücken. Ist die Meldung bei einem Fehler verständlich? Nimmt FL dir Tasten weg, solange das Feld den Fokus hat?
- [ ] **36. Loop zerschneiden:** einen Schlagzeugloop laden, „Körner“ > Pegel hoch, Art „Scheiben“. Sitzen die Schnitte? „Als Melodie“ in die Klaviatur-Rolle ziehen: Läuft der Loop im Projekttempo? Welche Taste nennt FL für die erste Scheibe (MIDI 36)?
- [ ] **37. Welle verbiegen:** PLK Papierschwalbe, leise und hart anschlagen. Details > Quellen > „Verformer“: Folgt das Wellenbild? Knackt es, wenn du die Art im klingenden Ton wechselst?
- [ ] **38. Akkord einfrieren:** PAD Standbild spielen (hält jeden Takt neu), dann Kachel Spektral > „Neues Bild“ auf „Hand“ stellen und „Einfrieren“ drücken. Bleibt der Akkord als ruhige Fläche stehen? „Leben“ auf 0 und auf 1: welches klingt besser? Hört man beim Bildwechsel ein Knacken? „Alle Noten aus“ und Stopp lassen es ausklingen: kommt das so an?
- [ ] **39. Verwischen:** PAD Nebelmeer. „Rauschen / Töne“ ganz nach links und rechts: merkt man den Unterschied deutlich?
- [ ] **40. Teilton-Echo:** ARP Teiltonleiter, BAS Frostkante. Laufen die einzelnen Obertöne sauber im Raster? Auch nach Tempowechsel?
- [ ] **41. Körner:** ARP Korntakt, PAD Staubwolke, LED Kristallbahn. Körnig auf schöne Art oder nur unruhig? Wirkt es mit „Takt“ (statt Frei) rhythmisch?
- [ ] **42. Echo mit Tonhöhe:** PLK Frostperle (Oktaven), LED Quintenecho (Quinten), BAS Schlagschatten. Klingen die Wiederholungen sauber, oder verwaschen/metallisch? Ab wann nervt die Treppe?
- [ ] **43. Raum aus Werkklang:** LED Treppenhaus, PLK Trommelkeller. Klingt es wie ein Raum? Welche Werkklänge lohnen sich als Raum?
- [ ] **44. Rückwärts-Raum:** PAD Gegenlicht zum Metronom: Läuft die Fahne auf die Zählzeit zu und endet dort? (gemessen ±3 ms, gehört nicht)
- [ ] **45. Eigener Klatscher:** Im Treppenhaus einmal klatschen, aufnehmen, die Datei auf die Kachel „Eigener Raum“ ziehen. Klingt es nach dem Treppenhaus? Rauscht etwas? Projekt speichern, FL neu starten: ist der Raum noch da? Beim Öffnen des Projekts kommt der eigene Raum einen Moment nach dem Rest dazu: Stört das?
- [ ] **46. Fehlende Dateien:** Eine sehr laute und eine leere Aufnahme laden: ist die Meldung verständlich?
- [ ] **47. Shimmer:** PAD Wolkenorgel (Akkord, 10 s). Schwebt die Oktave oder klingelt sie? Gibt es Unruhe im Ausklang?
- [ ] **48. Akkordhall:** PAD Akkorddom, PAD Zitterlicht, ARP Akkordregen, PLK Banjonebel. Akkorde wechseln: Singt der Raum den neuen Akkord mit, stört der alte? Das Stereobild kreist langsam (einmal in 4 s): angenehm oder zu merken?
- [ ] **49. Klangkörper:** PAD Glockengrund, PAD Gongtempel, LED Glasatem, PLK Kettenglied, BAS Torfstecher, BAS Grubenlampe. Taste loslassen: Hört man, wie Klang A zu Klang B wird?
- [ ] **50. Melodie-Echo:** LED Spiegelkanon, BAS Zwiesprache, ARP Laufmasche. Passen die Antworten zur Tonart der Melodie-Seite? Zu laut, zu leise, zu viele?
- [ ] **51. Echos:** PAD Bandsalat (Band), BAS Echolot, PLK Tropfstein, PAD Gegenstrom (Rückwärts). Beim Fahren der Zeit rutscht die Tonhöhe bei Band und Eimerkette mit, das ist Absicht. Gut so?
- [ ] **52. Verzerrung und Druck:** LED Stadionfeuer, BAS Schmiede, BAS Kettenhund, BAS Knirschkies. Wird es fett oder nur laut und müde?
- [ ] **53. Bewegung:** LED Strahltriebwerk (Flanger durch Null), LED Drehorgel (Modulationsrad macht den Rotor schneller), LED Geisterfunk, PLK Kaffeehaus, PAD Nebelhorizont.
- [ ] **54. Effekt-Vorlagen:** Details > Effekte > „Vorlagen“, bei einem eigenen Klang alle durchklicken. Nur die Effekte ändern sich. Welche behältst du? Einige machen den Klang bis etwa 4 LU lauter.

Nebenbei, wenn du das Filter als Effekt benutzt: Die Art „Diode“ singt bei voller Resonanz nur, solange etwas hereinkommt, und verstummt in Pausen. Passt das?

## F. Bedienung und Lesbarkeit

- [ ] **55. Skalierung:** Windows auf 125 oder 150 %, Fenster groß und ganz klein ziehen. Alles scharf, lesbar, Klicks treffen?
- [ ] **56. Werte tippen:** Strg+Klick auf Cutoff, „1,5 kHz“, Enter. Startet die Leertaste danach wieder FL? Dasselbe nach der Preset-Suche.
- [ ] **57. Oberfläche:** Fenster offen lassen, alle Seiten durchblättern, bei laufender Melodie Regler drehen, einen Regler von FL automatisieren, Preset und Klang wechseln. Bleibt irgendwo ein altes Bild stehen? (Auf Linux und in der Windows-CI geprüft, in FL nicht.)
- [ ] **58. Bedienung:** Kacheln Spektral, Körner, Echo (Art „Tonhöhe“), Eigener Raum bei deiner Windows-Skalierung lesbar? Versteht man die Regler ohne Anleitung?
- [ ] **59. Bedienung:** Versteht man die Seite ohne Anleitung? Alle Texte lesbar bei deiner Windows-Skalierung? Eigene Vorlage speichern, FL neu starten: Ist sie noch da?
- [ ] **60. A/B:** Klang einstellen, „B“ klicken (erst eine Kopie), B verändern, mehrmals hin und her, auch bei gehaltenem Akkord und laufender Melodie. Knackt es? „Zurück“ nimmt auch den Wechsel zurück. A/B wird nicht mit dem Projekt gespeichert.
- [ ] **61. Eigene Presets:** Klänge > „Preset speichern“, Name mit Umlaut. Kann man im Feld tippen, ohne dass FL die Tasten abfängt, und startet die Leertaste danach wieder FL? FL neu starten: unter „Eigene“ und in der Suche da, lädt es richtig? (Ordner: `%APPDATA%\WT Synth\Eigene Presets`.)
- [ ] **62. Schaltbild:** Details > Filter > „Zerre + Wege“. Quellen anklicken (auch Rechtsklick und Mausrad), Filter 2 und Zerre an- und ausklicken, die FB-Pille ziehen und doppelklicken, bei gehaltenem Akkord. Knackt es, und versteht man das Bild ohne Anleitung?
- [ ] **63. Aufnahme als Wavetable:** Details > Quellen > „Tabelle“ > „Datei laden“, eine eigene Aufnahme eines gehaltenen Tons wählen. Stimmt der Grundton? Unteren Regler gedrückt halten: hörst du das Bild (110 Hz), knackt es beim Loslassen? „Importieren“ und spielen: klingt es nach der Aufnahme? „Zurück“ nimmt den Import zurück. Zum Vergleich dieselbe Datei auf „Spektral/Frei“. Geht eine mp3 unter Windows auf?
- [ ] **64. Morph-Filter:** Details > Filter > „Morph-Filter“ > „Filter 1 auf Pol/Nullstelle stellen“. Die Punkte P und N ziehen, Mausrad, Alt halten, den Puck durch das Quadrat ziehen, bei gehaltenem Akkord. Knackt oder pfeift etwas? Sind hohe Güten zu laut? Klingen die vier Voreinstellungen brauchbar? LFO-Chip auf X oder Y ziehen. Cutoff und Resonanz verschieben die Kurve gegenüber der Grundstellung: passt dieses Gefühl? Versteht man die Seite ohne Anleitung?
- [ ] **65. Punkt-Modulation:** Details > Bewegung > „Kurven“. Kurve 1 als Zerre oder Quelle benutzen, LFO-Chip auf einen Punkt ziehen (X, Y, Kurve), Tiefe im Fenster und an den Schnurrhaaren ändern, bei gehaltenem Akkord. Knackt etwas, auch wenn sich zwei Punkte treffen? Trifft man Punkte und Felder gut, und versteht man es ohne Anleitung?
- [ ] **66. Feinschliff:** Rechtsklick auf einen modulierten Regler: Tiefe ziehen und „±“. Mausrad auf LFO-Chips (frei und im Takt), scrollt FL dabei mit? Klänge: eigenes Preset rechts anklicken, umbenennen (Umlaut), löschen: liegt es im Papierkorb? Effektseite: findet man das ×? Schaltbild „Nebeneinander“: Balance ziehen.

Die Liste zu den Aufnahmen und Werkklängen (Motor 2) und die älteren liegen unverändert in `docs/Hoer-Checkliste-Archiv.md` und sind weiter offen.

Notizen:
