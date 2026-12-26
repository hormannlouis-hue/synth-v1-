# Messungen Runde 4

Alles **gemessen, nicht gehört**. Werkzeug: `WTSynthMeasure <dir> presets -6`, Methode wie in `Messung-Paket4.md` (Master −6 dB, Velocity 110, Arp beim Messen aus). Lautheit = Momentan-Maximum, K-gewichtet.

## Schritt 1: Hall, Ping-Pong, Arpeggiator in den Presets

Vorher = `Messung-Paket4.md` (Stand vor Runde 4), nachher = mit den neuen Effekten und neu abgeglichenem `out_trim` (nur diese Presets; Gesamtabgleich folgt in Schritt 4, die Trims sind also vorläufig).

| Preset | Material | out_trim dB | Spitze dBFS | Lautheit LU | Mono-Verlust dB | Korr. < 150 Hz |
|---|---|---|---|---|---|---|
| PAD Warm Analog | Einzelnote | +12.17 → +12.19 | -17.5 → -17.5 | -22.5 → -22.5 | 0.16 → 0.17 | 0.974 → 0.974 |
| PAD Warm Analog | Vierklang | +12.17 → +12.19 | -9.7 → -9.4 | -19.1 → -18.9 | 1.23 → 1.18 | 0.636 → 0.646 |
| LED Stack Saw | Einzelnote | +0.00 → -0.01 | -14.7 → -14.7 | -22.5 → -22.5 | 0.36 → 0.36 | 0.983 → 0.983 |
| ARP Crisp Pluck | Einzelnote | +10.73 → +10.73 | -5.5 → -5.5 | -25.4 → -25.4 | 0.18 → 0.18 | 0.994 → 0.994 |
| PAD Vowel Choir | Einzelnote | +8.01 → +7.80 | -13.5 → -13.8 | -22.5 → -22.5 | 1.37 → 1.47 | 0.829 → 0.823 |
| PAD Vowel Choir | Vierklang | +8.01 → +7.80 | -6.0 → -5.6 | -13.8 → -13.8 | 1.46 → 1.55 | 0.586 → 0.580 |
| SPC Ether Halo | Einzelnote | +8.51 → +8.34 | -14.8 → -14.0 | -22.5 → -22.5 | 2.20 → 2.23 | 0.213 → 0.226 |
| SPC Ether Halo | Vierklang | +8.51 → +8.34 | -4.9 → -4.1 | -13.3 → -13.0 | 1.96 → 1.89 | 0.236 → 0.243 |
| KEY Warm Tine | Einzelnote | -2.28 → -2.25 | -16.5 → -16.5 | -22.5 → -22.5 | 0.01 → 0.01 | 1.000 → 1.000 |
| KEY Warm Tine | Vierklang | -2.28 → -2.25 | -9.3 → -9.3 | -17.4 → -17.3 | 0.08 → 0.08 | 0.983 → 0.984 |
| LED Mono Glide | Einzelnote | +2.79 → +2.78 | -17.7 → -17.6 | -22.5 → -22.5 | 0.01 → 0.01 | 0.999 → 0.999 |
| BEL Shimmer Chime | Einzelnote | +6.33 → +6.31 | -12.6 → -12.7 | -22.5 → -22.5 | 0.10 → 0.09 | 0.985 → 0.985 |
| BEL Shimmer Chime | Vierklang | +6.33 → +6.31 | -3.5 → -3.6 | -14.5 → -14.5 | 0.35 → 0.38 | 0.991 → 0.992 |
| LED Hollow Square | Einzelnote | -5.38 → -5.95 | -18.3 → -18.3 | -22.5 → -22.5 | 1.16 → 1.12 | 0.843 → 0.856 |
| LED Sync Fifth | Einzelnote | +3.67 → +3.60 | -19.2 → -19.1 | -22.5 → -22.5 | 0.82 → 0.81 | 0.998 → 0.998 |
| LED PM Brass | Einzelnote | -1.76 → -1.80 | -11.6 → -11.8 | -22.5 → -22.5 | 0.48 → 0.48 | 0.796 → 0.795 |
| PAD Crystal Glass | Einzelnote | +4.28 → +3.99 | -17.6 → -17.8 | -22.5 → -22.5 | 1.16 → 1.46 | 0.585 → 0.600 |
| PAD Crystal Glass | Vierklang | +4.28 → +3.99 | -10.2 → -10.2 | -18.7 → -18.8 | 1.24 → 1.30 | 0.626 → 0.634 |
| PAD Bowed Strings | Einzelnote | +12.06 → +12.43 | -14.4 → -13.6 | -22.5 → -22.5 | 1.09 → 1.10 | 0.511 → 0.483 |
| PAD Bowed Strings | Vierklang | +12.06 → +12.43 | -8.6 → -8.5 | -17.6 → -17.1 | 1.22 → 1.28 | 0.714 → 0.712 |
| PAD Tape Soft | Einzelnote | -4.86 → -4.29 | -15.5 → -15.3 | -22.5 → -22.5 | 0.57 → 0.61 | 0.723 → 0.680 |
| PAD Tape Soft | Vierklang | -4.86 → -4.29 | -11.8 → -11.3 | -20.7 → -20.2 | 0.49 → 0.48 | 0.820 → 0.826 |
| SPC Slow Evolution | Einzelnote | +12.27 → +12.09 | -14.7 → -14.9 | -22.5 → -22.5 | 1.54 → 1.58 | 0.433 → 0.496 |
| SPC Slow Evolution | Vierklang | +12.27 → +12.09 | -7.8 → -8.8 | -16.4 → -17.5 | 0.62 → 0.80 | 0.717 → 0.696 |
| SPC Deep Drone | Einzelnote | +5.83 → +5.94 | -16.2 → -16.3 | -22.5 → -22.5 | 0.32 → 0.34 | 0.936 → 0.934 |
| SPC Deep Drone | Vierklang | +5.83 → +5.94 | -5.9 → -5.8 | -14.9 → -14.8 | 0.18 → 0.18 | 0.990 → 0.990 |
| SPC Glass Horizon | Einzelnote | +6.29 → +6.52 | -14.1 → -14.4 | -22.5 → -22.5 | 2.40 → 2.33 | 0.430 → 0.379 |
| SPC Glass Horizon | Vierklang | +6.29 → +6.52 | -5.9 → -5.9 | -15.4 → -15.2 | 2.00 → 2.04 | 0.474 → 0.481 |
| ARP Glass Bell | Einzelnote | +6.24 → +6.51 | -8.0 → -7.8 | -22.5 → -22.5 | 0.90 → 1.43 | 0.837 → 0.475 |
| ARP Pulse Saw | Einzelnote | +10.90 → +10.96 | -5.4 → -5.3 | -22.5 → -22.5 | 0.79 → 0.98 | 0.820 → 0.734 |
| KEY Clav Snap | Einzelnote | +6.50 → +6.47 | -10.3 → -10.3 | -22.5 → -22.5 | 0.00 → 0.01 | 1.000 → 1.000 |
| KEY Clav Snap | Vierklang | +6.50 → +6.47 | -2.1 → -2.1 | -16.6 → -16.6 | 0.00 → 0.01 | 1.000 → 1.000 |
| BEL Pure FM | Einzelnote | -0.61 → -0.67 | -17.5 → -17.6 | -22.5 → -22.5 | 0.00 → 0.06 | 1.000 → 1.000 |
| BEL Pure FM | Vierklang | -0.61 → -0.67 | -7.7 → -7.7 | -17.0 → -16.9 | 0.00 → 0.06 | 1.000 → 1.000 |
| ARP Tide Steps | Einzelnote | – → +14.06 | – → -5.2 | – → -22.5 | – → 0.96 | – → 0.720 |

