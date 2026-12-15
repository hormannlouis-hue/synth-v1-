# Klangziel aus Louis' Projekt 1422

Stand: 15.12.2026. Gelesen per Screenshot aus FL Studio 2024 (Projekt 1422, 140 BPM). Was nicht lesbar war, steht unten unter "Offen". Nichts davon ist gemessen, es ist die Beschreibung der verwendeten Sounds.

## Was im Projekt klingt

Die Melodie- und Basssounds sind Factory-Presets des FL-Synths GMS (Groove Machine Synthesizer), die Drums sind Samples, dazu kommt ein Loop-Sample.

GMS (Kanal 7): Bank "Basses", Programm "Fat Saw TE", Tiefpassfilter, Effekt Distortion eingeschaltet, XY-Pad auf Distortion und Filter, LFO mit Tempo-Sync (3/4 gewählt).

GMS #2 (Kanal 10): Bank "Basses", Programm "Cosmic Seans LS", Effekt Echo eingeschaltet, XY-Pad auf Feedback und Filter, LFO mit Tempo-Sync (3/4).

FLEX Bass (Kanal 5): Synth FLEX von FL Studio. Preset nicht lesbar. Die Makros heißen Filter, Vibrato, Gated, Character, Reverb, Delay.

Drums: Samples von Jay Cactus (Attack Snare, Blast Kick). Dazu ein Loop-Sample (Looperman).

Effekte im Mixer: Fruity Fast Dist (auf der Snare), Love Philter, Gross Beat, Fruity Delay 2.

## Was daraus für den Synth folgt

Die Klangfamilie ist: fette Sägezahn-Bässe mit Tiefpassfilter, hörbarer Verzerrung und einem synchronen Echo. Für das Plugin heißt das Oszillatoren mit Sägezahn und leichter Verstimmung plus Sub, Tiefpassfilter mit Resonanz und Hüllkurve, eine weiche Sättigung als Verzerrung und ein Delay mit Tempo-Sync (zum Beispiel 3/16). Drums kommen nicht aus dem Synth.

## Bewusste Entscheidung

GMS4 hält ein einzelnes C als Dauerton. Das liegt außerhalb von Fis-Moll und ist Absicht (Louis, 15.12.2026). Der Generator und die Tests dürfen das nicht als Fehler behandeln: ein Dauerton darf außerhalb der Tonleiter liegen.

## Messwerte der Referenz-Beats (15.12.2026)

Gemessen an den fertigen Mixen, also mit Kick und Drums. Das sind keine Werte des Synths allein und keine Zielwerte, die der Synth erreichen muss. Sie zeigen nur die Umgebung, in der er klingen soll.

1422 beat 140: -13,3 LUFS, Lautheitsumfang 1,6 LU, Spitze 0,70, Spektralschwerpunkt 254 Hz. Energie: 47 % Sub (20 bis 60 Hz), 27 % Bass (60 bis 120 Hz), 11 % Tiefmitten (120 bis 250 Hz), 13 % Mitten (250 Hz bis 2 kHz), 2 % Höhen (2 bis 8 kHz).

1421 car beat: -11,1 LUFS, Lautheitsumfang 10,7 LU, Spitze 1,00, Spektralschwerpunkt 129 Hz. Energie: 81 % Sub, 13 % Bass, 3 % Tiefmitten, 3 % Mitten, 1 % Höhen.

Stärkster Peak unter 200 Hz in beiden Beats bei etwa 54 Hz, vermutlich die Kick. Folge für den Synth: zuerst Sub und Bass bis etwa 120 Hz sauber prüfen, Obertöne danach.

## Offen

GMS #3 und GMS #4: Fenster nicht gelesen, nur die Muster (Noten) liegen als MIDI vor.
Konkrete Reglerwerte (Cutoff, Resonanz, Attack, Decay) sind in den Screenshots nur grob erkennbar und hier nicht angegeben.
Messbare Zielwerte fehlen noch. Nächster Schritt: aus den Referenz-MP3s (1422 beat 140, 1421 car beat) Bass-Energie, Helligkeit und Lautheit messen und als Prüfwerte für den Klang eintragen.
