# Hybrid-Ausbau: Klangkern, Quellen, Wege, Spiel (Plan, 26.12.2026)

Grundlage ist Louis' Vorschlagsliste „Hybrid-Synth Architektur und Sounddesign“ (26.12.). Jeder Punkt daraus ist gegen den Code von `090fe90` geprüft. Rechenvorlage: `Tools/hybrid_prototyp`. Eine zweite, unabhängige Prüfung hat den Plan am 26.12. gegen den Code gelesen, ihre Funde sind eingearbeitet. **Wo die Liste und dieser Plan sich widersprechen, gilt der Plan.** Die Gründe stehen in Abschnitt 2.

Reihenfolge: zuerst der Auftrag „Fehler und Bedienung“ (steht noch aus), dann Hybrid 1 bis 4, jeweils ein eigener Chat. Zwischen den Aufträgen hört Louis.

| Auftrag | Danach kann Louis |
|---|---|
| **Hybrid 1, Klangkern** (Abschnitt 4) | Akkorde verzerren ohne Matsch, Wellen verbiegen und falten, Vokale, Saiten und „Zaps“ aus dem Filter holen, jede Quelle an ein eigenes Filter schicken |
| **Hybrid 2, Quellen** (5) | Körnerwolken auf der Tastatur spielen, eigene Aufnahmen als Wavetable oder zerschnitten spielen, Wavetables aus Formeln bauen |
| **Hybrid 3, Wege und Effekte** (6) | Effekte nur auf Höhen oder Seiten legen, Geister-Wege neben dem trockenen Kern, dieselben Effekte auf Gesang und Beats (WT Synth FX) |
| **Hybrid 4, Bewegung und Spiel** (7) | Chaos statt LFO, acht Makros, Arp-Muster zeichnen, Klänge nach Taste und Anschlag schichten |

**Hörstand (26.12.):** Louis hat die elf Beispiele der „Hybrid-Hörprobe“ gehört und alle elf mit „geil“ bewertet: Zerre je Note, Falter, Growl, Diffusor, Saiten-Kamm, Vokalfilter, Körner als Quelle, Aufnahme als Wavetable, Chaos statt LFO, Arp-Muster, Geister-Weg. Eine Person, ein Durchgang, nicht blind. Die Werte der Beispiele sind damit die Startwerte. **Ungehört** bleiben alle anderen Einstellungen, die übrigen Verformer und Filterarten, Band, Scheiben, Formeltabellen, Bandwahl und alles im fertigen Plugin.

---

## 1. Was die Liste ist, und was wir daraus machen
Die Liste beschreibt über weite Strecken einen fertigen großen Synth: seine Messkurven, seine Menünamen, seine Konfigurationsdatei. Für uns zerfällt sie in drei Teile:
1. **Funktionen**, die uns fehlen: gebaut wird, was einen neuen Klang oder ein neues Spiel ergibt.
2. **Eigenheiten jenes Synths** (Teil 2.3): werden nicht nachgebaut, unsere Regler sind teils besser.
3. **Klangwissen** (Teile 6 bis 8): wird zu Presets, Startwerten und Prüfregeln.

Namen, Reglerbeschriftungen und Oberfläche des Vorbilds übernehmen wir nicht. Alles bekommt eigene, deutsche, beschreibende Namen.

## 2. Nachgerechnet
**Stimmt:** Faltungsfrequenzen bei 44,1 kHz, Schwebungszeiten (393,5 und 231,4 ms), Mix-Kurve (Summe +1,9 dB bei 50 %, +2,2 dB bei 75 %), 28 Signalwege bei vier Tönen und siebenfachem Unisono.

**Stimmt so nicht, und das ändert den Bau:**
- **Mischtöne im Akkord (6.1).** Die Formel `f1 ± f2` gilt für `tanh` nicht: Eine symmetrische Kennlinie erzeugt nur ungerade Mischtöne. Die genannten Frequenzen (90, 171, 221 Hz) sind `a+b−c`, `a−b+c`, `b+c−a`, nachgerechnet bei −14 dB. Erst mit **Schieflage** (Bias) kommen Differenztöne dazu, im C-Moll-Dreiklang ein Brummen bei 24,8 Hz mit −13 dB (Bias 0,8). Folge: Schieflage gehört in die Zerre je Note und bei Akkorden nie auf die Summe.
- **Gegenprobe im Prototyp** (Säge, Filter, `tanh(6x)`): auf der Summe liegen die drei Mischtöne bei −23 bis −24 dB, je Note unter −80 dB.
- **Reese-Rezept gegen Bassregel.** Blaupause 1 (−34/+23 Cent) löscht sich bei A1 alle 554 ms fast aus, wovor 6.2 warnt. Auflösung: Hochpass hinter den verstimmten Wellen (`vs_hp`, 4.2), Sub gerade daneben. `fund_remove` allein reicht nicht: Es wirkt nur auf Oszillator 1, und Verformer bauen den Grundton neu auf (Biegen auf −3 bis +3 dB gegen den stärksten anderen Teilton, Schief auf +9 dB).
- **Hall-Formel** `2000/(12,5−decay)³` ergibt bei Stellung 10 schon 128 s, bei 12 über 4 Stunden. Unser Regler zeigt echte Sekunden und bleibt.
- **„Zwei Verformer“ sind nicht harmlos.** Mit einfachen Formeln landen bis −17 dB Störanteil neben den Obertönen (C5, Säge). Die Regel in 4.1 bringt das auf −66 dB und mit doppelter Rate auf −82 dB.

## 3. Regeln für alle vier Aufträge
- Alle bestehenden Programme bitgleich bei 48 kHz (Prüfsummen vor der ersten Änderung rechnen, `.wtlib` danebenlegen). Alte Projekte und gespeicherte Vorlagen laden unverändert.
- Neue Parameter nur anhängen, je Auftrag alle in einem Zug in Stufe 1, **immer ganz am Ende der Gesamtliste**. In der Reihenfolge der Tabellen, Start = keine Wirkung. Achtung: Hinter der Schleife über `kFxParams` stehen ab Hybrid 1 weitere Parameter. Wer später noch etwas in `kFxParams` anhängt, verschiebt sie. Hybrid 3 bekommt deshalb eine zweite Tabelle, die ganz am Schluss angelegt wird. Auswahllisten mit der genannten Reserve; freie Einträge klingen wie „Aus“ und werden nicht angeboten. **Keine bestehende Liste verlängern**, auch nicht `filter_mode`, `f2_type`, `sub_wave`, `arp_mode`, `mN_src`: Dafür gibt es neue Parameter daneben.
- Aus heißt aus: kein Rechenweg, kein Bit anders. Neue Wege stehen im `Tick` (`setRoutes`), nicht als Abfrage je Sample.
- **Rechenzeit:** Grundlinie zuerst mit `WTSynthMeasure tempo`. Ohne neue Funktionen höchstens 2 % langsamer. Neue Presets: schwerster Block mit 16 Stimmen höchstens 35 % auf der Windows-CI. Was darüber liegt, bekommt weniger Stimmen, nicht weniger Güte.
- Audio-Thread, Blockgrößen, Abtastraten, Lizenz, öffentliches Repo: wie in `CLAUDE.md`. Alles, was mit `sr` rechnet, gehört in `forgetKept()`.
- Der Würfel verändert weiter nur, was er heute verändert. Neue Quellen und Verformer kommen nur über die Presets hinein, die er als Vorlage nimmt.
- Neue Modulationsziele: Einträge 64 und höher der vorhandenen 128er-Liste. `kNumModTargets` steht im Motor heute auf 64 und muss mitwachsen; `accumulate` darf dadurch nicht teurer werden (nur belegte Ziele anfassen).

---

## 4. Hybrid 1: Klangkern

### 4.1 Zwei Verformer je Oszillator (1 und 2)
`o1_w1`, `o1_w2`, `o2_w1`, `o2_w2` (Auswahl, Liste 32) und je eine Stärke `…a` (0 bis 1, Start 0). Arten:

| Nr. | Name | Formel | Bemerkung |
|---|---|---|---|
| 1 | Biegen zur Mitte | `e(p) = (exp(kp)−1)/(exp(k)−1)` je Halbwelle gespiegelt, k bis 5 | |
| 2 | Biegen zum Rand | dasselbe mit −k | die Potenzformel **nicht** nehmen, sie ist am Rand unendlich steil |
| 3 | Pulsbreite | Welle auf `1−0,95a` gestaucht, dann Halt | |
| 4 | Schief | Knick bei `0,5−0,48a` | |
| 5 | Spiegel | Überblendung zur hin und zurück gelesenen Welle | |
| 6 | Umklappen | Vorzeichenwechsel ab `1−a`, 1/64 Zyklus breit verschliffen | rau, Absicht |
| 7 | Phasentreppe | `2^(8−6,5a)` Stufen, die erste Zehntel-Strecke aus dem Original eingeblendet | rau, Absicht |
| 8 | Sync mit Fenster | Faktor `1+7a`, Lautstärke fällt zum Zyklusende auf null | ohne den Sprung des harten Sync. Geändert nach der Prüfung: Bis Stärke 1/24 schließt nur das Fenster, erst danach steigt der Faktor, ab 1/12 gilt `1+7a` |
| 9 | Umordnen | `p + a·(0,16·sin 2πp + 0,08·sin 4πp)` | |
| 10 | Sinusfalter | `sin(g·x)`, g = 1 bis 9 | Form, nicht Phase |
| 11 | Dreieckfalter | | Form |
| 12 | Röhre | `tanh(g·x + b) − tanh(b)` | Form, leichte Schieflage |
| 13 | Hart | | Form |
| 14 / 15 | Dunkler / Heller | Einpol am Oszillator, folgt der Taste | nach den Formarten |

- **Reihenfolge:** Phasenarten (1 bis 9) vor dem Lesen der Tabelle, Formarten (10 bis 13) direkt danach, dann 14 und 15; innerhalb einer Gruppe Platz 1 vor Platz 2. Nr. 6 und 8 ändern zusätzlich die Lautstärke des gelesenen Werts.
- **Stärke 0 = Original.** Falter und Röhre sind bei kleiner Stärke nicht von selbst neutral (`sin x` ist nicht `x`), deshalb blenden sie von 0 bis 0,1 aus dem Original ein.
- **Regel gegen Störtöne:** Mip-Stufe nach der **steilsten Stelle** der Phasenkurve wählen (`inc · Steigung`), beide Verformer multipliziert, und die doppelte Rate benutzen, die der Motor für seine Extras schon hat. Formarten zusätzlich mit erster Stammfunktion (ADAA).

| Störanteil bis 16 kHz, Säge | C3 | C5 | C7 |
|---|---|---|---|
| Biegen zum Rand, Potenzformel, 1x | −23 dB | −17 | −13 |
| dasselbe mit k = 4 und steilster Stelle, 1x / 2x | −86 / −101 | −66 / −82 | −47 / −62 |
| Schief 0,8, steilste Stelle, 1x / 2x | −49 / −56 | −42 / −49 | −31 / −41 |
| Sinusfalter ×5: roh 1x / 2x + ADAA | −35 / −70 | −29 / −63 | −22 / −54 |

  Ziel im Plugin: höchstens 3 dB schlechter als diese Tabelle (2x). Ausgenommen Nr. 6 und 7.
- PM verschiebt die Phase zuerst, danach kommen die Phasenarten, dann die alte Phasenverzerrung `osc_warp` (unverändert), Lesen, Formarten, Ring. Beim Pulse-Modus von Oszillator 2 (`osc2_table` 0) gelten nur die Formarten.
- Pegel: Formarten auf gleiche Lautheit bei jeder Stärke nachführen (Tabelle je Art, gemessen mit Säge und Sinus, ±1 LU).
- Kosten im Prototyp: zwei Verformer mit doppelter Rate 0,44 % je Stimme und Oszillator, Falter mit ADAA 0,07 %. Zum Vergleich auf derselben Maschine: eine einfache Säge-Stimme heute 0,19 %, eine große Lead-Stimme 1,2 %. Ziel im Plugin mit Bündelung über das Raster: höchstens 0,35 %. Bei Unisono über 3 Stimmen je Oszillator teilen sich die Kopien die Kurve (eine Berechnung je Sample und Kopie bleibt, die Koeffizienten nicht).

### 4.2 Zerre je Note
`vs_type` (Aus, Röhre, Band, Diode, Hart; Liste 16), `vs_amt` 0 bis 1, `vs_bias` 0 bis 1, `vs_pos` (Vor Filter 1, Zwischen den Filtern, Hinter Filter 2; Liste 4, Start Zwischen), `vs_mix` 0 bis 1 (Start 1), `vs_hp` 20 bis 400 Hz (Start 20 = aus): Hochpass 24 dB dahinter, damit der Sub allein den Grundton trägt.
- Im Nebeneinander der Filter (4.4) bedeutet „Zwischen“ dasselbe wie „Hinter Filter 2“: hinter beiden. „Zwischen“ in Reihe trennt die gemeinsame Filterbank in zwei Durchgänge, wie in 4.4.
- **Störtöne** (Säge durch Tiefpass, C5): Röhre mit Faktor 24 nur mit ADAA −42 dB, mit doppelter Rate und ADAA −58 dB; Hart −41 und −56 dB. Deshalb immer beides. Das kostet 15 Samples Laufzeit: Solange die Zerre an ist, laufen alle anderen Anteile derselben Stimme samt Sub dieselben 15 Samples später.
- `pre_sat` bleibt daneben bestehen, ist aber nur eine sanfte Röhre bis Faktor 4 an einer festen Stelle.
- Faktor 1 bis 24, logarithmisch. Lautheit bei Einzelnoten auf ±1 LU halten. Schieflage: Gleichanteil **je Stimme** abziehen, nicht erst auf der Summe.
- Akkorde werden mit Zerre je Note leiser gegen Einzelnoten als mit Zerre auf der Summe (die Summe wirkt nebenbei als Begrenzer: Spitze 0,36 gegen 0,81 bei gleicher Lautheit). Das ist richtig so, der Limiter am Ausgang muss es abfangen. Presets entsprechend einpegeln.
- Prüfung: Dreiklang C3–Es3–G3, Mischtöne `a+b−c` und Verwandte unter −70 dB gegen den lautesten Grundton. Startwerte des Hörbeispiels: Röhre, Faktor 6, zwischen den Filtern.

### 4.3 Neue Filterarten für beide Filter
`f1_ext`, `f2_ext` (Auswahl, Liste 32, 0 = die heutigen Filter) und `f1_var`, `f2_var` (0 bis 1, Start 0,5). Tastenverfolgung gibt es schon (`mod_key_cut`, 2 Oktaven = genau mit der Taste; `f2_key`). Ist eine neue Art gewählt, ersetzt sie die alte an derselben Stelle.

| Nr. | Art | Eckfrequenz | Resonanz | Var |
|---|---|---|---|---|
| 1 / 2 | Kerbe / Glocke | Mitte | Schärfe | Breite |
| 3 / 4 / 5 | Tief-, Hoch-, Bandpass 24 dB | Ecke | Resonanz | Sättigung im Kreis |
| 6 | Wandler | Ecke | Resonanz | Tiefpass, Kerbe, Hochpass stufenlos |
| 7 / 8 | Kamm hell / hohl (Rückkopplung + / −) | Dämpfung im Kreis | Nachklang | Stimmung −24 bis +24 Halbtöne zur Taste |
| 9 | Diffusor | Mitte | Schärfe 0,5 bis 3 | 4 bis 48 Stufen |
| 10 | Vokal | Größe des Mundes, ±12 Halbtöne um 1 kHz | Schärfe | a, e, i, o, u stufenlos |
| 11 | Diode | Ecke | Resonanz bis Selbstschwingung | Antrieb |
| 12 | Phaser-Kette | Mitte | Rückkopplung | 2 bis 12 Stufen |
| 13 | Abtaster | Abtastrate 500 Hz bis volle Rate | Körnung (Stufen) | Zittern |
| 14 | Ring | Trägerfrequenz oder Verhältnis zur Taste | Anteil | Frei / Taste |

- **Kamm:** Die Laufzeit des Tiefpasses und des Gleichspannungsfilters im Kreis von der Kammlänge abziehen (Formel in `hybrid.h`). Dann stimmt er auf 0,1 Cent von A2 bis C6, ohne die Korrektur des Gleichspannungsfilters lag A3 7,6 Cent daneben. Ziel im Plugin: 2 Cent bis C7. Die Formel gilt für einen stehenden Ton. Mit starker Dämpfung klingt er schnell ab, dann dreht der Tiefpass die Phase weniger (bis 26 Cent daneben). Im Plugin rechnet die Kammlänge das Abklingen mit ein. Ohne Gleichspannungsfilter im Kreis sammelt er Brummen. Speicher je Stimme und Kanal fest (8192 Werte bei 48 kHz, bei 96 kHz doppelt), beim Notenstart leeren, ohne in einem Block alles auf einmal zu schreiben (nur den benutzten Teil).
- **Diffusor:** Allpässe zweiter Ordnung, Betrag flach auf 0,1 dB. Wechsel der Stufenzahl überblenden. 28 Stufen kosten 0,23 % je Stimme, deshalb stereo nur, wenn die Stimme stereo ist.
- **Vokal:** `tan` nur auf dem Raster rechnen, sonst teuer (0,44 %).
- **Gezupfte Saite:** Kamm hell, kurze Säge plus Rauschen (20 ms) als Anstoß. Damit die Saite nach dem Anstoß weiterklingt, muss die Lautstärke-Hüllkurve die Saite steuern und eine andere den Anstoß. Im Preset: Env 3 auf Osz-1-Pegel und auf Rauschpegel. Rauschpegel gibt es als Ziel noch nicht, es kommt dazu (86).
- Wechsel der Filterart bei klingender Note: 5 ms überblenden, kein Knacken (heute wird bei `f2_type` hart zurückgesetzt, so lassen).

### 4.4 Wege durch die Filter
- `flt_route`: Reihe (heute), Nebeneinander (Liste 8). `flt_bal` 0 bis 1: Anteil Filter 1 gegen Filter 2 im Nebeneinander, gleiche Leistung.
- Je Quelle ein Ziel: `way_o1`, `way_o2`, `way_o3`, `way_spc`, `way_noise` (Liste 8): Wie bisher, Filter 1, Filter 2, Beide, Direkt (hinter den Filtern), Nur Modulator (nicht hörbar, moduliert weiter). In Reihe heißt „Filter 2“: Filter 1 überspringen.
- „Wie bisher“ ist der Startwert und achtet auf `spc_route` und `noise_post`. Der Sub geht heute schon an beiden Filtern vorbei.
- `VoiceFilterBank` rechnet beide Filter heute fest hintereinander je Spur. Im Nebeneinander sind das zwei Spuren mit je einem Filter: zwei Durchgänge der Bank (sie fasst 32 Spuren, bei 16 Stereostimmen nebeneinander wären es 64). Danach Bits und Tempo der alten Wege beweisen.
- Der Pegelausgleich der Resonanz (`svf_res_comp`) steckt heute in der Lautstärke der ganzen Stimme. Sobald ein Weg an Filter 1 vorbeigeht, muss er an den Ausgang von Filter 1 wandern, sonst wird „Direkt“ mit leiser.

### 4.5 Kleine Ergänzungen
- `sub_ext` (Aus, Dreieck, Weiches Rechteck, Säge, Puls; Liste 8), überschreibt `sub_wave`. Dreieck und weiches Rechteck machen den Sub auf kleinen Boxen hörbar.
- `uni_stack` (Aus, Oktave, Quinte + Oktave, Mitte −12, Mitte −24; Liste 8) für Oszillator 1. Kopien außen bekommen das Intervall, die Lautheit bleibt.
- **Weicher Tabellenwechsel:** `o1_tbl_b` („Aus“, dann die Liste von `wt_table`, dazu 32 Plätze Reserve), `o1_morph` 0 bis 1. Zwei Tabellen gleichzeitig lesen. Weil jede Tabelle ihre eigenen Phasen hat, löschen sich Teiltöne beim einfachen Überblenden aus. B auf die Phasen von A zu drehen genügt nicht: Sieben Tabellen (Falt-, PM- und Pulsreihen) springen selbst zwischen Nachbarbildern um mehr als 60°. Deshalb **beide** Tabellen für diesen Zweck auf einen gemeinsamen festen Phasensatz bauen (wie die Bank „Core“), beide auf 64 Bilder umgerechnet. Nur wenn `o1_tbl_b` nicht „Aus“ ist, sonst liest Oszillator 1 die alte Tabelle. Ziel: kein Teilton 1 bis 16 fällt unterwegs mehr als 1 dB unter die Verbindungslinie.

### 4.6 Parameter in dieser Reihenfolge
`o1_w1, o1_w1a, o1_w2, o1_w2a, o2_w1, o2_w1a, o2_w2, o2_w2a, vs_type, vs_amt, vs_bias, vs_pos, vs_mix, vs_hp, f1_ext, f1_var, f2_ext, f2_var, flt_route, flt_bal, way_o1, way_o2, way_o3, way_spc, way_noise, sub_ext, uni_stack, o1_tbl_b, o1_morph, o_fund` (30, der letzte aus dem Nachtrag 4.8)

Ziele: 64 bis 67 Stärke der vier Verformer, 68 Zerre je Note, 69 Var Filter 1, 70 Var Filter 2, 71 Balance, 72 Tabelle A wird B, 86 Rauschpegel. Die Nummern 73 bis 85 gehören den späteren Aufträgen und bekommen ihre Namen schon jetzt als „(frei …)“.

### 4.7 Presets „Welle 5“ (12)
Vier Bässe, je drei Leads und gezupfte Klänge, zwei Flächen. Pflicht darunter: eine Stab-Taste mit Zerre je Note, ein Reese mit `o_fund` und zwei Verformern (Triolen), ein Diffusor-Bass, eine Saite, ein Vokal-Lead, eine Fläche mit Tabelle A wird B.

Seit dem Nachtrag 4.8 sind die vier Bässe: der Growl wie gehört (mit `vs_hp`), derselbe Growl mit `o_fund` zum Vergleich, der Reese mit `o_fund` und der Diffusor-Bass.

### 4.8 Nachtrag: „Grundton weg“ (`o_fund`)
Aus, Oszillator 1, Oszillator 2, Beide. Liste mit 8 Plätzen, Start Aus.

- **Warum:** `vs_hp` dreht die Phase der Obertöne, zusammen mit dem Sub steigt die Spitze (Säge plus Sub bei A1: 1,04 gegen 0,59 ohne Grundton). `fund_remove` wirkt nur auf Oszillator 1 und vor den Verformern, die den Grundton neu aufbauen.
- **Wie:** hinter den Verformern, vor den Filtern, für jede Unisono-Kopie einzeln. Das Signal wird über einen vollen Zyklus mit Sinus und Kosinus der eigenen Phase multipliziert und gemittelt, das Ergebnis geglättet abgezogen. Bei Sync gilt die Phase der Note.
- **Ziele** (Growl mit Sub, Spitze minus Lautheit): gehaltenes A1 10,6 dB statt 12,5 dB, Basslinie 11,9 dB statt 13,3 dB, Grundton höchstens 1 dB neben dem Sub allein, Aus bitgleich.
- **Wofür was:** `o_fund` für Bässe mit eigenem Sub. `vs_hp` für alles, was die Zerre je Note unten erzeugt.

---

## 5. Hybrid 2: Quellen

### 5.1 Rohklang als gemeinsame Grundlage
Heute speichert das Projekt Aufnahmen nur als Teiltonmodell. Körner, Band und Scheiben brauchen den Klang selbst.
- **Werkklänge:** aus dem Modell in Rohklang rechnen (`renderNatural`, je Zone, 48 kHz mono), im Hintergrund, einmal je Prozess, geteilt zwischen Instanzen (`SoundLibrary` macht das für die Modelle schon so).
- **Eigene Aufnahmen:** ab jetzt zusätzlich das Original, höchstens 10 s, 16 Bit, verlustfrei gepackt wie die Raumaufnahmen, stereo wenn vorhanden. Schalter „Original mitspeichern“ (an). Ältere Aufnahmen im Projekt nehmen das Modell.
- Übergabe an den Motor wie `setSound` (zwei Plätze, warten bis ungelesen).

### 5.2 Vierte Quelle „Körner“
| Kennung | Bereich | Start |
|---|---|---|
| `korn_level` | 0 bis 1 | 0 |
| `korn_mode` | Körner, Band, Scheiben (Liste 8) | Körner |
| `korn_src` | Klang A, Klang B, A und B gemischt (Liste 8) | Klang A |
| `korn_semi` / `korn_fine` | −36 bis +36 / −100 bis +100 ct | 0 |
| `korn_pos` | 0 bis 1 | 0,15 |
| `korn_scan` | −2 bis +2 (1 = Originaltempo), Raste bei 0 | 0,1 |
| `korn_size` | 5 bis 500 ms, log | 190 ms |
| `korn_dens` | 1 bis 200 Hz, log | 26 Hz |
| `korn_sync` | Frei, 1/32 bis 1/4 (wie `gran_sync`, Liste 16) | Frei |
| `korn_spray` | 0 bis 1 (bis 0,5 s) | 0,22 |
| `korn_ptch` | Streuung der Tonhöhe, 0 bis 1 (bis ±50 ct) | 0,05 |
| `korn_oct` | Anteil eine Oktave höher | 0,2 |
| `korn_rev` | Anteil rückwärts | 0,25 |
| `korn_width` | 0 bis 1 | 0,9 |
| `korn_shape` | Fenster von weich bis kantig | 0 |
| `way_korn` | Ziel wie in 4.4 | Filter 1 |
| `band_a` / `band_b` | Anfang und Ende, 0 bis 1 | 0 / 1 |
| `band_loop` | Aus, Vorwärts, Hin und her, Schwanz (Liste 8) | Aus |
| `band_xf` | Übergang 1 bis 128 ms, log | 10 ms |
| `sch_n` | Anschläge, 4, 8, 16, 32 (Liste 16) | Anschläge |

- Startwerte aus dem Hörbeispiel. Lautstärke je Korn beim Start festlegen, nie nach der Zahl der gerade klingenden Körner (dieselbe Falle wie im Effekt „Körner“). Das erste Korn beginnt mit der Note, nicht erst nach einer Wartezeit.
- Zone nach Tonhöhe wählen, bei jedem Korn neu. Kein Korn liest über das Ende hinaus.
- **Grenzen:** 32 Körner je Stimme, 256 im ganzen Motor. Ist das Maß voll, fällt das neue Korn weg, nie ein klingendes. Kosten im Prototyp: 0,28 % je Stimme bei 5 gleichzeitigen, 1,2 % bei 38.
- **Band:** die Aufnahme spielt einfach ab, Tempo und Tonhöhe gekoppelt, mit Anfang, Ende, Schleife (Übergang 1 bis 128 ms gleich laut) und „Schwanz“: läuft bis zum Ende, kehrt um und klingt aus.
- **Scheiben:** Anschläge finden (Energieanstieg in drei Bändern) oder gleich lang teilen (4, 8, 16, 32). Ab C2 liegt auf jeder Taste eine Scheibe, sie spielt in Originalhöhe. Knopf „Als Melodie“: erzeugt die passende Notenfolge und lässt sich wie der MIDI-Export nach FL ziehen. Schnittmarken im Bild verschiebbar, höchstens 64, gespeichert im Zustand neben der Aufnahme.
- Klingt neben dem Teiltonmotor, ersetzt ihn nicht.
- Ziele: 73 Pegel, 74 Tonhöhe, 75 Position, 76 Größe, 77 Dichte, 78 Streuung.

### 5.3 Eigene Wavetables
`o1_own`, `o2_own`, `o3_own` (Aus, Eigene 1 bis 4; Liste 16): „Aus“ nimmt die Liste wie heute. Im Projekt gespeichert als Teiltonpegel (64 Bilder × bis 512 Teiltöne, ein Byte) plus Phasen, nicht als Wellenform.

Drei Wege hinein, eine Seite „Tabelle“:
1. **Aus einem Klang** (Werkklang oder Aufnahme): Tonhöhe mit `trackPitch`, 64 Stellen über die Dauer, Pegel jedes Teiltons über sechs Perioden. **Alle 64 Bilder bekommen dieselben Phasen**, sonst löscht das Überblenden Teiltöne aus. Stille vorn und hinten abschneiden. Findet die Tonhöhensuche nichts Sicheres (unter 0,5): Hinweis zeigen, trotzdem versuchen. Saxofon und Didgeridoo im Prototyp mit Sicherheit 0,98 und 0,99.
2. **Aus einer Formel:** Louis' Thema. Feld für `f(x, z)`, x = 0 bis 1 im Zyklus, z = 0 bis 1 über die 64 Bilder. Erlaubt: `+ − * / ^ ( )`, `sin cos tanh exp log abs sign min max floor frac`, `pi`, `e`. Eigener kleiner Zerleger, kein Fremdcode. Unendlich und „keine Zahl“ werden 0, Gleichanteil weg, Pegel angeglichen. Zwölf Beispiele zum Antippen, darunter `sin(2*pi*x + 6*z*sin(2*pi*3*x))` und eine Ziffernfolge von π als Teiltonpegel. Fehler im Feld zeigen, die alte Tabelle klingt weiter.
3. **Von Hand:** 64 Balken für die Teiltöne 1 bis 64, bis zu 8 Stützbilder, dazwischen rechnet das Plugin. Start aus jeder vorhandenen Tabelle. Knöpfe „Grundton weg“, „Nur ungerade“, „Heller/Dunkler“.

„Einfrieren“: den heutigen Klang (Oszillatoren mit Verformern, ohne Filter und Effekte) als eigene Tabelle ablegen.

### 5.4 Reihenfolge, Presets
Parameter: Tabelle aus 5.2 in dieser Reihenfolge, dann `o1_own, o2_own, o3_own` (25). „Welle 6“, 12 Presets: vier Körnerflächen, zwei Körner-Arps im Takt, vier mit Tabellen aus Werkklängen, zwei mit Formeltabellen. Presets nutzen nur Werkklänge.

---