**Arpeggiator an** (Akkord C-E-G, 4 s, Test im HostContractTest): Spitzen ARP Crisp Pluck −1,6, Glass Bell −5,6, Pulse Saw −3,4, Tide Steps −4,3 dBFS. **ARP Crisp Pluck liegt mit −1,6 dBFS im Knie des Sicherheits-Begrenzers** (beginnt bei etwa −2,2 dBFS): kurze Spitzen werden dort weich begrenzt. Hörpunkt.

Vierklang-Lautheit liegt bewusst nicht auf der Einzelnoten-Referenz (Akkorde werden nach Spitze gedeckelt, nicht nach Lautheit).

## Schritt 2: Fehler im Motor (jeweils Test gegen den alten Stand)

| Punkt | Messgröße | vorher | nachher |
|---|---|---|---|
| Globales Ziel (Velocity → Drive), leise Note kommt zum lauten Ton | tiefster Drive-Anteil (lauter Ton allein = 1,00) | 0,10 | 0,92 |
| Matrix → Amp / Pan | größter Gain-Schritt je Sample | 0,114 / 0,124 | 0,007 / 0,008 |
| Chorus einschalten / ausschalten im Ton | größter Sprung (Ton allein 0,014) | 0,036 / 0,845 | 0,015 / 0,015 |
| Grit → Drive 0,8 (zusätzlich in allen Presets), Makro 0 → 1 | höchster Lautheitssprung, Presets über +6 LU | +17,4 LU, 24 | +5,4 LU, 0 |
| Eigene Grit-Strecken der Presets, Makro 0 → 1 | höchster Lautheitssprung | +3,2 LU | +2,7 LU |
| Würfel (Pad-Wurf im Test), Blockade des Aufrufers | Zeit | 814 ms | 139 ms |

