# Hybrid-Ausbau: Stand je Zeile der Gesamtliste

## Schlussbilanz des Hauptplans (Hybrid 1 bis 5b)

Alle 83 Zeilen aus `docs/Hybrid-Plan.md`, Abschnitt 9, sind entschieden: **59 fertig, 24 entfallen** (davon bleiben 5, wie sie schon waren), **keine offen**. „Fertig“ heißt gebaut und geprüft, nicht gehört. Die letzte Spalte nennt Datei und Stelle, per Skript am Quelltext nachgesehen. Commits aus der Zeit vor dem Hybrid-Ausbau sind nicht einzeln genannt.

Offen ist nur noch, was kein Test beantworten kann:
- **Hören:** alles, was mit „ungehört“ markiert ist, der Reihe nach in `docs/Hoer-Checkliste.md`.
- **FL Studio:** kein Handgriff ist dort ausprobiert, auch WT Synth FX nicht.
- **Verfehlte Ziele, mit Zahl:** „Außenkopien“ zusammen mit FM ändern die Lautheit um bis zu 2,5 dB statt höchstens 0,5 (Hybrid 5b, Stufe 2). „Original“, fünf Werkklänge ohne sichere Tonhöhe verlieren 1,33 bis 2,03 dB statt höchstens 1 (Stufe 3).

