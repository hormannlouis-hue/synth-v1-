# Effekte: Ausbau (Plan, 23.12.2026)

Grundlage: `Neon_WT-Synth_Effekt-Architektur.pdf` (im Folgenden „Neon“). **Wo dieser Plan abweicht, gilt dieser Plan.** Rechenvorlage: `Tools/effekt_prototyp/`.

## Was Louis gehört hat (23.12., je Effekt ein Beispiel über die echte Engine)
| Hörprobe | Urteil |
|---|---|
| Hall alt gegen Hall 2, blind: Lead, Klavier, Fläche | dreimal Hall 2 |
| Klangkörper, Akkordhall, Band-Echo, Phaser, 3-Band-Druck, Wolke | „geil“ |
| Melodie-Echo | „Idee gut“, aber klickt: neu gebaut, Urteil offen |
| Shimmer | „gute Idee“, muss sauberer: neu gebaut, Urteil offen |

Eine Person, ein Durchgang: ein Startsignal, kein Beweis. **Einschränkung beim Hall:** Hall 2 klang in den Proben je nach Tonlage 19 bis 26 % länger aus als der alte (bei gleicher Lautstärke), weil ich die Zeit falsch umgerechnet hatte. Der Vorzug kann zum Teil daran liegen. Für Hall 2 sprechen unabhängig davon das erhaltene Seitensignal und die kleineren Resonanzspitzen. Fair vergleichen lässt es sich mit dem Schalter aus Abschnitt 7. Alles andere aus Neons Bericht ist ungehört.

## 1. Zuerst: Knackser im Einschwingen (Fehler im jetzigen Stand `3762076`)
**Befund.** `attackResidual()` in `SpectralModel.cpp` setzt den Anschlagrest aus Fenstern im Abstand `kHop` = 512 zusammen. Bei hohen Tönen gewinnt oft das Fenster mit M = 512. Dann überlappen die Fenster nicht, und an jeder Naht (Probe 256, 768, 1280 …, also alle 10,7 ms) wird durch fast null geteilt: ein Knackser. Zusätzlich fehlt das zweite Fenster nach der Rücktransformation.

**Wo hörbar.** 5 von 24 Werkklang-Presets: LED Okarina, PLK Kammerton, PAD Klosterhof, PAD Strandstimme, PAD Beckenmeer, jeweils nur auf einem Teil der Tasten. Ebenso Louis' eigene Aufnahmen hoher Töne. Die Originalaufnahmen der Okarina sind sauber.

**Korrektur.** `naht.patch`: eigener Fensterabstand `min(kHop, M/4)`, Teiltöne zwischen den Modellrahmen interpoliert, Hann-Fenster auf dem Rückweg. Passt auf `3762076`.

**Belegt.** `naht_test.cpp` (10 Töne): alt 4 von 10 mit +24 bis +56 dB, neu alle ≤ 1 dB. Alle 24 Presets abgesucht (jede dritte Taste): Knackser im 10,7-ms-Raster weg. Ein einzelner Treffer (Runenharfe, Note 52, bei 54 ms) ist im alten und neuen Stand gleich stark und liegt nicht im Raster; die Aufnahme hat an dieser Stelle selbst eine Spitze. Lautstärke unverändert, außer Kammerton −0,3 LU und Daumenglocke −0,2 LU. Die vorhandenen Kerntests hatten den Fehler nicht bemerkt.

**Folge.** Bibliothek neu rechnen. Eigene, schon geladene Aufnahmen enthalten den Fehler weiter, weil nur das Modell gespeichert ist: Louis muss sie neu laden.

## 2. Aufbau
Wie Neon, Kapitel 2 und 5: sechs sortierbare Plätze (`fx_slot0..5`, Start: Verzerrung, Echo, Space, Hall, aus, aus), ein paralleler Send-Weg mit Hochpass, jedes Modul genau einmal mit festen Parameter-Kennungen, neue Parameter nur anhängen, alte Auswahllisten nicht verlängern. Dazu:

1. **Auswahllisten von Anfang an mit Reserve.** FL speichert Auswahlwerte als Bruch der Listenlänge. Eine später verlängerte Liste verschiebt alte Automationen. Deshalb: `fx_slot*` mit 32 Einträgen, `fx_send_slot` mit 16, `rev2_char`, `echo_engine`, `drive_ext`, `chorus_ext`, `mecho_mode` mit je 16. Unbenutzte Einträge zeigt die Oberfläche nicht, der Klang behandelt sie wie „aus“ beziehungsweise „Classic“. Spektral (16) und Granular (17) sind reserviert. **Einzige Ausnahme bei alten Listen:** die Zielliste der Modulations-Plätze (`m*_dst`, heute 47 Einträge) wird einmalig auf 128 verlängert, damit sie danach fest bleibt. Projekte speichern den Zielwert als Nummer und bleiben richtig (testen!); nur eine Automation des Zielwahl-Reglers selbst würde sich verschieben.
2. **Ein Modul, ein Platz.** Wählt Louis ein Modul, das schon steckt, tauschen die beiden Plätze. Kommt ein ungültiger Zustand von außen (Automation, altes Projekt), zählt der erste Platz. Liegt ein Modul im Send, ist sein Platz in der Reihe stumm geschaltet.
3. **Latenz bleibt 38 Samples.** Nur die alte Verzerrung nutzt den verzögernden Oversampler. Alle neuen Module melden und haben **keine** Zusatzlatenz im trockenen Weg, auch Multiband-Zerre und Bitcrusher (Antiderivative Antialiasing ohne Oversampler oder minimalphasig). Reicht das nicht für Neons Aliasing-Ziele, Zahl berichten statt Latenz erhöhen.
4. **Umsortieren:** Die 10 ms Lücke aus Neon 2 (Regel 4) gilt nur beim Umstecken. Ein Modul, das nur aus- oder eingeschaltet wird, blendet allein seinen Anteil.
5. **Bass-Regel:** neue Raum- und Bewegungseffekte wirken oberhalb von `fx_bass_hz`; darunter bleibt es trocken und mono.

## 3. Abweichungen von Neon
| Neon | Hier | Grund |
|---|---|---|
| `reverb_time` bis 20 s, `reverb_pre` bis 120 ms, neue Startwerte für `reverb_time`, `reverb_pre`, `reverb_low` | Bereiche und Startwerte bleiben (0,3–12 s / 0–100 ms / 20–1000 Hz; 2,0 s / 15 ms / 200 Hz) | sonst ändern sich alte Projekte und Presets |
| Hall-Leitung 16384 Proben | 65536 (oder nach Rate und Größe berechnet) | „Wolke“ braucht bei 48 kHz und Größe 1,8 schon 18438 |
| Wolke = Faktor 1,5 mal Größe | bleibt, Größe des Produkts auf 2,7 begrenzen | Speicher |
| Energienormierung der Klangkörper- und Akkord-Moden | Norm-Exponent 0,5 (Körper) und 0,75 (Akkord) plus Pegelhaltung am Eingang (`Level` in `proc.cpp`) | mit Neons Norm wird es +33 bis +45 dB lauter, sobald der gespielte Ton eine Mode trifft; in echter Musik +19 LU |
| Shimmer mit zwei Leseköpfen, Fenster 2048, Intervalle +12/+7/−12 | Oktavstufe mit Phasenverdopplung (`shimmer.h`), nur +12 | siehe Abschnitt 4 |
| Melodie-Echo mit Tonhöhenversatz | echte zusätzliche Stimmen | siehe Abschnitt 5 |
| Echo-Modus 7 „Tonhöhe“ | nicht gebaut, Eintrag reserviert | gleicher Tonhöhenversatz, bis 39 Cent daneben |
| `echo_duck` 0,35 bis 0,45 in den Presets | 4 bis 5 | der Regler ist in dB (0 bis 12) |
| Echodichte 0,90 bei 60 ms als Messziel | ≥ 0,80 bei 60 ms, ≥ 0,90 bei 120 ms | in meinem Nachbau 0,80 bis 0,88 bei 60 ms |
| `rev2_shim_int`, `echo2_pitch` | nicht anlegen | gehören zu den gestrichenen Funktionen, lassen sich später anhängen |
| Spektral, Granular | später, eigener Auftrag | erst muss die Kette stehen |

**Nachgemessen und bestätigt (Hall 2, Prototyp):** Nachhall 2,0 und 8,0 s genau getroffen (alter Hall 1,7 und 6,6 s), Seitensignal bleibt (alter Hall löscht es), Resonanzspitzen 10,6 bis 12 dB (alt 14 bis 16), Rechenlast etwa 1,1 % eines Kerns im Container.

## 4. Shimmer
Oktave über dem **Hallausgang**, zurück in den Halleingang. Fenster 4096, Schritt 512, Phase jedes Bins verdoppeln (z²/|z|), halb so lange Rücktransformation. Verdoppeln ist ganzzahlig, also ist die Oktave exakt und braucht keinen Phasenspeicher. Band 350 bis 5200 Hz. Der Kreis kann nur nach oben (f → 2f) und endet am Tiefpass.

Gemessen im geschlossenen Kreis, 440-Hz-Dauerton: Oktaven (±10 Cent) gegen allen übrigen Klang 44 bis 49 dB. Die alte Oktave brachte in der strengeren Messung (±3 Hz) −0,2 dB, die neue Stufe allein 37 bis 41 dB. 60 s Rauschen: stabil bis Kreisverstärkung 4, klingt danach aus. Last 2,3 % eines Kerns im Container, einschließlich Hall.