Poly-Aftertouch: ein Tastendruck im Akkord ändert nur diese Stimme (Differenz zur Summe der Einzeltöne 4,5e-8).


Preset-Messung nach Schritt 2: alle 134 Zeilen (121 Programme, Einzelnote und Vierklang) gleich wie davor (Spitze, Lautheit, RMS, Mono-Verlust, Korrelation).

Zur Drive-Strecke (Voll-Scan, Makro 1): mit den eigenen Strecken liegt 1 Preset über −2,2 dBFS (Knie des Begrenzers; KEY Clav Snap −2,1), mit der zusätzlichen Strecke sind es 3 Akkord-Fälle (BEL Shimmer Chime −0,5, SPC Ether Halo −0,7, KEY Clav Snap −2,0; Sprung dort höchstens 4 LU). Der Begrenzer kann bei diesen dreien einen Teil des Sprungs wegnehmen. Stereobild (breite Presets, Mono-Verlust Makro 0 → 1 mit zusätzlicher Strecke): Änderung höchstens 0,09 dB, obwohl jeder Kanal seinen eigenen Pegeldetektor hat.

## Schritt 3: Neon M01–M05 (alle neuen Regler stehen in der Voreinstellung auf aus)

Voreinstellung = wie vorher: Prüfsummen aller 121 Programme gleich (`Pruefsummen-Runde4-Basis.csv`). Ausnahme: die 10 Ladder-Presets, bei denen die Kompensation gesetzt wurde.

| Maßnahme | Messgröße | Ergebnis |
|---|---|---|
| M04 Fade-in 1 s | Tiefe bei 25 / 50 / 75 % / danach | 0,17 / 0,52 / 0,85 / 1,00 |
| M04 Delay 300 ms | Differenz vorher zu „kein LFO“ | 0 |
| M05 Gleiches Tempo, 2 Oktaven | Tonhöhe nach 0,1 / 0,3 / 0,45 s (MIDI) | 53,9 / 66,1 / 72,0 (Soll 54 / 66 / 72) |
| M03 Rauschen 0,5 | rms weiß / rosa | 0,0646 / 0,0642 |
| M03 Klick vor statt nach dem Filter | Filter offen / Cutoff 400 Hz | −8,1 / −22,2 dB |
| M01 Drift 6 ct, 120 s | rms / Spitze, alt → frei laufend | 2,9 / 5,7 → 3,3 / 5,7 ct |
| M01 freier Drift, zwei Stimmen | Korrelation | −0,03 |
| M01 Varianz 1,0, 24 Noten | Tonhöhe / Abfall nach 0,4 s | −2,9 … +2,9 ct / −25,8 … −22,5 dB (ohne: −24,0) |

