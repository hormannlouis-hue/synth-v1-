# Messung Kern 2: „Lebendig“, Sallen-Key v2, neuer Standard, Welle 1

Auftrag nach dem ersten Hören des Reiters „Kern“ (Dezember 2026). Alle Zahlen sind gemessen, nichts hier ist gehört. 48 kHz, Block 512, wenn nichts anderes dabeisteht.

## 1. „Lebendig“ hörbar machen

**Was sich bewegt** (`timbre_drift`; jede Stimme hat für jeden Punkt einen eigenen Zufallslauf):

| Ziel | Stärke bei 100 % |
|---|---|
| Osz. 1: Position + zweiter, versetzter Leser | gewollt 5,0 dB je Teilton (`kTimbreDb`, vorher 1,35), Position höchstens ±0,30 (Schritt `kTimbrePos` 0,15, vorher 0,05) |
| Osz. 2: dasselbe mit eigenen Läufen; als Puls bewegt sich statt der Position die Pulsbreite | wie Osz. 1; Pulsbreite ±0,06 |
| Verhältnis Osz. 1 zu Osz. 2 | ±0,32 rad Drehung, die Summe der Leistungen bleibt; als PM/Ring: Tiefe ±50 % |
| Verstimmung von Osz. 2 | ±3 ct (als PM/Ring ±1,5 ct) um den eingestellten Wert: die Schwebung pendelt nicht mehr gleichmäßig |
| Tonhöhe der Note | ±2 ct |
| Cutoff von Filter 1 und 2 | ±0,4 Oktaven, solange er unter 2 kHz liegt; bis 8 kHz ausgeblendet |
| Vorspannung der Sättigung | wie vorher, dreifach |

- **Reglerkurve:** Stärke = Regler^0,7. 25 % sind damit 38 % der Bewegung. Nackter Ton über alle 22 Core-Tabellen und Classic: **25 % = 1,5 bis 2,3 dB, 50 % = 2,3 bis 4,0 dB, 100 % = 3,3 bis 5,9 dB** (vorher bei 100 % rund 1 dB).
- **Lautheit bleibt stehen:** Der zweite Leser und die andere Position ändern die Leistung. Beides wird aus der Tabelle vorausberechnet und herausgerechnet (`Motion::corr`, `powerAt`). Nackter Ton: 0,13 dB Standardabweichung bei 100 %. Ohne diesen Ausgleich schwankte LED Stimme um 1,16 statt 0,25 dB.
- **Tonhöhe bleibt stehen:** Der zweite Leser dreht die Phase des Grundtons, in der Messung waren das bis zu 12 ct Schwanken im Bass. Die Drehung wird beim Lesen abgezogen.
- **Tempo** (`timbre_rate`, neuer Regler, hinten angehängt, Vorgabe 0,5 = Geschwindigkeit wie bisher): 0 = sechsmal langsamer, 1 = sechsmal schneller. Änderung der Teiltöne je 100 ms: 0,32 / 2,01 / 6,17 dB bei 0 / 0,5 / 1.

**Echte Presets**, 0 gegen den genannten Wert, gleiche Noten (sechs zu 5 s, Zupfklänge zwölf zu 2 s; Bässe C2, sonst C4). „Unterschied“ = Effektivwert der Differenz der Pegelverläufe, Mittel der Teiltöne 1–12. Tonhöhe = gemeinsame Verschiebung aller Teiltöne über 0,5 s, 95-%-Wert.

