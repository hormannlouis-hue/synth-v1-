# Archiv der Hör-Checkliste: gemessen, nicht gehört

Stand 22.12.: Die aktuelle Liste steht in `docs/Hoer-Checkliste.md` (höchstens 10 Punkte). Hier liegen die früheren 28 Punkte unverändert, damit
nichts verloren geht. Was darin an Zahlen steht, ist gemessen bzw. per Test belegt; **gehört ist davon nur, was Louis selbst zurückgemeldet hat**.
Einige Punkte sind keine Hörfragen, sondern Bedienung in FL (MIDI ziehen, Latenz/PDC, Automation, Aftertouch, Maus): die sind **weder gehört
noch gemessen**. Ältere Verweise auf „Checkliste Punkt N“ in `CLAUDE.md` meinen die Nummern in diesem Archiv. Aktuelle Werte können von den
damals genannten abweichen (spätere Runden haben Presets geändert).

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

# Liste vom 22.12., abgelöst am 23.12.

Von Louis gehört und beurteilt: die Punkte K3 (beide schlecht), K4 („neu“ gut, „alt“ schlecht) und die zwölf Kern-Presets (gut). Alles andere ist offen. Einige genannte Presets stehen jetzt im Reiter „Archiv“.

## Zuerst: Reiter „Kern“ (16 Punkte, alles ohne Hall, Echo, Chorus und Verzerrung)

Einzelne Töne spielen und mindestens 4 Sekunden halten. Frage bei jedem: **Willst du diesen Ton länger hören?** Mod-Rad öffnet das Filter, Makro „Motion“ bewegt die Welle.

**Vier Paare** (je „alt“ und „neu“, gleich laut, genau eine Sache ist anders). Notieren: neu / alt / egal, und warum.

| Nr. | Paar | so spielen | was in „neu“ anders ist | Urteil |
|---|---|---|---|---|
| K1 | BAS Paar Ladder | C1 bis C3, kurz und lang | Ladder v2: Resonanz bleibt stehen, Drive macht Obertöne statt nur Lautstärke | |
| K2 | BAS Paar Sallen-Key | C1 bis C3, kurz und lang | Sallen-Key v2: kräftigere Resonanz, dazu gerade Obertöne | |
| K3 | LED Paar Einzelton | C4 mindestens 6 s halten | `timbre_drift` 1,0: die Klangfarbe wandert | |
| K4 | LED Paar Osz | C3 bis C5 | zweiter Oszillator (Puls, eine Oktave tiefer, 5 ct daneben) | |

**Zwölf Presets**

| Nr. | Preset | so spielen | worauf achten | Urteil |
|---|---|---|---|---|
| K5 | BAS Leiter Tief | C1 bis G2 | rund und fest im Bass? | |
| K6 | BAS Knurr | C1 bis G2 | knurrt es, ohne zu kratzen? | |
| K7 | BAS Holzrohr | C1 bis C3, kurz | weicher Anschlag („wow“) statt Klick? | |
| K8 | BAS Stahlseil | C1 bis G2, kurz | metallischer Anschlag, der ins Runde fällt? | |
| K9 | LED Stimme | C4 bis C5, gebunden | hörst du Vokale? | |
| K10 | LED Zungenschlag | C3 bis C5 | Sync-Fahrt im Anschlag: spannend oder nervig? | |
| K11 | LED Rohrblatt | C4 bis C5, lang | nasal wie ein Blasinstrument, lebt der Ton? | |
| K12 | LED Glasdraht | C4 bis C6 | schwebend oder verstimmt? | |
| K13 | PAD Streicher Nah | Akkord, 5 s | trägt die Fläche ganz ohne Hall? | |
| K14 | PAD Dunst | Akkord, 8 s | Bewegung angenehm oder phasig? | |
| K15 | PLK Zupfdraht | C3 bis C5, laut und leise | reagiert es auf Anschlagstärke? | |
| K16 | PLK Metallstab | C4 bis C6 | Glocke oder Blech? | |

Danach zwei Regler im eigenen Klang probieren: **„Lebendig“** (Synth-Seite, neben „Wellenform“) von 0 bis 100 % und **„Startphase“** (Details > Spiel).

## Weiter offen aus Runde 4