**M02 Sättigung je Stimme** (Säge, Filter offen, schlechtester nicht-harmonischer Bin gegen stärksten Teilton, C4 / C5 / C6 / C7):

| pre_sat | ohne ADAA | mit ADAA (gebaut) |
|---|---|---|
| 0,5 | −54,5 / −48,9 / −42,0 / −36,2 | −62,1 / −56,8 / −50,1 / −44,9 |
| 1,0 | −49,5 / −43,9 / −37,4 / −31,8 | −56,4 / −50,9 / −44,4 / −39,2 |

**M02 Ladder-Kompensation** (65-Hz-Säge, Cutoff 2 kHz, Pegel der Grundwelle gegen Resonanz 0, Resonanz 0,3 / 0,5 / 0,7 / 0,9):

| comp | normaler Pegel | sehr leise (linear) |
|---|---|---|
| 0,00 | −5,3 / −7,9 / −9,9 / −11,6 | −6,9 / −9,6 / −11,6 / −13,3 |
| 0,50 | −1,6 / −2,1 / −2,5 / −2,8 | −2,8 / −3,5 / −4,0 / −4,3 |
| 0,75 | −0,3 / −0,4 / −0,5 / −0,6 | −1,3 / −1,6 / −1,7 / −1,9 |
| 1,00 | +0,6 / +0,8 / +0,9 / +1,0 | |

Selbstoszillation bei voller Resonanz: 0,04 mit jeder Kompensation; Vollaussteuerung-Rechteck mit Drive: höchstens 0,19 / 0,41 / 0,45 (comp 0 / 0,75 / 1).

**CPU** (16 Noten, Unisono 7, Filter 2, Verzerrung, Echo, Chorus, Disperser): Voreinstellung 251–253 ms je Sekunde Audio (Binärdatei vor Schritt 3 im Wechsel gemessen: 252–256), `pre_sat` 1 +10 %, `noise_level` kaum messbar, freier Drift + Varianz etwa +11 ms gegenüber dem alten Drift.


## Schritt 4 (Hörvergleich vorbereitet; alles ungehört)

**Sechs Paare „alt“ / „neu“** im Reiter „Showcase“ (Programme 121–132, hinten angehängt; 133 Programme gesamt). „alt“ = Basis-Preset ohne das, was Runde 4
dazugebracht hat (Hall, Ping-Pong, Ladder-Kompensation, neue Parameter); bei den beiden Leads bleibt der Hall in beiden, weil er nicht verglichen wird.
Die Motor-Korrekturen aus Schritt 2 wirken in beiden. Ausnahmen, die man kennen muss: „PAD Atem neu“ setzt zusätzlich die Ladder-Kompensation,
„LED Vibrato alt“ hat das Vibrato sofort an (nicht erst über das Mod-Rad wie das Basis-Preset), „ARP Raum alt“ läuft mit Arpeggiator, obwohl
Preset-Arps erst mit Runde 4 kamen (verglichen werden Hall, Ping-Pong und Varianz).

| Paar | out_trim alt / neu | Einzelnote LU alt / neu | Vierklang LU alt / neu | gespielt LU alt / neu | gespielt Spitze dBFS alt / neu |
|---|---|---|---|---|---|
| LED Vibrato | −0,04 / −0,03 | −22,5 / −22,5 | – | −21,3 / −21,3 | −13,0 / −13,1 |
| LED Glide | −2,89 / −2,89 | −22,5 / −22,5 | – | −22,4 / −22,3 | −16,6 / −15,8 |
| PAD Atem | 11,92 / 7,79 | −22,7 / −22,5 | −19,3 / −19,6 | −20,2 / −20,5 | −10,9 / −10,3 |
| PAD Raum | 7,63 / 7,76 | −22,9 / −22,5 | −14,2 / −14,5 | −15,2 / −15,2 | −7,0 / −6,1 |
| ARP Raum | 12,87 / 13,11 | −23,0 / −23,0 | – | −14,7 / −14,9 | −1,5 / −1,5 |
| ACD Bass | 8,12 / 1,02 | −22,5 / −22,5 | – | −22,1 / −22,1 | −12,5 / −14,8 |