### 5.5 Nachträge zu Hybrid 2 (27.12.2026, gelten vor 5.1 bis 5.4)
1. **Rohklang sauber lesen.** Vier Stützstellen reichen nicht: Bei 48 kHz und 4 Halbtönen höher liegt der Störabstand für einen 9-kHz-Ton bei 32 dB, für 12 kHz bei 23 dB. Deshalb doppelte Rate, acht Stützstellen (gefensterter Sinc, Tabelle), für hohes Spielen je Oktave eine Fassung ohne die Anteile, die sich falten würden. Ziel: 60 dB bis 12 kHz bei −12 bis +12 Halbtönen. Gemessene Wahl in `docs/Messung-Hybrid-2.md`.
2. **Formeln in der üblichen Schreibweise**, damit fremde Formeln passen (ersetzt `f(x, z)` aus 5.3):
   - Welle: `x` −1 bis 1, `w` 0 bis 1 im Zyklus, `y` 0 bis 1 und `z` −1 bis 1 über die 64 Bilder.
   - Teiltöne: Kommt `q` vor (Nummer des Teiltons, 1 bis 512), beschreibt die Formel Pegel statt Welle.
   - Dazu `? :`, Vergleiche, `%`, `tan asin acos atan sinh cosh ln log2 log10 sqrt rint`, `rand` mit festem Startwert.
   - Nicht: Phasenformeln, Sprachausgabe.