- [ ] **1. Die sechs Paare** (Reiter „Showcase“, je „alt“ und „neu“, gleich laut abgeglichen; bei ACD Bass gibt es zusätzlich „neu hell“). Pro Paar notieren: neu besser / alt besser / egal, und warum.
  **Der Hall war bis zum 22.12. praktisch unhörbar** (rund 11 dB zu leise). Frühere Höreindrücke zu Hall gelten nicht mehr.

  | Paar | so spielen | was in „neu“ anders ist | Urteil |
  |---|---|---|---|
  | LED Vibrato | lange Töne (≥ 2 s) | Vibrato setzt nach ≈ 0,35 s ein und blendet 0,6 s ein | |
  | LED Glide | Melodie mit Sprüngen, auch abgesetzt | Gleiten 0,08 s von der letzten Note | |
  | PAD Atem | Akkord halten, loslassen | Hall, Atemrauschen (hell, ab etwa 4 kHz, leise; liegt jetzt hinter dem Filter), Stimmenvarianz, freier Drift, Ladder-Kompensation | |
  | PAD Raum | Akkord halten, loslassen | Hall, Varianz, freier Drift (sein Rauschen ist praktisch unhörbar: unter 1 dB in jedem Band) | |
  | ARP Raum | Dreiklang halten (Arp läuft) | Ping-Pong, Hall, Varianz. Beide sind jetzt leiser ausgepegelt; Dur- und Moll-Dreiklänge erreichen den Begrenzer nicht mehr | |
  | ACD Bass | kurze Töne mit Akzenten | Bass bleibt bei Resonanz, leichte Sättigung je Stimme. „neu“ hat weniger Höhen (1–4 kHz 6 dB unter „alt“), „neu hell“ dasselbe mit geöffnetem Filter | |

- [ ] **2. Spielgefühl auf einem Lead.** Leise und hart anschlagen, Pitch-Bend, Aftertouch (falls dein Keyboard das kann); Reiter „Spiel“: Gleit-Art und
  Mono-Priorität durchprobieren. Fühlt es sich ausdrucksstark an, was fehlt?
- [ ] **3. Hall und Ping-Pong in den Presets** (PAD, SPC, LED, KEY, BEL, ARP): matscht etwas, ist es in Leads zu viel, fehlt es irgendwo?
  Der Hall ist jetzt deutlich: kurze Töne etwa −6 bis −8 dB (Pads, Spacey, Glocken) bzw. −12 dB (Leads, Arps, Keys) gegen den trockenen Klang.
  Gehaltene Pads und Glocken werden viel nasser (bis +6 dB über dem trockenen Klang, z. B. BEL Pure FM, SPC Ether Halo). Zu nass?
  In tiefer Lage (um C2) nimmt der Tiefschnitt des Halls bei manchen Presets viel weg (PAD Warm Analog, PAD Atem, ARP Raum: etwa −15 bis −17 dB). Fehlt er dir dort?
- [ ] **4. Mehr Bass in den Ladder-Presets** (10 Stück, z. B. ACD Ladder, ACD Ladder Pulse, PAD Warm Analog, RES Growl): besser oder zu dick?
  Vergleich: Details > Filter/FX, „Ladder: Bass halten“ auf 0 (wird dabei auch 2 bis 7 LU leiser, also nachregeln).
- [ ] **5. Lautstärke bei Resonanz** (noch offene Entscheidung). Tief-Filter, Cutoff ≈ 220 Hz, Resonanz von 0 auf 100 %: zu dünn, zu laut oder richtig?
- [ ] **6. Schmutz in hohen Lagen** (C5 bis C6): Warp, Sync, PM, Sättigung je Stimme voll, Verzerrung „Falten“. Hörst du Klirren, das stört?
- [ ] **7. Mono-Schalter in FL:** werden Pads oder Spacey hohl (SPC Glass Horizon, PAD Crystal Glass, PAD Bowed Strings, SPC Slow Evolution: hier kostet
  der lautere Hall mono am meisten), bleibt der Bass stehen (Fat Saw Bass, 808)?
- [ ] **8. Makro „Grit“ voll auf** (PAD Warm Analog, ARP Tide Steps): dreckiger ohne Lautstärkesprung? Pumpt es beim Ausklingen?
- [ ] **9. Würfel** (Smart Dice je Ziel, Pad auch mit Akkord): brauchbare Treffer? Keys und Arp werden teils leiser (Spitzengrenze): stört das?
- [ ] **10. Melodie-Seite:** passen die Bass-Rhythmen (Drone 1, Long 2, Offbeat 4 Noten je Takt, **meine Annahme**) und klingt die Melodie musikalisch?

---