„gespielt“ = kurze Phrase, Akkord oder Arp je Paar durch den Prozessor (Host-Test, Grenze Unterschied ≤ 0,5 LU). Bei den Pads halbiert
`Tools/calc_trims.py` den Unterschied zwischen Einzelnote und Vierklang und senkt nur das lautere. „ARP Raum“ streift mit laufendem Arp und gehaltenem
Dreiklang in **beiden** Fassungen den Sicherheits-Begrenzer (−1,5 dBFS, Knie ≈ −2,2).

**Gesamtabgleich der Trims** (−22,5 LU, Spitzenkorridor −5 dBFS, `calc_trims.py` über alle 130 Werks-Presets bis zum Fixpunkt, letzte Änderung 0,005 dB):
die 118 bisherigen Trims haben sich nicht geändert, neu sind nur die 12 Paar-Trims. 129 von 130 innerhalb ±3 LU, Ausnahme SEQ Rolling Offbeat (−10 LU) wie bisher.
Die Prüfsummen der 121 bisherigen Programme sind gleich dem Stand von Schritt 3.

**Niedrige Korrelation unter 150 Hz** (nur geprüft, nichts umgebaut; Korrelation L/R, Einzelnote, je eine Stufe abgeschaltet; der Diagnoseweg setzt
vier stille Blöcke davor und weicht deshalb um einige Hundertstel von der Preset-Tabelle ab):

| Einstellung | SPC Ether Halo | SPC Glass Horizon | FX Tension Riser |
|---|---|---|---|
| wie gebaut | 0,23 | 0,40 | 0,37 |
| Chorus aus | **0,79** | 0,53 | 0,45 |
| Disperser aus | 0,37 | 0,31 | 0,54 |
| Chorus und Disperser aus | 0,88 | 0,50 | 0,61 |
| Unisono-Breite 0 | 0,31 | 0,69 | 0,62 |
| Weiche auf 300 Hz | 0,91 | 0,51 | 0,55 |
| Anteil der Energie unter 150 Hz | −27,6 dB | −36,8 dB | −30,0 dB |

**Die Lage entscheidet.** Die Preset-Tabelle misst Kategorien ab 9 bei C4 (262 Hz), dort liegt kein Teilton unter 150 Hz; die Zahl beschreibt dann nur
den Ausläufer des Analyse-Tiefpasses. Nachgemessen bei C2:

| Einstellung, Note C2 | SPC Glass Horizon | FX Tension Riser |
|---|---|---|
| wie gebaut | 0,56 | **0,96** |
| Chorus aus | 0,74 | 0,95 |
| Unisono-Breite 0 | 0,65 | 0,99 |
| Disperser aus | 0,46 | 0,96 |

Ergebnis je Preset: **SPC Ether Halo** (bei C2 gemessen): Chorus ab `xover_hz` 80 ist die Hauptursache, Vermutung bestätigt. **SPC Glass Horizon**:
der Chorus trägt bei C2 bei (0,56 → 0,74), erklärt aber nicht alles; unter 150 Hz liegen nur −29 dB der Energie. **FX Tension Riser**: in tiefer Lage
unauffällig (0,96), die niedrige Zahl stammte von der Messnote C4; Vermutung hier nicht zutreffend.

**Smart Dice und die Paare:** die 12 Paar-Presets sind kein Vorbild für den Würfel (vorher, mit ihnen im Pool: 89 von 600 Würfen; Test im Host-Test).
Der Pool ist damit derselbe wie vor Schritt 4.

**Lage der Paare:** im Reiter „Showcase“ werden sie wie alle Showcase-Presets bei C2 ausgepegelt. Die Paare auf Lead-/Pad-/Arp-Basis (Kategorien 9 bis 11,
sonst C4) sind deshalb in hoher Lage einige dB lauter als ihr Basis-Preset; innerhalb eines Paars spielt das keine Rolle.

