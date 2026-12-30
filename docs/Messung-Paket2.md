# Messung Paket 2 (Klangcharakter)

Alle Zahlen: gemessen (Testlauf bzw. `WTSynthMeasure`), **ungehört**. Quelle der Testzahlen: `Tests/RenderTest.cpp` und `Tests/HostContractTest.cpp`, Abschnitte „Paket 2“.

## Werks-Presets vor/nach Paket 2
Die drei Werks-Presets sind unverändert (Paket 2 setzt alle neuen Regler im Preset auf „aus“). Bench-Gegenprobe (Fat Saw Bass, C2): Spitze −6,2 dBFS, RMS −19,1 dBFS, Crest 8,6 dB, H2 −3,3 / H3 −13,5 dB: **identisch zu Paket 1** (`docs/Messung-Paket1.md`). Neue Regler auf Standard ⇒ Ausgabe bitgleich zu vorher (die bestehenden Blockgrößen-/Pegeltests laufen unverändert grün).

## Wavetables (30 Tabellen, 32 Frames)
| Kennzahl | Wert |
|---|---|
| deterministisch (gleicher Seed) | ja, bitgleich; anderer Seed ändert die Morph-Tabellen |
| DC, Spitze | DC < 1e-5, Spitze ≤ 0,98 in jedem Frame |
| RMS-Spreizung innerhalb einer Tabelle | höchstens 7,9 dB (Tilt Open/Close), sonst ≤ 8,1 dB (schmaler Puls); Spitzenbremse |
| Energie über Oberton 900 | ≤ −50 dB (Tilt), meist ≤ −57 dB |
| größter Sprung zwischen Nachbar-Frames | 0,62 × RMS (Pulse Narrowing) |
| Mip Stufe 0 gegen Basis-Frame | −100,9 dB Fehler |
| Lautstärke über alle 31 Tabellen (Note 48, Pos. 0,5) | −37,8 … −29,3 dBFS RMS (8,5 dB Spanne) |

## Oszillator-Extras: Aliasing (Säge, schlechtester inharmonischer Bin re stärkstem Teilton, dB)
| Fall | Note 36 | 48 | 60 | 72 | 84 |
|---|---|---|---|---|---|
| Phase Warp 1,0 | −52 | −46 | −40 | −37 | −29 |
| PM 1:1 Tiefe 1 | −92 | −94 | −92 | −83 | −48 |
| PM 2:1 Tiefe 0,6 | −92 | −92 | −66 | −56 | −37 |
| Hard Sync ×2 / ×3 (ganzzahlig) | ≤ −92 | | | | |
| Hard Sync ×1,5 | −57 | −52 | −45 | −40 | −35 |
| Ringmod ×2 | ≤ −92 | | | | |

Testgrenzen (C2–C4, Regressionsschutz): Warp −38, PM 1:1 −80, PM 2:1 −60, Sync ganzzahlig −80, Sync ×1,5 −44, Ring −80. 2×-Oversampling wurde später nachgebaut (Schalter `osc_os`), Vorher/Nachher in `Messung-Paket2-OS.md`; Stand dieser Tabelle: ohne Oversampling (begründet in CLAUDE.md §17); Entscheidung nach Gehör.

## Weitere Messwerte
- Zweites Filter: Flanke 2 Oktaven über dem Cutoff Ladder −50 dB, Sallen-Key −25 dB; Resonanz 0,9: Ladder −13,0 dB Durchlasspegel, Sallen-Key +0,2 dB; Accent-Speicher: 4. Akzent 1,6 dB heller als der 1.
- Chorus/Disperser (Note 72): Seite/Mitte −210 → −9,6 dB (Chorus) / −6,5 dB (Disperser), Mono-Summe Chorus −2,4 dB; Bass-Sinus (Note 28) ±0,00 dB, Seite −68 dB.
- Unisono: Pegelschwankung bei Drift 6 ct, 5 Stimmen 3,1 dB (Schwebung).
