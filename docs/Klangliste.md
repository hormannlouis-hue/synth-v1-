# Klangliste für die Werkklänge (Stand 23.12.2026)

Grundlage: Neons Bericht "Lizenzsichere Klangquellen", danach von Claude (Chat) nachgeprüft. **Für Etappe 5 gilt diese Liste vor dem Quellenabschnitt in `Motor-2-Plan.md`.** Maschinenlesbar: `Klangliste.csv` (eine Zeile je Datei: Welle, Lizenz, Quelle, Pfad, gemessene Tonhöhe, Abstand beider Modelle).

## Geprüft
- LICENSE-Datei direkt im Repository geöffnet: bei allen unten freigegebenen Quellen vorhanden und eindeutig.
- 139 Klänge mit je bis zu 3 Tonhöhen durch den Prototyp gerechnet (414 Dateien, erste 4 s). Abstand 80 Hz bis 8 kHz, besseres der beiden Modelle, Median über die Tonhöhen.
- **107 Klänge liegen bei höchstens 6 dB** (103 freigegeben, 4 zurückgestellt), 32 darüber. Gemessen, nicht gehört.

## Freigegebene Quellen
| Quelle | Lizenz |
|---|---|
| sgossner/VSCO-2-CE, sgossner/VCSL | CC0 |
| sfzinstruments: aliexpress-erhu, ganjo, dsmolken.double-bass, karoryfer-bigcat.cello | CC0 |
| sfzinstruments/karoryfer.*: ergo, meatbass, sneakybass, growlybass, black-and-blue-basses, pastabass, swagbass, fashionbass, horsepulse, string-cyborgs, scarypiano, war-tuba, bear-sax, weresax, shinyguitar, black-and-green-guitars, caveman-cosmonaut | CC0 |
| thepok/epic-choir (Release v1.0, abgeleitet von VocalSet) | CC BY 4.0, Namensnennung Pflicht |
| sfzinstruments/GregSullivan.E-Pianos | CC BY 3.0, Namensnennung Pflicht |

CC-BY-Klänge in Etappe 5 von Anfang an in `docs/Klangquellen.md` und im Info-Fenster des Plugins nennen, mit Hinweis "bearbeitet: in Spektralmodelle umgerechnet".

## Nicht verwenden oder zurückgestellt
- **sfzinstruments/MTG.SoloSax:** misst sehr gut, Repo sagt CC BY 4.0. Die Aufnahmen stammen aus Good-Sounds auf Freesound, dort ist die Lizenz nicht bestätigt.
- **Terkelsen.Marimba, EthanWiner.Soundfonts, SplendidGrandPiano:** keine Lizenzdatei im Repo.
- **Freesound Qvantor 46730 und 46852:** laut Paketseite in einem Browser-Synthesizer erzeugt, keine Aufnahmen.
- **Freesound 271370 (Klangschale) und 543897 (Nebelhorn):** nur als MP3.
- **Freesound 19265 (Bohrmaschine):** Lizenz auf der Paketseite nicht zu sehen.
- **FreePats Synth Bass/Lead, Orgel:** Klänge aus anderen Software-Synthesizern, "Lately Bass" bildet ein Werkspreset nach. Bringt uns nichts Eigenes.
- **272 Merry Orks:** CC0-Datei liegt bei, aber Schreigesang und Wörter, keine Töne.
- **VocalSet direkt (Zenodo 1442513):** Seite sagt CC BY 4.0. Reserve für Solostimmen, noch nicht gemessen.

## Bekannte Schwäche: Chor
Nur 8 von 20 Chorklängen liegen bei höchstens 6 dB (5,1 bis 9,7 dB), hohe Lagen sind am schlechtesten. Vermutung: Viele Sänger je Ton schweben gegeneinander, ein einzelner Teilton je Oberton bildet das nur grob ab. In Welle 1 stehen deshalb nur vier Chorklänge. Louis entscheidet nach Gehör.

## Welle 1 (40 Klänge)
| Kategorie | Klänge (Abstand in dB) |
|---|---|
| Stimme | Chor Sopran ee (5.1), Chor Alt ee (5.8), Chor Tenor ah (5.8), Chor Bass ah (5.7) |
| Selten | Erhu gestrichen (4.7), Tagelharpa gezupft (4.55), Psalter gestrichen (4.5), Psalter gezupft (4.9), Didgeridoo (2.9), Strumstick (3.4), Banjo-Gitarre (5.1), Mbira Nyamaropa (5.6), Okarina (5.0) |
| Ungewoehnlich gespielt | Vibrafon gestrichen (1.7), Becken gestrichen (4.0), Baritonsax Subtone (1.8), Baritonsax Growl (4.5), Horn gestopft (1.7), Trompete Harmon-Daempfer (3.9) |
| Hybrid | Cyborg Zink (3.0) |
| Streicher | Cellogruppe Tremolo (4.7), Cellogruppe Vibrato (3.8), Kontrabass gestrichen 1958 (2.1) |
| Glas und Metall | Weinglas gerieben (5.6), Hand Chimes (3.6), Gong (4.9) |
| Geraeusch | Meerestrommel (5.3) |
| Material | Blasen (5.5), Kette (5.6) |
| Blaeser | Kriegstuba lang (1.8), Altsax Weresax (1.5), Floete ohne Vibrato (2.2), Klarinette (3.2) |
| Bass | Ergo gezupft (3.9), Growlybass (1.8), Pastabass (2.2) |
| Elektrisch | Transistororgel trompette (1.1), Pianet T (1.6), Wurlitzer (1.6) |
| Tasten | Pfeifenorgel (4.3) |

Schreibweise in der CSV ohne Umlaute; im Plugin schöne deutsche Namen vergeben. Wo die Bibliothek mehr Tonhöhen hat, darf Claude Code passendere wählen als die drei gemessenen. Klänge unter 0,5 s (z. B. Tagelharpa) mit vollem Ausklang prüfen.

**Stand nach dem Bau (Motor 2):** 18 der 40 Klänge nutzen teils andere Tonhöhen als die ursprünglich gemessenen; in der CSV fehlen bei diesen Zeilen die Prototyp-Werte. Neue Spalten: `anzeigename` (Name im Plugin), `taste_hz` (nur Klänge ohne Tonhöhe), `laenge_s`. Ergebnisse je Klang: `docs/Messung-Motor-2.md`.
