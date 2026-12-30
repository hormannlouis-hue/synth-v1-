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

## 5. Bibliothek, Welle 2

32 neue Presets am Ende angehängt, Programme 179 bis 210 (**211 Programme** = 3 + 208): 10 Leads, 8 Flächen, 5 Spacey, 5 Tasten und Glocken, 4 Arp/Sequenz, keine Bässe. Jedes nutzt mindestens zwei der neuen Bausteine. Keine Core-Tabelle kommt öfter als viermal vor (ein reiner Sinus zählt nicht mit).

Seite/Mitte ohne Effekte bei C3 / C4 / C5 in dB. „Gehalten“ ist die Lautheit eines gehaltenen C4 in LU mit allen Effekten, gemittelt über 2 s nach dem Anstieg (Flächen und Spacey 4 s). „5 Töne“ ist die Spitze des Akkords C3-G3-C4-E4-G4 bei Anschlag 127 ohne Begrenzer in dBFS, Arpeggiator aus.

| Preset | Idee | Bausteine | Seite/Mitte | Gehalten | 5 Töne | nächster Nachbar (dB) |
|---|---|---|---|---|---|---|
| LED Nordwind | kalter Wind, Obertöne kommen und gehen über zwei Takte | Breite, Osz. 3 (Rauschen), Kurve | −9,1 / −8,2 / −7,9 | −25,7 | −15,9 | 6,13 (LED Sturmfront) |
| LED Glutfaden | glüht beim Anschlag auf und kühlt ab | Breite, Osz. 3 als PM | −6,9 / −7,6 / −11,2 | −24,3 | −17,3 | 5,44 (SAW Ring Edge) |
| LED Scherenschnitt | schmal und scharf, 13 Schnitte gegen den Takt | Osz. 3, Schritte | mono | −24,1 | −17,0 | 7,35 (LED Nachtzug) |
| LED Zitterpappel | Zittern setzt spät ein, in Lautstärke, Atem und Breite | Breite, Osz. 3 (Rauschen) | −7,6 / −5,9 / −4,1 | −24,2 | −16,3 | 9,86 (LED Scherenschnitt) |
| LED Doppelhelix | zwei Stränge laufen gegeneinander | Breite, zwei Kurven | −10,6 / −9,9 / −9,8 | −24,0 | −13,8 | 9,17 (LED Nachtzug) |
| LED Stahlseil | angeschlagenes Seil, das nach dem Schlag ausschwingt, Kette 3 auf 2 auf 1 | Osz. 3 als PM-Kette, Kurve | −8,2 / −5,2 / −5,0 | −25,0 | −14,5 | 5,55 (LED Brandung) |
| LED Waldhorn | schmal, erst Atem, dann Ton von unten | Osz. 3 (Rauschen), Kurve | mono | −24,9 | −14,6 | 6,11 (Echo Bass) |
| LED Leuchtspur | jede Note schießt an ihren Platz, eine Quinte leuchtet mit | Breite, Osz. 3, Kurve | −11,3 / −7,8 / −6,3 | −24,9 | −17,1 | 6,21 (LED Nachtzug) |
| LED Brandung | Akkord-Lead, rollt zweimal je Takt zurück | Breite, Kurve | −8,0 / −6,8 / −8,3 | −24,5 | −5,8 | 5,08 (LED Flackerlicht) |
| LED Flackerlicht | flackert nach den Ziffern von Pi | Breite, Osz. 3, Schritte | −5,4 / −5,3 / −6,9 | −23,9 | −14,5 | 5,08 (LED Brandung) |
| PAD Weitblick | so weit wie möglich, öffnet über vier Takte | Breite, Osz. 3, Kurve | −9,9 / −5,9 / −6,0 | −26,3 | −8,0 | 7,23 (PAD Samtpfote) |
| PAD Nebelbank | Nebel, der sich über acht Takte verdichtet | Breite, Osz. 3 (Rauschen), Kurve | −8,0 / −9,2 / −12,2 | −25,7 | −6,6 | 6,51 (SPC Raumfahrer) |
| PAD Samtpfote | dunkel, nach zwei Sekunden kommt eine Oktave darunter hervor | Breite, Osz. 3 | −11,9 / −10,5 / −8,9 | −26,5 | −7,2 | 5,24 (PAD Cellobogen) |
| PAD Gezeiten | Helligkeit und Breite schwellen gemeinsam | Breite, Kurve | −12,3 / −11,2 / −10,1 | −25,9 | −7,3 | 5,05 (PAD Morgenrot) |
| PAD Kathedrale | Pfeifen und Stimmen im Steinraum | Breite, Osz. 3 | −7,5 / −6,3 / −7,3 | −27,4 | −9,6 | 5,51 (INIT Kern) |
| PAD Windharfe | Osz. 3 zupft eine Linie aus Obertönen | Breite, Osz. 3, Schritte | −6,7 / −6,6 / −6,2 | −25,2 | −7,0 | 5,17 (PAD Dunst) |
| PAD Polarnacht | Licht über dunklem Himmel, nur aus PM | Breite, Osz. 3 als PM, Kurve | −6,9 / −6,6 / −7,2 | −25,4 | −4,9 | 5,92 (PAD Samtpfote) |
| PAD Herbstlaub | keine zwei Noten gleich, unregelmäßiger Wind | Breite, Schritte | −8,2 / −9,2 / −11,3 | −25,0 | −5,9 | 5,77 (LED Funkenflug) |
| SPC Raumfahrer | Funkverkehr: Rauschstöße durch einen langsamen Chor | Breite, Osz. 3 (Rauschen), Schritte | −6,4 / −6,3 / −6,9 | −25,6 | −6,5 | 6,48 (LED Nordwind) |
| SPC Zeitlupe | jede Note schwillt an wie ein Band rückwärts | Breite, zwei Kurven | −5,4 / −5,3 / −5,0 | −28,1 | −5,4 | 6,79 (PAD Morgenrot) |
| SPC Quallentanz | kurzer Stoß, langes Gleiten | Breite, Osz. 3, zwei Kurven | −8,6 / −8,8 / −10,4 | −25,6 | −5,1 | 6,99 (LED Flackerlicht) |
| SPC Echolot | ein Ping, die Tiefe antwortet in anderer Farbe | Breite, Osz. 3 als PM, Schritte | −5,9 / −6,3 / −7,4 | −26,9 | −5,8 | 8,40 (ARP Raum neu) |
| SPC Kometenschweif | heller Kopf, sinkender Staub | Breite, Osz. 3 (Rauschen) | −9,2 / −5,9 / −7,2 | −25,3 | −5,9 | 7,02 (LED Leuchtspur) |
| KEY Mondklavier | leise rund, laut klingelnd | Breite, Osz. 3 als PM | −12,9 / −12,9 / −6,5 | −29,8 | −2,4 | 8,16 (ECH Skank) |
| KEY Glasklavier | Hämmer auf Glas, weit offen | Breite, Osz. 3 als PM | −6,0 / −4,9 / −8,2 | −29,3 | −3,7 | 5,82 (PLK Zupfdraht) |
| KEY Holzorgel | Holzpfeifen mit Anblasgeräusch | Breite, Osz. 3 (Rauschen), Kurve | −14,0 / −10,1 / −10,5 | −26,3 | −7,4 | 5,00 (LED Atemrohr) |
| BEL Turmuhr | heller Schlag, langes dunkles Summen | Breite, Osz. 3 als PM | −5,7 / −5,7 / −7,0 | −28,1 | −6,4 | 12,53 (SPC Kometenschweif) |
| BEL Schneekugel | kleine Glocken, ungleichmäßiges Glitzern | Breite, Osz. 3, Schritte | −7,1 / −5,9 / −6,4 | −28,4 | −6,1 | 8,55 (PLK Metallstab) |
| ARP Murmelbahn | Akzente auf 13, Noten auf 16 | Breite, Osz. 3, Schritte | −7,2 / −7,6 / −9,1 | −28,3 | 0,8 | 5,38 (ARP Raum neu) |
| ARP Kolibri | Zweiunddreißigstel, von einer Kurve geführt | Breite, Kurve | −5,2 / −5,2 / −5,9 | −25,5 | 0,8 | 6,44 (LED Nordwind) |
| ARP Uhrwerk | hackt gehaltene Akkorde, ohne Arpeggiator | Breite, Osz. 3 (Rauschen), Schritte, Kurve | −10,4 / −8,6 / −8,3 | −27,7 | −3,7 | 7,09 (LED Nordwind) |
| ARP Spiegelsaal | Osz. 3 springt in Quinten und Oktaven | Breite, Osz. 3, Schritte | −11,7 / −7,0 / −7,4 | −29,0 | 0,5 | 6,71 (ACD Bass neu) |