3. **Null durch null am ersten Bild:** Ist ein ganzes Bild ungültig, wird es mit y und z knapp daneben neu gerechnet. Drei Formeln sind Test und Beispiel zugleich: `atan(y*sin(2*pi*w)/(1 - y*cos(2*pi*w)))/(2*y)`, `q <= rint(y*64 + 1) ? 1/q : 0`, `(q % 2 == 1) ? (1/q)*(1 - y) : (1/q)*y`.
4. **Grundton einer Aufnahme:** messen. Steht im Dateinamen eine Note (auch mit # oder b), entscheidet sie nur bei unsicherer Messung und nur über den Tonnamen. Die Oktavzahl zählt jedes Programm anders.

Beim Bau entschieden:
- **Fünfter Tabellenplatz „Aus dem Preset“:** Die Liste von `o1_own` bis `o3_own` hat hinter „Eigene 1 bis 4“ einen Eintrag für die Tabelle, die ein Preset mitbringt. So überschreibt ein Presetwechsel nie eine Tabelle von Louis.
- **Klang mit mehreren Höhen als Tabelle:** genommen wird die mittlere.
- **Scheiben** spielen immer in Originalhöhe, die Taste wählt nur die Scheibe (ab MIDI 36). Wie FL diese Taste nennt, ist ungeprüft.
- **`korn_pos`** gilt nur für Körner. Ziel 75 verschiebt beim Band den Anfang.
- **Einfrieren** nimmt nur Teiltöne, die auf Vielfache des Grundtons fallen. Ein Oszillator, der eine Quinte höher klingt, fehlt danach.

---

## 6. Hybrid 3: Wege und Effekte

### 6.1 Drei Wege statt einer Kette
- Vier Plätze mehr: `fx_slot6` bis `fx_slot9` (gleiche Liste, Start Aus), `fx_on6` bis `fx_on9`.
- `fx_way0` bis `fx_way9`: Haupt, Weg A, Weg B (Liste 8, Start Haupt).
- `fx_band0` bis `fx_band9`: Alles, Nur Höhen, Nur Tiefen, Nur Mitte, Nur Seiten (Liste 8, Start Alles). `fx_split` 60 bis 6000 Hz, log, Start 200: Trennfrequenz dafür. **Das ersetzt die Splitter-Module der Liste** und ist einfacher: Der Platz selbst weiß, worauf er wirkt.
  Nur Höhen / Nur Tiefen: Weiche (LR4) am Platz, Modul auf den einen Teil, danach addieren. Tief + Hoch ist schon flach, **kein** zusätzlicher Allpass. Nur Mitte / Nur Seiten meint Mitte und Seite des Stereobilds: Hier wird zuerst bei `fx_bass_hz` geteilt, der Bass geht bei beiden vorbei, das Modul bekommt nur M oder S des Rests.
  **Falle:** Viele Module teilen innen selbst bei `fx_bass_hz` und drehen damit die Phase. Außen geteilt löscht sich der Klang dann aus (gerechnet −9,9 dB bei 182 Hz mit den Startwerten). Deshalb wird die innere Teilung bei jeder Bandwahl außer „Alles“ umgangen. Bei der Verzerrung läuft der unberührte Teil dieselben 38 Samples später.
  Prüfung: jedes Modul mit Anteil knapp über 0 (bei 0 läuft es gar nicht) ist in jedem Band flach auf 0,3 dB.
- `way_a`, `way_b` 0 bis 1 (Start 1): Pegel zurück in den Hauptweg, vor Lautstärke und Limiter. `way_a_hp`, `way_b_hp` 20 bis 1000 Hz (Start 150): Hochpass am Anfang des Wegs. Ohne ihn ließe zum Beispiel der Frequenzschieber den Bass trocken durch und verdoppelte ihn.
- Zuspielung je Quelle, 0 bis 1, Start 0: `sa_o1, sa_o2, sa_o3, sa_spc, sa_korn, sa_noise, sa_sum` und dasselbe mit `sb_`. Einzelne Quellen gehen **nach** der Lautstärke-Hüllkurve und **vor** den Filtern ab, `sum` ist die fertige Stimme hinter den Filtern. Der Motor braucht dafür zwei zusätzliche Stereopuffer, nur wenn benutzt. Jede Zuspielung bekommt den Gleichspannungsfilter der Stimmsumme; der alte Motor-Antrieb und `side_mono_hz` wirken nur auf den Hauptweg.
- Ein Modul gibt es weiter nur einmal. Bei Zerre und EQ gibt es eine zweite, eigene Ausgabe (6.2).
- Jeder Weg bekommt am Anfang dieselbe Verzögerung von 38 Samples wie heute die Kette ohne Verzerrung. Gemeldete Latenz bleibt 38. Der alte Send (`fx_send_*`) bleibt daneben unverändert; „Hinter Platz 3“ meint den Hauptweg nach den ersten drei Plätzen, auch wenn dort Module anderer Wege stehen.
- **Was „nass“ auf Weg A und B heißt:** Echo (alle Arten), Hall (immer Hall 2, wie beim Send), Eigener Raum, Spektral, Körner, Klangkörper und Akkordhall geben nur den Effekt aus (`wetOnly`, gibt es dort schon). Alle anderen Module behalten ihren eigenen Anteilregler. Melodie-Echo gibt es nur im Hauptweg.
- `FxRouting`, Vorlagen, Umstecken und Rückgängig rechnen heute mit 6 Plätzen; alte Vorlagen und Projekte lassen die neuen Plätze leer.

### 6.2 Neue Module (Liste hat 32 Plätze, 22 belegt)
| Nr. | Modul | Regler |
|---|---|---|
| 22 | Filter | Arten aus 4.3, Ecke, Resonanz, Var, Antrieb, Anteil. Ein Filter für alles spart gegen 16 Stimmenfilter Rechenzeit |
| 23 | Werkzeug | Hochpass, Tiefpass, Mono unter (0 bis 400 Hz), Breite 0 bis 200 %, Lage, Vorzeichen je Seite, Pegel ±24 dB |
| 24 | Zerre 2 | alle Arten der Zerre je Note, Hochpass davor (Start 150 Hz), Schieflage, Pegel. Nur ADAA ohne doppelte Rate, damit der Weg nicht gegen den Hauptweg verrutscht: halbes Sample Verzug beim trockenen Anteil ausgleichen, Höhenverlust (−2 dB bei 10 kHz) mit festem Regal zurückholen |
| 25 | EQ 2 | wie EQ |

`drive_ext` bekommt aus seiner Reserve: Sinusfalter, Gleichrichter, Nulldurchgang, Eigene Kennlinie (gezeichnet mit Kurve 2 aus „Bewegung“). Phaser-Stufen über 12 und ein drittes Echo bringt der Plan nicht, das deckt der Bestand ab.

Ziele: 79 Filter-Ecke, 80 Filter-Var, 81 Weg A, 82 Weg B, 83 Zerre 2, 84 Trennfrequenz.

### 6.3 WT Synth FX
Zweites Plugin aus demselben Code: nur die Effektseite, Ton kommt von der FL-Spur. Damit laufen Körner, Spektral, Eigener Raum und Klangkörper auf Gesang und Beats.
- Eigene Kennung `Wts2`, Name „WT Synth FX“, VST3-Kategorie Fx, mono und stereo hinein. Kennung und Name des Synths bleiben.
- Prozessor: nur `kFxParams` und die klassischen Effektregler, dieselben Kennungen, damit Effekt-Vorlagen in beide passen. Keine Stimmen, kein Generator.
- Notenabhängiges: `starts` für „Jeder Anschlag“ aus einem Anschlagsucher am Eingang; Akkordhall nimmt Noten über MIDI, sonst `gen_root` und `gen_scale` als feste Tonart (zwei eigene Regler). Melodie-Echo wird nicht angeboten.
- Eigener Host-Test und eigener pluginval-Lauf. Beide Plugins liegen im selben Download, die Klangdatei nur einmal.
- Synth und FX sind zwei Dateien mit je eigenem Speicher: Sie lesen dieselbe Klangdatei, halten die Klänge aber getrennt. Beim Speichern von Lieblingen dürfen sie sich nichts überschreiben.

### 6.4 Reihenfolge, Vorlagen
Parameter: `fx_slot6…9, fx_on6…9, fx_way0…9, fx_band0…9, fx_split, way_a, way_b, way_a_hp, way_b_hp, sa_* (7), sb_* (7)`, dann die Regler der Module 22 bis 25 (Kennungen `ffx_*, util_*, zr2_*, eqb_*`; Bereiche wie die vorhandenen Module, Anteil 0 oder neutral). 16 Vorlagen, die ohne Wege nicht gingen, darunter „Geister-Weg“ (Startwerte des Hörbeispiels: Frequenzschieber 7 Hz gegenläufig, Ping-Pong 3/16 mit Rückkopplung 0,45, Hall 3,2 s, zusammen 5 dB unter dem Kern), „Hall nur auf den Seiten“, „Zerre nur oben“, „Rauschfahne“. Dazu Presets „Welle 7“ (siehe 6.6).

### 6.5 Vier Ergänzungen von Louis (27.12., alle ungehört)
Gelten zusätzlich zu 6.1 bis 6.4. „Gerechnet“ heißt: außerhalb des Synths simuliert, noch nicht am fertigen Synth gemessen.

**A. Oszillator bewegt das Filter.** `f1_fm` 0 bis 1 (Start 0) bewegt die Ecke von Filter 1 je Stimme und je Sample um bis zu ±3 Oktaven, exponentiell. `f1_fm_src`: Eigener Sinus, Oszillator 1, 2, 3 (Liste 8, Start Eigener Sinus). `f1_fm_ratio` 0,25 bis 8, log, Start 1: Verhältnis des eigenen Sinus zur Note, rastet an ganzen Zahlen ein. Ziel 87 der Matrix für die Tiefe.
- Die Quelle wird vor ihrem Pegelregler abgegriffen und angeglichen, damit nur `f1_fm` die Tiefe bestimmt.
- Nur Tiefpass, Hochpass und Bandpass von Filter 1, bei den übrigen Arten ist der Regler grau.
- Störtöne (gerechnet mit `Svf`): Sinus bei C5 und 3 Oktaven −95 dB, bei C6 nur −34 dB, mit einer Säge als Quelle bei C5 schon −39 dB; mit doppelter Rate −110 dB und besser. Also doppelte Rate, solange die Funktion an ist, Laufzeit ausgleichen wie bei der Zerre je Note. Ziel: −70 dB bis C6 bei voller Tiefe.
- `VoiceFilterBank` rechnet mit festen Werten je Abschnitt: Stimmen mit dieser Funktion gehen einen eigenen Weg, der alte bleibt unberührt.

**B. Zerre je Note, neue Art „Oktave“** (Gleichrichter) aus der Reserve von `vs_type`.
- Ein nackter Gleichrichter reicht nicht (bei einer Säge bleibt der Grundton 43 dB lauter als die Oktave). Davor läuft ein Tiefpass mit 24 dB, Ecke gleich Notenfrequenz. Danach liegt der Grundton gerechnet 27 dB unter der Oktave, beim Puls 18 dB.
- Ziel: Säge, Rechteck, Puls und Dreieck von A1 bis C6, Grundton mindestens 15 dB unter der Oktave. Moll-Dreiklang: Mischtöne höchstens −70 dB.
- `vs_amt` macht die Oktave rauer (Sättigung danach), `vs_mix` mischt das Original dazu, `vs_bias` führt zur Halbwelle. Gleichanteil entfernen. Eigene gemessene Pegelzeile.

**C. Verstimmung folgt der Tonhöhe.** `uni_low` „Unten schmaler“ 0 bis 1 (Start 0), Unisono von Oszillator 1 und 2: Verstimmung mal 2^((Note − 60) / 12 · `uni_low`), nur unterhalb von Note 60, stetig beim Gleiten. Bei 1 werden aus 20 Cent bei A1 4,2 Cent, die erste Auslöschung kommt nach 1,9 statt 0,4 Sekunden. Bei 0 bleibt der alte Weg mit gemeinsamen Werten. Die feste Stimmung zwischen den Oszillatoren bleibt unberührt.

**D. Mono-Knopf** in der Kopfzeile: schaltet den Ausgang hinter dem Limiter auf (L + R) / 2. Daneben ständig der Pegelverlust in Mono (Leistung der Mitte gegen den Mittelwert aus L und R, etwa 1 s geglättet), ab −3 dB gelb, ab −6 dB rot, bei Stille leer. Kein Parameter, nicht im Projekt, nach dem Laden aus, beim Export wirkungslos (`isNonRealtime`), ohne Knacken. Auch in WT Synth FX. Einmal alle Presets messen und die mit mehr als 6 dB Verlust auflisten, nichts ändern.

### 6.6 Neu gegenüber dem Plan (gilt vor 6.1 bis 6.4)
1. **Der Sub muss mitdrehen.** Die Weiche der Bandwahl dreht im Hauptweg die Phase, der saubere Sub geht daran vorbei. Gerechnet fehlen bei 200 Hz Trennung in der Summe 3,5 dB bei 110 Hz, bei 120 Hz Trennung 18 dB. Der Sub läuft deshalb durch dieselben Allpässe wie der Hauptweg, nur bei aktiver Bandwahl, sonst bitgleich. Test: Sub plus gleicher Ton im Hauptweg, E1 bis A2, höchstens 0,5 dB Unterschied zwischen Bandwahl an und aus.
2. **Schieflage auf Akkorden.** Bei Zerre 2 erzeugt sie neue tiefe Töne (C-Moll: 24,8 Hz bei etwa −13 dB), die der Hochpass davor nicht verhindert. Bei Schieflage über 0 liegt derselbe Hochpass auch hinter der Zerre.
3. **Rumble.** „Nur Tiefen“ liefert mit Hall 2 auf einem Weg wirklich tiefen Hall: ohne innere Basstrennung, `reverb_low` bis 20 Hz. Unter „Mono unter“ im Werkzeug bleibt er mono.

Zusätzliche Parameter nach denen aus 6.4: `f1_fm, f1_fm_src, f1_fm_ratio, uni_low`. Presets: zwölf „Welle 7“ statt acht, darunter der Geister-Weg, zwei Kicks mit Rumble, zwei Growls mit bewegtem Filter, ein Lead mit „Oktave“, ein breiter Bass mit „Unten schmaler“. Gehört und für gut befunden ist bisher nur der Geister-Weg (als Prototyp).

---

## 7. Hybrid 4: Bewegung und Spiel

### 7.1 Mehr Verbindungen, mehr Quellen
- Verbindungen 17 bis 24 (`m17_*` bis `m24_*`) mit neuer Quellenliste (Liste 64) für Quelle und „über“, dazu `mN_crv` −1 bis +1 (Biegung wie `CurveShape::bendOf`). Die alten 16 behalten ihre Liste ohne Reserve. Die Oberfläche zeigt eine gemeinsame Liste: Wählt Louis in einem alten Platz eine neue Quelle, wandert die Verbindung in einen freien neuen Platz, mit Hinweis.
- Neue Quellen ab 18: Chaos 1 X, Chaos 1 Y, Chaos 2 X, Chaos 2 Y, LFO 4, 5, 6, Makro 3 bis 8, Wechsel (0/1 mit jeder Note), Würfel je Verbindung (jede Verbindung ein eigener Wert je Anschlag), Stimme Nr., Aktive Stimmen (0 bis 1), Klangkarte.
- **Drei Stellen im Motor sind dafür zu eng:** Die Maske der benutzten Quellen hat 32 Bit (`1u << s`), das reicht nur bis Quelle 31. `viaScale` hält alles ab Quelle 15 für zweiseitig, ein Makro auf 0 ergäbe als „über“ dann 50 %; Polarität deshalb je Quelle in eine Tabelle. Und „Würfel je Verbindung“ braucht die Platznummer, die `srcValue` heute nicht kennt.
- **Chaos:** `cha1_type` (Lorenz, Rössler; Liste 8), `cha1_rate` 0,02 bis 20 Hz, `cha1_voice` (gemeinsam / je Note), dasselbe für 2. Feste kleine Rechenschritte (`hybrid.h`), Schrittzahl je Raster gedeckelt, Startpunkt aus dem Notenzähler, damit der Export gleich klingt. Werte auf etwa ±1 begrenzt.
- LFO 4 bis 6 wie LFO 3 (Form, Tempo, Takt, Art, Phase, Einblenden). Bis 1000 Hz wie in der Liste gehen sie nicht: Das Raster hat 3 kHz, darüber wird es Treppe. Tonfrequente Modulation übernehmen PM, Ring und Verformer.
- `macro3` bis `macro8`. Grit und Motion bleiben Makro 1 und 2. Jedes Makro bekommt einen Namen im Zustand.

### 7.2 Klangkarten und Hüllkurven
- `karten` 0 bis 1: acht feste kleine Abweichungen (Stimmung ±4 ct, Lage, Ecke, Zeiten), Stimme k nimmt Karte k mod 8. Anders als `voice_var`, das je Note neu würfelt: Derselbe Platz klingt immer gleich.
- Ziel 85: Abklingzeit der Filter-Hüllkurve (±2 Oktaven), damit harte Töne kürzer und weiche länger klingen.
- `env_rate` 0,25 bis 4 für alle Hüllkurven, `env_tempo` (Schalter: Zeiten folgen dem Tempo, bezogen auf 120 BPM), `amp_hold` und `flt_hold` 0 bis 2 s, `flt_leg` (Filter-Hüllkurve startet auch bei Legato neu).

### 7.3 Arp-Muster
- `arp_pat` (Aus = heutige fünf Arten; 24 Werkmuster, 4 eigene; Liste 64), `arp_plen` 1 bis 32 (0 = Länge des Musters), `arp_prob` 0 bis 1 (Grundwahrscheinlichkeit, Start 1).
- Ein Schritt: an/aus, Akkordton (1 bis 8, höher faltet eine Oktave hinauf), Oktave ±2, Anschlag, Länge (bis Bindung), Wirbel 1 bis 4, Wahrscheinlichkeit, Akkord statt Einzelton mit Anschlagsrichtung (auf, ab; 0 bis 60 ms). Werkmuster als Tabelle im Code, eigene im Zustand (`Extra/Arp`), 4 Plätze.
- Auf der Arp-Seite zeichnen: Zeilen wie im Schritte-Editor. „Vorschlagen“ mit den vorhandenen Zahlenfolgen (Euklid, Fibonacci, Collatz, π).
- Wahrscheinlichkeit hängt an der Liedposition, nicht am Zufall des Augenblicks: Der Export klingt wie das Vorhören.
- Startwerte des Hörbeispiels: Länge 14 gegen den Takt, Wirbel auf Schritt 7 (zwei) und 13 (drei).
- **Melodie-Plätze:** 8 Einstellungen des Generators merken, `gen_mem` (Aus, 1 bis 8; Liste 16) mit Wechsel am Taktanfang, automatisierbar. Das ist unser Ersatz für den Clip-Sequenzer der Liste: Die Klaviatur-Rolle hat FL, und Melodien lassen sich schon hinüberziehen.

### 7.4 Zonen, Stimmung, Stimmen
- Je Quelle (Osz 1, 2, 3, Aufnahme, Körner, Sub) Tasten von/bis und Anschlag von/bis: `z_<quelle>_kl, _kh, _vl, _vh` (0 bis 127). Beide Bedingungen gelten zugleich, an den Anschlaggrenzen 8 Stufen weicher Übergang. Ein Oszillator außerhalb seiner Zone moduliert weiter.
- `tuning` (Gleichstufig, Rein Dur, Rein Moll, Pythagoreisch, Mitteltönig, Eigene; Liste 32) und `tuning_root`. Eigene lädt `.scl`. Gilt für Stimmen, Kamm und Melodie-Echo.
- `poly_max` 1 bis 16 und `steal` (Wie bisher, Älteste, Tiefste, Höchste; Liste 8). „Wie bisher“: die leiseste ausklingende, sonst die älteste gehaltene. „Gleiche Note nur einmal“ gilt heute schon immer.

### 7.5 Presets
„Welle 8“, 12 Stück: vier Arps mit Muster, vier Flächen mit Chaos, vier geschichtete Klänge mit Zonen.

### 7.6 Ergänzungen von Louis (28.12., alle ungehört)
Sie gelten vor 7.1 bis 7.5.
1. **Chaos:** Das Tempo zählt Umläufe je Sekunde. Gemessen: Rössler braucht 6,0 Zeiteinheiten je Umlauf, Lorenz 0,96 (mit 1,5 liefe Lorenz 1,56-mal zu schnell). Schritte mit RK4, höchstens 0,01 Zeiteinheiten. Auf ±1: Lorenz x/19,5 und y/26,5, Rössler (x − 1,16)/10,5 und (y + 1,48)/9,5. Chaos verstärkt Rundung: Prüfsummen nicht zwischen Windows und Linux vergleichen. Auf einem System ist zweimal exportiert zweimal gleich, bei jeder Blockgröße.
2. **Formel als Bewegung:** Die Formliste von LFO 4 bis 6 bekommt „Eigene 1 bis 4“ (Liste 32). Der LFO liest die eigene Tabelle aus Hybrid 2, je Umlauf ein Bild, nach 64 Umläufen von vorn. Im Takt hängt das Bild an der Liedposition.
3. **Gezeichneter Weg:** eine Linie im Quadrat (bis 16 Punkte, gerade oder gebogen, offen oder geschlossen), die ein Punkt gleichmäßig abfährt. Tempo, Takt und Neustart wie LFO 3. Quellen Weg X und Weg Y. Bogenlänge im Hintergrund tabelliert, im Audio-Thread nur gelesen. Werkformen: Kreis, Acht, Dreieck, Stern, Spirale, Zickzack.
4. **Kurvenpunkte bewegen:** je Kurve (1 und 2) ein Punkt. Ziele 88 bis 91: Kurve 1 Punkt X und Y, Kurve 2 Punkt X und Y. Läuft ein Punkt über seinen Nachbarn, verschmelzen beide in der Mitte (vorwärts Maximum, rückwärts Minimum, Mittelwert). Ohne Kreuzung bleibt die Kurve genau, wie sie ist.
5. **Kennlinie je Verbindung:** `mN_map` für 17 bis 24 neben `mN_crv` (Aus, Kurve 1, Kurve 2, Treppe 3, 4, 8, Schwelle, Umgekehrt; Liste 16).
6. **Hüllkurven:** dazu `amp_rel_crv` und `flt_rel_crv` −1 bis 1 (0 = heutige Form).
7. **Arp:** `arp_pmode` (Schritt wird still, Muster wartet; Liste 4) und `arp_shift` 1 bis 24 Halbtöne (Start 12), der Abstand zwischen den Durchgängen von `arp_oct`.
8. **Spielen in der Tonleiter:** `play_scale`. Jede gespielte Note geht auf den nächsten Ton von `gen_root` und `gen_scale`, bei Gleichstand nach unten. Ein Note-Aus beendet genau die Stimme, die sein Note-An gestartet hat. Fallen zwei Tasten auf denselben Ton, hört er erst mit der letzten auf.
9. **Beugen nach unten:** `bend_dn` (Wie hoch, 1 bis 24 Halbtöne). `bend_range` bleibt.
10. **„Aktive Stimmen“** leicht negativ auf die Lautstärke in den Flächen-Presets, damit dichte Akkorde nicht lauter werden.

Nicht gebaut: MPE (FL nimmt es nicht auf) und eine tonfrequente Matrix.
Gehört und „geil“ (Prototyp): Lorenz je Note mit Tempo 0,9 und das Arp-Muster P.

---

## 8. Oberfläche
- Bestehende Seitennummern bleiben, neue hinten anhängen. Zehn Reiter in einer Zeile sind voll: Zwei Zeilen. Oben fünf Gruppen (**Quellen, Filter, Bewegung, Effekte, Spiel**), darunter die Reiter der Gruppe. Umbau einmal in Hybrid 1, danach kommen nur Reiter dazu.
- Verformer: Das Wellenbild zeigt die verformte Welle live. Ohne dieses Bild sind zwei Verformer Raten.
- Filterbild: Jede neue Art zeigt ihre eigene Kurve; Diffusor zeigt Laufzeit statt Pegel.
- Regler einer Funktion, die aus ist, treten zurück, statt zu verschwinden.
- Stil wie bisher: Bleistift, Meer, Kiesel. Kein Skin-System.

## 9. Gesamte Liste, Punkt für Punkt
Zeichen: ✔ vorhanden, ◐ teilweise, ＋ kommt, ✖ nicht, mit Grund.

| Liste | Stand | Heute oder Auftrag |
|---|---|---|
| 1.1 Reines 64 Bit, VST3 | ✔ | JUCE, Windows und Linux in der CI |
| 1.1 Mac, ARM, weitere Formate | ✖ | Louis arbeitet unter Windows in FL; kein Testgerät. CLAP brächte in FL nichts Hörbares |
| 1.1 Effekt-Version | ＋ | Hybrid 3 |
| 1.1 Alte Presets klangtreu | ✔ | Prüfsummen, Archiv |
| 1.2 Gepacktes Presetformat, eigene Klänge im Projekt | ✔ | zlib + Base64, bis 4 Aufnahmen und Raumaufnahmen |
| 1.2 Skin-System | ✖ | die gezeichnete Oberfläche ist die Signatur |
| 1.2 Slicing-Fenster | ＋ | Hybrid 2, im selben Fenster |
| 1.2 Multisample-Befehle (SFZ) | ✖ | bis 4 Aufnahmen in verschiedenen Höhen gehen schon; Instrumentenpakete spielt FL besser |
| 1.2 Legato nach Anschlag, Haltepedal-Option, „In Matrix zeigen“ | ◐ | Legato und Haltepedal vorhanden; Regler zeigen ihre Verbindung schon direkt an. Legato nach Anschlag: nein |
| 1.2 MPE-Slides | ✖ | FL gibt kein MPE aus. Ungeprüft, Stand der eigenen Recherche vom 15.12. |
| 1.2 Fünf Ansichten | ＋ | Abschnitt 8 |
| 1.2 Acht Makros sichtbar | ＋ | heute 2, Hybrid 4 |
| 1.3 Stimmen, Wege, None als Modulator | ◐ | Wege je Quelle in Hybrid 1 |
| 1.3 Transponieren und Skala am Eingang | ✖ | macht FL in der Klaviatur-Rolle; der Generator bleibt ohnehin in der Skala |
| 1.3 Drei Busse, Direct Out | ◐ | heute 6 Plätze + 1 Send; Hybrid 3 |
| 1.4 Grenze Stimme / Summe | ◐ | `pre_sat`, Filter-2-Antrieb je Stimme vorhanden; volle Zerre je Note in Hybrid 1, Filter als Effekt in Hybrid 3 |
| 2.1 Bandbegrenzte Tabellen | ✔ | 2048 Werte, 19 Mip-Stufen mit weicher Überblendung (feiner als die Liste), bis 64 Bilder |
| 2.1 256 Bilder | ✖ | mit Überblendung hört man ab etwa 64 keinen Gewinn, Speicher und Ladezeit vervierfachen sich. Annahme, nicht gehört |
| 2.1 Aliasing bei Verformern | ＋ | Regel in 4.1 |
| 2.2 Good / High / Ultra, „Render High“ | ✖ | Doppelte Rate, vierfache beim Falter und ADAA laufen schon immer dort, wo sie nötig sind. Ein anderer Klang im Export als beim Hören wäre schlechter |
| 2.2 Zwei Threads, keine internen | ✔ | nur Laden und Messen laufen im Hintergrund |
| 2.2 OpenGL abschalten | ✖ | das Plugin benutzt kein OpenGL |
| 2.3 Kennlinien 1 bis 8 | ✖ | Eigenheiten des Vorbilds. Unsere Pegel sind je Preset gemessen und angeglichen |
| 3.1 Drei Oszillatoren frei stimmbar | ◐ | Halbtöne und Cent. Verhältnisse: `osc2_semi` und `osc3_semi` mit +12/+19/+24 treffen 2, 3, 4 auf 2 ct genau |
| 3.1 Tastenverfolgung abschalten | ＋ | nur für Körner, Band und Scheiben sinnvoll: Scheiben spielen in Originalhöhe |
| 3.2 Fünf Engines | ◐ | Wavetable, Teiltonmodell (= Spectral); Körner, Band, Scheiben in Hybrid 2 |
| 3.3 Weiche Zwischenbilder | ✔ | überall |
| 3.3 Spektrales Morphen | ✔ | Bank „Core“ mit gemeinsamen Phasen; eigene Tabellen ebenso |
| 3.3 Teilton-Editor, Formeln, Import, Einfrieren | ＋ | Hybrid 2 |
| 3.3 Sechs Import-Verfahren zur Wahl | ✖ | eins, das der Tonhöhe folgt; bei Geräuschen ein Hinweis |
| 3.3 Sprachausgabe als Tabelle | ✖ | Vokalfilter und Aufnahmen können mehr |
| 3.3 Unisono bis 16 | ✖ | 7 reichen; die Liste rät selbst zu 3 bis 5, und „zu breit“ war Louis' Kritik am Fat Saw |
| 3.3 Verstimmkurven, Breite | ✔ | `uni_shape`, `spread` |
| 3.3 Stapel (12, 12+7) | ＋ | Hybrid 1 |
| 3.3 Startphasen | ✔ | `phase_mode`, `phase_angle`, `sub_phase`, Weiterlaufen |
| 3.3 Zwei Verformer | ＋ | Hybrid 1 |
| 3.3 PD / FM / AM / RM über Kreuz | ◐ | PM, Ring, Sync, Kette 3→2→1 vorhanden. Echte lineare FM mit konstanter Tiefe klingt wie PM, driftet aber bei Gleichanteil |
| 3.4 Multisample | ◐ | 1 bis 4 Höhen je Klang |
| 3.4 Sample, Slices, Tailed Loop | ＋ | Hybrid 2 |
| 3.4 Granular | ＋ | als Effekt vorhanden, als Quelle Hybrid 2 |
| 3.4 Spectral | ✔ | Motor 2: Tempo frei, Formant, Dehnen, Gerade/Ungerade, Morph A>B; Effekt „Spektral“ |
| 3.4 Spektralgrenzen, Maske, Vocoder | ✖ | Vokalfilter, Formantregler und Morph A>B decken den hörbaren Teil |
| 3.4 Bilder als Spektrum | ✖ | selten musikalisch, viel Aufwand |
| 3.4 Sub mit 6 Wellen | ◐ | Sinus, Rechteck; vier weitere in Hybrid 1 |
| 3.4 Rauschen als Sample, Klick | ✔ | Rauschen mit Farbe und Hochpass, Klick; Geräusche über Werkklänge |
| 4.1 Zwei Filter, Reihe / parallel | ◐ | Reihe; Hybrid 1 |
| 4.1 100 Modelle | ◐ | heute 3 + 4 Arten, Hybrid 1 bringt 14. Kein Sammeln um der Zahl willen |
| 4.1 Lage, Anteil und Pegel je Filter | ◐ | Balance und Wege in Hybrid 1; Stereo-Versatz der Ecke: nein, solange „zu breit“ gilt |
| 4.1 Gezeichnetes Morph-Filter (8 Bänder, X/Y) | ✖ | „Wandler“ und „Vokal“ sind stufenlos; Zeichnen kostet Rechenzeit und Bedienung |
| 4.1 Clean Mode | ✖ | Filter 1 ist bis zur Resonanzspitze sauber |
| 4.1 Phase, Spektrum im Bild | ◐ | Kurve vorhanden, Laufzeit beim Diffusor |
| 4.2 Sends je Quelle | ＋ | Hybrid 3 |
| 4.2 „Env 1 Ignore“ | ◐ | Rauschen, Klick und Sub gehen schon an den Filtern vorbei; Quellen einzeln über Env 3/4 auf Pegel |
| 4.3 Splitter | ＋ | als Bandwahl je Platz, Hybrid 3. Dreiband: zwei Plätze mit Höhen und Tiefen, dazu Multiband-Zerre und 3-Band-Druck |
| 4.3 Frequenzschieber, Faltung, EQ, Kompressor, 3-Band, Phaser, Flanger, Chorus, Delay, Hall | ✔ | dazu Rotor, Tremolo, Transienten, Klangkörper, Akkordhall, Melodie-Echo |
| 4.3 Utility, Filter-FX, zweite Zerre, Kennlinie zeichnen | ＋ | Hybrid 3 |
| 4.3 Faltung mit Minimalphase für Drums | ✖ | „Eigener Raum“ ist als Raum gebaut (Hochpass 180 Hz). Für Kicks: Diffusor und Transienten |
| 4.3 Unbegrenzt duplizieren | ✖ | jeder Regler müsste vervielfacht werden; zweite Zerre und EQ genügen für die Rezepte der Liste |
| 5.1 Hüllkurven | ◐ | 6 (Amp, Filter, Mod, 3, 4, PM); Halten, Tempo, Rate in Hybrid 4 |
| 5.1 10 LFOs, Pfad, Chaos, S&H | ◐ | 3 LFOs, 2 Kurven, Schritte. Hybrid 4: +3 LFOs, 2 Chaos. Pfad = zwei Kurven zusammen |
| 5.1 Kurvenpunkte modulieren | ✖ | Tiefe und Tempo der Kurve reichen; einzelne Punkte findet später niemand wieder |
| 5.1 LFO als Wavetable | ✖ | der Formelweg in Hybrid 2 kann mehr |
| 5.2 Remap, Aux | ◐ | „über“ vorhanden; Biegung je Verbindung in Hybrid 4 |
| 5.2 Wechsel, Zufall je Ziel, Stimmenzahl, Voice-Cards | ＋ | Hybrid 4 |
| 5.2 Ziele Makro, Hüllkurvenbiegung, Neustart; Makro einbacken | ✖ | Verbindungen auf Verbindungen machen Klänge schwer lesbar; Abklingzeit als Ziel kommt (85) |
| 5.2 Tonfrequente Matrix | ✖ | Raster 16 Samples; dafür PM, Ring, Sync |
| 5.2 Mikrotonal | ＋ | Hybrid 4, `.scl`; MTS-ESP nicht |
| 5.3 Clip-Sequenzer | ◐ | Melodie-Generator mit MIDI-Export; Melodie-Plätze in Hybrid 4 |
| 5.3 Arp mit Mustern, Strum | ＋ | Hybrid 4 |
| 5.3 Zwölf Arp-Plätze auf Tasten, Falten | ◐ | `arp_pat` lässt sich in FL automatisieren; Umschalttasten würden Spieltasten belegen |
| 5.3 MIDI-Ausgang | ✖ | ändert den Aufbau des Plugins in alten Projekten. Ziehen nach FL geht schon |
| 5.3 Zonen | ＋ | Hybrid 4 |
| 5.3 32 Stimmen | ✖ | 16 + 8 Echo-Stimmen; Begrenzung und Vorrang in Hybrid 4 |
| 6.1 Zerre je Note | ＋ | Hybrid 1 |
| 6.2 Vier Bassregeln | ✔ | Sub sauber (`sub_bypass`), `fund_remove` (Osz 1), `vs_hp` kommt, Phase fest, Mono unter Frequenz (`side_mono_hz`, `fx_bass_hz`) |
| 6.3 Mehrere sanfte Zerren, Hochpass davor | ◐ | Zerre 2 mit Hochpass in Hybrid 3 |
| 6.4 Mikro-Tonhöhe, Klick | ✔ | `pitch_env_*`, `mod_env_pitch`, Klick |
| 6.4 Anschlag auf Ecke und Abklingen | ◐ | Ecke ja; Abklingzeit als Ziel 85 (Hybrid 4) |
| 6.4 Raum auf Bussen | ＋ | Hybrid 3 |
| 6.5 Chaos, Klangkarten | ＋ | Hybrid 4; Drift und „Lebendig“ vorhanden |
| 7 Vier Rezepte | ＋ | als Presets in Welle 5 bis 8, Reese mit der Auflösung aus Abschnitt 2 |
| 8.1 Lastgleichung | ✔ | Auftrag „Tempo“; Körner gedeckelt |
| 8.2 Sechs Hebel | ◐ | Filter als Effekt, `poly_max`, Einfrieren |

## 10. Was am ehesten schiefgeht
1. **Bitgleichheit beim Umbau der Filterbank** (4.2, 4.4). Zuerst den neuen Weg daneben bauen, alten unangetastet lassen.
2. **Zu viele Regler.** Heute 555 Parameter, danach rund 800. Jede Funktion muss ohne Anleitung verständlich sein, sonst lieber weglassen. Hybrid 4 zuletzt, weil es am meisten Regler bringt.
3. **Last durch Zusammenspiel:** Verformer × Unisono × 16 Stimmen, Körner × Stimmen. Deshalb Deckel und Messung mit den schwersten neuen Presets.
4. **Projektgröße** durch Originalaufnahmen (10 s stereo rund 2 MB). Neue Grenze je Projekt 12 MB für alle Originale zusammen, Meldung statt stillem Abschneiden.
5. **Der Stapel des Ungehörten wächst.** Deshalb Halt nach jedem Auftrag.

## 11. Ablauf je Auftrag
**Vorher:** `CLAUDE.md` ganz, im Arbeitsprotokoll der letzte Abschnitt. Steht dort ein offener Fund, zuerst den erledigen. Basis nennen, Prüfsummen aller Programme und `tempo` rechnen und ablegen.

**Stufen.** Je Stufe: bauen, durch das fertige Plugin messen, Tests, ein Commit, pushen, CI grün. Zahlen nach `docs/Messung-Hybrid-<n>.md`, Stand als neuer Abschnitt im Arbeitsprotokoll, damit ein neuer Chat weitermachen kann.

| | Hybrid 1 | Hybrid 2 | Hybrid 3 | Hybrid 4 |
|---|---|---|---|---|
| 1 | alle Parameter und Ziele, Reiter in zwei Zeilen | alle Parameter, Rohklang-Speicher (5.1) | alle Parameter, `FxRouting` auf 10 Plätze | alle Parameter, Verbindungen 17 bis 24 |
| 2 | Verformer mit Wellenbild (4.1) | Körner (5.2) | Wege A und B, Zuspielung (6.1) | Chaos, LFO 4 bis 6, Makros (7.1) |
| 3 | Zerre je Note (4.2) | Band und Scheiben (5.2) | Bandwahl je Platz (6.1) | Klangkarten, Hüllkurven (7.2) |
| 4 | Filterarten (4.3) | Tabelle aus Klang, Einfrieren (5.3) | neue Module (6.2) | Arp-Muster (7.3) |
| 5 | Wege durch die Filter (4.4) | Formel und Handzeichnung (5.3) | Vorlagen, Presets (6.4) | Melodie-Plätze, Zonen, Stimmung (7.3, 7.4) |
| 6 | Ergänzungen (4.5) | Presets (5.4) | WT Synth FX (6.3) | Presets (7.5) |
| 7 | Presets (4.7) | Prüfung | Prüfung | Prüfung |
| 8 | Prüfung | | | |

**Tests, die jede neue Funktion braucht:** gleiches Ergebnis bei Blockgröße 1, 17, 64, 512; 44,1 / 48 / 96 kHz; Regler hart gerissen ohne Knacken; Notenklau und Legato mitten in der Funktion; nach `reset()` wie frisch; Projekt speichern und laden; Aus = bitgleich.

**Unabhängige Prüfung:** Ein frischer Agent, der den Bau nicht kennt, bekommt nur diesen Plan, Basis und Endstand und versucht, die Ergebnisse zu widerlegen: alle Tests, pluginval Stufe 10 allein, Prüfsummen, Bilder aller neuen Seiten, die Messziele des Abschnitts selbst nachgemessen, dazu gezielt die Punkte aus Abschnitt 10. Funde beheben und erneut prüfen.

**Abschluss:** Hör-Checkliste (neue Presets mit „behalten / ändern / weg“), `docs/code.txt` neu, Bericht auf höchstens einer Bildschirmseite: was jetzt geht, Zahlen gegen die Ziele, was nicht klappte, was unsicher ist, Commit und Artifact zum Installieren, höchstens fünf Handgriffe für FL. Danach Halt, bis Louis gehört hat.

## 12. Startwerte der Hörbeispiele für Hybrid 1
Jedes Beispiel wird im Plugin als Preset nachgebaut und gegen den Prototyp verglichen (gleiche Noten, `notes.py`; Lautheit auf 1 LU, mittlere Abweichung der Terzbänder von 100 Hz bis 8 kHz höchstens 2 dB). Größere Abweichungen im Bericht begründen, zum Beispiel durch die sauberen Biegeformeln aus 4.1.

**Abweichung bei der Lautheit (27.12., von Louis bestätigt):** Die Nachbauten stehen auf dem Niveau der übrigen Presets (-22,5 LU), nicht auf 1 LU neben dem Prototyp. Grund: Die Prototypen liegen untereinander bis 14 LU auseinander (-5,1 bis -19,4 LUFS). Gleich laut wie dort würden die Presets beim Durchschalten springen. Die Terzbänder werden nach Pegelausgleich verglichen, ihr Ziel von 2 dB gilt weiter.

| Beispiel | Aufbau im Prototyp (`hybrid.cpp`) |
|---|---|
| Zerre je Note | zwei Sägen ±6 ct, Tiefpass 500 Hz mit +3,2 Oktaven Hüllkurve (Abfall 0,3 s), Röhre Faktor 6 dahinter |
| Falter | Dreiecknahe Welle plus Oktave tiefer, Sinusfalter Faktor 1,2 bis 1,2 + 3 + 7 × Anschlag, Hüllkurve 0,28 s, Tiefpass 9 kHz |
| Growl (als Preset zweimal: wie gehört mit `vs_hp` 110 Hz, dazu mit `o_fund`) | zwei Sägen −34 und +23 ct, Biegen zur Mitte und Sync mit Fenster gegenläufig, Falter Faktor 1 bis 4,2, Schritte in Achteltriolen, Hochpass 110 Hz, Sinus-Sub daneben |
| Diffusor | 28 Stufen, Schärfe 0,9, Mitte je Note 220 / 420 / 300 / 700 Hz |
| Saiten-Kamm | Anstoß 20 ms Säge und Rauschen, Rückkopplung 0,996, Dämpfung 0,35, rechts 4 ct höher |
| Vokalfilter | drei Sägen ±9 ct, Vokale auf Achteln, Schärfe 7, Größe +1,5 Halbtöne |

## 13. Hybrid 5a: Klangkern 2
Auftrag von Louis, Basis 53666ba. Unisono, Verformer, Tabellen und Effekte kommen in Hybrid 5b. Die Zahlen des Auftrags stammen von einem Prototyp, alles ist ungehört.

**Reihenfolge:** 0 Melodie-Echo (Protokoll 51), 1 Parameter, 2 Frequenzmodulation, 3 Rückkopplung, 4 Filter, 5 Presets „Welle 9“, 6 Prüfung durch einen frischen Prüfer, eine Runde.

**13.1 Parameter** (`Source/CoreParams2.h`, ganz am Ende hinter Hybrid 4)

| Kennung | Bereich | Voreinstellung |
|---|---|---|
| `o1_fm_kind`, `o2_fm_kind` | Aus, Durch null, Exponentiell, Geklemmt, Amplitude (Liste 16) | Aus |
| `o1_fm`, `o2_fm` | 0 bis 1 | 0 |
| `o1_fm_src` | Eigener Sinus, Oszillator 2, Oszillator 3, Sub, Rauschen (Liste 8) | Eigener Sinus |
| `o2_fm_src` | Eigener Sinus, Oszillator 3, Sub, Rauschen (Liste 8) | Eigener Sinus |
| `o1_fm_ratio`, `o2_fm_ratio` | 0,25 bis 8, rastet an ganzen Zahlen ein | 1 |
| `o1_fb` | −1 bis 1 | 0 |
| `f1_y`, `f2_y` | 0 bis 1 | 0,5 |
| `f1_set`, `f2_set` | acht Sätze (Liste 32) | Vokale |

Ziele der Matrix ab 92: Osc 1 FM, Osc 2 FM, Osc 1 Feedback, Filter 1 Y, Filter 2 Y.

**13.2 Frequenzmodulation**
- Durch null: Hub bis 8-mal Grundton, die Phase läuft auch rückwärts. Exponentiell und Geklemmt verstimmen sonst (Prototyp: 202 und 341 Cent bei Tiefe 0,25, 2429 und 1940 bei 1), deshalb wird die mittlere Frequenz über einen Zyklus des Modulators herausgeteilt. Ziel: höchstens 2 Cent bei ganzzahligem Verhältnis, nicht bei Rauschen.
- Immer doppelte Rate, Mip-Stufe nach der höchsten Momentanfrequenz. Ziel: Störtöne unter −70 dB bis C6. Keine vierfache Rate, kein Qualitätsschalter.

**13.3 Rückkopplung**
- Filter 1 wirkt als Phase auf Oszillator 1 zurück, höchstens ±0,5 Zyklus. Beide laufen dafür Sample für Sample gemeinsam auf der doppelten Rate. Nur diese eine Schleife, kein Signalgraph.
- Ziel: bei 0,3 mindestens 90 % der Energie auf den Obertönen. Bei jeder Einstellung begrenzt.

**13.4 Sechs Filterarten** aus der Reserve von `kFilterList`, für Filter 1 und 2 und das Effekt-Modul „Filter“. `f2_type` bleibt, wie es ist.

| Art | Ziel |
|---|---|
| Leiter genau | Fehler gegen die auskonvergierte Lösung höchstens 0,0005, überall |
| Leiter sauber | dieselbe mit −24 dB davor und +24 dB dahinter |
| Formwandler | drei Bänder, vier Eckpunkte in X (`fN_var`) und Y (`fN_y`), acht Sätze (`fN_set`). Kein Punkt mehr als 6 dB über dem Original |
| Farbe | links Tiefpass, rechts Hochpass, in der Mitte bitgleich zum Eingang |
| Inverter | klingt bei voller Resonanz mindestens so lange nach wie Filter 1, 48 gegen 96 kHz höchstens 0,5 dB |
| Doppelkamm | zweiter Kamm im Abstand `fN_y` (bis 2 Oktaven), höchstens 2 Cent daneben |

**13.5 Grenzen:** Bestehende Programme und Vorlagen bitgleich bei 48 kHz (außer Stufe 0), auch mit 24 gehaltenen Noten. Latenz 38. Alte Presets im Mittel höchstens 2 % mehr Befehle. Neue Presets höchstens 35 % im schwersten Block auf der Windows-CI. Nicht gebaut werden: 2x/4x-Umschaltung, Signalgraph, Speicher-Umbau, MPE.

## 14. Hybrid 5b: Klangkern 2, zweiter Teil
Auftrag von Louis, Basis 27f42e6 (Code wie 8876d47). Danach ist der Hauptplan abgeschlossen. Die Zahlen des Auftrags stammen von einem Prototyp, alles ist ungehört.

**Reihenfolge:** 0 Doppelkamm stimmen, 1 Parameter, 2 Unisono und Verformer, 3 Tabellen, 4 Effekte und zwei Vorlagen, 5 sechs Presets „Welle 9“ dazu, 6 Prüfung durch einen frischen Prüfer, eine Runde, und Schlussbilanz.

**14.0 Doppelkamm:** 2 Cent von A1 bis C6, bei allen Abständen von `fN_y` und jeder Ecke, solange der Ton mindestens 100 ms nachklingt. Nur Klänge mit Doppelkamm dürfen sich ändern. Danach ist dieser Stand die Grundlinie.

**14.1 Parameter** (`Source/CoreParams3.h`, ganz am Ende hinter Hybrid 5a)

| Kennung | Bereich | Voreinstellung |
|---|---|---|
| `o1_uni_crv`, `o2_uni_crv` | Wie bisher, Gleichmäßig, Super, Innen dicht, Außen dicht, Zufall (Liste 16) | Wie bisher |
| `o1_uni_blend`, `o2_uni_blend` | 0 bis 1, Pegel der äußeren gegen die mittleren Kopien | 1 |
| `uni_sym` | Schalter, für beide Oszillatoren | Aus |
| `wt_smooth` | Schalter, zwischen vier statt zwei Bildern lesen | Aus |
| `fshift_time` | 0 bis 500 ms | 0 |
| `fshift_blur` | 0 bis 1 | 0 |
| `conv_front` | Schalter „Vorn“ (Minimalphase) | Aus |

Ziele der Matrix ab 97: Osc 1 Unison Blend, Osc 2 Unison Blend, Shift Zeit, Shift Unschärfe. Die drei letzten Parameter gehören zum Effektteil und gelten auch in WT Synth FX.

**14.2 Unisono:** Die äußersten Kopien liegen bei jeder Kurve am eingestellten Wert, außer bei „Zufall“ (hängt am Notenzähler). Lautheit bei `oN_uni_blend` auf 0,5 dB gleich. `uni_sym` spiegelt die Kopien paarweise und verteilt sie abwechselnd. Höchstzahlen bleiben (7 und 5).

**14.3 Verformer** aus der Reserve von `kWarpList`: Nur ungerade, Nur gerade, Pegelstufen, Umformen mit Kurve 1, Umformen mit Kurve 2. Störtöne nach 4.1, „Pegelstufen“ darf rauschen (messen und nennen). Alle Verformer einmal mit starker FM über C5: höchstens −50 dB.

**14.4 Tabellen:** `wt_smooth`. Import „Original“ neben „Aus Klang“ (echte Wellenzüge, jedes Bild an das vorige gedreht, in der Mitte zwischen zwei Bildern höchstens 1 dB weniger im schlechtesten Zehntel). WAV-Tabellen laden und speichern (2048 Werte je Bild, Block „clm “). Formeln: `in`, `sel`, `sum`, `avg`, `asinh`, `acosh`, `atanh`, `mod`, `clamp`, `atan2`, `**`, dazu `rrnd` und `rfix`.

**14.5 Effekte:** Frequenzschieber mit Zeit und Unschärfe in der Rückkopplung (endlose Spiralen, bei jeder Einstellung begrenzt, klingt aus). „Eigener Raum“ mit „Vorn“, Betrag auf 0,5 dB erhalten.

**14.6 Grenzen:** wie 13.5. Nicht gebaut werden: 2x/4x-Umschaltung, Signalgraph, Speicher-Umbau, MPE, SFZ, 16-faches Unisono, zweiter Spektral-Oszillator.