| Liste | Stand | Bemerkung | Beleg im Code |
|---|---|---|---|
| 1.1 Reines 64 Bit, VST3 | fertig, war vorhanden | JUCE, Windows und Linux in der CI | `CMakeLists.txt`: `FORMATS` |
| 1.1 Mac, ARM, weitere Formate | entfallen | Louis arbeitet unter Windows in FL; kein Testgerät. CLAP brächte in FL nichts Hörbares | – |
| 1.1 Effekt-Version | fertig (Stufe 7) | WT Synth FX, eigene Kennung `Wts2`. Ungehört, in FL ungeprüft | `Source/Edition.h`: `kFxEdition` |
| 1.1 Alte Presets klangtreu | fertig, war vorhanden | Prüfsummen, Archiv | `Tests/MeasureBench.cpp`: `stealHashReport` |
| 1.2 Gepacktes Presetformat, eigene Klänge im Projekt | fertig, war vorhanden | zlib + Base64, bis 4 Aufnahmen und Raumaufnahmen | `Source/PluginProcessor.cpp`: `getStateInformation` |
| 1.2 Skin-System | entfallen | die gezeichnete Oberfläche ist die Signatur | – |
| 1.2 Slicing-Fenster | fertig (214d1e9) | Seite „Körner“: Schnitte im Bild ziehen, setzen, löschen; „Als Melodie“ zum Ziehen nach FL. Scheiben ungehört | `Source/PluginEditorKorn.h`: `sch_n` |
| 1.2 Multisample-Befehle (SFZ) | entfallen | bis 4 Aufnahmen in verschiedenen Höhen gehen schon; Instrumentenpakete spielt FL besser | – |
| 1.2 Legato nach Anschlag, Haltepedal-Option, „In Matrix zeigen“ | entfallen, bleibt wie es ist | Legato und Haltepedal vorhanden; Legato nach Anschlag entfällt laut Plan | `Source/SynthEngine.h`: `setSustainPedal` |
| 1.2 MPE-Slides | entfallen | FL gibt kein MPE aus. Ungeprüft, Stand der eigenen Recherche vom 15.12. | – |
| 1.2 Fünf Ansichten | fertig | Reiter in fünf Gruppen und zwei Zeilen, dazu „Körner“, „Tabelle“, „Makros“, „Chaos + LFO“, „Weg“, „Arp“, „Stimmung“, „FM + Formen“ und „Unisono“ | `Source/PluginEditor.cpp`: `Verformer` |
| 1.2 Acht Makros sichtbar | fertig (Hybrid 4, Stufe 2) | Seite „Makros“: Grit, Motion und Makro 3 bis 8, mit Namen, die im Projekt stehen. Ungehört | `Source/PlayParams.h`: `srcMacro3` |
| 1.3 Stimmen, Wege, None als Modulator | fertig (a39f2d8) | Wege je Quelle, „Nur Modulator“; seit Hybrid 2 auch für die Körner (`way_korn`) | `Source/HybridParams.h`: `wyModOnly` |
| 1.3 Transponieren und Skala am Eingang | fertig (Hybrid 4, Stufe 5) | Louis, 28.12.: „In der Tonleiter spielen“. Das Transponieren entfällt, das macht FL | `Source/PlayParams.h`: `play_scale` |
| 1.3 Drei Busse, Direct Out | fertig (0c4729a) | Hauptweg, Weg A und B, zehn Plätze; der alte Send bleibt | `Source/WayParams.h`: `way_b_hp` |
| 1.4 Grenze Stimme / Summe | fertig (261b6dc) | volle Zerre je Note und Filter als Effekt | `Source/NoteDrive.h`: `class Channel` |
| 2.1 Bandbegrenzte Tabellen | fertig, war vorhanden | 2048 Werte, 19 Mip-Stufen mit weicher Überblendung (feiner als die Liste), bis 64 Bilder | `Source/Wavetable.h`: `readMorphMip` |
| 2.1 256 Bilder | entfallen | mit Überblendung hört man ab etwa 64 keinen Gewinn, Speicher und Ladezeit vervierfachen sich. Annahme, nicht gehört | – |
| 2.1 Aliasing bei Verformern | fertig (97a9088) | doppelte Rate, Stammfunktion bei Faltern | `Source/Shaper.h`: `underFm` |
| 2.2 Good / High / Ultra, „Render High“ | entfallen | Doppelte Rate, vierfache beim Falter und ADAA laufen schon immer dort, wo sie nötig sind. Ein anderer Klang im Export als beim Hören wäre schlechter | – |
| 2.2 Zwei Threads, keine internen | fertig, war vorhanden | nur Laden und Messen laufen im Hintergrund | `Source/PluginProcessor.cpp`: `setNonRealtime` |
| 2.2 OpenGL abschalten | entfallen | das Plugin benutzt kein OpenGL | – |
| 2.3 Kennlinien 1 bis 8 | entfallen | Eigenheiten des Vorbilds. Unsere Pegel sind je Preset gemessen und angeglichen | – |
| 3.1 Drei Oszillatoren frei stimmbar | entfallen, bleibt wie es ist | Halbtöne und Cent reichen laut Plan | `Source/PluginProcessor.cpp`: `osc3_semi` |
| 3.1 Tastenverfolgung abschalten | fertig (214d1e9), weicht ab | kein eigener Schalter: Scheiben spielen immer in Originalhöhe, Körner und Band folgen der Taste | `Source/KornVoice.h`: `kmSlices` |
| 3.2 Fünf Engines | fertig (214d1e9) | Körner, Band und Scheiben als vierte Quelle. Band und Scheiben ungehört | `Source/KornVoice.h`: `class Voice` |
| 3.3 Weiche Zwischenbilder | fertig, war vorhanden | überall; seit Hybrid 5b auf Wunsch über vier statt zwei Bilder (`wt_smooth`). Ungehört | `Source/Wavetable.h`: `readSoft` |
| 3.3 Spektrales Morphen | fertig, war vorhanden | Bank „Core“ mit gemeinsamen Phasen; eigene Tabellen ebenso | `Source/WtGen.cpp`: `flatPhases` |
| 3.3 Teilton-Editor, Formeln, Import, Einfrieren | fertig (214d1e9) | Seite „Tabelle“. Formeln in üblicher Schreibweise (x, w, y, z, q), siehe Plan 5.5. Formel und Handzeichnung ungehört | `Source/OwnTable.cpp`: `fromFormula` |
| 3.3 Sechs Import-Verfahren zur Wahl | fertig (Hybrid 5b, Stufe 3), weicht ab | zwei Verfahren statt sechs: „Aus Klang“ (Teiltöne) und „Original“ (echte Wellenzüge mit Phasen), dazu WAV-Tabellen laden und sichern. Ungehört | `Source/OwnTable.cpp`: `fromSoundOriginal` |
| 3.3 Sprachausgabe als Tabelle | entfallen | Vokalfilter und Aufnahmen können mehr | – |
| 3.3 Unisono bis 16 | entfallen | 7 reichen; die Liste rät selbst zu 3 bis 5, und „zu breit“ war Louis' Kritik am Fat Saw | – |
| 3.3 Verstimmkurven, Breite | fertig (Hybrid 5b, Stufe 2) | `uni_shape`, `spread`, dazu sechs Verteilungen, Pegel der Außenkopien, Seitenausgleich. Ungehört | `Source/UniShape.h`: `curveAt` |
| 3.3 Stapel (12, 12+7) | fertig (5f4f7e6) |  | `Source/HybridParams.h`: `usMiddle24` |
| 3.3 Startphasen | fertig, war vorhanden | `phase_mode`, `phase_angle`, `sub_phase`, Weiterlaufen | `Source/PluginProcessor.cpp`: `phase_angle` |
| 3.3 Zwei Verformer | fertig (97a9088, Hybrid 5b Stufe 2) | je zwei für Oszillator 1 und 2, 20 Arten; fünf davon neu und ungehört | `Source/Shaper.h`: `wkCurve2` |
| 3.3 PD / FM / AM / RM über Kreuz | fertig (Hybrid 5a, Stufen 2 und 3) | vier Arten FM und die Rückkopplung von Filter 1, neben PM, Ring, Sync und Kette. Ungehört | `Source/OscFm.h`: `Loop` |
| 3.4 Multisample | entfallen, bleibt wie es ist | 1 bis 4 Höhen je Klang, jetzt auch für Körner und Band | `Source/SpectralModel.h`: `zones` |
| 3.4 Sample, Slices, Tailed Loop | fertig (214d1e9) | „Tailed Loop“ heißt „Schwanz“. Ungehört | `Source/KornParams.h`: `band_loop` |
| 3.4 Granular | fertig (214d1e9) | Quelle „Körner“; Klangfarbe im Prototyp gehört | `Source/KornParams.h`: `korn_size` |
| 3.4 Spectral | fertig, war vorhanden | Motor 2: Tempo frei, Formant, Dehnen, Gerade/Ungerade, Morph A>B; Effekt „Spektral“ | `Source/SpectralVoice.h`: `tempo` |
| 3.4 Spektralgrenzen, Maske, Vocoder | entfallen | Vokalfilter, Formantregler und Morph A>B decken den hörbaren Teil | – |
| 3.4 Bilder als Spektrum | entfallen | selten musikalisch, viel Aufwand | – |
| 3.4 Sub mit 6 Wellen | fertig (5f4f7e6) | sechs Formen | `Source/HybridParams.h`: `sub_ext` |
| 3.4 Rauschen als Sample, Klick | fertig, war vorhanden | Rauschen mit Farbe und Hochpass, Klick; Geräusche über Werkklänge | `Source/SynthEngine.h`: `noiseCol` |
| 4.1 Zwei Filter, Reihe / parallel | fertig (a39f2d8) | Reihe und nebeneinander, Balance | `Source/HybridParams.h`: `flt_route` |
| 4.1 100 Modelle | fertig (99f26f5, Hybrid 5a Stufe 4) | 20 Arten; kein Sammeln um der Zahl willen. Sechs davon neu und ungehört | `Source/HybridParams.h`: `kNumFilterKinds` |
| 4.1 Lage, Anteil und Pegel je Filter | fertig (a39f2d8) | Balance und Wege; Stereo-Versatz der Ecke entfällt | `Source/HybridParams.h`: `flt_bal` |
| 4.1 Gezeichnetes Morph-Filter (8 Bänder, X/Y) | entfallen | „Wandler“ und „Vokal“ sind stufenlos; Zeichnen kostet Rechenzeit und Bedienung | – |
| 4.1 Clean Mode | entfallen | Filter 1 ist bis zur Resonanzspitze sauber | – |
| 4.1 Phase, Spektrum im Bild | fertig (99f26f5) | Kurve je Art, Laufzeit beim Diffusor | `Source/PluginEditor.cpp`: `lateness` |
| 4.2 Sends je Quelle | fertig (0c4729a) | sieben Quellen je Weg, auch die Körner | `Source/WayParams.h`: `sa_korn` |
| 4.2 „Env 1 Ignore“ | entfallen, bleibt wie es ist | über Wege und Env 3/4 auf Pegel | `Source/HybridParams.h`: `way_o1` |
| 4.3 Splitter | fertig (0c4729a) | Bandwahl je Platz: Höhen, Tiefen, Mitte, Seiten; der saubere Sub dreht mit | `Source/WayParams.h`: `fx_split` |
| 4.3 Frequenzschieber, Faltung, EQ, Kompressor, 3-Band, Phaser, Flanger, Chorus, Delay, Hall | fertig, war vorhanden | dazu Rotor, Tremolo, Transienten, Klangkörper, Akkordhall, Melodie-Echo; Frequenzschieber seit Hybrid 5b mit Zeit und Unschärfe. Ungehört | `Source/FxMotion.h`: `ShiftLoop` |
| 4.3 Utility, Filter-FX, zweite Zerre, Kennlinie zeichnen | fertig (Stufe 5) | dazu EQ 2, Sinusfalter, Gleichrichter, Nulldurchgang; Zerre 2 ohne „Oktave“, die braucht die Note | `Source/WayFx.h`: `class FilterFx` |
| 4.3 Faltung mit Minimalphase für Drums | fertig (Hybrid 5b, Stufe 4) | Schalter „Vorn“ am „Eigenen Raum“, für Lautsprecher und Körper. Der Hochpass bei 180 Hz bleibt, für Kicks also weiter Diffusor und Transienten. Ungehört | `Source/RoomResponse.cpp`: `toFront` |
| 4.3 Unbegrenzt duplizieren | entfallen | jeder Regler müsste vervielfacht werden; zweite Zerre und EQ genügen für die Rezepte der Liste | – |
| 5.1 Hüllkurven | fertig (Hybrid 4, Stufe 3) | Halten, gemeinsames Tempo, Zeiten nach Songtempo, Ausklangform, Filter auch gebunden neu. Ungehört | `Source/PlayParams.h`: `amp_hold` |
| 5.1 10 LFOs, Pfad, Chaos, S&H | fertig (Hybrid 4, Stufe 2) | 6 LFOs, 2 Chaos, gezeichneter Weg. Chaos als Prototyp gehört, Rest ungehört | `Source/PlayParams.h`: `path_form` |
| 5.1 Kurvenpunkte modulieren | fertig (Hybrid 4, Stufe 3) | Louis, 28.12.: je Kurve ein beweglicher Punkt (Ziele 88 bis 91). Ungehört | `Source/PlayParams.h`: `curve1_pt` |
| 5.1 LFO als Wavetable | fertig (Hybrid 4, Stufe 2) | Louis, 28.12.: LFO 4 bis 6 spielen „Eigene 1 bis 4“, je Umlauf ein Bild. Ungehört | `Source/PlayMoves.h`: `kNumLfoTables` |
| 5.2 Remap, Aux | fertig (Hybrid 4, Stufe 3) | Biegung und Kennlinie für Verbindung 17 bis 24. Die alten 16 bleiben, wie sie sind | `Source/PlayParams.h`: `_map` |
| 5.2 Wechsel, Zufall je Ziel, Stimmenzahl, Voice-Cards | fertig (Hybrid 4, Stufen 2 und 3) | Wechsel, Würfel, Stimme Nr., Aktive Stimmen, Klangkarte; Klangkarten auch als Regler. Ungehört | `Source/PlayParams.h`: `karten` |
| 5.2 Ziele Makro, Hüllkurvenbiegung, Neustart; Makro einbacken | entfallen | Verbindungen auf Verbindungen machen Klänge schwer lesbar; Abklingzeit als Ziel kommt (85) | – |
| 5.2 Tonfrequente Matrix | entfallen | Raster 16 Samples; dafür PM, Ring, Sync | – |
| 5.2 Mikrotonal | fertig (Hybrid 4, Stufe 5) | vier Stimmungen, eigene aus `.scl`. Akkordhall bleibt gleichstufig. Ungehört | `Source/PlayParams.h`: `tuning_root` |
| 5.3 Clip-Sequenzer | fertig (Hybrid 4, Stufe 5) | acht Melodie-Plätze, Wechsel am Taktanfang | `Source/PlayParams.h`: `gen_mem` |
| 5.3 Arp mit Mustern, Strum | fertig (Hybrid 4, Stufe 4) | 24 Werkmuster, 4 eigene, Zeichenseite. „Vierzehn“ als Prototyp gehört, Rest ungehört | `Source/ArpPattern.h`: `struct ArpPattern` |
| 5.3 Zwölf Arp-Plätze auf Tasten, Falten | entfallen, bleibt wie es ist | `arp_pat` lässt sich automatisieren | `Source/PlayParams.h`: `arp_pat` |
| 5.3 MIDI-Ausgang | entfallen | ändert den Aufbau des Plugins in alten Projekten. Ziehen nach FL geht schon | – |
| 5.3 Zonen | fertig (Hybrid 4, Stufe 5) | sechs Quellen, Tasten hart, Anschlag über acht Stufen. Ungehört | `Source/PlayParams.h`: `ZoneSource` |
| 5.3 32 Stimmen | entfallen | 16 + 8 Echo-Stimmen; Begrenzung und Vorrang fertig (Hybrid 4, Stufe 5) | – |
| 6.1 Zerre je Note | fertig (261b6dc) |  | `Source/HybridParams.h`: `vs_type` |
| 6.2 Vier Bassregeln | fertig (261b6dc, 15f1ae4) | `vs_hp` und `o_fund` dazugekommen | `Source/HybridParams.h`: `o_fund` |
| 6.3 Mehrere sanfte Zerren, Hochpass davor | fertig (Stufe 5) | Zerre 2, Hochpass davor, mit Schieflage auch dahinter | `Source/WayParams.h`: `zr2_hp` |
| 6.4 Mikro-Tonhöhe, Klick | fertig, war vorhanden | `pitch_env_*`, `mod_env_pitch`, Klick | `Source/PluginProcessor.cpp`: `pitch_env` |
| 6.4 Anschlag auf Ecke und Abklingen | fertig (Hybrid 4, Stufe 3) | Abklingzeit als Ziel 85. Ungehört | `Source/PlayParams.h`: `ptFltDecay` |
| 6.4 Raum auf Bussen | fertig (0c4729a) | auf einem Weg ist nur der nasse Teil zu hören | `Source/FxChain.h`: `wetOnly` |
| 6.5 Chaos, Klangkarten | fertig (Hybrid 4, Stufen 2 und 3) | Drift und „Lebendig“ bleiben daneben | `Source/PlayParams.h`: `chaos` |
| 7 Vier Rezepte | fertig (Hybrid 4, Stufe 6) | Welle 5 bis 8 | `Source/FactoryPresets.h`: `Welle` |
| 8.1 Lastgleichung | fertig, war vorhanden | Auftrag „Tempo“; Körner gedeckelt | `Tests/MeasureBench.cpp`: `cpuReport` |
| 8.2 Sechs Hebel | fertig (Hybrid 4, Stufe 5) | Einfrieren, Filter als Effekt, `poly_max` | `Source/PlayParams.h`: `poly_max` |

## Was außerhalb der Liste dazukam
| Punkt | Stand |
|---|---|
| „Grundton weg“ (`o_fund`, Plan 4.8) | fertig (15f1ae4) |
| „Tabelle A wird B“ (Plan 4.5) | fertig (5f4f7e6) |
| Presets „Welle 5“ (Plan 4.7) | fertig (d220fc6), ungehört bis auf den Prototyp |
| Rohklang-Speicher, Originale im Projekt (Plan 5.1) | fertig (214d1e9) |
| Presets „Welle 6“ (Plan 5.4) | fertig (a3377d4), vier aus den Hörproben, acht ungehört |
| Klangkarten, Zonen, Stimmung (Plan 7) | fertig (Hybrid 4, Stufen 3 und 5), ungehört |
| Oszillator bewegt Filter 1 (`f1_fm`, Plan 6.5 A) | fertig, ungehört |
| Zerre je Note „Oktave“ (Plan 6.5 B) | fertig, ungehört |
| „Unten schmaler“ (`uni_low`, Plan 6.5 C) | fertig, ungehört |
| Sechzehn Vorlagen mit Wegen (Plan 6.2) | fertig (Stufe 6), ungehört bis auf den Geister-Weg |
| Presets „Welle 7“ | fertig (Stufe 6), ungehört; LED Geisterzug ist dem gehörten Prototyp nachgebaut |
| Mono-Knopf (Plan 6.5 D) | fertig (Stufe 5) |
| WT Synth FX (Plan 6.3) | fertig (Stufe 7), ungehört, in FL ungeprüft |
| Original mitgeben (`fx_thru0` bis `9`) | fertig (Hybrid 4, Stufe 0); LED Geisterzug und Vorlage „Geister-Weg“ jetzt in der Kette der Hörprobe. Neu eingestellt, ungehört |
| Spielen in der Tonleiter, Beugen nach unten (Plan 7.6) | fertig (Hybrid 4, Stufe 5), ungehört |
| Presets „Welle 8“ (Plan 7.5) | fertig (Hybrid 4, Stufe 6): vier Flächen mit Chaos, vier Arps, vier Schichtungen. Bewegung von „PAD Wetterleuchten“ und Muster von „ARP Vierzehnender“ als Prototyp gehört, sonst ungehört |