| Preset | Unterschied 25 % dB | **Unterschied 100 % dB** | davon ohne festen Versatz | Bewegung 0 / 100 % dB | Lautheit Std 0 / 100 % | Tonhöhe ct | 100 % bei Tempo 1: dB | ct |
|---|---|---|---|---|---|---|---|---|
| BAS Leiter Tief | 2,54 | **4,70** | 4,17 | 0,16 / 4,17 | 0,11 / 0,34 | 4,7 | 5,87 | 2,3 |
| BAS Knurr | 4,91 | **7,28** | 6,36 | 2,87 / 5,45 | 0,16 / 0,37 | 5,6 | 8,39 | 3,0 |
| BAS Holzrohr | 1,96 | **5,05** | 4,07 | 0,59 / 4,10 | 0,38 / 0,62 | 5,3 | 7,56 | 2,1 |
| BAS Stahlseil | 1,73 | **3,72** | 3,19 | 0,14 / 3,19 | 0,10 / 0,57 | 1,6 | 3,58 | 1,3 |
| LED Stimme | 4,43 | **5,94** | 5,53 | 3,88 / 5,19 | 0,11 / 0,26 | 1,3 | 7,18 | 1,3 |
| LED Zungenschlag | 5,70 | **6,03** | 4,47 | 2,80 / 4,65 | 0,02 / 0,27 | 1,8 | 6,73 | 1,2 |
| LED Rohrblatt | 4,05 | **5,79** | 5,48 | 4,11 / 4,96 | 0,42 / 0,72 | 2,0 | 6,91 | 1,6 |
| LED Glasdraht | 3,69 | **5,89** | 5,56 | 4,12 / 5,31 | 0,44 / 0,76 | 3,3 | 7,06 | 2,1 |
| PAD Streicher Nah | 3,18 | **4,63** | 4,40 | 3,88 / 4,72 | 0,81 / 0,90 | 2,3 | 5,55 | 2,1 |
| PAD Dunst | 4,55 | **5,93** | 5,61 | 4,28 / 4,79 | 1,11 / 1,10 | 2,9 | 6,28 | 2,7 |
| PLK Zupfdraht | 1,74 | **4,30** | 2,11 | 11,43 / 10,64 | 9,80 / 9,81 | 2,5 | 4,70 | 1,4 |
| PLK Metallstab | 4,83 | **6,12** | 4,72 | 8,99 / 9,66 | 11,34 / 11,41 | 1,4 | 6,27 | 1,2 |
| **Mittel** | 3,61 | **5,45** | 4,64 | | | | 6,34 | |

Ziele: Unterschied ≥ 3 dB in allen zwölf erfüllt; Lautheit höchstens 0,5 dB unruhiger (erlaubt 1 dB); Tonhöhe höchstens 5,6 ct (erlaubt 6). Bei PLK Zupfdraht kommt gut die Hälfte des Unterschieds aus dem festen Versatz je Note: der Ton ist nach einer halben Sekunde vorbei, die Läufe sind langsamer. Dort klingt vor allem **jede Note anders**, weniger die Note in sich.

**Umrechnung alter Werte:** neu = (0,235 · alt)^(1/0,7). Gewählt so, dass die Bewegung der Teiltöne gleich bleibt (alt gegen neu, dB): Leiter Tief 0,49/0,65, Knurr 2,92/3,03, Holzrohr 0,99/0,98, Stimme 4,02/4,12, Rohrblatt 4,02/4,14, Glasdraht 4,14/4,20, Streicher Nah 4,05/4,18, Dunst 4,35/4,18, Zupfdraht 11,39/11,39, Metallstab 9,51/9,07. Zwei Werte von Hand, weil die Formel dort daneben lag: Stahlseil 0,075 statt 0,034, Zungenschlag 0,025 statt 0,047. Projekte, die vor diesem Schritt gespeichert wurden (sie kennen `timbre_rate` nicht), werden beim Laden genauso umgerechnet. Bitgleich können diese 13 Presets nicht bleiben, weil Osz. 2 und Filter jetzt mitwandern.

**Bitgleich:** alle 141 Programme ohne „Lebendig“ (Prüfsumme über 2,5 s mit Haltepedal, Anschlag, Rad, Makros). Zusätzlich die 20 Kern-Presets mit `timbre_drift` = 0 im alten und im neuen Stand: gleich.

