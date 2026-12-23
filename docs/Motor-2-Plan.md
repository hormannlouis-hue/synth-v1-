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

## Werkklänge aus freien Bibliotheken (Stufe 5, nach Stufe 1 bis 4)
Kein klassischer Sample-Player. Freie Aufnahmen werden mit derselben Analyse zu Modellen gerechnet und als Werkklänge mitgeliefert. Anders als Louis' eigene Aufnahmen dürfen diese Modelle ins öffentliche Repo.

**Nur diese Quellen (geprüft am 23.12.2026):**
| Quelle | Lizenz | Verwendung |
|---|---|---|
| VSCO 2 Community Edition (`github.com/sgossner/VSCO-2-CE`) | CC0 1.0, LICENSE liegt bei | Streicher, Bläser, Harfe, Schlagwerk |
| VCSL (`github.com/sgossner/VCSL`) | CC0 1.0, LICENSE liegt bei | Weingläser, Psalter, Mbira, Didgeridoo, Glocken, Mundharmonika |
| University of Iowa MIS (`theremin.music.uiowa.edu/MIS.html`) | laut Seite ohne Einschränkung nutzbar, aber keine Standardlizenz | Reserve; nur wenn in den ersten beiden etwas fehlt |

**Nicht verwenden:** Philharmonia Orchestra (Verkauf oder Weitergabe als Samples oder Sampler-Instrument untersagt; ob ein Modell darunter fällt, ist unklar), alles mit NC, SA oder "nur für Musik frei". Einzelne Freesound-Dateien nur mit CC0 und Eintrag je Datei.

**Gemessen** (je eine Note, bis 4 s, Prototyp mit 64 Teiltönen, spektraler Abstand 80 Hz bis 8 kHz, kleiner ist besser):
| Klang | harmonisch | frei |
|---|---|---|
| Tuba F1 | **2,4** | 8,4 |
| Mundharmonika C4 | **2,9** | 3,6 |
| Cellogruppe G1 | **3,1** | 4,4 |
| Didgeridoo | **3,4** | 7,4 |
| Psalter gestrichen C4 | **3,8** | 6,5 |
| Klarinette D3 | **4,4** | 11,0 |
| Weinglas | **5,6** | 9,0 |
| Kontrabass E1 | 4,2 | **3,8** |
| Becken gestrichen | 5,1 | **4,2** |
| Mbira B3 | 7,0 | **5,2** |
| Röhrenglocke C4 | 11,7 | **5,3** |

Alle 11 liegen mit dem besseren Modell unter Neons Ziel von 6 dB. Bei 4 von 11 gewinnt das freie Modell: Punkt 3 oben (beide rechnen, besseres nehmen) bestätigt sich. Ob es gut klingt, sagt die Messung nicht; das entscheidet Louis.

**Umfang:** Ziel 150 Klänge in drei Wellen (40, 55, 55) mit je 3 bis 4 Tonhöhen (Formanten wandern sonst mit). Zuerst nur Welle 1 aus den beiden CC0-Bibliotheken, dann hört Louis. Welle 2 und 3 auch aus weiteren, einzeln geprüften Quellen. Speicher grob geschätzt 0,1 MB je Modell: Welle 1 etwa 12 bis 16 MB, alle zusammen etwa 45 bis 60 MB. Die Klänge liegen in einer eigenen Bibliotheksdatei neben dem Plugin und werden erst bei Benutzung geladen. Notennamen in den Dateien liegen oft eine Oktave tiefer als üblich (Psalter "C4" klingt mit 523 Hz): Tonhöhe messen, nicht dem Dateinamen glauben.

**Nachweis:** `docs/Klangquellen.md` mit Klang, Quelldatei, Bibliothek, Lizenz. Namensnennung ist bei CC0 keine Pflicht, wir nennen Versilian Studios trotzdem. Keine rohen Aufnahmen ins Repo, nur Modelle und das Umrechnungsskript.