# Liste „Kern 2 und Welle 1“ (Stand 23.12., vor Motor 3)

Beim Ablegen gab es dazu nur einen ersten Eindruck von Louis (Richtung stimmt, mehr Tiefe und mehr Leads, Flächen, Tasten). Die einzelnen Punkte sind nicht beantwortet.

Nichts davon ist gehört, außer du hast es selbst gemeldet. Zwölf Punkte, wichtigste zuerst. Welle 2 der Bibliothek beginnt erst nach deinem Urteil.
Frühere Listen (Reiter „Kern“, Runde 4) liegen unverändert in `docs/Hoer-Checkliste-Archiv.md`.

Vorbereitung: Plugin in einen leeren Kanal, 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

- [ ] **1. „Lebendig“ 0 / 50 / 100 %** (Synth-Seite, neben „Wellenform“) an zwei Presets: **LED Rohrblatt** (C4, 6 s halten) und **PAD Streicher Nah** (Akkord, 8 s).
  Hörst du jetzt den Unterschied? Welche Stellung gefällt dir, ab wann ist es zu viel? Danach „Lebendig: Tempo“ (Details > Oszillator) ganz links und ganz rechts.
- [ ] **2. Startklang.** Plugin frisch laden (INIT Kern): Ist das ein Ton, von dem aus du weiterdrehen willst?
- [ ] **3. SUB Kellerholz, SAW Blechkante, ECH Tiefseekabel** (C1 bis G2): Trägt der Bass, hat jeder einen eigenen Charakter?
- [ ] **4. Dieselben drei über Handy oder Laptop**, im Wechsel mit Fat Saw Bass: Ist die Basslinie noch zu erkennen?
- [ ] **5. ACD Quecksilber, ACD Gummiband** (kurze und gebundene Töne, mit Akzenten): flüssig gegen schnappend. Nervt das Schnappen von unten in den Ton?
- [ ] **6. LED Nachtzug, LED Quinthorn, LED Atemrohr** (C3 bis C5, lange Töne): Vibrato setzt spät ein. Zu viel, zu wenig?
- [ ] **7. LED Kupferdraht, LED Zwielicht, LED Sturmfront, LED Funkenflug** (Mod-Rad und harte Anschläge): Spricht Zwielicht am Mod-Rad? Sprühen bei Funkenflug harte Anschläge?
- [ ] **8. PAD Morgenrot, Chorraum, Eisblume, Cellobogen, Moosgrund** (Akkord, 8 s, Makro „Motion“ langsam auf): Klingen es fünf verschiedene Flächen?
- [ ] **9. SPC Nordlicht, Tiefenrausch, Sternstaub** (ein Ton, 10 s, loslassen): Bewegung angenehm oder unruhig, Hall zu viel?
- [ ] **10. ARP Regentropfen, ARP Zahnrad, PLK Daumenklavier, PLK Nylon** (Dreiklang bzw. einzelne Töne laut und leise).
- [ ] **11. Resonanz.** BAS Paar Sallen-Key neu, C3: Resonanz von Filter 2 von 80 auf 100 %. Pfeift es noch schön, ohne zu springen?
- [ ] **12. Würfel** (Smart Dice, je Ziel fünf Würfe): Klingen die Würfe nach dem neuen Kern? Wie viele von fünf würdest du behalten?

**Kurzurteil je Preset** (behalten / ändern / weg):

| Bass | | Lead | | Pad, Spacey | | Arp, Pluck | |
|---|---|---|---|---|---|---|---|
| SUB Kellerholz | | LED Nachtzug | | PAD Morgenrot | | ARP Regentropfen | |
| SAW Blechkante | | LED Kupferdraht | | PAD Chorraum | | ARP Zahnrad | |
| ACD Quecksilber | | LED Quinthorn | | PAD Eisblume | | PLK Daumenklavier | |
| ACD Gummiband | | LED Atemrohr | | PAD Cellobogen | | PLK Nylon | |
| ECH Tiefseekabel | | LED Zwielicht | | PAD Moosgrund | | | |
| | | LED Sturmfront | | SPC Nordlicht | | | |
| | | LED Funkenflug | | SPC Tiefenrausch | | | |
| | | | | SPC Sternstaub | | | |

Notizen:

---

## Liste „Motor 3“ (abgelöst durch Motor 2, unverändert)

Nichts davon ist gehört oder von Hand in FL ausprobiert. Zwölf Punkte, wichtigste zuerst.
Frühere Listen (Welle 1, Reiter „Kern“, Runde 4) liegen unverändert in `docs/Hoer-Checkliste-Archiv.md`.

