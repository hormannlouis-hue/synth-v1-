# Messung Hybrid 5b

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört.

## Doppelkamm (`core2` 40 und 62)
- **Ursache:** Die Resonanzen der beiden Kämme lagen schon vorher höchstens 0,1 Cent neben dem Ton. Daneben lag die Spitze der Antwort: Der direkte Weg und die Obertöne des ersten Kamms ziehen sie zur Seite. Beim Stimmen werden deshalb jetzt Kopplung, Anteil des direkten Wegs und Länge (höchstens 1,9 Cent) zusammen gelöst.
- **Offene Ecke:** 15 Abstände, 6 Noten, 44,1, 48 und 96 kHz: höchstens 1,8 Cent (Ziel 2).
- **Alle Ecken** (15 Abstände, 7 Ecken von 20 Hz bis 20 kHz, 3 Resonanzen, 5 Noten von A1 bis C6, 3 Raten, Töne ab 100 ms): mehr als 2 Cent daneben vorher 256 von 5789, jetzt 11. Neun davon: A1, Abstand 0,79, Ecke 20 bis 200 Hz, bis 17 Cent. Zwei: C6, Abstand 0,79, 2,2 Cent.
- **Dichter abgetastet** (Abstand in Schritten von 0,01, 48 kHz): Ton 1 vorher 1347, jetzt 38 von 10807, Ton 2 vorher 1659, jetzt 119 von 8190. Der Rest sind fast nur Paare, die so dicht liegen und so kurz klingen, dass die beiden Spitzen zu einer verschmelzen.
- **Dämpfung an die Note binden** (Vorschlag des Auftrags) ausprobiert, eine bis sechs Lagen über der Note: hilft nicht, deshalb nicht eingebaut.
- **Klopfer** durch das laufende Filter: beide Töne höchstens 0,5 Cent daneben.
- **Kosten:** Eine Einstellung dauert 2,1 µs statt 0,6 µs, solange sich der Regler bewegt, und einmal bis 82 µs je Stimme, wenn er ruht.
- **Werksklänge:** Alle 337 Programme, 54 Vorlagen und derselbe Durchlauf mit 24 gehaltenen Noten sind bitgleich zu `8876d47`. Der einzige Werksklang mit Doppelkamm (PLK Zwillingssaite, Quinte) lag schon innerhalb des Ziels, und dann ändert die neue Rechnung nichts.
