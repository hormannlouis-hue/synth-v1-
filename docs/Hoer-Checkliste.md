# Hör-Checkliste für FL Studio (WT Synth)

Stand: nichts davon wurde bisher in FL geladen oder gehört. Alle Werte im Plugin sind Vorschläge aus Messungen,
keine Klangurteile. Bitte beim Hören ehrlich abhaken oder daneben schreiben, was nicht stimmt.
Bis alles gehört ist, wird nichts Neues gebaut.

Vorbereitung: Plugin in einen leeren FL-Kanal laden, Projekt-Tempo 140 BPM, ein Pattern mit langen Noten (A1, C2, E2) und
einzelnen kurzen Noten. Programme wechselt man im Plugin-Menü von FL (Pfeile oben im Plugin-Fenster).

**Allererster Schritt:** Wenn das Plugin nach dem Scan in FL **fehlt** oder beim Laden **„Bad Image“** erscheint, ist wahrscheinlich Windows Smart App Control schuld (blockiert unsignierte VST3). Bitte mir das melden und **nichts abschalten**; dann klären wir Signierung.

Grundcheck vorab (kein eigener Punkt): Plugin lädt ohne Fehlermeldung, Fenster sichtbar, Knöpfe mit der Maus ziehbar (Doppelklick = Standardwert),
Taste anschlagen = Ton, loslassen = Ende, keine hängenden Noten bei Stopp/Play, Fenster skalierbar, Leertaste startet in FL weiter die Wiedergabe.

- [ ] **1. Pegel bei Resonanz.** Einzelne Taste (A2), Filter „Tief“, Cutoff etwa 220 Hz, Resonanz langsam von 0 auf 100 % drehen.
  Frage: wird es zu leise (dünn), zu laut oder gerade richtig? Aktuell ist die Pegelregelung auf **0,5** (vorläufig, Schalter `kResComp`
  in `Source/SynthEngine.h`, 0 = aus, 1 = volle Regel). Messwert: bei Resonanz 100 % noch hart am Limit (Spitze 1,0), helle Töne etwa 7 dB leiser.
  Notieren: ____ (zu leise / passt / zu laut, ab welchem Resonanz-Wert).
- [ ] **2. Slide / Legato.** „Stimmen“ auf Legato, „Gleiten“ etwa 0,15 s. Zwei überlappende Noten spielen (zweite beginnt vor Ende der ersten):
  die Tonhöhe soll gleiten, ohne dass die Hüllkurve neu startet. Dann auf Mono: es soll bei jeder Note neu anschlagen. Dann Melodie-Generator
  (Punkt 7) mit Legato + Gleiten ausprobieren.
- [ ] **3. Unisono.** „Unisono“ 1 → 4, Verstimmung 0 → 50 Cent. Es soll breiter/dicker werden, nicht lauter oder hohl (Pegel etwa gleich),
  keine Schwebungs-Klicks bei neuen Noten. Das Plugin ist mono (kein Stereo-Spreizen).
- [ ] **4. Verzerrung.** „Verzerrung“-Regler hochdrehen, die drei Arten (Weich / Hart / Falten) durchschalten. Auf Aliasing achten (feines
  Klirren oder „Geschepper“ bei hohen Noten ab C5). Bei „Falten“ ist jetzt 4-faches Oversampling aktiv (Messung: schlechtester Fremdton
  −44,6 dB statt −4,9 dB). Außerdem: das Plugin meldet 38 Samples Latenz an FL. Bitte prüfen, ob Kick/Bass-Layer mit anderen Spuren
  zeitlich zusammenbleiben (PDC-Effekt) oder ob es „flammt“.
- [ ] **5. Echo.** „Echo“ auf etwa 35 %, Takt 3/16, Rückkopplung 45 %. Wiederholungen müssen im Tempo des Projekts sitzen (bei 140 BPM
  Abstand 0,32 s). Takt auf „frei“ stellen und Zeit ziehen: kein Knacken, kein Aufschaukeln auch bei Rückkopplung 95 %. Tempo in FL ändern:
  folgt das Echo?
- [ ] **6. Presets (Programme).** Fat Saw Bass, Echo Bass, Sub 808 anwählen und je eine tiefe Note (A1) spielen. Passt der Klang zur
  Beschreibung (`docs/Klangziel_1422.md`)? Sind die drei etwa gleich laut (Messwert vorher/nachher: gleich im rms)? Welcher Bass fehlt noch?
- [ ] **7. Melodie-Generator.** Seite „Melodie →“ (unten links), dort „Start“ (läuft auch ohne FL-Play im Host-Tempo, folgt FL, wenn es spielt). Profile durchklicken, Würfel neu würfeln, „Aufbau“
  von 0 nach 100 % (ab 38 % kommt Bass, ab 55 % die Melodie, ab 75 % Akkorde). Bass-Rhythmus je Profil: Drone = 1 Note/Takt, Long = 2 Noten/Takt,
  Offbeat = 4 Achtel-Offbeats/Takt (**meine Annahme, `core.js` definiert das nicht**: stimmt das?). Läuft er im Takt, auch nach Loop-Sprung
  und Stopp? Akzent-Regler („Akzent“) hochziehen: Akzentnoten (Velocity 120) sollen heller aufmachen.
- [ ] **8. Sub-Oszillator und LFO (neu).** „Sub“-Regler hochziehen: Sinus eine Oktave tiefer, dann „Rechteck“, „-2“, und „Sub-Weg“ auf
  „Sauber“ (Sub umgeht die Verzerrung): bei starker Verzerrung muss der Sub dann sauber bleiben. LFO: Ziel „Cutoff“, Tiefe hoch, Takt 1/8:
  hörbares Pumpen/Wobbeln im Tempo; Ziel „Pitch“ = Vibrato (±2 Halbtöne bei voller Tiefe); Ziel „Welle“.

- [ ] **9. Runde 2 (Klang).** *Fat Saw Bass*: breiter? Mixer-Mono-Schalter in FL einmal an: bricht der Bass ein (gemessen: Mono-Summe 92–96 % des Kanalpegels, unter 120 Hz Seite −27,5 dB)? *Sub 808*: Punch statt „Boing“ (Pitch-Drop 12 Halbtöne/40 ms, Regler „Pitch-Drop“/„Drop-Zeit“ oben)? *Verzerrung*: kratzt es noch (Soft 0,30, Regler „Ton vor Verzerrung“)? *Echo Bass*: Echo klar unter dem Direktsignal, kein Aufbau?
- [ ] **10. Melodie-Seite.** Band/Ring per Klick auf die Fläche, Tonart/Skala wählen, Zahlenquelle π/e/√2/Fibonacci/Primzahlen mit Lesart Ton/Schritte, Würfel (ändert nur die Melodie), „von selbst“ (Aufbau-Automatik), Preset speichern und neu laden (Seite/Ansicht/Einstellungen bleiben?).
- [ ] **11. Paket 1 (Fundament, Verzerrung, Ausgang) – alle Punkte sind Hörentscheidungen, die neuen Regler stehen vorerst nur in der Parameterliste des Hosts (FL: „Plugin-Einstellungen“ bzw. Automation), noch nicht im Editor.**
  (a) *Fat Saw Bass* (jetzt: 3 Stimmen, 12 ct, Breite 0,6, Grundton aus dem Haupt-Oszillator entfernt, sauberer Sinus-Sub auf Spielton Pegel 0,6, Bassband < 150 Hz trocken am Verzerrer vorbei, Auto-Gain 75 %): weniger weich, weniger breit als vorher? Mixer-Mono-Schalter: bricht nichts ein?
  (b) `Mono Below (LR4)` 100 / 150 / 200 Hz: bei welchem Wert klingt der Bass fest, ohne dass die Mitten schmal werden? `Bass Band Dry` an/aus: klingt der Bass an/aus druckvoller?
  (c) `Remove Fundamental` an/aus bei Fat Saw: trägt der Sub allein die Tiefe sauberer als Sub + Oszillator-Grundton? `Sub Phase` 0…360°: bei einem Wert dicker (Auslöschung/Addition mit dem Oszillator, falls Grundton an)?
  (d) `Distortion Antialiasing` Oversampling / ADAA (besonders Modus Fold): hörbar anders (Höhen weicher bei ADAA)? `Distortion Asymmetry` (gerade Obertöne, wärmer?), `Distortion Feedback` (Fold-Klang vokalischer, schrill?), `Distortion Auto-Gain` 0 / 75 / 100 %: bei welchem Wert lässt sich Drive hoch/runter regeln, ohne dass es nur lauter/leiser klingt?
  (e) *Echo Bass*: `Echo Duck` 0 / 8 / 12 dB (Echo weicht, solange eine Taste gehalten wird) und Feedback-Hochpass 250 Hz (Preset): stört das Echo den Bass jetzt weniger, fehlt ihm die Tiefe nicht?
  (f) `Output Limiter`: bei voll aufgedrehtem Master und voller Velocity hörbar zerrend oder unauffällig?
  (g) *Sub 808* (jetzt: Decay 2,4 s, Sub durch den Soft-Clip, Drive 0,6, Asymmetrie 0,5, Auto-Gain 75 %): trägt es lang genug, klingt es noch „Boing“ oder jetzt satt? Messung: Pegel −1/−3/−9/−21/−33/−47 dB bei 0,1/0,25/0,5/1,0/1,5/2,0 s, H2/H3 −23/−34 dB; der Pitch-Drop selbst ist unverändert.
- [ ] **12. Paket 2 (Klangcharakter) – alle neuen Regler nur in der Host-Parameterliste, noch nicht im Editor; alles ungehört.**
  (a) `Wavetable` 1…30 (eigener Generator) mit `WT Position` durchfahren: klingen die Tabellen eigenständig (Tilt, Formant, Pulse, Fold, PM, Comb, Morph, Grit), gibt es harte Sprünge beim Durchfahren, ist die Lautstärke zwischen den Tabellen vergleichbar (gemessen: Spanne 8,5 dB bei Note 48, Position 0,5)?
  (b) `Phase Warp`, `PM Depth` mit `PM Ratio` 1:1 / 2:1 / 3:2, `Hard Sync Ratio`, `Ring Mod` mit `Ring Ratio`: brauchbar im Bass (C1–C3)? Aliasing hörbar bei hohen Noten (gemessen: ab C5 bei Extremwerten −29…−48 dB, siehe CLAUDE.md §17; kein 2x-Oversampling gebaut)?
  (c) `Noise Click` 0,2…0,6, `Click Time` 5…25 ms, Weiß/Rosa: gibt es dem 808 / dem Pluck einen Anschlag, ohne zu rauschen?
  (d) Unisono-Charakter: `Unison Shape` (asymmetrisch, nichtlinear, Mitte lauter), `Unison Random Phase`, `Unison WT Spread`, `Pitch Drift (ct)` 2…6, `Voice Variance`: lebendiger oder nur verstimmt? Welche Drift-Stärke?
  (e) Zweites Filter `Filter 2` Ladder 4-pol gegen Sallen-Key 2-pol (Cutoff, Resonanz, `Filter 2 Drive`, `Filter 2 Env`, `Filter 2 Key Track`): welches gibt mehr Handschrift? `Accent Memory` mit der Melodie-Seite (Akzente hintereinander): werden Wiederholungen bissiger?
  (f) `Chorus` I / II / I+II und `Stereo Disperser`: Breite oben ohne dass der Bass wegkippt? Mixer-Mono-Schalter: Pegelverlust (gemessen Chorus: −2,4 dB Mono-Summe)?
