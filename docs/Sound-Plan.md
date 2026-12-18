# Sound-Plan (nach Louis' Hörtest 2 und Neons Bericht "Bass-Synthesizer Klangcharakter und Architektur")

Quelle: docs/Neon_Bass-Synthesizer_Klangcharakter_und_Architektur.pdf (30 Seiten, Stand Dezember 2026). Lies das PDF selbst, dieser Plan ist nur die Ordnung. Neons Dezibel-Korridore sind laut PDF teils "abgeleitete QA-Richtwerte", keine Naturgesetze. Zeilen- und Quellenangaben nicht blind übernehmen, Lizenz jeder übernommenen Datei selbst prüfen.

## 1. Befund (Louis hat gehört)
- Fat Saw Bass: zu weich und zu breit.
- Sub 808: klingt weiter nur wie ein heller "Boing", nicht nach Sub oder 808.
- Echo Bass: passt. Layout und Melodie-Ansicht: gefallen, Melodie läuft.
- Melodie-Ansicht hat nicht alle Funktionen des Browser-Prototyps (siehe docs/melody-generator/ui-reference), kein MIDI-Export.

## 2. Was der Bericht zu diesen Befunden sagt (Hypothesen, am Ohr/an WAV zu prüfen)
- 808: Kernbereich der Töne ist E1 bis A1 (41 bis 55 Hz). Auf C2/C3 gespielt klingt ein Sinus eher wie ein Tom/Boing. Sinus oder Dreieck, Mono, Phase-Reset 0 Grad (identischer Anschlag). Pitch-Drop: Attack 0 ms, exponentielles Decay 35 bis 80 ms, Hub +12 bis +24 Halbtöne (+36 für Klick). Amp: Attack 1 bis 5 ms, Trap Decay 1,5 bis 3 s Sustain 0, Drill Sustain 80 bis 100 %, Release 120 bis 250 ms. Legato-Glide 60 bis 100 ms. Weicher Clip am Sub (2./3. Harmonische, damit der Ton auf Handy-Lautsprechern trägt, "missing fundamental"). Kurzer Noise-Klick (1 bis 5 kHz). Exponentielle Hüllkurven sind der Grund für den "Snap".
- Fat Saw: Reihenfolge Filter, dann Verzerrung (sonst schneidet der Filter die neuen Obertöne weg). Unser neuer Tiefpass VOR der Verzerrung ("Ton vor Verzerrung") und die Soft-Kennlinie machen den Klang weicher: prüfen. Typische Werte: Cutoff 150 bis 600 Hz, Key-Track 10 bis 35 %, Filter-Env Attack 0 bis 5 ms, exp. Decay 120 bis 350 ms, Sustain 20 bis 40 %, Velocity 50 bis 100 %, Pre-Drive; Amp Sustain 80 bis 100 %, Release 30 bis 80 ms; 1 bis 3 (max. 5) Unison-Stimmen plus Sub. Zu viele verstimmte Stimmen verschmieren im Bass (Nolvra, nur eine Quelle). Mono-Grenze 100 bis 150 Hz (unsere 200 Hz ist konservativ, einstellbar machen).
- Breite: Haas-Verzögerung (5 bis 25 ms L/R) NICHT einbauen (Kammfilter in Mono bei f = 1000/(2d) Hz, z. B. 50 Hz bei 10 ms). Breite stattdessen über Allpass-Dekorrelation oberhalb der Weiche.

## 3. Pakete (in dieser Reihenfolge, nach Paket kurze Meldung, CI grün, nichts als gehört ausgeben)

### Paket 0: Messbank (zuerst, klein)
Offline-Renderer für Presets (Note, Länge, Rate 48 kHz, Blockgrößen 1 bis 1024) mit Messungen: Grundton-Stabilität, Pegel von 2. und 3. Harmonischen relativ zu f0, True Peak, RMS, Crest im Sustain, LDR (schnelle 35 bis 100 ms gegen langsame 1 bis 3 s Lautheit), Korrelation unter 150 Hz, Mono-Verlust, DC, Aliasing-Spitzen (chromatisch C1 bis C5), Spectral Centroid über 2 s. Ausgabe als Tabelle und als WAV (Louis kann hören, ich kann auswerten). Zielkorridore laut Bericht (Richtwerte): DC unter -80 dBFS, Preset-Peak höchstens -5 dBFS, True Peak höchstens -0,3 dBTP, Korrelation unter 150 Hz mindestens +0,95, Mono-Verlust unter 0,5 dB, Aliasing unter -65 bis -70 dBFS bei Drive, Sustain-Crest Bass etwa 3 bis 8 dB.

### Paket 1: Fundament (Rang 1, 4, 6, 9 im Bericht)
1. LR4-Weiche (juce::dsp::LinkwitzRileyFilter oder eigener TPT, Summe flach: von mir bei 20 bis 5000 Hz auf 0,000 dB nachgerechnet) bei 100 bis 150 Hz einstellbar: alles darunter mono und trocken am Verzerrer vorbei, Sub-Phase-Regler 0 bis 360 Grad, Phase-Sync, Schalter "Fundament entfernen" (Teilton 1 gleich 0 im Haupt-Osc). Ersetzt den bisherigen 200-Hz-Seitenfilter.
2. Exponentielle (formbare) Hüllkurven nach EarLevel ADSR Part 2 (Overshoot-Rekursion), für Amp, Filter und Pitch-Drop. Prüfe, ob der 808-Drop wirklich exponentiell läuft.
3. Cytomic Dynamic Smoothing (Simper, 2014) statt fester 1-Pol-Glättung für Regler. Sub-Blöcke 16 bis 32 Samples, Blockgrößen-fest (FL liefert 1 bis über 1000), nie prepare/reset bei Blockgrößenwechsel.
4. Verzerrer: ADAA 1. Ordnung (Parker, Zavalishin, Le Bivic 2016, selbst nach dem Paper implementieren, KEIN Code aus chowdsp_waveshapers, das ist GPL), mit 2x-Oversampling und A/B gegen 4x (Fold). Asymmetrie-Bias (2. Harmonische), Fold mit Pre-Fold-Bias und Feedback (tanh), DC-Blocker 10 bis 15 Hz nach asymmetrischen Stufen, Auto-Gain (Kompensation 70 bis 85 % als Startwert, nicht 100 %).
5. Ausgang: Safety-Limiter oder Clipper (juce::dsp::Limiter oder Signalsmith basics, MIT) bei -0,3 dBTP. Echo: Feedback-Hochpass mindestens 250 Hz, Wet-Ducking während aktiver Note um 6 bis 12 dB.
6. Mono/Unison: Pegel zwischen 1 und 7 Stimmen konstant (plus/minus 0,5 dB).

### Paket 2: Klangcharakter (Rang 2, 3, 5, 7, 8)
1. Eigener Wavetable-Generator als Tool im Repo (Python oder C++-CLI, reproduzierbar, mit Seed): additiv per iFFT, spektrales Keyframe-Morphing mit Phasenausrichtung, Formel-Sweeps (Fold/PM), 2048 Samples pro Frame, 32 bis 64 Frames, 30 bis 50 Tabellen, RMS-normalisiert. Mip-Maps beim Laden per FFT (AudioFFT MIT/BSD ohne FFTW-Backend, kissfft oder pffft), 3 Stufen pro Oktave, Normierungsfaktor nur auf Stufe 0 bestimmen und für alle Stufen übernehmen, DC und Nyquist-Bin nullen, Lanczos-Sigma auf die Harmonischen (von mir nachgerechnet: harter Schnitt bei 64 Harmonischen gibt 16,5 % Überschwinger, mit Sigma 0,1 %). Serum-Import (2048 Samples) optional.
2. Oszillator: Phase-Warp (Bend/PWM: für Phase kleiner w gilt 0,5 mal Phase durch w, sonst 0,5 plus 0,5 mal (Phase minus w) durch (1 minus w)), Phasenmodulation durch den Sub-/Sinus mit festen Verhältnissen (1:1, 2:1, 3:2), Hard-Sync, Ringmod. Bei Warp/PM/Sync mindestens 2x-Oversampling. Phasenakkumulatoren und Filterzustände in double. Rausch-Klick (weiß/rosa, 5 bis 25 ms) für Anschlag.
3. Unison: asymmetrische Detune-Verteilung, nichtlineare Detune- und Mix-Kurve (fein bei kleinen Werten), zufällige Startphase pro Stimme, Wavetable-Positions-Spread pro Stimme, Pitch-Drift plus/minus 2 bis 6 Cent (JND liegt bei 7,5 bis 10 Cent), Stimmen-Varianz (Cutoff/Zeiten). Nicht mehr als 7 Stimmen.
4. Zweites Filter: Diode-Ladder (4-polig, TB-303-Familie, Pegelverlust bei Resonanz ca. 12 dB) oder K35-Sallen-Key (kein Grundpegelverlust, aggressiv), TPT/ZDF mit schnellem tanh, Pre-Filter-Drive, Accent-Speicher (Leak-Integrator auf dem Velocity-Akzent, Wiederholungen werden bissiger; Devil-Fish-Prinzip, nicht kopieren, nur das Verhalten nachbauen).
5. Effekte: Allpass-Disperser (Stereo-Dekorrelation nur oberhalb der Weiche), Chorus mit Hochpass/Split (Juno-Prinzip, nur oberhalb 120 bis 150 Hz). Bitcrusher später (nur Band 200 Hz bis 5 kHz), Hall niedrige Priorität.

