# WT Synth

Wavetable-Synth als VST3 und Standalone (JUCE 9.0.7, C++20) für FL Studio unter Windows.
Oberfläche, Doku und Commits auf Deutsch, Code-Kommentare auf Englisch.

<!-- Pflege: Hier steht nur, was in fast jeder Sitzung gilt und sich nicht aus dem Code ablesen lässt.
Messwerte, Begründungen und der Stand eines Auftrags gehören ans Ende von docs/Arbeitsprotokoll.md. -->

## Wo was steht
- `docs/Arbeitsprotokoll.md`: alle Entscheidungen, Messwerte und Fallen je Auftrag (rund 140 KB). Vor einer
  Änderung mit `grep -n` nach Parameter, Klasse oder Preset suchen und den passenden Abschnitt lesen, nicht die
  ganze Datei. Spätere Abschnitte heben frühere auf. Der letzte Abschnitt nennt den Stand und worauf gewartet wird.
- Verweise auf „CLAUDE.md Abschnitt N“ in Code und Doku meinen Abschnitt N dieses Protokolls.
- Nach einem Auftrag dort einen neuen Abschnitt anhängen, nicht hier.
- Pläne: `docs/*-Plan.md`. `Motor-2-Plan.md` und `Effekte-Plan.md` gelten vor Neons PDF, `docs/Klangliste.md` gilt bei
  den Klangquellen vor `Motor-2-Plan.md`.
- `docs/code.txt` ist ein Abzug des ganzen Quelltexts. Bei Suchen ausschließen, sonst kommt jeder Treffer doppelt.

## Bauen und Testen (Linux)
Pakete wie im Linux-Teil von `.github/workflows/build.yml`. JUCE lädt CMake selbst.

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
    ctest --test-dir build --output-on-failure --parallel 4

Gemessen auf 4 Kernen (Cloud-Container): Bauen 10 min, alle Tests in Teilen parallel 9 min, also im Hintergrund starten.
ctest führt die Blöcke einzeln (`host_12`, `core_osc2`), Block 38 (alle Presets) in fünf Teilen. Ein neuer Block läuft ohne
Eintrag in `host_rest`, ein neuer Motorteil in `core_rest`. Misst er gegen die Uhr, mit `block (true)` kennzeichnen
(Effekte: `judgesTimes` in `Tests/Fx*Test.cpp`), dann läuft er allein in `host_clock`. Teile einzeln aufrufen:

    build/WTSynthHostTests blocks         # Anzahl der Blöcke
    build/WTSynthHostTests block 12       # nur Block 12 (zählt ab 0)
    build/WTSynthHostTests fx 2           # Effekte, Teil 2 (ohne Zahl: alle)
    build/WTSynthCoreTests_artefacts/Release/WTSynthCoreTests part osc2   # Namen: main() in Tests/CoreTest.cpp
    build/WTSynthFxTests through          # zweites Plugin „WT Synth FX“ (dieselben Quellen mit WTSYNTH_FX=1, siehe Source/Edition.h)

- Nach jeder Änderung an Motor oder Prozessor: alle ctest-Tests und pluginval mit Strictness 10 (Aufruf in `build.yml`).
  pluginval allein starten, nicht neben anderen Tests: Unter Last scheitert es auf Linux an einem eigenen Fehler (Protokoll 40 und 42).
- Bilder der Oberfläche: `WTSYNTH_SCREENSHOT_DIR=<ordner> build/WTSynthHostTests`
- Messbank: `build/WTSynthMeasure <ordner> <modus>`, die Modi stehen in `main()` von `Tests/MeasureBench.cpp`.

## Audio-Thread
Gilt für `processBlock` und alles, was es aufruft.
- Keinen Speicher anfordern, nichts sperren, kein `juce::String`, kein Dateizugriff. `juce::Synthesiser` nicht verwenden, es sperrt intern.
- Die Ausgabe ist bei jeder Blockgröße bitgleich. Klangzustand deshalb nur je Sample oder auf dem globalen
  16-Sample-Raster ändern, nie je Block. `setupTick` läuft bei kleinen Blöcken mehrmals je Raster: dort nichts aufsummieren.