Vorbereitung: Plugin in einen leeren Kanal, 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

- [ ] **1. Breite** (Details > Osz 2+3) auf 0 / 50 / 100 % bei **LED Nachtzug** und **LED Quinthorn**, C4 halten, Kopfhörer und Lautsprecher.
  Ist das breit, ohne hohl oder schief zu werden? Danach denselben Ton mit dem Mono-Schalter in FL.
- [ ] **2. Leads, weit:** LED Nordwind, Doppelhelix, Stahlseil, Leuchtspur, Zitterpappel (C3 bis C5, lange Töne). Hat jeder einen eigenen Charakter?
- [ ] **3. Leads, eigenwillig:** LED Glutfaden (Tasten nachdrücken, falls Aftertouch da ist), Brandung (Akkorde), Flackerlicht. Scherenschnitt und Waldhorn sind mit Absicht mono: Fehlt da etwas?
- [ ] **4. Tasten und Glocken:** KEY Mondklavier, Glasklavier, Holzorgel, BEL Turmuhr, Schneekugel, dieselbe Phrase leise und hart. Reagieren sie genug auf den Anschlag, oder zu viel?
- [ ] **5. Flächen:** PAD Weitblick, Nebelbank, Samtpfote, Gezeiten (Akkord, 8 bis 16 s, FL laufen lassen). Stört das Atmen im Takt oder trägt es?
- [ ] **6. Flächen, Teil 2:** PAD Kathedrale, Windharfe, Polarnacht, Herbstlaub. Bei Windharfe: Ist die gezupfte Linie schön oder lenkt sie ab?
- [ ] **7. Spacey:** SPC Raumfahrer, Zeitlupe, Quallentanz, Echolot, Kometenschweif (ein Ton, 10 s, loslassen). Zu viel Hall, zu unruhig?
- [ ] **8. Arp und Muster:** ARP Murmelbahn, Kolibri, Uhrwerk, Spiegelsaal (Dreiklang halten, FL läuft). Sitzt alles im Takt? Uhrwerk hackt ohne Arpeggiator.
- [ ] **9. Kurve und Schritte zeichnen** (Details > Bewegung): einen Punkt ziehen, eine Linie biegen, Balken malen, „Muster vorschlagen“ und „Melodie folgen“ probieren. Versteht man es ohne Anleitung?
- [ ] **10. Quelle ziehen und Ringe:** auf der Synth-Seite „Modulation“ klicken, eine Quelle auf „Cutoff“ ziehen, mit der rechten Maustaste die Tiefe ändern. Klappt das in FL? Ist die Schrift überall lesbar?
- [ ] **11. Harte Akkorde:** PLK Daumenklavier und PLK Nylon, fünf Töne mit voller Stärke. Hörst du den Begrenzer im Anschlag? Wenn ja, nehme ich dort etwa 3 dB weg.
- [ ] **12. Noch offen aus der letzten Liste:** Mit „Lebendig“ 0 / 50 / 100 % an PAD Streicher Nah: Welche Stellung ist richtig? Und welche Presets aus Welle 1 sollen weg?

**Kurzurteil je Preset** (behalten / ändern / weg):

| Lead | | Fläche | | Spacey, Tasten | | Glocke, Arp | |
|---|---|---|---|---|---|---|---|
| LED Nordwind | | PAD Weitblick | | SPC Raumfahrer | | BEL Turmuhr | |
| LED Glutfaden | | PAD Nebelbank | | SPC Zeitlupe | | BEL Schneekugel | |
| LED Scherenschnitt | | PAD Samtpfote | | SPC Quallentanz | | ARP Murmelbahn | |
| LED Zitterpappel | | PAD Gezeiten | | SPC Echolot | | ARP Kolibri | |
| LED Doppelhelix | | PAD Kathedrale | | SPC Kometenschweif | | ARP Uhrwerk | |
| LED Stahlseil | | PAD Windharfe | | KEY Mondklavier | | ARP Spiegelsaal | |
| LED Waldhorn | | PAD Polarnacht | | KEY Glasklavier | | | |
| LED Leuchtspur | | PAD Herbstlaub | | KEY Holzorgel | | | |
| LED Brandung | | | | | | | |
| LED Flackerlicht | | | | | | | |

Notizen:

---

