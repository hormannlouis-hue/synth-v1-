# Effekt-Prototyp

Rechenvorlage zu `docs/Effekte-Plan.md`. Eigener Code, kein GPL. **Nicht als Plugin-Code übernehmen, wie er ist:** 48 kHz fest, doppelte Genauigkeit, keine Glättung bei Reglerfahrten.

- `fx2.h`: Hall 2, Modenbank, Weichen. `shimmer.h`: Oktavstufe und Shimmer-Kreis.
- `proc.cpp`: ein Effekt auf eine Datei (float32, stereo, 48 kHz): `g++ -O3 -std=c++20 proc.cpp -o proc`, dann `./proc ein.f32 aus.f32 <modus> …`. Modi: `hall`, `shimmer`, `oktave`, `koerper`, `akkord`, `band`, `phaser`, `druck`, `alt` (alter Hall). Die Ausgabe ist nur der nasse Anteil, bei `phaser` und `druck` das ganze Signal. `kanon` ist die **verworfene** erste Fassung des Melodie-Echos (klickt).
- `melodie_echo.py`: Notenlogik der neuen Fassung.
- `spektral.h`, `faltung.h`, `proc2.cpp`: zweite Runde (`docs/Effekte-2-Plan.md`). Modi: `bild`, `wisch`, `techo`, `ton`, `tonecho`, `korn`, `falt`. Nur der nasse Anteil. Der Parameter `neon` bei `korn` ist die verworfene Fassung (knackt).
- `raum_antwort.py`: Impulsantworten aus einem Klatscher oder einem Werkklang.
- `naht.patch`, `naht_test.cpp`: Fehlerkorrektur und Test für die Knackser im Einschwingen (Plan, Abschnitt 1).