- Kreisverstärkung = 1,5 × `rev2_shim`. Louis' zweite Hörprobe ist genau dieser Kreis mit 0,8 (`rev2_shim` ≈ 0,53), Größe 1,25, 6 s. Der Nasspegel steigt dabei um 0,5 dB, bei Vollausschlag um 2 dB: ausgleichen.
- Die 64 ms Verzögerung liegen nur im Shimmer-Weg.
- Die FFT-Arbeit über die 512 Proben verteilen, damit bei kleinen Puffern kein Block die ganze Last trägt.
- Andere Abtastraten: Fenster mitskalieren, Zweierpotenz.

## 5. Melodie-Echo
Das Echo spielt **Noten**, nicht verstimmtes Audio: jede gespielte Note löst vier weitere, leisere Noten desselben Klangs aus. Kein Klicken, Tonhöhe exakt, funktioniert auch mit Akkorden. Logik und gehörte Werte: `melodie_echo.py`.

- Eigener Stimmenvorrat (8, Sparmodus 4), unabhängig von den 16 Stimmen und von Mono/Legato. Echos stehlen nie eine gespielte Stimme.
- Quelle ist jede Note, die die Engine erreicht: Tastatur, Sequenzer, Arpeggiator. Echo-Noten lösen selbst keine Echos aus.
- Jedes der vier Echos hat eigene Seite, eigenen Tiefpass, eigenen Pegel. Etwas weicherer Anschlag (mindestens 8 ms). Hochpass bei 150 Hz.
- `mecho_mode`: Skala (Start), Akkord, Sequenz. Skala nimmt Grundton und Tonleiter des Generators. Leiterfremde Noten: von der nächsten Leiternote darunter rechnen, Abstand behalten.
- `mecho_fb`: ganze Vierergruppe erneut, jeweils mit diesem Faktor leiser, höchstens 4 Durchgänge.
- Einspeisung am Eingang des Platzes, auf dem das Modul steckt: spätere Effekte wirken auf das Echo, frühere nicht.
- Stopp, Sprung und „alle Noten aus“ leeren die Warteschlange. Feste Größe, keine Speicheranforderung.

Gemessen: höchster Hochton-Ausschlag gegen den Gesamtpegel alt −20 dB, neu unter −60 dB (mit der Korrektur aus Abschnitt 1).

## 6. Gehörte Einstellungen (Startwerte für Regler und Presets)
| Effekt | Werte |
|---|---|
| Hall 2 Lead / Klavier / Fläche | `reverb_time` 2,8 / 2,6 / 4,1 s, Größe 1, Bass 1,15×, Höhen 0,55× ab 4,5 kHz, Frühreflexionen 0,4, Bewegung 0,35 rad, Vorverzögerung 15 ms, Hochpass 170 Hz; nass −7 / −5 / −4 LU unter trocken |
| Wolke | Größe 1,5, 8 s, Bass 1×, Höhen 0,7× ab 5 kHz, Frühreflexionen 0,05, Bewegung 0,6 rad, nass −1 LU |
| Klangkörper | Cello → Glocke, 32 Moden, 3,2 s, Ausklang-Drift 1, nass +1 LU, dahinter Hall −12 LU |
| Akkordhall | 3,5 s, Steifheit 0,3, **6** Moden je Note (Neon: 4), Pegel h^−0,6, Abklingen h^−0,45, nass gleich laut wie trocken |
| Band-Echo | Rückkopplung 0,72, Alterung 0,8, nass −3 LU |
| Phaser | 0,22 Hz, Tiefe 0,75, Rückkopplung 0,65, Mitte 900 Hz, 12 Stufen, links/rechts 90° versetzt |
| 3-Band-Druck | Tiefe 0,75, Eingang auf −14 LU gebracht, Trennung 150 Hz / 2,5 kHz; Schwellen und Zeiten in `proc.cpp`, Modus `druck` |

## 7. Alte Presets und der neue Hall
Alle Programme bleiben bitgleich, einzige Ausnahme sind die 24 Werkklang-Presets (neu gerechnete Bibliothek). Weil Louis den neuen Hall dreimal blind vorzog: ein globaler Schalter „Werk-Presets mit Hall 2“, Start **aus**, wirkt nur beim Laden eines Werk-Presets, nie auf gespeicherte Projekte. Beim Umsetzen `reverb_time` **unverändert** übernehmen: gemessen klingen beide Motoren bei gleichem Wert fast gleich lang aus (Regler 2,4 s, Bänder 200 Hz bis 6,4 kHz, alt 2,36 / 2,29 / 2,26 / 2,04 / 1,60 s, Hall 2 2,48 / 2,40 / 2,30 / 2,07 / 1,72 s; Bass 1,15×, Höhen 0,55× ab 4,5 kHz). Den Nasspegel je Preset auf ±0,5 LU angleichen.

## 8. Lizenz und Privates
Kein GPL-Code. Repo ist öffentlich: keine Aufnahmen von Louis und keine daraus berechneten Modelle einchecken.
