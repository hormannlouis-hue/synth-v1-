# Messung Motor 3

Auftrag vom 23.12. (Stand davor: f421be5). Alles hier ist gemessen, nichts ist gehört.

## 1. Breite und Oszillator 2

**Neue Regler** (alle neutral voreingestellt, Reiter „Osz 2“): `osc2_unison` (1–5), `osc2_detune` (0–100 ct), `osc2_spread`, `osc2_pan`, `voice_width` („Breite“), `voice_spread` („Akkord auffächern“).

**Wie die Breite arbeitet.** Oszillator 1 und 2 drehen gegenläufig nach links und rechts, der leisere weiter als der lautere, damit die Mitte in der Mitte bleibt. Dazu liest Osz. 1 die Tabelle etwas weiter oben, Osz. 2 etwas weiter unten (±0,06, beim Puls die Pulsbreite). Was dann noch bis zum Ziel fehlt, kommt aus einem Allpass, der mit der Note mitläuft und nur ins Seitensignal geht: Die Mono-Summe behält ihr Spektrum. Ist ein Klang durch sein Unisono schon breit, wird nur der Rest aufgefüllt.

**Bass bleibt mono.** Der Seiten-Hochpass `side_mono_hz` (150 Hz) sitzt dahinter und gilt für alles. Er nimmt grundtonlastigen Klängen mehr Seite weg als hellen. Deshalb misst der Tabellenbau jetzt den Grundtonanteil je Tabellenplatz mit, und die Breite gleicht den Verlust aus (höchstens Faktor 1,5).

### Werks-Presets ohne Effekte, Breite 1

Vorher (Breite 0) sind LED Nachtzug, Zwielicht und Quinthorn exakt mono. Gehaltene Note, 1 bis 5 s nach dem Anschlag. Zielwerte: Seite/Mitte −8 bis −4 dB, Mono-Verlust höchstens 2 dB, Korrelation unter 150 Hz mindestens 0,9.

| Preset | Seite/Mitte C2 | C3 | C4 | C5 | größter Mono-Verlust dB | kleinste Korrelation < 150 Hz |
|---|---|---|---|---|---|---|
| LED Nachtzug | −10,4 | −8,8 | −6,9 | −6,7 | 0,84 | 0,991 |
| LED Zwielicht | −5,5 | −5,0 | −4,7 | −5,5 | 1,27 | 0,968 |
| LED Quinthorn | −11,7 | −8,4 | −7,3 | −6,5 | 0,88 | 0,960 |
| INIT Kern | −13,4 | −9,3 | −6,5 | −6,2 | 0,94 | 0,989 |
| PAD Moosgrund (0: −15,4 / −10,2 / −7,2 / −6,8) | −10,6 | −6,5 | −5,8 | −5,6 | 1,06 | 0,940 |
| LED Rohrblatt | −6,1 | −4,8 | −4,5 | −6,5 | 1,32 | 0,995 |

- **Ziel erreicht** ab C4 bei allen sechs, bei C3 bei drei von sechs.
- **Abweichung:** Bei C3 und tiefer bleiben dunkle Klänge darunter (C3 bis −9,3 dB). Der Grundton von C3 (131 Hz) liegt unter der Ecke des Bass-Mono-Filters; mehr Breite dort hieße, den Bass aus der Mitte zu nehmen.
- **Links/rechts** ungleich laut um höchstens 2,5 dB (Zwielicht bei C2: 3,6 dB), weil die beiden Oszillatoren verschieden hell sind und auf verschiedenen Seiten stehen.
- **Pegel:** Breite 1 macht tiefe Noten (C2) bis 1,7 dB leiser, ab C4 höchstens 1,5 dB Unterschied.

Zwölf Testklänge (ein Oszillator, Paare, Puls, PM, Sync, Unisono, „Lebendig“ mit Leiter v2) bei vier Noten stehen im Test `WTSynthCoreTests part image`. Die Teiltöne der beiden Seiten unterscheiden sich im Mittel um 4,7 dB und mehr, es ist also nicht nur ein Pegelunterschied.

### Jeder Regler, 0 gegen 1

| Regler | Änderung |
|---|---|
| Osz. 2 Unisono 1 → 5 | 0,7 dB (Mix), 2,8 (PM), 3,8 (Ring), −12,5 (Sync), bezogen auf den Klang selbst |
| Osz. 2 Verstimmung 0 → 25 ct | 0,0 dB (also so groß wie der Klang selbst) |
| Osz. 2 Unisono-Breite 1 | Seite/Mitte −8,6 dB statt mono |
| Osz. 2 Panorama ±1 | ±3,6 dB links gegen rechts |
| Akkord auffächern 0 → 1, fünf Töne | Seite/Mitte mono → −6,9 dB, Mono-Verlust 0,8 dB; eine einzelne Note bleibt bitgleich |

Bei Sync ist das Unisono am schwächsten: Alle Kopien werden vom selben Oszillator 1 zurückgesetzt und behalten dieselbe Tonhöhe, nur die Klangfarbe streut.

**Bitgleich:** alle 179 Programme (Prüfsummen gegen f421be5).

## 2. Oszillator 3 und Phasenmodulation

**Neue Regler** (neutral voreingestellt, Reiter „Osz 2+3“): `osc3_level`, `osc3_table` (0 = Rauschen, 1 = Classic, danach wie `osc2_table`), `osc3_pos`, `osc3_semi` (−24 bis +48), `osc3_fine`, `osc3_route` (Mix / PM auf Osz. 1 / PM auf Osz. 2), dazu die PM-Hüllkurve `pm_env_amt`, `pm_env_a` (ms), `pm_env_d` (ms bis −60 dB).

- **Kette:** 3 auf 2 auf 1, wenn Osz. 2 selbst auf „PM on Osc 1“ steht. Steht er auf Mix, verbiegt Osz. 3 nur ihn.
- **Mix:** Osz. 3 kommt vor der Breite dazu und nimmt am Raumbild von Osz. 1 teil.
- **Rauschen:** weißes Rauschen hinter einem Tiefpass (12 dB/Okt.), der mit der Note mitläuft. Position 0 = eine Oktave über dem Grundton, 1 = offen. Der Pegel bleibt über Farbe und Tastatur gleich.
- **PM-Hüllkurve:** wirkt auf **alle** PM-Tiefen (eingebauter Sinus `pm_depth`, Osz. 2, Osz. 3). Anstieg 0 heißt: Schon das erste Sample ist hell.

### Aliasing

Schlechtester Bin neben den Teiltönen in dB gegen den stärksten, 44,1 kHz, Filter offen (`WTSynthCoreTests measure osc3`). −93 bis −98 ist die Messgrenze.

| Aufbau | C4 aus / 2x | C5 aus / 2x | C6 aus / 2x |
|---|---|---|---|
| Osz. 3 im Mix, Säge +12 | −93 | −97 | −93 |
| 3 auf 1, Sinus 1:1 oder 1:2, voller Pegel | −93 / −93 | −97 / −97 | −93 / −93 |
| 3 auf 1, Sinus 1:4, Pegel 0,5 | −97 / −97 | −93 / −93 | −71 / −89 |
| 3 auf 1, Träger Säge, 1:1, voller Pegel | −87 / −93 | −71 / −83 | −52 / −66 |
| Kette 3-2-1, Pegel 0,5 / 0,6 | −93 / −93 | −97 / −97 | −93 / −93 |
| Kette 3-2-1, voller Pegel, 1:2 | −95 / −95 | −56 / −71 | −30 / −48 |

Nur die Kette mit voller Tiefe bei C6 bleibt über −60 dB. Das ist ein Extremfall; mit halber Tiefe ist sie sauber.

**2x nur wenn aktiv:** Das doppelte Tempo läuft nur, solange ein Weg mit PM an ist (und `osc_os` an). Im Mix und als Rauschen läuft Osz. 3 einfach.

### CPU

Nur der Motor, ms je Sekunde Audio (10 = 1 % eines Kerns), bester von fünf Läufen, dieser Container; Streuung zwischen zwei Läufen bis 20 %.

| Aufbau | 8 Stimmen | 16 Stimmen |
|---|---|---|
| Osz. 1 allein | 21 | 40 |
| + Osz. 2 im Mix | 38 | 77 |
| + Osz. 3 im Mix | 62 | 106 |
| + Osz. 3 als Rauschen | 62 | 102 |
| 3 auf 1, 2x aus | 44 | 85 |
| 3 auf 1, 2x an | 48 | 114 |
| Kette 3-2-1, 2x an | 75 | 158 |
| Kette + Breite + „Lebendig“ + Leiter v2 | 179 | 321 |

### Prüfung

Alle 179 Programme sind bitgleich zum Stand davor (Prüfsummen `f421be5`, lokal Linux/GCC). Host-Tests 39 von 39 Blöcken, Motor-Tests vollständig. pluginval (Stufe 10): 29 von 30 Läufen „SUCCESS“, einer brach unter „Fuzz parameters“ mit einem Speicherfehler ab und ließ sich in den 29 weiteren Läufen nicht wiederholen (Ursache offen).

## 3. Bewegung

**Neu:** 16 statt 8 Verbindungen, LFO 3 (sieben Formen), zwei Hüllkurven je Note, zwei gezeichnete Kurven, ein Step-Modulator. Alles hängt an einer Verbindung im Reiter „Modulation“; ohne Verbindung ist die Ausgabe bitgleich.

| Baustein | Was er kann |
|---|---|
| Kurve 1 und 2 | 2 bis 16 Punkte, Biegung je Abschnitt, Schleifenanfang, Takt 1/16 bis 8 Takte oder frei in Hz; laufend mit dem Host, je Note, oder je Note einmal |
| Schritte | 1 bis 32, 1/32 bis 1 Takt je Schritt, Glättung, Swing 50 bis 75 %, gleiche drei Abläufe |
| Muster vorschlagen | Euklid, Fibonacci modulo n, Collatz, Pi; jeder Klick eine andere Variante |
| Melodie folgen | Töne der Melodie-Seite mit versetzter Länge (16 wird 13, 8 wird 5, 32 wird 29), tiefster gespielter Ton −1, höchster +1 |
| Neue Ziele | Breite, Osz-3-Pegel, -Tonhöhe, -Position, alle PM-Tiefen, „Lebendig“, Hall-Zeit |

**Zur versetzten Länge:** Die Melodien der Melodie-Seite sind 64 bis 128 Schritte lang (4 bis 8 Takte). 13 Schritte laufen also gegen den Takt (16) und gegen die Schleife; beides trifft sich erst nach 13 Durchläufen wieder.

### Messung (`WTSynthCoreTests part motion`, `WTSynthHostTests movement`)

- **Jeder Regler wirkt:** 0 gegen 1 ändert das Signal um mindestens −22,9 dB (Ausklang der Hüllkurven, am wenigsten) und bis +1,4 dB (PM-Tiefen). Zwei Formen von LFO 3 liegen sich am nächsten: Sinus und Dreieck, −23 dB.
- **Am Takt:** Bei 120 und 133,7 BPM, auch bei Start mitten im Takt, beginnt jeder Schritt auf seinem Sechzehntel. Nach einem Sprung des Hosts stimmt die Kurve sofort wieder.
- **Blockgröße:** alle Quellen in allen Abläufen, als Quelle und als „Via“, mit gestohlenen Stimmen, bitgleich; ebenso durch das ganze Plugin (512, 1000, 64, 17), Host laufend und gestoppt.
- **Keine Speicheranforderung** im Audio-Weg (gezählt, nicht nur gelesen).
- **Hall-Zeit als Ziel:** 0,9 s nach dem Ton ist der Hall um 111 / 57 / 30 dB gefallen (halbe, eingestellte, doppelte Zeit).

**Grenzen.** Die gezeichneten Werte (122 Punkte und Schritte) stehen nicht in der Automationsliste des Hosts. „Melodie folgen“ zieht nach einem Melodiewechsel bis 0,1 s später nach. Die Hall-Zeit ist ein Ziel für alle Stimmen zusammen und nimmt bei Quellen je Note das pegelgewichtete Mittel.

## 4. Oberfläche

- **Ringe:** Jeder Regler, den eine Verbindung bewegt, zeigt den Weg als Spur (am Knopf ein Bogen, am Schieber ein Band) und einen hellen Punkt dort, wo er gerade steht. Der Weg kommt aus allen Verbindungen auf dieses Ziel, bei Kurven und Schritten aus dem, was wirklich gezeichnet ist. Ist „Via“ belegt, reicht die Spur bis zum größten möglichen Ausschlag.
- **Quelle ziehen:** Unten auf den Detailseiten stehen 17 Quellen. Eine davon auf einen umrandeten Regler ziehen legt die nächste freie Verbindung mit Tiefe 0,3. Dieselbe Paarung ein zweites Mal belegt keine zweite. Sind alle 16 belegt, wird nichts überschrieben. Auf der Synth-Seite erscheint die Leiste erst nach Klick auf „Modulation“.
- **Tiefe:** rechte Maustaste auf dem bewegten Regler halten und ziehen (mit Umschalt feiner). Der Regler selbst bleibt stehen.
- **Zeichnen:** Punkt ziehen, an der Linie ziehen (Biegung), Doppelklick setzt oder entfernt einen Punkt; Balken mit einem Strich über mehrere Schritte.
- **Lesbarkeit:** Auf der Wiese lag der Kontrast dunkler Schrift stellenweise bei 2,4 zu 1. Schriftfarbe und Untergrund richten sich jetzt nach der gemessenen Helligkeit des Bildes an dieser Stelle (Ziel 5 zu 1).

Geprüft mit künstlichen Mausereignissen im Host-Test und auf Bildern aller Seiten (Linux, ohne Fenster). In FL und von Hand mit der Maus ist nichts davon erprobt. **Ziele ohne Ring:** Tonhöhe, Panorama und „alle PM-Tiefen“ haben keinen eigenen Regler, sie gehen nur über die Tabelle.