**Rechenzeit** (16 Stimmen, Unisono 7): „Lebendig“ allein 260 statt 222 ms je Sekunde, alles Neue zusammen 432 statt 337.

## 2. Sallen-Key v2 und Ladder v2 bei hoher Resonanz

**Ursache.** Ab Resonanz 0,975 schwingt die Schleife von selbst. Wie laut, bestimmt der Begrenzer in der Rückkopplung, und der stand auf dem 2,5-Fachen der Knie-Spannung: viel lauter als das Signal selbst.

**Änderung** (nur über Resonanz 0,9; darunter bitgleich):
- Sallen-Key v2: Der Hub des Rückkopplungs-Begrenzers schrumpft von 0,9 bis 1,0 auf 19 % (`kClipTop`). Selbstoszillation bleibt, ist aber leiser als vorher.
- Ladder v2: Schleifenverstärkung bei 1,0 4,05 statt 4,1 (`kLadderTop`), Ausgang bis 2 dB leiser (`kLadderOut`).

Stehende Classic-Säge, C2/C3/C4, Drive 0/0,5/1, eine Stimme. Höchster Anstieg des Pegels irgendwo zwischen Resonanz 0,9 und 1,0, dB:

| Cutoff Hz | Ladder v2 vorher | nachher | Sallen-Key v2 vorher | nachher | höchster Einzelwert nachher dBFS |
|---|---|---|---|---|---|
| 200 | 3,3 | 1,1 | 10,1 | 1,2 | -7,9 |
| 400 | 3,8 | 1,8 | 10,8 | 2,0 | -7,4 |
| 800 | 3,8 | 1,8 | 11,9 | 2,0 | -7,4 |
| 1500 | 6,0 | 2,7 | 12,3 | 2,2 | -7,1 |
| 3000 | 6,0 | 2,7 | 12,6 | 2,1 | -7,3 |
| 5000 | 6,2 | 3,8 | 12,7 | 2,2 | -8,1 |
| 8000 | 5,8 | 1,5 | 12,7 | 2,2 | -8,6 |

- **Feines Raster** (17 Cutoffs, 7 Noten von G1 bis C5, 3 Drive-Werte; 336 Fälle mit Cutoff ab dem Grundton): Sallen-Key v2 höchstens **+2,3 dB**, Ladder v2 +2,8 dB, mit `ladder_comp` 0,75 kein Anstieg. Der Ladder-Wert 3,8 dB bei 5000 Hz oben (C4, Drive 1) ist der höchste, den wir gefunden haben.
- **Ausnahme, die bleibt:** Liegt der Cutoff *unter* dem Grundton (21 Fälle, z. B. C5 mit 200 Hz), ist vom Ton kaum etwas übrig, und man hört nur das Filter pfeifen. Dort ist der Anstieg gegen 0,9 größer als 4 dB. Der Pegel selbst bleibt begrenzt: höchstens -12,4 dBFS (Sallen-Key) und -23,1 dBFS (Ladder), offenes Filter -19,3 dBFS.
- Geprüft auch durch das ganze Plugin mit den beiden Presets „BAS Paar … neu“ (HostTests).

## 3. Neuer Standard: Startklang und Würfel

**Startklang.** Eine frische Instanz lädt „INIT Kern“ (Programm 154, am Ende angehängt): Core-Tabelle Analog Warmth, Osc 2 als Pulse mit Pegel 0,55 und 6 ct, Ladder v2, „Lebendig“ 0,3. Gemessen: Teiltonbewegung 3,2 dB (die fünf alten INIT-Klänge 0,0), Niveau -22,5 LU.
- Die Voreinstellungen der *Parameter* sind unverändert, weil alte Projekte und Werks-Presets darauf aufbauen. Test: Ein altes Projekt ohne die neuen Parameter klingt in einer frischen Instanz bitgleich wie vorher.
- Die alten INIT-Presets bleiben als nackte Wellenformen stehen.