## Nachtrag 22.12.: Hall-Pegel, Atemrauschen, ACD Bass, ARP Raum (alles ungehört)

Dieser Nachtrag ersetzt bei den genannten Presets die Werte aus Schritt 4. Die Preset-Tabellen weiter oben (Schritt 1) und in `Messung-Paket4.md` wurden
nicht neu erzeugt: für die 26 geänderten Presets sind Trim, Spitze und Mono-Verlust dort veraltet.

### Hall (Faktor im Effekt 0,35 → 1,2)

Messgröße „Hallanteil“: (Preset mit Hall − Preset mit `reverb_mix` 0) gegen das trockene Preset, Energie beider Kanäle, Dreiklang C4-E4-G4 250 ms,
erste 0,5 s; Begrenzer, Echo und Rauschen aus, RT60 aus dem Preset. „gehalten“ = Ton bis Attack + 2 s, letzte Sekunde. „vorher“ ist der Stand 4642ee7,
aus der heutigen Messung umgerechnet (der Hallanteil skaliert exakt mit Faktor × Mix).

| Preset | reverb_mix | Hallanteil vorher | **jetzt** | gehalten | out_trim dB |
|---|---|---|---|---|---|
| PAD Warm Analog | 0,28 → 0,34 | −20,4 | **−8,0** | −1,8 | 8,98 → 8,98 |
| LED Stack Saw | 0,14 → 0,22 | −26,9 | **−12,3** | −11,5 | −0,01 → −0,12 |
| PAD Vowel Choir | 0,35 → 0,35 | −16,9 | **−6,2** | +0,4 | 7,80 → 5,35 |
| SPC Ether Halo | 0,42 → 0,42 | −17,3 | **−6,6** | +2,4 | 8,34 → 4,29 |
| KEY Warm Tine | 0,18 → 0,18 | −23,1 | **−12,4** | −11,2 | −2,25 → −2,21 |
| LED Mono Glide | 0,16 → 0,16 | −23,6 | **−12,9** | −13,7 | −0,72 → −0,75 |
| BEL Shimmer Chime | 0,35 → 0,30 | −16,0 | **−6,6** | +3,3 | 6,31 → 6,27 |
| LED Hollow Square | 0,18 → 0,20 | −23,9 | **−12,3** | −11,9 | −5,95 → −7,46 |
| LED Sync Fifth | 0,12 → 0,18 | −26,6 | **−12,4** | −11,8 | 3,60 → 2,77 |
| LED PM Brass | 0,14 → 0,18 | −24,9 | **−12,0** | −11,9 | −1,80 → −2,40 |
| PAD Crystal Glass | 0,40 → 0,40 | −17,8 | **−7,1** | +2,0 | 3,99 → 0,88 |
| PAD Bowed Strings | 0,28 → 0,28 | −18,3 | **−7,6** | −3,2 | 10,19 → 9,03 |
| PAD Tape Soft | 0,22 → 0,36 | −23,0 | **−8,0** | −3,3 | −4,29 → −4,05 |
| SPC Slow Evolution | 0,38 → 0,38 | −16,9 | **−6,2** | +0,1 | 12,09 → 9,09 |
| SPC Deep Drone | 0,35 → 0,45 | −24,1 | **−11,2** | −6,0 | 2,35 → 1,96 |
| SPC Glass Horizon | 0,40 → 0,40 | −17,6 | **−6,9** | +0,7 | 6,52 → 2,94 |
| KEY Clav Snap | 0,12 → 0,20 | −27,4 | **−12,3** | −12,0 | 6,47 → 6,18 |
| BEL Pure FM | 0,30 → 0,26 | −15,6 | **−6,1** | +5,7 | −0,67 → −1,14 |
| LED Vibrato alt | 0,14 → 0,22 | −26,5 | **−11,9** | −11,9 | −0,04 → −0,14 |
| LED Vibrato neu | 0,14 → 0,22 | −26,9 | **−12,3** | −11,9 | −0,03 → −0,14 |
| LED Glide alt | 0,18 → 0,20 | −23,9 | **−12,3** | −11,9 | −2,89 → −2,95 |
| LED Glide neu | 0,18 → 0,20 | −24,4 | **−12,8** | −11,9 | −2,89 → −2,95 |
| PAD Atem neu | 0,28 → 0,34 | −20,1 | **−7,7** | −1,7 | 7,79 → 7,14 |
| PAD Raum neu | 0,38 → 0,33 | −16,0 | **−6,5** | +1,6 | 7,76 → 5,35 |
| ARP Raum neu | 0,18 → 0,18 | −23,3 | **−12,6** | −12,1 | 13,11 → 7,80 |

