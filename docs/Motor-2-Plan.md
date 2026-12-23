# Motor 2: Klang aus eigenen Aufnahmen (Plan, 23.12.2026)

Grundlage: `Neon_WT-Synth_Bauplan_Zweiter_Klangmotor.pdf`. Wo dieser Plan abweicht, gilt dieser Plan. Prototyp (Python, eigener Code): `Tools/spektral_prototyp/`.

## Entscheidung
Blindvergleich von Louis, gleiche Noten und Aufnahme, Motor gegen normales Sample: Bass = Motor, Fläche = Motor, Lead = Sample. Vorher festgelegte Grenze: 2 von 3. Also bauen. Eine Runde, eine Person: ein Startsignal, kein Beweis.

## Was gemessen ist
- Drei Stimmaufnahmen (128, 151, 161 Hz), Nachbau gegen Original: spektraler Abstand 4,5 / 4,5 / 4,6 dB (80 Hz bis 8 kHz; Neons Ziel <= 6).
- Freeze: 0,03 dB Pegelunterschied zwischen Sekunde 1 und 4 (Kunststimme).
- CPU: 16 Stimmen x 64 Teiltöne + 16 Rauschbänder = 2,1 % eines Kerns (C, Container, nicht Windows).

## Abweichungen von Neons Bauplan
1. **Zahl der Teiltöne nach Tonhöhe, nicht fest 64.** 64 enden auf C1 bei 2 kHz. Ziel: bis etwa 12 kHz oder höchstens 192 Teiltöne; Sparmodus 64.
2. **Kein roher 60-ms-Anschlag.** Er enthält die alte Tonhöhe und klingt auf jeder anderen Taste verstimmt. Nur den Rest (Original minus Teiltöne) speichern.
3. **Nicht nach Schwellwerten entscheiden, welcher Modus passt.** Ein künstliches Glas wurde mit Konfidenz 0,95 als "tonal" erkannt. Stattdessen harmonisches und freies Modell rechnen und das mit dem kleineren Abstand nehmen (Glas: 7,2 gegen < 0,1 dB; Stimme: 3,1 gegen 5,1 dB). Louis kann umschalten.
4. **Formanten direkt aus der Hüllkurve E(Zeit, Frequenz) lesen** (so im Prototyp, `env()`), statt Pegel mal Verhältnis.
5. **Startphasen:** Teiltöne an den Grundton gekoppelt, kleiner Versatz (+-0,7 rad). Völlig zufällige Phasen klingen verwaschen.

## Lehre aus dem Lead
Beim Lead gewann das Sample. Vermutung, nicht belegt: zu viel gestaltet (Doppelung links/rechts, Formantfahrt, Gleiten, Vibrato) und zu wenig von der natürlichen Tonhöhenbewegung (nur 25 %). Der Grundklang muss deshalb zuerst natürlich sein; Gestaltung kommt dazu, sie ist nicht die Voreinstellung.

## Privates
Louis' Aufnahmen enthalten seine Stimme. **Dieses Repo ist öffentlich: keine Aufnahmen und keine daraus berechneten Modelle einchecken.** Tests laufen mit Kunstsignalen (`test_kunstsignale.py`).