## Abweichungen in Hybrid 4
| Punkt | Wie gebaut | Grund |
|---|---|---|
| Chaos Y | y/26,5 wie im Auftrag; der Prototyp nutzte z, (z − 24)/17 | Der Auftrag gilt. Der Unterschied steht in `docs/Messung-Hybrid-4.md` |
| Arp-Muster, Notenlänge und Richtung | gelten nur ohne Muster, der Regler tritt zurück | Ein Muster hat eigene Längen und nennt die Taste selbst |
| Gezeichneter Weg | die 48 Zahlen der Zeichnung sind nicht automatisierbar | sonst stünden 48 weitere Regler in FL; Form, Tempo und Takt sind automatisierbar |
| Tonleiter | bleibt beim Presetwechsel stehen, die Stimmung wechselt mit | Tonart und Skala gehören zum Song, die Stimmung zum Klang |
| Eigene Stimmung | der Grundton liegt in der Oktave um C5 (FL-Zählung), `.kbm` wird nicht gelesen | eine Datei genügt; Zuordnungen lädt sonst niemand |
| Aktive Stimmen | zählt die Hüllkurven, eine Taste = 0, acht = 1 | so bleibt ein Einzelton unverändert, und das Ausklingen springt nicht |
| Melodie-Echo, geklaute Stimmen | behoben (Hybrid 5a, Stufe 0), bei jeder Blockgröße bitgleich | Von Louis freigegeben. Welche Klänge sich ändern, steht unten bei Hybrid 5a |