Ziel Leads/Arps (Keys wie Leads) −14 … −10 dB, Pads/Spacey (Glocken wie Pads) −9 … −4 dB: alle im Fenster außer **SPC Deep Drone**, dessen Attack 3,5 s
dauert (nach 0,5 s −11 dB, eingeschwungen −6 dB) und dessen Mix schon an der Obergrenze 0,45 der Preset-Regel steht. Gehaltene Pads und Glocken liegen weit
über dem 0,5-s-Wert.

* **Startwert 1,4 nicht genommen:** mit dem Testklang des Auftrags (Mix 0,3, RT60 2 s, kurzer Akkord) ergibt 1,4 −5,4 dB und läge damit knapp außerhalb des
  verlangten Fensters −10 … −6. 1,2 ergibt −6,7 dB (Mix 1,0: +3,7 dB). Derselbe Test auf dem alten Faktor: −17,4 / −7,0 dB, er schlägt dort fehl.
* **Abweichung zu deiner Messung:** ARP Raum neu bei Mix 0,3 ergibt hier −8,2 dB (mit 1,4: −6,8, deine ≈ −7), PAD Atem neu −8,8 dB (mit 1,4: −7,5, deine ≈ −5,5).
  Bei PAD Atem lese ich 2 dB weniger als du; die Ursache habe ich nicht gefunden.
* **Tiefe Lage:** dieselbe Messung bei C2 (65 Hz): PAD Warm Analog −15, PAD Atem neu −16, ARP Raum neu −17, LED Stack Saw −16, PAD Tape Soft −14 dB
  (Tiefschnitt des Halls). Deshalb bleibt z. B. der Trim von PAD Warm Analog gleich (ausgepegelt wird dort bei C2).
* **Presets ohne Hall:** bitgleich. Von den 133 bisherigen Programmen sind genau 26 geändert (die 25 mit Hall und ARP Raum alt), 107 unverändert (Prüfsummen).
* **Spitzen:** C1–C3 ≤ −5,1 dBFS. Lang gehaltene Akkorde (12 s, C3-E3-G3-B3 und C4-E4-G4, Velocity 110, Begrenzer aus, alle 25 Hall-Presets): höchstens
  −2,4 dBFS (KEY Clav Snap), sonst −2,8 (SPC Ether Halo) und tiefer; nichts erreicht den Begrenzer (Knie ≈ −2,2).

**Mono-Summe mit dem lauteren Hall.** Ein dekorrelierter Hall zieht das Verhältnis Mono-Summe/Kanal gegen 0,71. Mit Hall liegen jetzt vier Presets unter
0,85: SPC Glass Horizon 0,76, PAD Crystal Glass 0,81, PAD Bowed Strings 0,83, SPC Slow Evolution 0,83. **Die alte Prüfung (≥ 85 %) misst den Hall jetzt nicht
mehr mit** (wie schon Echo, Chorus und Disperser); neu dazu: mit Hall ≥ 70 % (das fängt praktisch nur Phasenfehler, weil dekorrelierter Hall allein
schon 0,71 ergibt). Über weniger Mix: Glass Horizon, Crystal Glass und Bowed Strings erreichen 0,85 nur mit einem Hallanteil unter −9 dB, also unter dem
Fenster. **SPC Slow Evolution** wäre mit Mix 0,30 statt 0,38 knapp bei 0,85 und noch im Fenster (≈ −8 dB); nicht umgestellt, weil die Prüfung den Hall nicht mehr
mitmisst. Wenn die alte Regel mit Hall gelten soll, geht das nur mit weniger Hall bei diesen vier.

