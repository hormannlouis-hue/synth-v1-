# So installiere ich Plugin und Klangbibliothek (Windows, FL Studio)

1. Auf GitHub unter **Actions** den neuesten grünen Lauf auf diesem Branch öffnen, unten **WT-Synth-VST3-windows** herunterladen und entpacken.
   Darin liegen drei Dinge: die Ordner `WT Synth.vst3` (der Synth) und `WT Synth FX.vst3` (dieselben Effekte für eine Mixerspur) und die Datei `WT-Synth-Klaenge.wtlib`.
2. FL Studio schließen.
3. **Alle drei** nach `C:\Program Files\Common Files\VST3` kopieren, nebeneinander (Windows fragt nach Administratorrechten). Die alte Version überschreiben.
   Die Bibliotheksdatei gehört **neben** die beiden Ordner, nicht hinein. Sie gilt für beide Plugins.
4. FL Studio öffnen, **Options > Manage plugins > Find installed plugins**.
5. Prüfen: Plugin öffnen, **Details > Aufnahme > Klänge zeigen**. Dort stehen 40 Klänge.

**Steht dort „Keine Klangbibliothek gefunden“?** Die Datei liegt am falschen Ort. Ohne Administratorrechte geht auch `Dokumente\WT Synth\WT-Synth-Klaenge.wtlib` (Ordner selbst anlegen).
Danach im Plugin auf die Meldung klicken, es sucht noch einmal. Ohne die Datei läuft alles andere normal, nur die Werkklänge fehlen.

**Fehlt das Plugin nach dem Suchen oder kommt „Bad Image“?** Vermutlich blockiert Smart App Control die unsignierte Datei. Bitte melden, **nichts abschalten**.