## Hybrid 5a: Klangkern 2
Auftrag und Bauweise: Plan, Abschnitt 13. Grundlinie ist der Stand nach Stufe 0. Alles Klangliche ist ungehört.

| Punkt | Stand |
|---|---|
| Stufe 0, Melodie-Echo | fertig. `untilStart` läuft auch über die Echo-Stimmen. Test vorher rot (ab 1,577 s, größte Abweichung 0,034 und 0,020), jetzt bei 1, 17, 64 und 512 bitgleich. Verglichen: 331 Programme, 54 Vorlagen auf drei Programmen, dazu alles mit 24 gehaltenen Noten. Geändert haben sich genau zwei: die Vorlagen „Sequenzkanon“ und „Akkordfächer“ |
| Stufe 1, Parameter und Ziele | fertig. 13 Parameter in `Source/CoreParams2.h` ganz am Ende, Ziele 92 bis 96, eigener Reiter „FM + Formen“ (Seite 23). Alle 770 Prüfsummen wie nach Stufe 0 |
| Stufe 2, Frequenzmodulation | fertig. `Source/OscFm.h`, Tests `core2` 2 bis 23. Tonhöhe höchstens 2 Cent daneben (Ziel 2), Störtöne höchstens −87 dB bis C6 (Ziel −70). „Geklemmt“ hatte erst −58 dB, weil die Kennlinie knickt: Sie wird jetzt über jeden Schritt gemittelt. Alle 770 Prüfsummen wie nach Stufe 0. Ungehört |
| Stufe 3, Rückkopplung Filter 1 auf Oszillator 1 | fertig. `ofm::Loop` in `Source/OscFm.h`: ein eigenes Filter in der Schleife, halbes Sample für halbes Sample mit dem Oszillator. Tests `core2` 24 bis 35. Bei 0,3 mindestens 98 % der Energie auf den Obertönen (Ziel 90), höchstens 0,04 Cent daneben, Störtöne höchstens −87 dB bis C6. Bei Resonanz ab 0,5 waren es erst 55 %: Ein Teil dessen, was die Resonanz anhebt, wird jetzt in der Schleife abgezogen. Alle 770 Prüfsummen wie nach Stufe 0. Ungehört |
| Stufe 4, sechs Filterarten | fertig, für Filter 1, Filter 2 und das Effekt-Modul „Filter“ (Liste hat Reserve). Tests `core2` 36 bis 49. Leiter höchstens 0,00007 neben der auskonvergierten Lösung (Ziel 0,0005), Formwandler höchstens +5,8 dB (Ziel 6), Farbe in der Mitte bitgleich, Doppelkamm höchstens 2 Cent daneben. Alle 770 Prüfsummen wie nach Stufe 0. Ungehört |
| Stufe 5, Presets „Welle 9“ | fertig: BAS Eisenherz, BAS Dampfhammer, LED Lichtbogen (FM), BAS Kettenbiss (Rückkopplung), PAD Wandelgang („Formwandler“), PLK Zwillingssaite („Doppelkamm“). 337 Programme. BAS Dampfhammer nach der Prüfung mit tieferer Ecke, damit das Mod-Rad wirkt. Test `core2` 50: Mod-Rad ändert bei allen ein Band um mindestens 3,3 dB. Rechenzeit der alten Programme im Mittel +0,31 %, höchstens +0,68 %. Ungehört |
| Stufe 6, Prüfung | fertig. Eine Runde, acht belegte Funde, alle behoben, Tests `core2` 51 bis 61 vorher rot (Protokoll 52). Alle 770 Prüfsummen weiter wie nach Stufe 0. Voller Testlauf 476 von 476. Ungehört |

