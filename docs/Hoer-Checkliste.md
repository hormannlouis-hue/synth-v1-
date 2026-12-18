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
  (g) *Sub 808*: noch unverändert (Paket 1 hat den Decay noch nicht angefasst, siehe Messung: Pegel −49 dB nach 1 s).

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
