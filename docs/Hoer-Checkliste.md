# Hör-Checkliste für FL Studio (WT Synth), Stand 22.12.

Nichts davon ist gehört, außer du hast es selbst gemeldet. Die Liste enthält nur, was das Ohr entscheiden muss, wichtigstes zuerst.
Alles andere liegt als „gemessen, nicht gehört“ in `docs/Hoer-Checkliste-Archiv.md`. Nach diesem Stand wird nichts Neues gebaut, bis du gehört hast
(Signatur-Effekte, Hall-Freeze, Formel-Modulation warten).

Vorbereitung: Plugin in einen leeren Kanal, 140 BPM, Lautstärke am Interface einmal einstellen und dann lassen.
Fehlt das Plugin nach dem Scan oder kommt „Bad Image“: vermutlich Smart App Control. Bitte melden, **nichts abschalten**.

- [ ] **1. Die sechs Paare** (Reiter „Showcase“, je „alt“ und „neu“, gleich laut abgeglichen). Pro Paar notieren: neu besser / alt besser / egal, und warum.

  | Paar | so spielen | was in „neu“ anders ist | Urteil |
  |---|---|---|---|
  | LED Vibrato | lange Töne (≥ 2 s) | Vibrato setzt nach ≈ 0,35 s ein und blendet 0,6 s ein | |
  | LED Glide | Melodie mit Sprüngen, auch abgesetzt | Gleiten 0,08 s von der letzten Note | |
  | PAD Atem | Akkord halten, loslassen | Hall, Atemrauschen, Stimmenvarianz, freier Drift, Ladder-Kompensation | |
  | PAD Raum | Akkord halten, loslassen | Hall, Rauschen, Varianz, freier Drift | |
  | ARP Raum | Dreiklang halten (Arp läuft) | Ping-Pong, Hall, Varianz. Nach jedem Umschalten Master auf −9 dB, sonst streifen beide den Begrenzer | |
  | ACD Bass | kurze Töne mit Akzenten | Bass bleibt bei Resonanz, leichte Sättigung je Stimme | |

- [ ] **2. Spielgefühl auf einem Lead.** Leise und hart anschlagen, Pitch-Bend, Aftertouch (falls dein Keyboard das kann); Reiter „Spiel“: Gleit-Art und
  Mono-Priorität durchprobieren. Fühlt es sich ausdrucksstark an, was fehlt?
- [ ] **3. Hall und Ping-Pong in den Presets** (PAD, SPC, LED, KEY, BEL, ARP): matscht etwas, ist es in Leads zu viel, fehlt es irgendwo?
- [ ] **4. Mehr Bass in den Ladder-Presets** (10 Stück, z. B. ACD Ladder, ACD Ladder Pulse, PAD Warm Analog, RES Growl): besser oder zu dick?
  Vergleich: Details > Filter/FX, „Ladder: Bass halten“ auf 0 (wird dabei auch 2 bis 7 LU leiser, also nachregeln).
- [ ] **5. Lautstärke bei Resonanz** (noch offene Entscheidung). Tief-Filter, Cutoff ≈ 220 Hz, Resonanz von 0 auf 100 %: zu dünn, zu laut oder richtig?
- [ ] **6. Schmutz in hohen Lagen** (C5 bis C6): Warp, Sync, PM, Sättigung je Stimme voll, Verzerrung „Falten“. Hörst du Klirren, das stört?
- [ ] **7. Mono-Schalter in FL:** werden Pads oder Spacey hohl (SPC Ether Halo, PAD Vowel Choir), bleibt der Bass stehen (Fat Saw Bass, 808)?
- [ ] **8. Makro „Grit“ voll auf** (PAD Warm Analog, ARP Tide Steps): dreckiger ohne Lautstärkesprung? Pumpt es beim Ausklingen?
- [ ] **9. Würfel** (Smart Dice je Ziel, Pad auch mit Akkord): brauchbare Treffer? Keys und Arp werden teils leiser (Spitzengrenze): stört das?
- [ ] **10. Melodie-Seite:** passen die Bass-Rhythmen (Drone 1, Long 2, Offbeat 4 Noten je Takt, **meine Annahme**) und klingt die Melodie musikalisch?

Notizen:
