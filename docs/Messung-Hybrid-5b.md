# Messung Hybrid 5b

Gemessen im Cloud-Container am fertigen Prozessor (48 kHz), wenn nichts anderes dasteht. Alles hier ist ungehört.

## Doppelkamm (`core2` 40 und 62, `core3` 58 und 59)
- **Ursache:** Die Resonanzen der beiden Kämme lagen schon vorher höchstens 0,1 Cent neben dem Ton. Daneben lag die Spitze der Antwort: Der direkte Weg und die Obertöne des ersten Kamms ziehen sie zur Seite. Beim Stimmen werden deshalb jetzt Kopplung, Anteil des direkten Wegs und Länge (höchstens 1,9 Cent) zusammen gelöst.
- **Offene Ecke:** 15 Abstände, 6 Noten, 44,1, 48 und 96 kHz: höchstens 1,8 Cent (Ziel 2).
- **Alle Ecken** (15 Abstände, 7 Ecken von 20 Hz bis 20 kHz, 3 Resonanzen, 5 Noten von A1 bis C6, 3 Raten, Töne ab 100 ms): mehr als 2 Cent daneben vor Hybrid 5b 256 von 5789, nach Stufe 0 noch 11, nach der Prüfung **0**.
- **Zufällige Einstellungen** (nur die Formel, 10833 Töne): 79 liegen weiter daneben, meist weil zwei dicht liegende Töne zu einer Spitze verschmelzen.
- **Pegel** (Fund der Prüfung): Die gestimmte Mischung klang bei manchen Noten viel lauter oder leiser. Im Plugin laufen beide Kammschleifen in ihre Begrenzung, deshalb sagt die Formel allein den Pegel nicht voraus. Jetzt bleiben zwei Dinge nahe am Üblichen: die berechnete Lautheit und der Anteil des ersten Kamms an der Summe.

| Größter Sprung von Halbton zu Halbton, A1 bis C5, im Plugin | nach Stufe 0 | jetzt |
|---|---|---|
| Abstand 0,5, Resonanz 0,8, Ecke 1 kHz | 2,6 dB | 0,2 dB |
| Abstand 0,5, Resonanz 0,8, Ecke 3 kHz | 2,6 dB | 0,4 dB |
| Abstand 0,5, Resonanz 1,0, Ecke 3 kHz | 2,8 dB | 0,7 dB |
| Abstand 1,0, Resonanz 1,0, Ecke 1 kHz | 5,5 dB | 0,8 dB |
| Abstand 1,0, Resonanz 0,9, Ecke 3 kHz | 5,2 dB | 0,9 dB |
| Abstand 0,29, Resonanz 0,8, Ecke 1 kHz | 0,2 dB | 0,2 dB |
| Abstand 0,79, Resonanz 0,8, Ecke 1 kHz | 3,8 dB | **2,1 dB** |

- **Bleibt:** Bei leisem Eingang, langem Nachklang und bestimmten Abständen (vor allem um 0,79) sagt die Formel weiter Sprünge bis rund 15 dB voraus. Betroffen sind 0,8 % der zufälligen Einstellungen mit mehr als 1 dB. Dort hat die Suche keine Mischung gefunden, die 2 Cent und gleichen Pegel zusammen hält; die Stimmung geht vor.
- **Dämpfung an die Note binden** (Vorschlag des Auftrags) ausprobiert, eine bis sechs Lagen über der Note: hilft nicht, deshalb nicht eingebaut.
- **Klopfer** durch das laufende Filter: beide Töne höchstens 1,0 Cent daneben.
- **Kosten:** im Mittel 3,0 µs je Einstellung, höchstens rund 80 µs, einmal je Stimme, wenn der Regler ruht (beste von fünf Messungen, 20000 zufällige Einstellungen; Stand nach Stufe 0 auf derselben Maschine: 2,0 und 93 bis 108 µs). Einzelne Messungen schwanken im Container stark.
- **Werksklänge:** Alle 337 Programme, 54 Vorlagen und derselbe Durchlauf mit 24 gehaltenen Noten sind bitgleich zu `8876d47`. Der einzige Werksklang mit Doppelkamm (PLK Zwillingssaite, Quinte) lag schon innerhalb des Ziels, und dann ändert die neue Rechnung nichts.

## Unisono (`core3` 4 bis 14)
- Lagen auf 0,01 Cent wie berechnet. Lautheit der Säge mit „Außenkopien“ von 0 bis 1 höchstens 0,11 LU anders (erlaubt 0,5).
- **Verfehlt, zusammen mit FM:** sieben Kopien, 25 Cent, C5, „Außenkopien“ 0 gegen 1: „Durch Null“ 0,4 +1,6 dB, „Exponentiell“ 0,4 −2,4 dB, „Amplitude“ 0,7 +2,5 dB, mit dem Sub als Quelle +1,2 dB. Bei 0,6 sind es höchstens 0,6 dB. Gemessen über 60 Noten, jede gleich. Ursache (aus Messung und Code geschlossen): Jede Kopie startet in einer eigenen, festen Phase, und die FM-Quelle läuft fest mit. Deshalb klingt jede Kopie dauerhaft anders laut, und die mittlere allein ist nicht so laut wie der Durchschnitt. Ein Ausgleich müsste die Lautheit jeder Kopie laufend berechnen und ist nicht gebaut.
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
- Volle Rückkopplung, 144 Einstellungen, Regler gerissen: höchstens 1,23 bei Eingang 1,0. Nach der gemeldeten Ausklangzeit mindestens 71 dB leiser, seit der Prüfung auch, wenn die Matrix „Zeit“ oder „Unschärfe“ bewegt (72 dB; vorher waren es 7).
- „Vorn“, Betrag in Zwölfteloktaven: höchstens 0,02 dB anders (Ziel 0,5). Anteil der Energie in den ersten 20 ms:

| Quelle | vorher | mit „Vorn“ | Rechenzeit |
|---|---|---|---|
| Klatscher, 48 kHz | 15 % | 63 % | 0,56 s |
| Gong | 2 % | 46 % | 0,37 s |
| Chor Sopran | 2 % | 57 % | 0,36 s |
| Meerestrommel | 2 % | 30 % | 0,37 s |
| Klatscher, 96 kHz | 14 % | 63 % | 1,31 s |

Der längste Raum (6 s bei 96 kHz) braucht 5,7 s. Wird das Plugin währenddessen geschlossen, bricht die Rechnung ab: 0,3 bis 0,4 s statt bis zum Ende der Rechnung.

## Presets „Welle 9“, zweite Hälfte (`core2` 50)
| Preset | Mod-Rad ändert ein Band um |
|---|---|
| LED Weitwinkel | 6,8 dB |
| BAS Hohlkehle | 10,5 dB |
| LED Zinkruf | 6,0 dB |
| PAD Stopfhorn | 5,3 dB |
| PAD Weichzeichner | 5,1 dB |
| PAD Schneckenhaus | 5,5 dB |

## Endstand
- **Prüfsummen** (337 alte Programme, 54 Vorlagen, dazu mit 24 gehaltenen Noten, zusammen 782 mit allen Durchläufen): alle gleich. Auch die sechs neuen Presets klingen nach den Behebungen bitgleich wie nach Stufe 5.
- **Befehle** (`callgrind`, 43 alte Programme gegen `27f42e6`): im Mittel −0,02 %, ohne PLK Zwillingssaite +0,17 %, höchstens +1,29 % (Programm 304). Grenze 2 % im Mittel. Nach den Behebungen an acht Programmen nachgezählt: sieben gleich, PLK Zwillingssaite +0,8 %.
- **Tests:** 552 von 552. pluginval 10 im Container für beide Plugins beim ersten Lauf grün. Latenz 38.
- **Windows-Zeitmessung** (Lauf 52423196129, Stand `df59a3e` gegen `27f42e6`): im Mittel über 13 Fälle +1,4 %. Ausreißer ist Blockgröße 1 mit +5,5 %, bei den übrigen Fällen +0,4 bis +1,8 %. Verglichene Prüfsummen (Programme 0 bis 282) alle gleich.

Schwerster Block „Welle 9“, 16 Tasten, 64 Samples, Grenze 35 %:

| Preset | schwerster Block, Windows-CI |
|---|---|
| BAS Eisenherz | 4,9 % |
| BAS Dampfhammer | 6,9 % |
| BAS Kettenbiss | 4,2 % |
| LED Lichtbogen | 5,6 % |
| PAD Wandelgang | 23,8 % |
| PLK Zwillingssaite | 19,0 % |
| LED Weitwinkel | 5,3 % |
| BAS Hohlkehle | 5,8 % |
| LED Zinkruf | 4,4 % |
| PAD Stopfhorn | 18,6 % |
| PAD Weichzeichner | 22,1 % |
| PAD Schneckenhaus | 19,0 % |