- [ ] **13. Paket 3 (Modulation) – nur in der Host-Parameterliste (Slots `Mod 1…8 Source/Target/Amount/Via`, feste Regler `Velocity > Cutoff`, `Key > Cutoff`, `Mod Env > Pitch`, `LFO 1 > Cutoff`, `Mod Env Attack/Decay`, `LFO 1 Key Retrigger`, `LFO 2 Rate/Shape`, `Macro Grit`, `Macro Motion`), noch nicht im Editor; ungehört.**
  (a) Fest verdrahtet: `Velocity > Cutoff` +1…+2 Okt.: reagiert der Bass musikalisch auf Anschlagstärke? `Key > Cutoff`: bleiben tiefe und hohe Noten gleich hell? `Mod Env > Pitch` +12 mit Decay 60…150 ms: Punch oder „Boing“? (gemessen: +12 Halbtöne zu Beginn, fällt auf die Note zurück)
  (b) Slots: *Mod Env → Pitch/WT Position/Cutoff*, *LFO 1 → WT Position/Warp/PM* (mit `LFO 1 Key Retrigger` an/aus: gleicher Anfang bei jeder Note oder freilaufend?), *LFO 2* (Smooth Random / Sample & Hold) → Cutoff oder WT Position: lebendig oder unruhig? `Via` (z. B. Mod Wheel als Via einer LFO-Strecke): taugt das Bedienkonzept?
  (c) Globale Ziele: `Dist Drive` und `Echo Send` per Macro/Mod-Rad/LFO 2: kein Zippern/Knacken beim Fahren (Quelle und Ziel bei laufender Note umschalten: die Strecke blendet in ca. 5 ms ein, das alte Ziel fällt abrupt weg)? `LFO 1 Rate` per Mod-Rad: sauber?
  (d) Makros `Grit` und `Motion` (haben ab Werk **keine** Verdrahtung, sie sind Quellen für die Slots; Paket 4 belegt sie in den Presets): reicht das, oder soll jedes Makro eine feste Mehrfach-Zuordnung bekommen?
  (e) Mod-Rad (CC1) in FL: kommt es an (ungeprüft)? Steht „Mod Wheel“ als Quelle sofort zur Verfügung?

Notizen:

| Punkt | Ergebnis (ok / nein / Kommentar) |
|-------|----------------------------------|
| 1 | |
| 2 | |
| 3 | |
| 4 | |
| 5 | |
| 6 | |
| 7 | |
| 8 | |
| 9 | |
| 10 | |
| 11 | |
| 12 | |
| 13 | |
| 14 | |
| 15 | |
| 16 | |
| 17 | |

14. **Paket 4, Presets und Würfel (ungehört).** a) Klingen die 86 Presets in ihrer Familie plausibel und gleich laut (±1,5 dB laut Messung)? b) Mutate: kleine Schritte angenehm? c) Smart Dice: brauchbare Treffer, Sperren wie erwartet? d) Pegelsprünge zwischen Presets?

15. **Details-Seiten (Bedienung, ungeprüft).** a) Lassen sich alle Regler mit der Maus ziehen, Doppelklick = Standard? b) Slot-Tabelle: Klick = nächster Eintrag, Rechtsklick = zurück? c) Schreibt FL die Änderungen als Automation (Last Tweaked)?

16. **MIDI-Export (ungeprüft in FL).** a) Lässt sich „MIDI ziehen“ in FL auf Piano Roll oder Playlist ablegen? b) Entspricht die Melodie im Piano Roll dem, was das Plugin spielt (Swing, Slides, Akzente)? c) Stimmen Tempo und Takt?

17. **Roadmap Schritt 1, Motor (ungehört).** a) 16 Stimmen: ein Pad-Akkord mit langem Release plus schnelle neue Töne, werden Stimmen hörbar abgeschnitten, und ist es die leiseste Release-Stimme, die geht? b) Pitch-Bend ±2/±7/±12: passt der Bereich zum Spielgefühl (Regler `bend_range`)? c) Attack-Kurve „Analog“ gegen „S-Kurve“ (`attack_curve`) bei einem langsamen Streicher-Pad: welche klingt natürlicher? d) `vel_amp` 0 bis 100 %: lässt sich ein Orgel-/Pad-Ton ohne Anschlagsdynamik einstellen? e) `side_mono_hz`: aus gegen 150 Hz bei einem breiten Pad, klingt Aus gut oder dünn/schwammig? f) Die neuen Modulationsziele (Sync, Filter 2, Warp/PM getrennt, Amp, Pan, Echo-Zeit, Space-Mix) und Aftertouch: sauber, ohne Knacken, auch beim Umhängen eines Slots im laufenden Ton? g) Ohne Vorab-Softclip: laute Akkorde bei Master −12 dB klingen sauberer, oder fehlt die Verdichtung (Pegel der Presets wurde nicht neu kalibriert)? Ergebnis:

18. **Roadmap Schritt 5, Welle 1: 12 Showcase-Presets + 4 Varianten (ungehört, Reiter „Showcase“ im Klänge-Fenster).** Bitte je Preset C1–C3 und C3–C5 anspielen, Anschlag 30/80/120. a) PAD Warm Analog, PAD Vowel Choir, SPC Ether Halo: tragen sie als Fläche, ohne Hohlklang beim Mono-Schalter? Warm Analog und Ladder Pulse sind am Master-Limit (+6 dB) 5,9 bzw. 2,5 dB leiser als der Rest, bitte Lautstärke beurteilen und entscheiden, ob der Master-Bereich erweitert werden soll. b) LED Stack Saw / LED Mono Glide: Vibrato kommt nur über das Mod-Rad (CC1), bei 0 stabil? c) 808 Tight Punch / 808 Classic Allround / 808 Long Tail: Punch ohne „Boing“, Länge passend? d) ARP Crisp Pluck: der Arpeggiator wird vom Preset NICHT eingeschaltet (arp_* werden beim Presetwechsel nicht verändert); bitte Arp 1/16 selbst einschalten und beurteilen. e) KEY Warm Tine, BEL Shimmer Chime: Modulation läuft auf „PM“ (Ziel 17) statt „Warp/PM“, damit Warp nicht mitmoduliert; Anschlagsklang bei Velocity 30/80/120? f) ACD Ladder Pulse, RES Dark Drift Fold, SAW Tight Core / SAW Wide Core / SAW Split 250 (Seitenweiche 250 Hz): Mono-Check, Bass auf Laptoplautsprecher. Alle Zahlen stammen aus Neons Tabellen (Richtwerte), nichts davon ist gehört.

