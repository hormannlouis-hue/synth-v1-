# UI-Referenz: Browser-Tool "Formel-Melodie"

Dies ist der Stand des Browser-Prototyps (index.html, im Browser oeffnen: Bilder liegen in art/). Er dient nur als Vorlage fuer Ansicht und Verhalten des Melodie-Generators im Plugin. Kein Code zum Uebernehmen, die Logik liegt in core.js.

- Zwei Ansichten: Band (Voegel/Moewen als Noten auf einer Flaeche) und Ring (Schritte auf einem Kreis, Tonhoehe = Radius, Playhead dreht sich). Wechsel per Klick auf die Flaeche oder Knopf.
- Kick: nur ein handgezeichneter Ring-Puls, keine Blumen oder Gischt (vom Nutzer verworfen).
- Bedienung: Profil, Tonart/Skala, Seed, Zahlenquelle (pi, e, wurzel2, Fibonacci, Primzahlen), Lesart Ton/Schritte, Aufbau-Regler mit Automatik, Wuerfel (aendert nur die Melodie), Play/Stop.
- ui_body.js und ui_head.html sind die Quellen von index.html (Logik von core.js eingebettet).
