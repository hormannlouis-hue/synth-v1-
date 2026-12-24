# Messung „Effekte 2“

Auftrag „Effekte 2“, Plan `docs/Effekte-2-Plan.md`. Gemessen im Cloud-Container (Linux, 4 Kerne), Kunstsignale, 48 kHz, wo nichts anderes steht.
**Alles hier ist gemessen, nichts davon hat Louis gehört.** Verhalten in FL Studio: ungeprüft.

## 1. Grundlage (Stufe 1)
| Ziel | erreicht | |
|---|---|---|
| Alle 267 Programme bitgleich zu 7936d97 (`WTSynthMeasure <ordner> hash`) | 267 von 267 | ja |
| Unverändertes Spektrum gibt das Signal auf −90 dB genau zurück | −116 bis −139 dB (44,1 / 48 / 96 kHz, Fenster 2048 bis 8192) | ja |
| Projekt aus 7936d97 lädt mit denselben Werten | ja, alle Regler; ebenso eine gespeicherte Vorlage (Test `firstRound`) | ja |
| Bestehende Regler: Reihenfolge, Bereich, Startwert, Listenlänge | unverändert, 28 neue hinten angehängt | ja |

Das Kurzzeitspektrum (`Source/Stft.h`) nimmt für die drei festen Schrittweiten 1/4 und 1/8 des Fensters. Krumme Schrittweiten (gebraucht vom Teilton-Echo, damit die Wiederholungen auf dem Raster sitzen) geben das Signal nur auf −79 bis −82 dB genau zurück.