- **Breite der Leads:** acht liegen bei allen drei Noten über −12 dB (schmalster Wert −11,3, Leuchtspur bei C3), Scherenschnitt und Waldhorn sind mit Absicht mono. Größter Mono-Verlust der Welle 1,4 dB (Zitterpappel).
- **Breite muss hörbar sein:** Ein neuer Test dreht bei jedem Preset, das „Breite“ nutzt, den Regler auf 0. Bei Stahlseil, Brandung und Gezeiten änderte sich dabei fast nichts, weil ein breites Unisono alles verdeckte. Bei Brandung und Gezeiten ist das Unisono jetzt schmaler, Stahlseil nutzt statt Unisono und Breite eine Kurve als zweiten Baustein. Jetzt mindestens 1,2 dB.
- **Mono-Prüfung:** Die bestehende Prüfung aller Presets fand zwei neue, die in Mono zu schwach waren (Glutfaden 0,77 der Kanallautstärke statt mindestens 0,85, Quallentanz mit Hall 0,65 statt 0,70). Beide sind jetzt schmaler, Quallentanz hat weniger Hall.
- **Tasten und Glocken:** Anschlag 30 gegen 120 ändert die Lautstärke um 5,0 bis 10,0 dB und verschiebt den Schwerpunkt der Teiltöne um 0,33 bis 0,67 Oktaven nach oben (Test über das ganze Spektrum: mindestens 0,30).
- **Mod-Rad und Motion** verändern jedes Preset um mindestens 1 dB. Bei sechs Presets lag das Mod-Rad im ersten Entwurf darunter, später auch einmal Motion (Raumfahrer); geändert wurden die Presets, nicht die Grenze.
- **Niveau:** Referenz −22,5 LU, alle 32 innerhalb ±3 LU. Gehaltene Töne liegen innerhalb jeder Gruppe höchstens so weit auseinander: Leads 1,8, Flächen 2,4, Spacey 2,8, Tasten und Glocken 3,5, Arp 3,5 LU (Ziel 4). Dafür sind Holzorgel und Uhrwerk 1,5 dB leiser gestellt (`LESS` in `Tools/calc_trims.py`).
- **Zusammen mit den älteren Presets derselben Kategorie:** Lead 2,1, Flächen und Spacey 3,9, Arp/Tasten/FX 4,8 LU. Das letzte verfehlt das Ziel wegen ARP Regentropfen (−30,3) und BEL Pure FM (−29,3) am leisen Ende; sie bleiben unverändert, weil bestehende Programme bitgleich sein sollen.
- **Zwillinge:** Abstand wie in Welle 1 (unter 5 dB), gegen die ganze Bibliothek. Die zu ähnlichen Entwürfe wurden umgebaut; am Ende liegt kein Preset der Welle unter 5,0 dB.

### Geänderte Prüfungen

- **Würfel und Zeichnung:** Bisher hatte kein Vorbild-Preset gezeichnete Kurven oder Schritte, der Test verlangte deshalb eine leere Zeichnung. Jetzt prüft er in 40 Würfen, dass genau die Zeichnung des Vorbilds ankommt.
- **Anschlag bei Glocken:** Die erste Fassung der neuen Prüfung zählte nur die Vielfachen des Grundtons und sah die Teiltöne der Glocken nicht. Sie misst jetzt das Spektrum in Terzbändern.

### Akkorde gegen den Begrenzer

Fünf Töne, Anschlag 127, 3 s gehalten. Der Begrenzer greift ab −2,5 dBFS.

| Preset | Spitze ohne Begrenzer | Zeit über der Schwelle |
|---|---|---|
| PLK Daumenklavier | −0,2 dBFS | 1 % |
| PLK Nylon | +0,6 dBFS | 1 % |
| ARP Murmelbahn, Kolibri, Spiegelsaal (Arpeggiator aus) | +0,5 bis +0,8 dBFS | höchstens 1 % |
| dieselben drei mit laufendem Arpeggiator | −8,0 bis −6,2 dBFS | 0 % |
| ARP Tide Steps (älter, Arpeggiator aus) | +7,5 dBFS | 1 % |
| alle übrigen der Welle 2 (Arp Uhrwerk −3,7) | höchstens −2,4 dBFS | 0 % |

**Daumenklavier und Nylon** treffen den Begrenzer nur im Anschlag, nicht dauernd. Sie sind unverändert, weil bestehende Programme bitgleich bleiben sollen. Etwa 3 dB weniger Trim nähme die Spitze ganz heraus.