## Hybrid 5b: Klangkern 2, zweiter Teil
Auftrag und Bauweise: Plan, Abschnitt 14. Grundlinie ist der Stand nach Stufe 0. Alles Klangliche ist ungehört.

| Punkt | Stand |
|---|---|
| Stufe 0, Doppelkamm stimmen | fertig. Töne, die mindestens 100 ms klingen, über 15 Abstände, 7 Ecken, 3 Resonanzen, 5 Noten und 3 Raten: vorher 256 von 5789 mehr als 2 Cent daneben, jetzt 0 (nach Stufe 0 noch 11, der Rest fiel mit der Behebung in Stufe 6). Alle 776 Prüfsummen sind gleich geblieben, auch PLK Zwillingssaite: Deren Quinte lag schon richtig, und die neue Rechnung lässt dann alles, wie es ist. Anders klingen nur eigene Klänge mit Doppelkamm, die vorher danebenlagen. Tests `core2` 40 und 62, `core3` 58 und 59 |
| Stufe 1, Parameter und Ziele | fertig. Neun Parameter in `Source/CoreParams3.h` ganz am Ende, Ziele 97 bis 100, eigener Reiter „Unisono“ (Seite 24). Die drei Effektregler laufen auch in WT Synth FX und in den Vorlagen mit. Tests `core3` 0 und 1. Alle Prüfsummen wie nach Stufe 0 |
| Stufe 2, Unisono und Verformer | fertig, ungehört. `Source/UniShape.h`: sechs Verteilungen, Außenkopien, Seitenausgleich. Lagen auf 0,01 Cent wie berechnet, Lautheit der Säge höchstens 0,11 LU anders (erlaubt 0,5). Der Seitenausgleich verändert auch die Plätze im Panorama: reines Abwechseln ließ links und rechts bis 47 Cent auseinander. Bei zwei und drei Kopien gibt es nichts auszugleichen. Fünf neue Verformer; „Umformen“ nimmt die gezeichneten Kurven (`Source/DrawnCurve.h`) und gleicht den Pegel laufend aus. „Nur gerade“ macht Klänge ohne gerade Teiltöne (Sinus, Rechteck) leise oder stumm, das liegt in der Sache. Mit starker FM über C5 enden die Stärken jetzt früher (`shaper::underFm`): höchstens −50 dB Störtöne bei D5 bis C7, vorher bis −28. Ausgenommen sind die rauen: „Umklappen“ −20, „Phasentreppe“ −12, „Pegelstufen“ −30 dB. Mit Amplituden-FM so viel wie ohne FM, und da liegen „Pulsbreite“, „Spiegel“, „Sync mit Fenster“ und „Schief“ über C5 schon immer bei −34 bis −42 dB: nicht geändert. Tests `core3` 2 bis 34. Alle 782 Prüfsummen wie nach Stufe 0 |
| Stufe 3, Tabellen | fertig, ungehört. „Weiche Bilder“ (`wt_smooth`) liest eine Kurve durch vier Bilder: Knick an der Bildgrenze 0,004 statt 0,107. Kosten: acht Noten mit je fünf Kopien 6,8 statt 4,8 % eines Kerns (Container). „Original“ nimmt echte Wellenzüge mit Phasen (`own::fromSoundOriginal`): Von 40 geprüften Werkklängen bleiben alle 35 mit sicherer Tonhöhe im schlechtesten Zehntel unter 1 dB Verlust. Ziel verfehlt bei den fünf ohne sichere Tonhöhe: Blasen 2,03, Kette 1,82, Meerestrommel 1,75, Cellogruppe Tremolo 1,63, Tagelharpa gezupft 1,33 dB. WAV-Tabellen laden und sichern (`Source/TableFile.cpp`), 3154 beschädigte Dateien abgefangen, hin und zurück ohne Abweichung. Formeln: neu `in`, `sel`, `sum`, `avg`, `asinh`, `acosh`, `atanh`, `mod`, `clamp`, `atan2`, `**`, `rrnd`, `rfix`. `rand` bleibt, wie es ist. Was `in` und `sel` in fremden Programmen genau bedeuten, ist nicht nachgelesen: Hier ist `in` der Inhalt des Platzes im selben Bild, `sel` das an den Balken gewählte Bild. Tests `core3` 35 bis 46 |
| Stufe 4, Effekte | fertig, ungehört, auch in WT Synth FX. Frequenzschieber: „Zeit“ und „Unschärfe“ in der Rückkopplung (`ShiftLoop` in `Source/FxMotion.h`). Jede Runde liegt genau eine Stufe weiter, bei 44,1, 48 und 96 kHz gleich lang (höchstens 1,4 ms daneben). Bei Zeit 0 und Unschärfe 0 bitgleich zu vorher. Volle Rückkopplung, 144 Einstellungen, Regler gerissen: höchstens 1,23 bei Eingang 1,0, nach der gemeldeten Ausklangzeit mindestens 71 dB leiser. „Vorn“ für den eigenen Raum (`toFront` in `Source/RoomResponse.cpp`): Betrag in Zwölfteloktaven auf 0,02 dB erhalten (Ziel 0,5), in den ersten 20 ms liegen 30 bis 63 % der Energie statt 2 bis 15. Rechenzeit 0,4 bis 1,3 s, beim längsten Raum (6 s bei 96 kHz) 5,7 s im Container. Beim Drehen und bei Presets im Hintergrund, beim Start des Audios wartet das Plugin darauf wie schon bei aufgenommenen Räumen. Zwei Vorlagen: „Spirale aufwärts“, „Spirale abwärts“ (56). Alle 782 alten Prüfsummen unverändert. Tests `core3` 47 bis 57 |
| Stufe 5, Presets „Welle 9“ | fertig, ungehört. Sechs dazu, zusammen zwölf, 343 Programme: LED Weitwinkel (Unisono „Super“ mit Seitenausgleich), BAS Hohlkehle („Nur ungerade“), LED Zinkruf und PAD Stopfhorn („Original“ aus Cyborg Zink und Horn gestopft), PAD Weichzeichner (Formel mit weichen Bildern), PAD Schneckenhaus (Spirale). Alle auf −22,5 LU. Das Mod-Rad ändert bei jedem ein Band um mindestens 5,1 dB. Test `core2` 50 |
| Stufe 6, Prüfung | fertig. Eine Runde, sieben belegte Funde: vier behoben (Tests `core3` 58 bis 61 vorher rot), die Lastspitze beim Stimmen nur leicht gesenkt. „Außenkopien“ mit FM sind als verfehltes Ziel genannt, eine Abweichung von höchstens 3e-8 bei FM mit dem Sub gab es schon vorher (Protokoll 53). Alle 782 alten Prüfsummen gleich, auch die der sechs neuen Presets seit Stufe 5. Voller Testlauf 552 von 552, pluginval 10 für beide Plugins grün. |
