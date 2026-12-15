# Melodie-Generator im Synthesizer: Einbindung

Ziel: Das Browser-Tool "Formel-Melodie" wird ein Teil des Synthesizers (Bereich "Generator" in der Oberfläche). Das Plugin erzeugt die Melodie selbst und spielt sie mit seinen eigenen Stimmen, ohne MIDI-Datei und ohne Browser.

Stand: `core.js` ist die getestete Referenz (reine Logik, keine Oberfläche). Der Klang des Browser-Tools ist nur ein Probehören und kein Klangziel. Nichts davon wurde im Plugin gehört.

## Was zu portieren ist (core.js nach C++)

Alle Funktionen sind rein, deterministisch und haben keine Zeitabhängigkeit. Zufall kommt nur aus `mulberry32(seed)`.

- `derive(profil, rs, ts, skala)` und `build(P, base)`: erzeugen die Schleife (64 Schritte, bei manchen Profilen länger, `len` kommt aus `P.len`). Jeder Schritt: `on`, `n` (Stufe), `pitch` (MIDI), `acc`, `slide`, `long`, `gap`.
- `pickSetup(profil, seed)`: Grundton, Skala, Tempo, Swing aus dem Seed.
- `noteSteps(schritt, gate, hold)`: Notendauer in Schritten.
- `effSwing(prozent, bpm)`: Swing mit 100-ms-Grenze.
- `bassPitch`, `stabPitches`, `drumPlan`, `kickFreq`, `ghostHat`.
- Zahlen-Modus: `encodeNumber`/`fromNumber` (Basis 32, Ziffer = Stufe), `encodeSteps`/`fromSteps` (Basis 16, Ziffer = Schritt), `numberFromSource`/`stepsFromSource` (π, e, √2, Fibonacci, Primzahlen). Zahlen sind BigInt (bis etwa 130 Stellen nötig); in C++ als Ziffernfeld oder Big-Integer-Bibliothek.
- `constDigits`: π, e, √2 als Ziffernfolge (600 Stellen); in C++ am einfachsten als fest eingebauter String.

## Prüfen

`golden_vectors.json` enthält pro Profil drei Seed-Paare mit allen erwarteten Schritten, Zahlen, Quellen-Ergebnissen, Bass-/Akkord-Tönen und Drum-Werten. Der C++-Port ist richtig, wenn er für alle Fälle exakt dieselben Werte liefert (Fließkommawerte wie `effSwing` und `kickFreq` auf 1e-9). Diese Prüfung gehört als `ctest` ins Repo.

## Im Plugin

1. Generator-Zustand speichern (Profil, rs, ts, Modus, Zahl, Quelle, Stelle, Lesart, Aufbau): als Plugin-Parameter bzw. im State-Baum, damit FL das Projekt vollständig wiederherstellt.
2. Interner Sequenzer: spielt die Schritte im Host-Tempo (Transport und Takt von FL), erzeugt Noten für die Stimmen des Synthesizers. Slide = überlappende Noten mit Gleiten, Akzent = Anschlagstärke und Filter, `long` = Note hält bis zur nächsten.
3. Aufbau-Regler (0 bis 1): Schwellen Hats 0,08, Kick 0,2, Bass 0,38, Melodie 0,55, Akkorde 0,75. Optional Automatik (4 Durchgänge Anstieg, 2 Durchgänge Drop).
4. Drums und Bass gehören zum Generator nur als Vorschlag; im Plugin sind es Optionen, die der Synthesizer mit eigenen Klängen füllt.
5. Optional später: MIDI-Ausgabe der Melodie, damit FL sie auch an andere Instrumente schicken kann.

## Offen

- Die Melodien wurden nie im Plugin gehört; Profile und Gewichte sind Annahmen (siehe Konfidenz-Angaben in `profiles.json`).
- Oberfläche: Kunststil aus dem Browser-Tool (Bleistift-Meer, Vögel als Noten, Kiesel-Regler, Drehknöpfe, Blumen-Schalter). Die Bilder erzeugt Louis mit Nano Banana; Bedarf und Größen müssen aus der JUCE-Oberfläche abgeleitet werden.