## Frühere Liste: Motor 2, Aufnahmen und Werkklänge (Stand vor dem Auftrag „Effekte“, unverändert, weiter offen)

Nichts davon ist gehört oder von Hand in FL ausprobiert. Zwölf Punkte, wichtigste zuerst.
Die Liste zu Motor 3 (Breite, Welle 2, Bewegung) und die älteren liegen unverändert in `docs/Hoer-Checkliste-Archiv.md`.

Vorbereitung: `docs/Anleitung-Installation.md` (Plugin **und** Bibliotheksdatei), 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

- [ ] **1. Eigene Aufnahme** (`docs/Anleitung-Aufnahme-laden.md`): eine gesungene Silbe laden, Start „Natürlich“, dieselbe Tonhöhe spielen wie gesungen. Erkennst du dich wieder? Dann eine Oktave höher und tiefer: Ab wann wird es künstlich?
- [ ] **2. Datei hineinziehen:** Klappt das Ziehen aus dem Explorer ins FL-Fenster, und die Handyaufnahme als M4A? Läuft FL währenddessen ohne Knacken weiter?
- [ ] **3. Speichern:** Projekt speichern, FL schließen, Aufnahme umbenennen, Projekt öffnen. Klingt alles gleich?
- [ ] **4. Die sechs Starts** (Natürlich, Bass, Lead, Fläche, Glas, Hauch) mit derselben Aufnahme. Der Prototyp verlor beim Lead gegen das Sample: Ist der neue Lead jetzt natürlich genug?
- [ ] **5. Werkklänge roh:** Details > Aufnahme > Klänge zeigen, acht bis zehn durchklicken (Sopranchor I, Erhu, Weinglas, Mbira, Klarinette, E-Kontrabass, Handglocken, Cellogruppe). Welche klingen echt, welche nach Computer? Bitte Namen notieren, das entscheidet Welle 2.
- [ ] **6. Chor:** Sopranchor, Altchor, Tenorchor, Basschor, jeweils auch als Akkord. Ist das ein Chor oder ein Summen?
- [ ] **7. Die zwei schwächsten:** Meerestrommel und Eisenkette (reines Geräusch, gut 6 dB Abstand). Behalten oder raus?
- [ ] **8. Flächen:** PAD Klosterhof, Polarchor, Bogenlicht, Cellonebel, Strandstimme, Zinkhimmel, Beckenmeer, Atemzug (Akkord, 10 s halten). Hörst du, wie ein Klang in den anderen übergeht? Zu langsam, zu schnell?
- [ ] **9. Leads:** LED Erhu Abend, Holzwind, Okarina, Blechschatten, Saxkehle, Orgeldraht (lange Töne und eine Melodie). Stört der Wechsel in den zweiten Klang mitten im Ton?
- [ ] **10. Gezupfte und Bässe:** PLK Harfenbogen, Daumenglocke, Bordunlaute, Kammerton, Runenharfe; BAS Darmsaite, Knurrhahn, Weichsaite, Erdhorn, Tiefstrich. Sitzt der Anschlag, ist der Bass fest genug?
- [ ] **11. Verbiegen:** „A wird B“, Tempo auf 0, Formant, Strecken und „Klangpaar würfeln“. Versteht man die Seite ohne Anleitung?
- [ ] **12. ARP Kolibri** mit laufendem Arpeggiator (Dreiklang, 120 BPM): jetzt gleich laut wie die anderen und in der Mitte? Dazu ARP Crisp Pluck und Pulse Saw: Sie messen etwa 3 dB lauter als der Rest. Soll ich sie angleichen?

**Kurzurteil je Preset** (behalten / ändern / weg):

| Fläche | | Lead | | Gezupft | | Bass | |
|---|---|---|---|---|---|---|---|
| PAD Klosterhof | | LED Erhu Abend | | PLK Harfenbogen | | BAS Darmsaite | |
| PAD Polarchor | | LED Holzwind | | PLK Daumenglocke | | BAS Knurrhahn | |
| PAD Bogenlicht | | LED Okarina | | PLK Bordunlaute | | BAS Weichsaite | |
| PAD Cellonebel | | LED Blechschatten | | PLK Kammerton | | BAS Erdhorn | |
| PAD Strandstimme | | LED Saxkehle | | PLK Runenharfe | | BAS Tiefstrich | |
| PAD Zinkhimmel | | LED Orgeldraht | | | | | |
| PAD Beckenmeer | | | | | | | |
| PAD Atemzug | | | | | | | |

Notizen:
