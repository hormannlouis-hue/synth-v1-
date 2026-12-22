# Hör-Checkliste für FL Studio (WT Synth), Stand 22.12.

Nichts davon ist gehört, außer du hast es selbst gemeldet. Die Liste enthält nur, was das Ohr entscheiden muss, wichtigstes zuerst.
Alles andere liegt als „gemessen, nicht gehört“ in `docs/Hoer-Checkliste-Archiv.md`. Nach diesem Stand wird nichts Neues gebaut, bis du gehört hast
(Signatur-Effekte, Hall-Freeze, Formel-Modulation warten).

Vorbereitung: Plugin in einen leeren Kanal, 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

## Zuerst: Reiter „Kern“ (16 Punkte, alles ohne Hall, Echo, Chorus und Verzerrung)

Einzelne Töne spielen und mindestens 4 Sekunden halten. Frage bei jedem: **Willst du diesen Ton länger hören?** Mod-Rad öffnet das Filter, Makro „Motion“ bewegt die Welle.

**Vier Paare** (je „alt“ und „neu“, gleich laut, genau eine Sache ist anders). Notieren: neu / alt / egal, und warum.

| Nr. | Paar | so spielen | was in „neu“ anders ist | Urteil |
|---|---|---|---|---|
| K1 | BAS Paar Ladder | C1 bis C3, kurz und lang | Ladder v2: Resonanz bleibt stehen, Drive macht Obertöne statt nur Lautstärke | |
| K2 | BAS Paar Sallen-Key | C1 bis C3, kurz und lang | Sallen-Key v2: kräftigere Resonanz, dazu gerade Obertöne | |
| K3 | LED Paar Einzelton | C4 mindestens 6 s halten | `timbre_drift` 1,0: die Klangfarbe wandert | |
| K4 | LED Paar Osz | C3 bis C5 | zweiter Oszillator (Puls, eine Oktave tiefer, 5 ct daneben) | |

**Zwölf Presets**

| Nr. | Preset | so spielen | worauf achten | Urteil |
|---|---|---|---|---|
| K5 | BAS Leiter Tief | C1 bis G2 | rund und fest im Bass? | |
| K6 | BAS Knurr | C1 bis G2 | knurrt es, ohne zu kratzen? | |
| K7 | BAS Holzrohr | C1 bis C3, kurz | weicher Anschlag („wow“) statt Klick? | |
| K8 | BAS Stahlseil | C1 bis G2, kurz | metallischer Anschlag, der ins Runde fällt? | |
| K9 | LED Stimme | C4 bis C5, gebunden | hörst du Vokale? | |
| K10 | LED Zungenschlag | C3 bis C5 | Sync-Fahrt im Anschlag: spannend oder nervig? | |
| K11 | LED Rohrblatt | C4 bis C5, lang | nasal wie ein Blasinstrument, lebt der Ton? | |
| K12 | LED Glasdraht | C4 bis C6 | schwebend oder verstimmt? | |
| K13 | PAD Streicher Nah | Akkord, 5 s | trägt die Fläche ganz ohne Hall? | |
| K14 | PAD Dunst | Akkord, 8 s | Bewegung angenehm oder phasig? | |
| K15 | PLK Zupfdraht | C3 bis C5, laut und leise | reagiert es auf Anschlagstärke? | |
| K16 | PLK Metallstab | C4 bis C6 | Glocke oder Blech? | |

Danach zwei Regler im eigenen Klang probieren: **„Lebendig“** (Synth-Seite, neben „Wellenform“) von 0 bis 100 % und **„Startphase“** (Details > Spiel).

## Weiter offen aus Runde 4

- [ ] **1. Die sechs Paare** (Reiter „Showcase“, je „alt“ und „neu“, gleich laut abgeglichen; bei ACD Bass gibt es zusätzlich „neu hell“). Pro Paar notieren: neu besser / alt besser / egal, und warum.
  **Der Hall war bis zum 22.12. praktisch unhörbar** (rund 11 dB zu leise). Frühere Höreindrücke zu Hall gelten nicht mehr.

  | Paar | so spielen | was in „neu“ anders ist | Urteil |
  |---|---|---|---|
  | LED Vibrato | lange Töne (≥ 2 s) | Vibrato setzt nach ≈ 0,35 s ein und blendet 0,6 s ein | |
  | LED Glide | Melodie mit Sprüngen, auch abgesetzt | Gleiten 0,08 s von der letzten Note | |
  | PAD Atem | Akkord halten, loslassen | Hall, Atemrauschen (hell, ab etwa 4 kHz, leise; liegt jetzt hinter dem Filter), Stimmenvarianz, freier Drift, Ladder-Kompensation | |
  | PAD Raum | Akkord halten, loslassen | Hall, Varianz, freier Drift (sein Rauschen ist praktisch unhörbar: unter 1 dB in jedem Band) | |
  | ARP Raum | Dreiklang halten (Arp läuft) | Ping-Pong, Hall, Varianz. Beide sind jetzt leiser ausgepegelt; Dur- und Moll-Dreiklänge erreichen den Begrenzer nicht mehr | |
  | ACD Bass | kurze Töne mit Akzenten | Bass bleibt bei Resonanz, leichte Sättigung je Stimme. „neu“ hat weniger Höhen (1–4 kHz 6 dB unter „alt“), „neu hell“ dasselbe mit geöffnetem Filter | |

- [ ] **2. Spielgefühl auf einem Lead.** Leise und hart anschlagen, Pitch-Bend, Aftertouch (falls dein Keyboard das kann); Reiter „Spiel“: Gleit-Art und
  Mono-Priorität durchprobieren. Fühlt es sich ausdrucksstark an, was fehlt?
- [ ] **3. Hall und Ping-Pong in den Presets** (PAD, SPC, LED, KEY, BEL, ARP): matscht etwas, ist es in Leads zu viel, fehlt es irgendwo?
  Der Hall ist jetzt deutlich: kurze Töne etwa −6 bis −8 dB (Pads, Spacey, Glocken) bzw. −12 dB (Leads, Arps, Keys) gegen den trockenen Klang.
  Gehaltene Pads und Glocken werden viel nasser (bis +6 dB über dem trockenen Klang, z. B. BEL Pure FM, SPC Ether Halo). Zu nass?
  In tiefer Lage (um C2) nimmt der Tiefschnitt des Halls bei manchen Presets viel weg (PAD Warm Analog, PAD Atem, ARP Raum: etwa −15 bis −17 dB). Fehlt er dir dort?
- [ ] **4. Mehr Bass in den Ladder-Presets** (10 Stück, z. B. ACD Ladder, ACD Ladder Pulse, PAD Warm Analog, RES Growl): besser oder zu dick?
  Vergleich: Details > Filter/FX, „Ladder: Bass halten“ auf 0 (wird dabei auch 2 bis 7 LU leiser, also nachregeln).
- [ ] **5. Lautstärke bei Resonanz** (noch offene Entscheidung). Tief-Filter, Cutoff ≈ 220 Hz, Resonanz von 0 auf 100 %: zu dünn, zu laut oder richtig?
- [ ] **6. Schmutz in hohen Lagen** (C5 bis C6): Warp, Sync, PM, Sättigung je Stimme voll, Verzerrung „Falten“. Hörst du Klirren, das stört?
- [ ] **7. Mono-Schalter in FL:** werden Pads oder Spacey hohl (SPC Glass Horizon, PAD Crystal Glass, PAD Bowed Strings, SPC Slow Evolution: hier kostet
  der lautere Hall mono am meisten), bleibt der Bass stehen (Fat Saw Bass, 808)?
- [ ] **8. Makro „Grit“ voll auf** (PAD Warm Analog, ARP Tide Steps): dreckiger ohne Lautstärkesprung? Pumpt es beim Ausklingen?
- [ ] **9. Würfel** (Smart Dice je Ziel, Pad auch mit Akkord): brauchbare Treffer? Keys und Arp werden teils leiser (Spitzengrenze): stört das?
- [ ] **10. Melodie-Seite:** passen die Bass-Rhythmen (Drone 1, Long 2, Offbeat 4 Noten je Takt, **meine Annahme**) und klingt die Melodie musikalisch?

Notizen:
