# WT Synth – Arbeitsregeln

8-stimmiger Wavetable-Synth, VST3 + Standalone, Ziel: FL Studio (Windows). **„ungeprüft"** = steht nur im
Recherchebericht „Synthesizer-Plugin-Entwicklung für FL Studio" (nicht im Repo), nicht gegen Code oder
Primärquelle geprüft. Alles ohne Marke ist im Code, in Tests oder in der CI belegt.

## 1. Stack
- **JUCE 9.0.7**, gepinnt: lokal `external/JUCE`, sonst FetchContent-Tag 9.0.7 (`CMakeLists.txt`). CMake ≥ 3.22, C++20, MSVC (CI) und GCC.
- **VST3 primär** (+ Standalone). **CLAP später**, über `clap-juce-extensions` (ungeprüft); noch nicht eingebaut.
- DSP in `Source/*.h` (`SynthEngine`, `Adsr`, `SvfFilter`, `Wavetable`), `PluginProcessor` bleibt dünn.
- Kopie nach `C:\Program Files\Common Files\VST3` nur mit `-DWTSYNTH_COPY_AFTER_BUILD=ON` (braucht Admin-Shell).
- `JUCE_DISPLAY_SPLASH_SCREEN=0` ist gesetzt; ob die gewählte JUCE-Lizenzstufe das erlaubt, ist ungeprüft – vor Release klären.

## 2. Echtzeit-Regeln (Audio-Thread, `processBlock` und alles, was er aufruft)
- Kein `new`/`delete`/`malloc`, kein Wachsen von `std::vector`, keine `String`/`std::string`, keine Locks, kein I/O. Tabellen nur im Konstruktor/`prepareToPlay` bauen.
- **Kein `juce::Synthesiser`** (nimmt intern `ScopedLock`, JUCE-Quelle geprüft). Eigene Stimmen fester Anzahl.
- `juce::ScopedNoDenormals` am Anfang von `processBlock`. Parameter-Atomics im Konstruktor cachen, nie per String im Audiopfad.
- Nur `buffer.getNumSamples()` verarbeiten (nie `samplesPerBlock`); Blöcke mit 0 Samples dürfen MIDI nicht verlieren; alle Ausgangskanäle löschen.
- Klangrelevanten Zustand nur **pro Sample** oder auf dem **globalen 16-Sample-Raster** ändern, Stimmen nur dort freigeben – nie pro Block/Chunk (sonst hängt der Klang von der Blockgröße ab).
- Ausgang immer endlich und ≤ 1,0 (`softClip`, NaN → 0); Filter begrenzen (Cutoff < 0,49·fs, Dämpfung k ≥ 0,03).
- Größere UI↔Audio-Kommunikation per lock-freiem SPSC-Ringpuffer mit `alignas(64)` (ungeprüft, nicht implementiert).

## 3. FL-Studio-Stolpersteine (alle FL-Verhaltensangaben: ungeprüft, nie in FL getestet)
- [x] **Variable Blockgrößen** (Bericht: FL teilt Blöcke, z. B. 2/512/1 Sample): Ausgabe ist bitidentisch bei Blockgrößen 1…4096 und zufällig; 0-Sample-Blöcke werden verarbeitet.
- [ ] **Last Tweaked / Gesten:** nur Parameter über `AudioProcessorValueTreeState`. Eigene GUI (Stufe 2) nutzt `juce::ParameterAttachment` (Gesten bei Ziehen, Doppelklick = Standardwert); Verhalten in FL ungeprüft. Neue Widgets müssen Attachments nutzen oder `beginChangeGesture → setValue → endChangeGesture` klammern; Presetwechsel nicht als Parameter-Spam senden. Verhalten in FL ungeprüft.
- [x] **Tail / PDC / Smart Disable:** `getTailLengthSeconds()` = Amp-Release·1,7 + 0,5 s (Test); Latenz 0 (kein Oversampling/Lookahead). Bei Latenz `setLatencySamples` setzen. Wirkung auf FL Smart Disable und Export ungeprüft.
- [ ] **HiDPI:** nicht auf 4K/125–150 % getestet. Bericht: Skalierung des `ComponentPeer` respektieren, 100–200 % und Monitorwechsel testen (ungeprüft).
- [ ] **Geklaute Tastenkürzel (Leertaste/Typing Keyboard):** nicht getestet. Eigene GUI: Tasten nur bei aktivem Textfeld konsumieren, Rest an den Host (ungeprüft). `EDITOR_WANTS_KEYBOARD_FOCUS` steht auf FALSE.
- [ ] **Scan-Pfad:** das Projekt legt die `.vst3` nach `C:\Program Files\Common Files\VST3` (Windows-Pfad konfiguriert, nur der Mechanismus unter Linux ausgeführt). Dass FL dort scannt und der Rescan im Plugin-Manager es findet, ist ungeprüft.
- [ ] **MIDI:** Sustain (CC64), CC120/121/123 sind umgesetzt. Slide Notes/MPE aus FLs Piano Roll kommen nicht an (ungeprüft).

## 4. Testregeln
- Nach jeder Änderung an Engine/Processor: `ctest` (`WTSynthTests`, `WTSynthHostTests`) **und** pluginval Strictness 10 grün (Linux: `xvfb-run -a pluginval --strictness-level 10 --validate "build/WTSynth_artefacts/Release/VST3/WT Synth.vst3"`).
- **Blockgrößen-Invarianz ist Pflicht:** Ausgabe bitidentisch bei 1, 17, 64, 480, 512, 1000, 4096 und zufälligen Blöcken, auch mit Stealing und Pitch-Bend. Neue Zustandslogik braucht einen Fall in `Tests/RenderTest.cpp`.
- Fehler zuerst mit einem Test auf dem alten Stand sichtbar machen; nicht reproduzierbare Funde melden und nicht ändern. Prüfungen nie lockern, um grün zu werden.
- Klick-Tests sind phasenabhängig: über eine Periode sweepen und A/B gegen denselben Stream ohne das Ereignis messen.
- Windows-CI: `pluginval.exe` ist ein GUI-Programm, daher `Start-Process -Wait`; die Ausgabe muss „Fuzz parameters" und „SUCCESS" enthalten. Testcode nicht `near`/`min`/`max` nennen (Windows-Makros).
- `clap-validator`/VST3Validator empfiehlt der Bericht; nicht eingebunden (ungeprüft).

## 5. Stand und offene Entscheidungen (Review-Runde, Head siehe `git log`)
- **Gebaut + CI-getestet (Windows MSVC, Linux GCC; ctest, pluginval 10):** Prio 3 (Host-Vertrag, MIDI, Editor), Prio 1 (Signalkette OSC→Filter→VCA, Retrigger, ADSR, Oszillator), Prio 2: 5a Bandpass `kk*v1`, 5c Glättung `filterEnvOct`/`pitchBend`. Prio 2 war noch nicht freigegeben; die Commits bleiben, weil klein und rückholbar.
- **Nur gemessen, nie gehört:** alles Klangliche. Kein Test ersetzt FL. Das Plugin wurde weder in FL geladen noch gehört; Neons Prüfung steht aus.
- **Nicht reproduziert, unverändert:** `(int) pMode->load()`, `SharedResourcePointer`, Filter-Stepping 5d (Seitenbänder ≥ 101 dB unter Peak, nur als Test), Sub-Bass-Imaging (Note 21: −74,6 dB, Grenze −70).
- **Offene Entscheidung nach Gehör (5b, nichts eingebaut):** Eine einzelne Säge-Stimme, LP 220 Hz, Resonanz 1,0 erreicht schon allein Pegel 1,0 (rms 0,94, fast hart geclippt); weitere Stimmen ändern daran nichts. Varianten: (a) Resonanz-Kompensation (Spitze sinkt, Filter klingt bei hoher Resonanz dünner), (b) weicher Limiter pro Stimme (sanftere Verzerrung statt hartem `softClip`). Erst entscheiden, wenn Louis es in FL gehört hat.
- **Zurückgestellt, nicht anfassen:** Mipmap-Erweiterungen (Pitch-Bend über Mip-Grenzen, Überblenden der Stufen).
- **Regel:** Keine weiteren Klangänderungen ohne Freigabe von Louis.

- **Geplant, noch nicht bauen: Würfel (Zufalls-Patch).** Bedingung: erst nach Gehör in FL und wenn pro Regler sichere Bereiche bekannt sind (insbesondere Resonanz und Pegel, Entscheidung 5b). Dann nur innerhalb dieser Bereiche würfeln, mit Pegelbegrenzung. Der Melodie-Würfel ist etwas anderes und gehört zum Melodie-Generator (`docs/melody-generator/INTEGRATION.md`, später portiert; Datei liegt nicht im Repo).