19. **Roadmap Schritt 5, Welle 2: 15 neue Presets, Würfel-Klassen (ungehört).** a) Reiter „Lead“ (LED Hollow Square, LED Sync Fifth, LED PM Brass): Vibrato nur über das Mod-Rad? Sync Fifth: 3:1-Sync, klingt es sauber (Aliasing)? b) „Pad/Spacey“ (Crystal Glass, Bowed Strings, Tape Soft, Slow Evolution, Deep Drone, Glass Horizon): tragen sie, Mono-Schalter, Slow Evolution und Bowed Strings am Master-Limit (+6 dB) leiser? c) „Arp/Keys/FX“: ARP Glass Bell und Pulse Saw mit eigenem Arpeggiator 1/16 oder 3/16 (der Arp wird nicht vom Preset eingeschaltet); KEY Clav Snap und BEL Pure FM bei Anschlag 30/80/120; FX Laser Drop und Tension Riser. d) Würfel: „Ziel“ (Auto/Bass/Lead/Pad/Spacey/Arp/Keys/FX) durchschalten, jeweils Smart Dice und Mutate: klingt die Klasse plausibel, und bleibt der Arpeggiator unverändert, solange er aus ist? e) Fünfte Sperre „Arpeggiator“. Ergebnis:
20. Tabellenpegel (Teil E): Tabellen klingen jetzt gleich laut (Spreizung 2,8 dB statt 8,5). Bitte kurz durch die Tabellen schalten (wt_table) und melden, ob Sprünge im Pegel noch stören.
21. Verzerrungs-Moduswechsel (Teil B): Soft/Hard/Fold während eines gehaltenen Tons umschalten (Drive ~0,6): ist das Umschalten jetzt klickfrei (10-ms-Überblendung)? Und: zeigt die Kachel „Verzerrung: Glättung“ bei Hard + ADAA den Hinweis „Hard: kein ADAA“? Ergebnis:
22. **Erledigt (Louis, 22.12.): −22,5 LU und −5 dBFS bleiben.** Pegel bei Master in der Mitte (Neon-Nachtrag a): Preset-Pegel jetzt über den festen `out_trim` (hinter dem Master), Master = −6 dB überall, Niveau −22,5 LU (im Schnitt 5,6 LU leiser als vorher, Spitzenkorridor −5 dBFS beibehalten). Bitte durch ein paar Kategorien klicken (808/Sub, Saw, Pad/Spacey, Pluck, Arp) ohne den Master anzufassen: klingen alle ähnlich laut? Besonders PAD Warm Analog und ACD Ladder Pulse (waren am +6-dB-Anschlag). Reicht das Niveau, oder soll es höher (dann Spitzenkorridor anheben, einige kurze Stabs bleiben darunter)? SEQ Rolling Offbeat bleibt bewusst leiser (0,12-s-Stab).
23. 2×-Oversampling der Extras (`osc_os`, Details > Oszillator „Osz. 2x Oversampling“): bei Warp 1,0, Sync ×1,5, PM 2:1 hoch (C5/C6) an/aus umschalten: hört man weniger Schmutz/Aliasing, oder ändert sich der Klang sonst (Helligkeit, Attack)? Und: reicht die CPU bei 16 Stimmen × Unisono 7 mit Extras (Messung etwa das Doppelte gegenüber aus)?
24. Würfel-Pegel (offen): Smart-Dice in Spacey/Pad mit Akkord: wird es zu laut (Begrenzer)? Falls ja, soll der Würfel nachpegeln?

25. Würfel-Nachpegeln (Entscheidung Louis 21.12., ungehört): Smart Dice und Mutate pegeln jetzt nur über `out_trim` nach (Referenz −22,5 LU wie die Werks-Presets, Spitzenkorridor wie dort). Bitte in jeder Klasse (besonders Pad/Spacey mit Akkord) mehrfach würfeln, ohne Master und Trim anzufassen: gleich laut wie die Werks-Presets, nichts im Begrenzer? Der Klick auf den Würfel blockiert den Editor kurz (typisch 0,2–0,5 s, bei langsamem Attack bis ≈ 2 s): stört das? Der Schalter `diceLevel` (nur im Code, Standard an) stellt das alte Verhalten wieder her. Ergebnis:
26. **Runde 4, Schritt 1 (ungehört):** Hall in PAD/SPC/LED/KEY/BEL (passt Menge und Länge, matscht es?), Ping-Pong (ARP Glass Bell, Pulse Saw, Tide Steps, SPC Slow Evolution, Glass Horizon), Arpeggiator in Crisp Pluck, Glass Bell, Pulse Saw, Tide Steps (Muster und Tempo). Crisp Pluck mit Arp streift den Begrenzer (−1,6 dBFS): hörbar? Ergebnis:
27. **Runde 4, Schritt 2 (ungehört):** a) Makro Grit ganz aufdrehen (PAD Warm Analog, ARP Tide Steps): wird es noch dreckiger, ohne laut zu springen; pumpt es beim Ausklingen? b) Chorus im gehaltenen Ton an/aus: klickfrei? c) Nach dem Würfeln springt der Pegel 0,2 bis 3 s später: stört das? Ergebnis:
28. **Runde 4, Schritt 3 (ungehört):** a) Die 10 Ladder-Presets (z. B. ACD Ladder, ACD Ladder Pulse, PAD Warm Analog) haben jetzt mehr Bass bei Resonanz: besser oder zu dick? b) Sättigung je Stimme hoch ab C6: hört man Schmutz? c) Drift „Frei laufend“ gegen „Per Note“ bei 6 ct auf einem Pad. d) Gleit-Arten und Mono-Priorität auf einem Lead. e) Rauschen und Klick vor dem Filter: brauchbare Bereiche?