### Paket 3: Modulation und Bedienung
Quellen (8): Filter-Env, Pitch/Mod-Env (AD), LFO1 (Sync, Key-Retrigger an/aus), LFO2 (frei, Smooth-Random oder S&H), Velocity, Key-Tracking, Random pro Note (bipolar), Mod-Wheel plus zwei Makros ("Grit", "Motion"). Ziele (12): Pitch, WT-Position, Warp/PM-Tiefe, Unison-Detune, Sub-Level, Noise-Level, Cutoff, Resonanz, Pre-Drive, Distortion-Drive, Echo-Send/Feedback, LFO1-Rate. Feste Regler für die vier Standard-Verbindungen, darunter Tabelle mit 6 bis 8 Slots (Quelle, Ziel, Tiefe bipolar, optional Via). Modulations-Ringe an Reglern im Kunststil.

### Paket 4: Presets und Würfel
64 bis 96 Werks-Presets, Kategorien: Init (4 bis 5), 808 und Sub (14 bis 18), Saw und Dirty (14 bis 18), Reese (10 bis 14), Acid (8 bis 12), Echo und Dub (8 bis 10), Sequenced (10 bis 14), Pluck und Perc (6 bis 8). Namenspräfix (SUB, 808, SAW, RES, ACD, ECH, SEQ, PLK), keine Markennamen (Moog, TB-303, Juno) in Namen und GUI. Peak höchstens -5 dBFS, plus/minus 1,5 LU bei obertonreichen Bässen, Dry-Test ohne FX, Mod-Wheel gleich 0 spielbar, C1 bis C3 mono geprüft. Würfel: "Mutate" (Edisyn-Regel: Schrittweite q gleich weight mal Bereich, weight 0,10 bis 0,25) und "Smart Dice" (Archetyp zuerst, dann gewichtete Verteilungen), Locks (Sub/Mono, Env, FX/Echo, Sequenzer), 5-Schritt-Undo, Nachvalidierung: (a) Haupt-Osc plus Sub-Pegel mindestens 0,6, (b) Amp-Decay mindestens 80 ms oder Sustain mindestens 25 %, (c) Cutoff plus Env-Menge mindestens 250 Hz bei Tiefpass, (d) Oktav-Rasten und Fine plus/minus 5 Cent, (e) Mono/Legato bei 808/Reese/Acid, (f) Limiter an.
Dazu aus dem Hörtest: MIDI-Export per Drag (performExternalDragDropOfFiles) und Funktionsvergleich Browser-Prototyp gegen Plugin.

## 4. Lizenzregeln (Neon, Stand Dezember 2026, nicht alle von uns geprüft)
Erlaubt (Lizenzdatei trotzdem selbst lesen, Copyright-Hinweise in THIRD_PARTY_NOTICES.txt): Signalsmith-Audio/dsp und basics (MIT), Airwindows (MIT, Filterkonstanten auf Samplerate-Unabhängigkeit prüfen, nicht als "Airwindows" bezeichnen), chowdsp_wdf (BSD-3), AudioFFT/kissfft/pffft (nicht das FFTW3-Backend), DaisySP (MIT, nicht das LGPL-Zusatzrepo), JUCE juce::dsp. Nicht erlaubt: chowdsp_utils-Module filters, waveshapers, reverb, compressor, sources (GPLv3); surge sst-filters und sst-waveshapers (GPL); Vital/Surge/Odin/Dexed-Quelltext; WaveEdit/Surge/Vital-Wavetables. Wavetables nur aus eigenem Generator oder CC0 (Adventure Kid Waveforms). Ocean Swift nicht ohne Lizenzdatei. HIIR (WTFPL) nicht nötig.

## 5. Nur am Ohr zu entscheiden (nicht raten)
Grad der Auto-Gain-Kompensation (70 bis 85 % gegen 100 %), ADAA gegen 4x-Oversampling im Fold, Mono-Grenze 100 bis 150 gegen 200 Hz, welches zweite Filter (Diode-Ladder oder K35) mehr Handschrift gibt, Drift-Stärke, Breite.

## 6. Nicht tun (laut Bericht Mythos oder schädlich)
Haas-Verbreiterung; 16 und mehr Unison-Stimmen; Bitcrusher unter 150 Hz; Normalisieren jeder Mip-Stufe einzeln; Marketing-Annahmen "gerade Harmonische gleich Röhre", "64 Bit klingt wärmer" (double nur für Phasen und Filterzustände), blinde LUFS-Normierung von Subs (K-Gewichtung täuscht, RMS und Gehör zusätzlich).