## 6. Stufe 1: Start-Presets (Quelle: `docs/Klangziel_1422.md`)
- **Gebaut:** 3 Host-Programme in `Source/Presets.h` (Fat Saw Bass, Echo Bass, Sub 808), nur Parameterwerte. Neuer Parameter `drive` (14. Parameter, 0 = bypass, sonst `tanh`-Sättigung der Stimmensumme, Raster-geglättet, blockgrößen-unabhängig getestet). Oszillator und Filterkern unverändert.
- **Nur gemessen:** Energieverteilung bei Note 33 (Sub 62/81/95 %), Pegel in [−1,1]. **Ungehört.** Die Werte sind Vorschläge aus der Beschreibung, nicht aus gemessenen Reglerwerten (die fehlen im Klangziel).
- **Offen:** Echo (Tempo-Sync-Delay, Preset „Echo Bass" klingt ohne Echo), Unisono/Verstimmung und Sub-Oszillator (im Klangziel genannt), LFO mit Tempo-Sync, Tonhöhen-Glide (Slide). Überlappende Noten laufen polyphon korrekt (Test), aber ohne Gleiten.

## 7. Stufe 2: Oberfläche im Kunststil
- **Gebaut:** `Source/PluginEditor.*` ersetzt den Generic-Editor. Logische Größe 960×600 (8:5), skalierbar 640×400 bis 1920×1200 mit festem Seitenverhältnis (`ComponentBoundsConstrainer`, Inhalt per `AffineTransform` skaliert). 14 Parameter: Drehknöpfe (Cutoff, Resonanz, Filter-Hüllkurve, Verzerrung, Lautstärke; `knob@2x`, −135°…+135° im Code gedreht), Kiesel auf Schiene (`wt_pos`, 8 Hüllkurven-Regler), drei Blumen für den Filter-Modus (genau eine blüht), Hintergrund `bg@2x.jpg`, Papierkorn `grain@2x.png`. Wellenform, Filterkurve und Hüllkurven werden im Code als Bleistift-Linie gezeichnet. Bilder und Schrift per `juce_add_binary_data` eingebettet (nur @2x-Dateien aus `docs/ui-assets`). Nicht gebaut: Wiedergabe-, Stopp-, Würfel-Bild.
- **Schrift:** Patrick Hand (Patrick Wagesreiter), SIL Open Font License 1.1, Datei und Lizenztext aus dem Repo `google/fonts` (`ofl/patrickhand/`), abgelegt in `Assets/fonts/` mit `OFL.txt`. OFL erlaubt Einbetten und Weitergabe, solange Copyright und Lizenztext beiliegen; kein „Reserved Font Name" in der Datei. Rechtliche Prüfung für ein Release: ungeprüft.
- **Ungeprüft:** Aussehen, Skalierung und HiDPI in FL (nur Offscreen-Rendern unter Linux bei 640/960/1920 px). Bedienbarkeit mit der Maus ist nur im Code vorgesehen, nicht von Hand erprobt. Screenshots: `WTSYNTH_SCREENSHOT_DIR=<ordner> ./build/WTSynthHostTests`.

## 8. Stufe 3a: Melodie-Generator, Port von `core.js`
- **Gebaut:** `Source/MelodyCore.{h,cpp}` (reine Logik: `pickSetup`, `derive`, `build`, `noteSteps`, `effSwing`, Bass/Stab-Töne, Zahlen-Modi mit eigener `BigUInt`, Zufall `mulberry32`, Drum-Formeln) und `Source/MelodyData.cpp` (aus `profiles.json` und `core.js` per `Tools/gen_melody_data.py` erzeugt, nur ASCII mit Oktal-Escapes, damit MSVC-Quellkodierung egal ist). Generierung allokiert: nur auf dem Message-Thread, nie im Audio-Thread.
- **CI-getestet (`ctest melody_golden`):** alle 21 Fälle aus `golden_vectors.json` (Schritte, Bass, Stab, beide Zahlen, `fromNumber`/`fromSteps`, 10 Quellen, Drum-Plan, `effSwing`, `constDigits`, `kickFreq`) sowie 3600 Zusatzprüfungen gegen Vektoren, die `Tools/gen_melody_extra.js` direkt aus `core.js` erzeugt (`Tests/melody_extra_golden.json`: `pickSetup` 420 Setups, 70 weitere Fälle, Euklid, Parser, `noteSteps`). Fließkomma 1e-9. Gegenprobe: eine geänderte RNG-Konstante bzw. ein vertauschtes Vorzeichen lassen die Tests sofort fehlschlagen.
- **Hinweis:** `golden_vectors.json` nennt die Seeds von `pickSetup` nicht (Root/Skala/BPM/Swing stehen nur als Ergebnis). `kickFreq` gehört zu `drumPlan(321)` (per Suche gefunden). `pickSetup` ist deshalb gegen die Zusatzvektoren aus `core.js` geprüft.

## 9. Stufe 3b/3c: Sequenzer und Bedienfeld des Melodie-Generators
- **Gebaut:** `Source/Sequencer.{h,cpp}`. `makePattern(profil, rs, ts)` (Message-Thread, allokiert) erzeugt ein `GenPattern` aus `MelodyCore`; `PatternExchange` reicht es lock-frei (Dreifachpuffer) an den Audio-Thread; `Sequencer::process` rechnet Ereignisse im Host-Tempo (ppq/bpm aus dem `AudioPlayHead`) auf **absolute Sample-Positionen** (Ganzzahl-Domäne, daher blockgrößen-unabhängig) und schreibt Note-On/Off in den MIDI-Strom vor `engine.render`. Neue Muster starten erst an der nächsten Loop-Grenze. Transport-Stopp oder Sprung gibt alle Noten frei.
- **Parameter (neu, 15–19):** `gen_on` (Standard **aus**: ohne ihn verhält sich das Plugin wie vorher), `gen_profile` (7 Profile), `gen_build` (Aufbau 0…1, Standard 0,6), `gen_rs`, `gen_ts` (Seeds, der Würfel würfelt beide neu). Die Anzeige-Würfel ändert **keinen** Klangparameter.
- **Abbildung:** 16tel-Raster, Swing über `effSwing` (Profil-Swing, 50–75 %); Melodie ab Aufbau ≥ 0,55; Slide = Note bleibt bis kurz nach dem nächsten Schritt, das nächste Note-On überlappt (polyphon, **kein Tonhöhen-Gleiten**, weil die Engine keinen Glide hat); Akzent = Velocity 120 statt 88 (+ CC74 wird gesendet, die Engine wertet es **nicht** aus, also kein Akzent-Filter); lange Note hält `noteSteps(...)` Schritte; Akkorde (`stabPitches`) ab ≥ 0,75.
- **Annahme, bitte prüfen:** Bass (ab Aufbau ≥ 0,38) ist ein einfacher Grundton pro Takt aus `bassPitch`; `core.js` definiert die Bass-Rhythmen (`Profile.bass`-Typen) nicht für den Sequenzer, die habe ich nicht nachgebaut. Drums (Hats ≥ 0,08, Kick ≥ 0,2) sind nicht gebaut (kein Schlagzeug im Plugin).
- **CI/ctest:** `sequencer` (7 Profile × Blockgrößen 1/17/64/480/512/1000/4096 und Zufallsblöcke: identische Ereignislisten; Note-Balance; Aufbau-Gate; Stopp), `host_contract` (Prozessor mit Fake-Playhead: aus = Stille, an = Klang ≤ 1, bitidentisch bei 512/64/1000).
- **Bedienfeld** (unten im Editor, Stil Stufe 2): Blume = ein/aus, Stift-Kasten = Profil (Klick weiter, Rechtsklick zurück), gezeichneter Würfel, Kiesel-Regler „Aufbau“. Kein neues Bild-Asset (Würfel im Code gezeichnet). Nur offscreen gerendert, Maus nicht von Hand erprobt.
- **Ungehört / ungeprüft:** wie die Melodie klingt, ob FL die Playhead-Position (ppq) im Tempo liefert und bei Loop/Sprung richtig meldet, Verhalten bei Tempowechsel mitten im Block (Tempo gilt pro Block).
- **Offen:** Glide für Slide, Akzent-Filter (CC74/Velocity → Cutoff), Bass-Rhythmen, Drums. Alles Klangänderungen: warten auf Freigabe.
