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

## Unisono (`core3` 4 bis 14)
- Lagen auf 0,01 Cent wie berechnet. Lautheit der Säge mit „Außenkopien“ von 0 bis 1 höchstens 0,11 LU anders (erlaubt 0,5).
- Seitenausgleich: Reines Abwechseln ließ links und rechts bis 47 Cent auseinander, deshalb verändert der Schalter auch die Plätze im Panorama.

## Verformer (`core3` 15 bis 34)
Störtöne aller Verformer zusammen mit starker FM, D5 bis C7:

| Verformer | mit starker FM | Bemerkung |
|---|---|---|
| alle übrigen | höchstens −50 dB | vorher bis −28 dB; die Stärke endet jetzt früher (`shaper::underFm`) |
| Umklappen | −20 dB | rau, das ist der Klang |
| Phasentreppe | −12 dB | rau, das ist der Klang |
| Pegelstufen | −30 dB | rau, das ist der Klang |

Ohne FM liegen einige alte Verformer über C5 schon immer darüber: Pulsbreite −34, Spiegel −35, Sync mit Fenster −41, Schief −42 dB. Das ist nicht geändert, sonst klängen alte Presets anders.

## Tabellen (`core3` 35 bis 46)
- Weiche Bilder: Knick an der Bildgrenze 0,0042 statt 0,1071. Acht Noten mit je fünf Kopien: 6,79 statt 4,84 % eines Kerns.
- „Original“, Verlust in der Mitte zwischen zwei Bildern im schlechtesten Zehntel (Ziel 1 dB): künstliche Klänge 0 dB, 35 Werkklänge mit sicherer Tonhöhe höchstens 0,99 dB (Erhu gestrichen). **Verfehlt** bei fünf ohne sichere Tonhöhe: Blasen 2,03, Kette 1,82, Meerestrommel 1,75, Cellogruppe Tremolo 1,63, Tagelharpa gezupft 1,33 dB.
- WAV hin und zurück: 0 Schritte Abweichung. 3154 beschädigte Dateien: Tabelle oder Meldung, nie ein Lesen über das Ende.

## Effekte (`core3` 47 bis 57)
- Spirale: jede Runde genau eine Stufe weiter, 200 ms höchstens um 1,4 ms daneben bei 44,1, 48 und 96 kHz. Unschärfe verteilt eine Runde auf 24 statt 1,8 ms, Energie +0,15 dB.
- Volle Rückkopplung, 144 Einstellungen, Regler gerissen: höchstens 1,23 bei Eingang 1,0. Nach der gemeldeten Ausklangzeit mindestens 71 dB leiser.
- „Vorn“, Betrag in Zwölfteloktaven: höchstens 0,02 dB anders (Ziel 0,5). Anteil der Energie in den ersten 20 ms:

| Quelle | vorher | mit „Vorn“ | Rechenzeit |
|---|---|---|---|
| Klatscher, 48 kHz | 15 % | 63 % | 0,56 s |
| Gong | 2 % | 46 % | 0,37 s |
| Chor Sopran | 2 % | 57 % | 0,36 s |
| Meerestrommel | 2 % | 30 % | 0,37 s |
| Klatscher, 96 kHz | 14 % | 63 % | 1,31 s |

Der längste Raum (6 s bei 96 kHz) braucht 5,7 s.

## Presets „Welle 9“, zweite Hälfte (`core2` 50)
| Preset | Mod-Rad ändert ein Band um |
|---|---|
| LED Weitwinkel | 6,8 dB |
| BAS Hohlkehle | 10,5 dB |
| LED Zinkruf | 6,0 dB |
| PAD Stopfhorn | 5,3 dB |
| PAD Weichzeichner | 5,1 dB |
| PAD Schneckenhaus | 5,5 dB |