- Neuer Zustand braucht einen Test über mehrere Blockgrößen und muss beim Notenstart und in `reset()` zurückgesetzt werden.
- Wavetables baut nur ein Thread unter `buildMutex`, nach `engine.waitUntilUnread`.

## Was gespeicherte Projekte kaputt macht
- Parameter-IDs, `PLUGIN_CODE`, `PLUGIN_MANUFACTURER_CODE` und Produktname nie ändern. Neue Parameter hinten anhängen,
  mit einer Voreinstellung, die nichts am Klang ändert.
- Programme, Kategorien und Seitennummern (`uiPage`) nur hinten anhängen. Abgelöste Presets wandern in „Archiv“ und behalten ihre Nummer.
- Einträge einer Auswahlliste nicht umsortieren. Auch Anhängen verschiebt eine in FL automatisierte Auswahl:
  neue Listen gleich mit Reserve anlegen, bestehende nur nach Rückfrage verlängern.
- In `docs/Klangliste.csv` nie die Spalte `name` ändern, daraus entsteht die Kennung in Presets und Projekten. Für die Anzeige gibt es `anzeigename`.
- Vor und nach einer Änderung am Motor `WTSynthMeasure <ordner> hash` vergleichen, auf derselben Maschine.
  Programme, die nicht gemeint waren, müssen dieselbe Prüfsumme behalten.

## Neuer Parameter
In `createLayout` anhängen, in `kCoreIds` samt Enum `CoreParam` eintragen (damit Presetwechsel und Smart Dice ihn mitnehmen;
Effektregler stehen stattdessen in `kFxParams` in `Source/FxParams.h`) und eine Kachel in `PluginEditor.cpp` geben. Der Host-Test
listet Parameter ohne Bedienelement nur als `[info]`, er schlägt deshalb nicht fehl.

## Erzeugte Dateien
Nicht von Hand ändern, sondern die Quelle ändern und neu erzeugen:
- `Source/FactoryPresets.cpp`: `python3 -I Tools/gen_presets.py Tools/preset_trim.txt`
- `Source/MelodyData.cpp`: `python3 -I Tools/gen_melody_data.py`
- `Tools/preset_trim.txt`: `Tools/calc_trims.py`, Messen und Rechnen wiederholen, bis sich nichts mehr ändert
- `Klaenge/WT-Synth-Klaenge.wtlib` und `docs/Klangquellen.md`: `Tools/werkklaenge/holen.py`, dann `bauen.py`

## Klang und Tests
- Messen ist nicht hören. Klangliches als „ungehört“ führen, bis Louis es in FL gehört hat, und die offenen
  Hörpunkte in `docs/Hoer-Checkliste.md` eintragen. Verhalten von FL als „ungeprüft“ kennzeichnen.
- Presets, die Louis gut fand, bleiben unverändert. Klangänderungen außerhalb des Auftrags vorher absprechen.
- Fehler zuerst mit einem Test auf dem alten Stand zeigen. Lässt er sich nicht zeigen: melden, nichts ändern.
- Prüfgrenzen nicht lockern, damit ein Test grün wird. Ist eine Grenze sachlich falsch, Änderung und Grund im Bericht nennen.
- Windows baut nur in der CI. MSVC-Fallen: Variablen nicht `near`, `min` oder `max` nennen, viele große Objekte in
  einer Testfunktion sprengen den Stack.

## Lizenz und öffentliches Repo
- Kein Code aus GPL- oder AGPL-Projekten (Vital, Surge, Dexed, Odin, `chowdsp_waveshapers` u. a.), nur das Verfahren in eigener
  Umsetzung. Anderer Fremdcode nur mit selbst gelesener MIT-, BSD-, zlib-, Apache- oder ISC-Lizenz und Eintrag in `THIRD_PARTY_NOTICES.txt`.
- Keine Markennamen (Moog, TB-303, Juno) in Presets und Oberfläche.
- Das Repo ist öffentlich: keine Aufnahmen von Louis, keine daraus berechneten Modelle, keine rohen Quelldateien der
  Werkklänge. Tests laufen mit Kunstsignalen. Neue Klangquellen nur nach Rückfrage, freigegeben sind die in `docs/Klangliste.md`.
