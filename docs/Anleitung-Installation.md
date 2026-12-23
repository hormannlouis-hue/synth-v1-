# So installiere ich Plugin und Klangbibliothek (Windows, FL Studio)

1. Auf GitHub unter **Actions** den neuesten grünen Lauf auf diesem Branch öffnen, unten **WT-Synth-VST3-windows** herunterladen und entpacken.
   Darin liegen zwei Dinge: der Ordner `WT Synth.vst3` und die Datei `WT-Synth-Klaenge.wtlib`.
2. FL Studio schließen.
3. **Beide** nach `C:\Program Files\Common Files\VST3` kopieren, nebeneinander (Windows fragt nach Administratorrechten). Die alte Version überschreiben.
   Die Bibliotheksdatei gehört **neben** den Ordner `WT Synth.vst3`, nicht hinein.
4. FL Studio öffnen, **Options > Manage plugins > Find installed plugins**.
5. Prüfen: Plugin öffnen, **Details > Aufnahme > Klänge zeigen**. Dort stehen 40 Klänge.

**Steht dort „Keine Klangbibliothek gefunden“?** Die Datei liegt am falschen Ort. Ohne Administratorrechte geht auch `Dokumente\WT Synth\WT-Synth-Klaenge.wtlib` (Ordner selbst anlegen).
Danach im Plugin auf die Meldung klicken, es sucht noch einmal. Ohne die Datei läuft alles andere normal, nur die Werkklänge fehlen.

**Fehlt das Plugin nach dem Suchen oder kommt „Bad Image“?** Vermutlich blockiert Smart App Control die unsignierte Datei. Bitte melden, **nichts abschalten**.