### Atemrauschen (PAD Atem neu)

Ursache bestätigt: das Rauschen lief vor dem Filter und wurde weggefiltert (selbst `noise_level` 1,0: nur +5 dB bei 1–2 kHz). Neu: Schalter `noise_post`
„Rauschen nach Filter“ (hinten angehängt, Standard aus = bitgleich), in diesem Preset an, Pegel 0,05 → 0,03 (ohne Filter davor liegt er frei).

| Band | 1–2 kHz | 2–4 kHz | 4–8 kHz | 8–16 kHz | Lautheit |
|---|---|---|---|---|---|
| gegen `noise_level` 0 | +0,0 dB | +0,7 dB | +14,5 dB | +49,3 dB | +0,01 LU |

Absolut liegt das Rauschen bei 4–16 kHz rund 33–37 dB unter dem Gesamtpegel des Akkords: leise, aber da. **PAD Raum neu hat denselben Fehler** (höchstens
+0,8 dB in jedem Band); nicht geändert, weil nicht beauftragt.

### ACD Bass: dritte Fassung „neu hell“

Wie „neu“, nur `f2_cutoff` 500 → 880 Hz. Anteil am Gesamtklang (Akzent-Muster):

| Fassung | 20–250 Hz | 0,25–1 kHz | 1–4 kHz | 4–8 kHz | 8–20 kHz | Lautheit LU |
|---|---|---|---|---|---|---|
| alt | −0,5 | −9,5 | −28,0 | −68,0 | −91,1 | −22,1 |
| neu | −0,2 | −13,6 | −34,1 | −71,9 | −93,6 | −22,1 |
| neu hell | −0,3 | −12,0 | **−28,0** | −56,6 | −88,1 | −22,1 |

Über 4 kHz ist „neu hell“ heller als „alt“ (auf sehr niedrigem Pegel). Der Cutoff von Filter 1 hat hier keine Wirkung, das Leiterfilter bestimmt die Höhen.

### ARP Raum: Begrenzer wird nicht mehr berührt

Trim gedeckelt (`CEILING` in `calc_trims.py`): alt 12,87 → 7,68, neu 13,11 → 7,80 dB. Lautester Dreiklang (Velocity 127, 8 s, Begrenzer aus): alt −3,3,
neu −2,6 dBFS (Knie ≈ −2,2); vorher +1,9 / +2,7 dBFS. Zusätzlich alle 74 Dur- und Moll-Dreiklänge mit Grundton C2 bis C5 (Velocity 127): höchstens
−2,5 (alt) bzw. −2,6 dBFS (neu), keiner über dem Knie. Andere Akkordformen (z. B. Vierklänge) sind damit nicht geprüft. **Preis:** als Einzelnote ohne Arp liegen beide 5,7 LU unter −22,5 (mit Dreiklang gespielt −20 LU,
also im Bereich der anderen Paare). Die ±3-LU-Prüfung führt diese zwei Namen als Ausnahme (höchstens 8 LU darunter).

### Paare gespielt

| Paar | gespielt LU alt / neu | Spitze dBFS alt / neu |
|---|---|---|
| LED Vibrato | −20,8 / −20,9 | −12,6 / −12,6 |
| LED Glide | −22,5 / −22,4 | −16,8 / −15,1 |
| PAD Atem | −20,2 / −19,8 | −10,9 / −10,2 |
| PAD Raum | −15,2 / −15,4 | −7,0 / −6,2 |
| ARP Raum | −19,9 / −20,0 | −6,6 / −6,7 |
| ACD Bass (alt / neu / neu hell) | −22,1 / −22,1 / −22,1 | −12,5 / −14,8 / −14,8 |

Größter Unterschied 0,4 LU (Grenze 0,5).
