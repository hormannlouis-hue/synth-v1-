# Messung: 2×-Oversampling der Oszillator-Extras (Warp, PM, Sync, Ring)

Alle Zahlen: **gemessen**, **ungehört**. Erzeugt mit `WTSynthMeasure <dir> os` und `... oscpu`; Tabellenform wie *Oszillator-Extras: Aliasing* in `Messung-Paket2.md` (Engine direkt, 44,1 kHz, Wavetable-Position 2/3, Filter offen, FFT 32768 Blackman-Harris, schlechtester Bin außerhalb der Teiltöne re stärkstem Teilton in dB; Sync ×1,5: Teilton-Raster f0/2). **Vorher** = Schalter `osc_os` aus (Schalter-Aus-Pfad ist der bisherige Code, die Vorher-Werte stimmen mit den Infozeilen des heutigen RenderTests überein), **nachher** = an (Voreinstellung). **Die Vorher-Werte weichen von denen in `Messung-Paket2.md` ab** (z. B. Warp C2 −58 statt −52, PM 2:1 C4 −90 statt −66). **Ursache, per Gegenmessung belegt** (RenderTest-Infozeilen, je ein eigener Build der Commits 15601e4 = Messung-Paket2.md, cf698e1 = unmittelbar vor und 3609f75 = der Commit „Neon review part A“): bei 15601e4 und cf698e1 identisch (Warp 1,0 C2…C6 −52/−46/−40/−37/−29, PM 2:1 −92/−92/−66/−56/−37, Sync ×1,5 −57/−52/−45/−40/−35); bei 3609f75 schon exakt die heutigen Werte (Warp −58/−53/−46/−39/−29, PM 2:1 −92/−96/−90/−73/−48, Sync ×1,5 −62/−56/−49/−44/−39). Alles Spätere (Teil E Tabellenpegel, Teil B, 16 Stimmen, `out_trim`) ändert diese Zeilen nicht. Der Commit 3609f75 enthält zwei Änderungen: (A3) das doppelte Sigma der Tabellen (erzeugte Tabellen trugen sinc², die klassische Tabelle kein Sigma), das die Mip-Stufen aller Tabellen verändert, und (A4) die Sprunghöhe des Hard-Sync-Resets als Grenzwert am Reset-Zeitpunkt (eine Zeile in `SynthEngine.h`). **Warp und PM kommen nicht aus dem Sync-Pfad, ihre Verbesserung (Warp C2 +6 dB, PM 2:1 C4 +24 dB) kann daher nur von A3 stammen**; der Sync-Fix erklärt nur Sync-Zeilen, und bei Sync ×1,5 (+4…+5 dB) lässt sich der Anteil von A3 und A4 nicht trennen (kein Build nur mit A4 gemessen). Die Vorher/Nachher-Spalten hier gelten für denselben Stand und vergleichen nur den Schalter `osc_os`; die Vorher-Werte stimmen mit den Infozeilen des heutigen RenderTests überein.

## Aliasing (C2 … C6 = Noten 36, 48, 60, 72, 84)

| Extra | Variante | C2 | C3 | C4 | C5 | C6 | schlechtester Bin C2..C4 |
|---|---|---|---|---|---|---|---|
| Phase Warp 1,0 | vorher (aus) | -58.1 | -52.8 | -46.3 | -38.6 | -28.8 | -46.3 |
|  | nachher (2x) | -65.7 | -60.2 | -53.8 | -46.0 | -38.1 | -53.8 |
| Hard Sync x1,5 | vorher (aus) | -61.6 | -56.0 | -49.4 | -43.6 | -39.0 | -49.4 |
|  | nachher (2x) | -69.2 | -63.5 | -56.9 | -51.0 | -48.4 | -56.9 |
| PM 2:1 Tiefe 0,6 | vorher (aus) | -91.9 | -96.2 | -89.9 | -72.9 | -48.3 | -89.9 |
|  | nachher (2x) | -91.9 | -96.2 | -92.1 | -82.3 | -57.6 | -91.9 |
| PM 1:1 Tiefe 1,0 | vorher (aus) | -91.9 | -93.9 | -92.2 | -93.8 | -61.4 | -91.9 |
|  | nachher (2x) | -91.9 | -93.9 | -92.1 | -93.8 | -70.8 | -91.9 |
| Hard Sync x2 | vorher (aus) | -96.5 | -92.1 | -96.2 | -92.1 | -97.0 | -92.1 |
|  | nachher (2x) | -96.5 | -92.1 | -96.2 | -92.0 | -97.0 | -92.1 |
| Ring x2 | vorher (aus) | -92.5 | -96.3 | -92.2 | -96.2 | -92.0 | -92.2 |
|  | nachher (2x) | -92.5 | -96.3 | -92.2 | -96.2 | -92.1 | -92.2 |

## CPU-Zeit (nur Engine, 16 Stimmen × Unisono 7, Block 512, 48 kHz)

Bester von 3 Läufen, Wanduhr, nicht deterministisch, auf diesem Container-Kern; nur Richtwert, kein Maß für Louis' Rechner. Ohne FX (die laufen unabhängig von den Extras, siehe `cpu`-Modus in Messung-Schritt1.md).

| Konfiguration | osc_os | ms pro s Audio | Kern-Anteil |
|---|---|---|---|
| keine Extras | - | 141.7 | 14.2 % |
| nur Warp 1,0 | aus | 162.8 | 16.3 % |
| nur Warp 1,0 | 2x | 330.0 | 33.0 % |
| nur Sync x1,5 | aus | 168.4 | 16.8 % |
| nur Sync x1,5 | 2x | 398.1 | 39.8 % |
| nur PM 2:1 | aus | 291.9 | 29.2 % |
| nur PM 2:1 | 2x | 633.5 | 63.3 % |
| alle Extras | aus | 366.9 | 36.7 % |
| alle Extras | 2x | 719.3 | 71.9 % |
