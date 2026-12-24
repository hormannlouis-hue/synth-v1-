# Effekte, zweite Runde: Spektral, Körner, Echo mit Tonhöhe, Eigener Raum (Plan, 24.12.2026)

Setzt auf Stufe 7 des Auftrags „Effekte“ auf (`7936d97` oder neuer). Formeln und Startwerte: `Neon_WT-Synth_Effekt-Architektur.pdf`, Abschnitte 3.2 (Modus 7) und 3.5. **Wo dieser Plan abweicht, gilt dieser Plan.** Rechenvorlage: `Tools/effekt_prototyp/spektral.h`, `faltung.h`, `raum_antwort.py`.

Danach ist die Effektliste vollständig: keine reservierten Module mehr, Neons 30 Vorlagen komplett.

**Hörstand (24.12.):** Louis hat die acht Beispiele des Prototyps gehört („Effekt-Hörprobe 2“), alle acht „geil“: Standbild, Verwischen, Teilton-Echo, Körner-Wolke, Takt-Körner, Echo mit Tonhöhe, Klang als Raum, Rückwärts-Raum. Eine Person, ein Durchgang, ohne Blindvergleich. Die Werte der Hörbeispiele sind damit die Startwerte. Ungehört bleiben alle anderen Einstellungen, die eigene Raumaufnahme (Klatscher) und der Bau im Plugin.

## 1. Regeln, die weiter gelten
Alles aus `Effekte-Plan.md`, Abschnitt 2: neue Parameter nur anhängen, Auswahllisten mit Reserve, 38 Samples Latenz, Bass unter `fx_bass_hz` trocken und mono, ein Modul nur einmal. Die Laufzeit der Spektren liegt immer nur im nassen Weg.

Einträge: Spektral = 16, Körner = 17 (beide reserviert), **Eigener Raum = 21** (neu, passt in die 32er-Liste). Im Send: 5 = Spektral, 6 = Körner, 7 = Eigener Raum.

## 2. Gemeinsamer Baustein: Kurzzeitspektrum
Eine Klasse für alle Spektral-Arten und das Tonhöhen-Echo, Hann-Fenster hin und zurück. Links und rechts teilen sich eine komplexe Transformation und die Rechenarbeit wird über den Schritt verteilt, beides wie in `Source/Octave.h`. Fenster bei 88,2/96 kHz verdoppeln.

Der Prototyp rechnet ungeteilt und kostet 4 bis 7 % eines Kerns. Ziel im Plugin: **höchstens 3 % im Mittel, schwerster 64er-Block höchstens das 1,5-Fache.**

## 3. Spektral (`specfx_mode`)
Neon nimmt Fenster 1024. Das löst Töne unter etwa 200 Hz nicht auf und klingt beim Einfrieren metallisch. Hier: 4096 mit Schritt 512 (Standbild, Verwischen), 2048 mit Schritt 256 (Teilton-Echo).

**0 Standbild.** Betrag und Momentanfrequenz je Bin merken, Phase gleichmäßig weiterdrehen. Vier Bilder im Vorrat: Das neue blendet in 0,12 s ein, die alten klingen über `specfx_time` aus.
- `specfx_when` entscheidet, wann eingefroren wird: **Hand** (`specfx_freeze`), **jeder Anschlag**, **jeder Takt**. Anschläge innerhalb von 40 ms zählen als einer. Aufgenommen wird 117 ms nach dem Auslösen, sonst friert der Anschlag mit ein.
- So bekommt man beim Spielen von selbst eine Fläche unter die eigene Melodie. Bei „jeder Takt“ zählt der Klang nach der Eins, gibt es dort keinen, bleibt das alte Bild.
- Sind alle Tasten los oder stoppt das Lied, klingt das Bild über `specfx_time` aus. Bei „Hand“ bleibt es, bis man loslässt.
- `specfx_amt` = Leben: begrenztes Schweben der Phasen. **Nicht** als Zufallslauf, sonst verliert der Ton bis 5 dB und zerfällt.
- Gemessen (220 Hz, 8 Teiltöne): Leben 0 hält den Pegel auf 0,01 dB und 63 dB rein, 0,3 auf 0,1 dB und 30 dB, 1,0 auf 1,2 dB und 19 dB.

**1 Verwischen.** Jeder Bin klingt einzeln über `specfx_time` nach. `specfx_tilt` trennt Töne und Rauschen: −1 verwischt nur das Rauschen, +1 nur die Töne. Das ersetzt Neons Bilateralfilter.

**2 Teilton-Echo.** Jedes Drittel-Oktav-Band hat seine eigene Echozeit, und zwar auf dem Taktraster (`specfx_sync`, Start 1/16), nicht stufenlos wie bei Neon. Muster `specfx_pattern`: auf, ab, auf und ab, gewürfelt (links und rechts verschieden). Schritte `specfx_steps` 3 bis 16. Rückkopplung `specfx_fb` bis 0,85 mit Sättiger. Zwei Abgriffe je Band: Der Ausgang liest mit abgezogener Laufzeit (`D − 2048`), der Kreis mit der vollen Zeit `D`. Liest auch der Kreis verkürzt, läuft jede Wiederholung 43 ms zu früh (war im ersten Prototyp so). Gemessen in vier Bändern: Der Abstand zwischen den Wiederholungen stimmt auf 0,03 Sechzehntel (4 ms) genau. Längste Bandzeit 4 s, sonst sinkt die Zahl der Schritte. Ringspeicher danach bemessen (rund 12 MB bei 48 kHz), erst beim Einstecken des Moduls außerhalb des Audio-Threads anfordern. Klangwechsel nur durch Verschieben ganzer Rahmen, keine Phasenrechnung.

Werte der Hörbeispiele: Standbild Leben 0,35, Ausklang 1,6 s, nass −2 LU. Verwischen 3,5 s, Tilt 0,6, Leben 0,3, nass −1 LU. Teilton-Echo 1/16, 8 Schritte, auf und ab, Rückkopplung 0,55, nass +1 LU.

## 4. Körner
Zwei Fehler in Neons Entwurf, beide nachgestellt:
- **Pegel durch √(aktive Körner):** Bei jedem Kornstart springt der Pegel aller anderen Körner. Das knackt: Hochton-Spitze bei einem reinen Sinus −12 dB gegen den Pegel, mit fester Norm −96 bis −119 dB (−59 dB bei 0,4 s und 40 Körnern). Hier: fester Faktor aus der erwarteten Überlappung `Größe × Dichte × 0,375`, gleitend nachgeführt.
- **8 Körner reichen nicht:** 400 ms bei 40 pro Sekunde sind 16 gleichzeitig, mit Streuung mehr. Hier 24 Plätze.

Dazu: `gran_oct` (Anteil der Körner eine Oktave höher, passt immer zur Tonart) und `gran_sync` (Körner auf dem Taktraster statt frei). Pegel über Dichte und Größe: höchstens 0,2 dB Unterschied ab Überlappung 1,5, bei wenigen Körnern leiser.

Rückwärtskörner brauchen keinen Sicherheitsabstand, Vorwärtskörner mit höherer Tonhöhe schon: `(r − 1) × Länge`.

Werte der Hörbeispiele: Wolke 240 ms, 18/s, Streuung 0,5, Rückwärts 0,45, Rückkopplung 0,3, Oktave 0,45, nass +1 LU. Takt 90 ms auf 1/16, Streuung 0,12, Rückwärts 0,25, Rückkopplung 0,25, Oktave 0,35, trocken auf 0,35.

## 5. Echo mit Tonhöhe (`echo_engine` = 7)
Kein Versatz mit zwei Leseköpfen (der eierte im letzten Entwurf bis 39 Cent), sondern Spektralgipfel verschieben, nach Laroche und Dolson 1999: Gipfel suchen, genaue Frequenz aus der Phasendifferenz, Umgebung des Gipfels um ganze Bins verschieben, Restfrequenz als laufende Phase. Links und rechts teilen sich die Gipfel.

- `echo2_pitch` −12 bis +12 Halbtöne, Start +12. Jede Wiederholung steigt oder fällt weiter.
- Gemessen mit diesen Fenstern, Einzelton: auf 0,2 Cent genau, 49 bis 63 dB rein, für +12, +7, +5, +3 und −12. Vorecho bei einem gezupften Ton (Fenster 8192): 40 ms vor dem Einsatz −37 dB, 20 ms davor −30 dB; mit 4096 −50 und −34 dB.
- **Fensterwahl nach Echozeit:** 8192 mit Schritt 2048 ab 230 ms, darunter 4096 mit Schritt 1024. Grund: Ein tiefer enger Moll-Akkord (C3) um eine Quinte versetzt ist mit 4096 nur 5 dB rein, mit 8192 sind es 23 dB (C4-Dur: 30 und 38 dB). Kürzeste Echozeit in diesem Modus 110 ms, längere Notenwerte bleiben im Takt.
- Die Laufzeit wird von der Echozeit abgezogen. In der Rückkopplung Hochpass 160 Hz, Tiefpass 7,5 kHz, tanh, Seiten getauscht.
- Feste Intervalle außer der Oktave können aus der Tonart fallen, das ist hier gewollt. Wer in der Tonart bleiben will, nimmt das Melodie-Echo.

Werte der Hörbeispiele: 3/16, Rückkopplung 0,62, +12 und +7, nass −3 LU.

## 6. Eigener Raum (Faltung)
Neon wollte das nicht bauen (externe Dateien, starre Räume). Wir bauen es, aber anders: **Presets nutzen nur Werkklänge als Raum**, es gibt keine Dateipfade. Eigene Aufnahmen sind für Louis selbst.

**Quellen.** (a) Werkklang aus der Bibliothek, einmal als Ton durch `spec::Voice` gerechnet, **stereo mit `width` = 1** und ohne Schleife. Klänge mit Tonhöhe rechnet man auf dem Grundton des Generators (`conv_tune` verschiebt), sonst reibt sich der Raum an der Tonart; Geräusche auf C4. Der Hall ist dann eine Meerestrommel, ein Chor, ein Gong. (b) Eigene Raumaufnahme (WAV, AIFF, FLAC, MP3, M4A): im Treppenhaus einmal klatschen, laden, fertig.
**Unterschied zum Klangkörper:** Der bildet 32 Eigentöne nach. Die Faltung nimmt den ganzen Klang samt Rauschen und Verlauf.

**Aufbereitung** (Hintergrund-Thread, `raum_antwort.py`): Anfang suchen (leise Geräusche vor dem Klatscher und Pausen überspringen, der lauteste Ausschlag zählt); bei eigenen Aufnahmen **je Oktave getrennt** Rauschboden finden und den Ausklang darüber hinaus fortsetzen (`raum()`). Höhen klingen viel früher aus als Tiefen, ein gemeinsamer Zerfall klänge oben zu lang. Test mit Kunstsignal: sieben Bänder von 0,25 bis 0,6 s, jedes auf 5 % genau gefunden, viermal gedehnt auf 6 %; steile Bänder nehmen und nicht über dB-Werte mitteln (Begründung in der Datei); die ersten 2,5 ms (der Klatscher selbst) abdämpfen und die Klangfarbe halb einebnen, sonst klingt der Raum nach Klatschen; bei Werkklängen Klangfarbe halb einebnen; Hochpass 180 Hz; **jede Seite für sich** auf Energie 1 bringen (die Meerestrommel stand sonst 4 dB schief). Klatscher ist in der Aufnahme übersteuert oder zu kurz: klare Meldung statt schlechtem Hall.

**Zweite Aufnahme für rechts.** Handys nehmen Mono auf, ein Klatscher ergibt also einen Raum ohne Breite. Deshalb zwei Plätze: „Links“ und „Rechts (freiwillig)“. Zwei Klatscher im selben Raum ergeben echtes Stereo (erprobt mit zwei Handy-Aufnahmen: Gleichlauf 0,01). Liegt nur eine vor oder ist eine Stereodatei auf beiden Seiten gleich, die rechte Seite aus derselben Aufnahme mit anderem Rauschen und einem Allpass herleiten, der nur die Phase ändert.

**Größer machen.** `conv_len` darf bei eigenen Aufnahmen auch **über** den echten Nachhall hinaus: Der Ausklang wird je Oktave gedehnt (`dehnen`), so wird aus einem Bad eine Halle mit derselben Farbe. Startwert beim Laden: der echte Nachhall.

**Rechnen.** Zwei Stufen: die ersten 8192 Proben in 256er-Teilen, der Rest in 4096er-Teilen mit einem Block Rechenzeit Vorlauf. Laufzeit 256 Proben, nur im nassen Weg. Prototyp gegen direkte Faltung −126 dB, Last 2,4 / 2,6 / 2,9 % bei 1 / 3 / 6 s. Mit nur einer Teilgröße waren es 16 % bei 6 s. Die 4096er-Arbeit verteilen, sonst trägt ein Block alles.

**Regler:** `conv_mix`; `conv_len` 0,2 bis 6 s (kürzt durch schnelleres Ausklingen, nicht durch Abschneiden; darf auch verlängern); `conv_pre` 0 bis 250 ms; `conv_tone` dunkel bis hell; `conv_rev` rückwärts; `conv_sync` Länge im Takt. Rückwärts mit Takt: Der Raum schwillt an und endet genau auf dem Schlag.
**Pegel:** Töne, die auf Eigentöne des Raums treffen, werden laut. Deshalb dieselbe Pegelhaltung wie bei Klangkörper und Akkordhall (`ModeLevel`), Ziel nass gegen trocken höchstens +3 LU.
**Wechsel** der Quelle oder eines Reglers, der die Antwort neu rechnet: fertige Antwort ohne Sperre übergeben (wie `BodyExchange`), 50 ms überblenden.
**Speichern:** Werkklang als Kennung. Eigene Aufnahme im Projekt, 16 Bit, verlustfrei gepackt, höchstens 6 s. Beim Speichern einer Vorlage mit eigener Aufnahme kommt sie mit.

Werte der Hörbeispiele: `meerestrommel` auf C4, 3,5 s, nass −2 LU. `chor-sopran-ee` auf D4 (Grundton), 2,0 s rückwärts, nass gleich laut.

## 7. Alle neuen Parameter (in dieser Reihenfolge anhängen)
| Kennung | Bereich | Kurve | Start |
|---|---|---|---|
| `specfx_mix` | 0 bis 1 | linear | 0 |
| `specfx_mode` | Standbild, Verwischen, Teilton-Echo | Auswahl, 16 | Standbild |
| `specfx_amt` (Leben) | 0 bis 1 | linear | 0,35 |
| `specfx_tilt` | −1 bis +1 | linear | 0 |
| `specfx_fb` | 0 bis 0,85 | linear | 0,55 |
| `specfx_freeze` | aus, an | Schalter | aus |
| `specfx_when` | Hand, Jeder Anschlag, Jeder Takt | Auswahl, 16 | Jeder Takt |
| `specfx_time` | 0,2 bis 12 s | log | 2 s |
| `specfx_sync` | 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4 | Auswahl, 16 | 1/16 |
| `specfx_steps` | 3 bis 16 | ganzzahlig | 8 |
| `specfx_pattern` | Auf, Ab, Auf und ab, Gewürfelt | Auswahl, 16 | Auf und ab |
| `gran_mix` | 0 bis 1 | linear | 0 |
| `gran_size` | 20 bis 400 ms | log | 110 ms |
| `gran_dens` | 4 bis 40 Hz | log | 14 Hz |
| `gran_pitch` | −12 bis +12 Halbtöne | ganzzahlig | 0 |
| `gran_spray` | 0 bis 1 | linear | 0,35 |
| `gran_rev` | 0 bis 1 | linear | 0,2 |
| `gran_fb` | 0 bis 0,75 | linear | 0,2 |
| `gran_oct` | 0 bis 1 | linear | 0 |
| `gran_sync` | Frei, 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4 | Auswahl, 16 | Frei |
| `echo2_pitch` | −12 bis +12 Halbtöne | ganzzahlig | +12 |
| `conv_mix` | 0 bis 1 | linear | 0 |
| `conv_len` | 0,2 bis 6 s | log | 2,5 s |
| `conv_pre` | 0 bis 250 ms | quadratisch | 0 |
| `conv_tone` | −1 bis +1 | linear | 0 |
| `conv_tune` | −12 bis +12 Halbtöne | ganzzahlig | 0 |
| `conv_rev` | aus, an | Schalter | aus |
| `conv_sync` | Frei, 1/4, 1/2, 1 Takt, 2 Takte | Auswahl, 16 | Frei |

Die Quelle des Raums (Werkklang oder eigene Aufnahme) steht im Zustand wie die Klänge des Klangkörpers, nicht als Parameter. `specfx_when` zählt nur, solange das Modul steckt und `specfx_mix` über null ist. Kurven, die `FxKind` noch nicht kennt (ganzzahlig), als gerasterten linearen Regler anlegen.

## 8. Modulation, Vorlagen, Presets
- Ziele: 50 Echo-Tonhöhe, 58 Körner-Dichte (beide reserviert), neu 61 Spektral-Stärke, 62 Körner-Größe, 63 Eigener Raum Anteil.
- Vorlagen: Neons F4, F5, F7, G3 und acht neue, je zwei je Effekt.
- 16 Presets „Welle 4“, vier je Gruppe, Pegelregeln wie Welle 3, Bässe ohne Hall.

## 9. Lizenz und Privates
Kein GPL-Code, eigene FFT. Repo ist öffentlich: keine Raumaufnahmen von Louis einchecken, Tests nur mit Kunstsignalen.