**Würfel.** Vorbilder aus der Zeit vor dem Kern werden erst auf den neuen Kern gehoben (`towardsCore` in `Dice.h`), dann wird um sie herum gewürfelt: passende Core-Tabelle je Klasse, Osc 2 (Pegel 0,45 bis 0,7, 5 bis 7 ct oder eine Oktave tiefer), Filter 1 offen, die Filterarbeit macht Ladder v2 oder Sallen-Key v2, „Lebendig“ 0,12 bis 0,45 als Mitte. „Mutate“ schaltet Osc 2 nur in einem von vier Fällen dazu, damit der Schritt klein bleibt.

168 Smart-Würfe (Test): 100 % mit Core-Tabelle, Osc 2 und neuem Filter; 115 Unisono, 38 Oktave, 15 PM/Ring/Sync, 22 von 22 Core-Tabellen kommen vor.

100 Würfe je Klasse (70 Smart, 30 Mutate), Einzelnote nach dem Nachpegeln, Ziel -22,5 LU:

| Klasse | leisester / Median / lautester Wurf LU | außerhalb ±3 LU | Stand vor dem neuen Kern (Messung-Paket4) |
|---|---|---|---|
| Bass | -25,2 / -22,5 / -19,3 | 1 | 2 |
| Lead | -23,4 / -22,5 / -17,4 | 1 | 8 |
| Pad | -26,8 / -22,5 / -21,2 | 1 | 0 |
| Spacey | -27,2 / -22,3 / -16,8 | 12 | 3 |
| Arp | -29,7 / -22,5 / -21,7 | 10 | 6 |
| Keys | -31,0 / -22,7 / -22,1 | 18 | 32 |
| FX | -23,2 / -22,5 / -20,0 | 0 | 4 |

Kein Wurf (Einzelnote) über -0,3 dBTP. Arp und Keys liegen nur nach unten daneben: Die Spitzenregel deckelt sie, wie bisher. **Schlechter als vorher ist Spacey (12 statt 3):** Dort schwankt schon dieselbe Note von Anschlag zu Anschlag stark (zufällige Startphasen vieler breit verstimmter Stimmen, dazu jetzt Osc 2; im Test acht gleiche Noten zwischen -27,7 und -19,5 LU), und in 17 Würfen steht der Pegelregler am Anschlag. Die Sonde braucht für Pad und Spacey im Median 1,9 und 2,6 s statt 1,1 und 1,7 s (vier Messungen gleichzeitig auf vier Kernen); sie läuft im Hintergrund.

**Gefunden und behoben:**
- *Stumme Würfe.* Weil Filter 1 jetzt bis 14 kHz offen steht, konnte ein Hochpass dort landen (ein Lead-Wurf mit -112 LU). Neue Regel: Hochpass höchstens 900 Hz (FX 4 kHz), Bandpass höchstens 3 kHz, und Filter 2 schließt nicht darunter.
- *Absturz beim Tabellenwechsel (alter Fehler).* Timer und Host-Thread konnten gleichzeitig dieselbe Reserve-Tabelle bauen, und nach zwei schnellen Wechseln konnte der Audio-Thread noch in der Tabelle lesen, die gerade neu gebaut wurde. Der neue Test „table changes from two threads“ stürzte damit in 4 von 4 Läufen ab. Jetzt baut nur ein Thread zur Zeit (`buildMutex`), und der Audio-Thread meldet ohne Sperre, welche Tabelle er liest (`PinTables`).
- *pluginval unter Volllast.* pluginval stürzt gelegentlich in seiner eigenen Linux-Ereignisschleife ab (`juce::RunLoop::registerEventHandler`, Aufrufstapel ohne unser Plugin). Das passiert auch mit dem Plugin von vor diesem Auftrag. Allein gestartet läuft pluginval durch.
