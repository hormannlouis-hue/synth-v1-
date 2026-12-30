# Hybrid-Prototyp

Rechenvorlage zu `docs/Hybrid-Plan.md`. Eigener Code, kein GPL. **Nicht als Plugin-Code übernehmen, wie er ist:** 48 kHz fest, Stimme für Stimme, keine Glättung bei Reglerfahrten, `tan` teils je Sample.

- `hybrid.h`: Verformer, Wellenformer mit Stammfunktion, Diffusor, gestimmter Kamm, Vokalfilter, Lorenz und Rössler, Körner je Stimme.
- `hybrid.cpp`: die Hörbeispiele und `toTable` (Aufnahme wird Wavetable). `hybrid bench` misst Störtöne und Kosten.
- `stoerton.cpp`: Vergleich zur Mip-Regel (Plan 4.1).
- `notes.py`: Notenfolgen der Beispiele, darunter das Arp-Muster.

Bauen aus dem Hauptordner:

    g++ -O3 -std=c++20 -ISource -ITools/hybrid_prototyp Tools/hybrid_prototyp/hybrid.cpp Source/Wavetable.cpp Source/WtGen.cpp Source/SpectralModel.cpp -o hybrid
    python3 -I Tools/hybrid_prototyp/notes.py
    ./hybrid falten n/arp.txt aus.f32 8.4 mit

Modi: `zerre summe|stimme`, `falten ohne|mit`, `growl ohne|mit`, `koerner <datei.f32> <Grundton> [Oktavanteil]`, `tabelle saege|<datei.f32>`, `diffusor ohne|mit`, `kamm ohne|mit`, `vokal ohne|mit`, `chaos sinus|lorenz`. Ein- und Ausgabe float32, 48 kHz, Eingabe mono, Ausgabe stereo.

**Bekannte Schwächen, im Plan gelöst:** `warp()` nutzt für „Biegen“ noch die Potenzformel und wählt die Mip-Stufe pauschal. Die richtige Fassung steht in `stoerton.cpp` (`bendE`, steilste Stelle).
