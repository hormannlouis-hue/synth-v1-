"""Rechnet die Klaenge der docs/Klangliste.csv in die Bibliotheksdatei um (Aufnahmen vorher mit holen.py laden).
Aufruf: python3 -I Tools/werkklaenge/bauen.py messen|bauen <ordner mit aufnahmen> [wellen, z. B. 1 oder 1,2] [--klangbau build/WTSynthKlangbau] [--aus <ordner>] [--liste <csv>]
messen: nur Tabelle (erste 4 s wie die Liste). bauen: Klaenge/WT-Synth-Klaenge.wtlib, docs/Klangquellen.md und Tabelle.
Neuer Klang = neue Zeilen in der Liste. Spalten: anzeigename (leer = name), taste_hz (nur fuer Klaenge ohne Tonhoehe: Taste, auf der die Aufnahme unveraendert klingt), laenge_s (leer = 6)."""
import csv, os, statistics, subprocess, sys, tempfile, unicodedata

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, HERE)
import holen

def kennung(name):      # stabil: steht in Presets und Projekten
    t = unicodedata.normalize("NFKD", name.lower()).encode("ascii", "ignore").decode(); return "-".join("".join(c if c.isalnum() else " " for c in t).split())

def main():
    a = sys.argv[1:]; opt = {}
    for k in ("--klangbau", "--aus", "--liste"):
        if k in a: i = a.index(k); opt[k] = a[i + 1]; del a[i:i + 2]
    art, roh = a[0], a[1]; wellen = (a[2] if len(a) > 2 else "1").split(","); tool = os.path.abspath(opt.get("--klangbau", os.path.join(ROOT, "build", "WTSynthKlangbau")))
    aus = os.path.abspath(opt.get("--aus", os.path.join(ROOT, "Klaenge"))); rows = [r for w in wellen for r in holen.liste(w, opt.get("--liste"))]
    fehlt = [r["datei"] for r in rows if not os.path.exists(holen.ort(roh, r))]
    if fehlt: sys.exit("zuerst holen.py: es fehlen " + ", ".join(fehlt[:5]))
    os.makedirs(aus, exist_ok=True); tsv = os.path.join(tempfile.mkdtemp(), "auftrag.tsv"); bericht = os.path.join(aus if art == "messen" else os.path.dirname(tsv), "messung.csv")
    with open(tsv, "w", encoding="utf-8") as f:
        for r in rows:
            note = r["lizenz"] if r["lizenz"].startswith("CC BY") else ""
            f.write("\t".join([kennung(r["name"]), r.get("anzeigename") or r["name"], KATEGORIE.get(r["kategorie"], r["kategorie"]), note, os.path.abspath(holen.ort(roh, r)), r["grundton_hz"], r.get("taste_hz") or "0", r.get("laenge_s") or "0"]) + "\n")
    lib = os.path.join(aus, "WT-Synth-Klaenge.wtlib"); p = subprocess.run([tool, art, tsv, bericht] + ([lib] if art == "bauen" else [])); erg = list(csv.DictReader(open(bericht, encoding="utf-8"), delimiter=";"))
    zahl = lambda s: float(s) if s not in ("", "nan") else float("nan"); klaenge = {}
    for r, e in zip(rows, erg): klaenge.setdefault(r["name"], []).append((r, e))
    print("Klang | Liste (Median) | hier (Median) | Unterschied | je Datei: Hz Liste/hier, bestes Modell"); schlechter, ueber = [], []
    for n, z in klaenge.items():
        best = [min(v for v in (zahl(e["abstand4_harmonisch"]), zahl(e["abstand4_frei"])) if v >= 0) for _, e in z if not e["fehler"]]; hier = statistics.median(best) if best else float("nan"); soll = zahl(z[0][0]["abstand_median_db"])
        if hier > soll + 1.0: schlechter.append(n)
        if hier > 6.0: ueber.append(n)
        print(f"{n} | {soll:.2f} | {hier:.2f} | {hier - soll:+.2f} | " + ", ".join(f"{zahl(r['grundton_hz']):.0f}/{zahl(e['grundton_hz']):.0f} {e['modell'][0]}{min(zahl(e['abstand4_harmonisch']), zahl(e['abstand4_frei'])):.1f}{' AKKORD' if e['akkord'] == '1' else ''}{' ' + e['fehler'] if e['fehler'] else ''}" for r, e in z))
    print("mehr als 1 dB schlechter als die Liste:", ", ".join(schlechter) or "keiner"); print("ueber 6 dB:", ", ".join(ueber) or "keiner")
    if art == "bauen" and p.returncode == 0: quellen(roh, rows)
    return p.returncode

KATEGORIE = {"Ungewoehnlich gespielt": "Besonders", "Glas und Metall": "Glas, Metall", "Geraeusch": "Geräusch", "Blaeser": "Bläser"}

def quellen(roh, rows):        # docs/Klangquellen.md: Klang, Quelldatei, Bibliothek, Lizenz
    staende = dict(l.split() for l in open(os.path.join(roh, "staende.txt")) if len(l.split()) == 2); o = []
    o += ["# Klangquellen der Werkklänge", "", "Erzeugt von `Tools/werkklaenge/bauen.py`. In der Bibliotheksdatei stecken keine Aufnahmen, sondern daraus berechnete Spektralmodelle.", "", "## Namensnennung (Pflicht bei CC BY)", ""]
    o += ["- **Chorklänge** (" + "; ".join(sorted({(r.get('anzeigename') or r['name']) for r in rows if r['repo'] == 'thepok/epic-choir'})) + "): Choir samples derived from VocalSet (Wilkins, Seetharaman, Wahl, Pardo 2018), CC BY 4.0, https://doi.org/10.5281/zenodo.1442513 — epic-choir by thepok, https://github.com/thepok/epic-choir. Lizenz: https://creativecommons.org/licenses/by/4.0/. **Bearbeitet: in Spektralmodelle umgerechnet.**",
          "- **E-Pianos** (" + "; ".join(sorted({(r.get('anzeigename') or r['name']) for r in rows if r['repo'].endswith('E-Pianos')})) + "): Greg Sullivan, „E-Pianos“, CC BY 3.0, https://github.com/sfzinstruments/GregSullivan.E-Pianos. Lizenz: https://creativecommons.org/licenses/by/3.0/. **Bearbeitet: in Spektralmodelle umgerechnet.**", "",
          "Keine Billigung durch die Urheber ist damit behauptet.", "", "## Dank (CC0, keine Pflicht)", "", "Versilian Studios (VSCO 2 Community Edition, VCSL), Karoryfer Samples, D. Smolken und die Beitragenden von sfzinstruments.", "", "## Bibliotheken und benutzter Stand", "", "| Bibliothek | Lizenz | Stand |", "|---|---|---|"]
    for repo in sorted({r["repo"] for r in rows}): o.append(f"| https://github.com/{repo} | {next(r['lizenz'] for r in rows if r['repo'] == repo)} | {'Release v1.0' if repo == 'thepok/epic-choir' else '`' + staende.get(repo, '?')[:12] + '`'} |")
    o += ["", "## Jede Datei", "", "| Klang im Plugin | Quelldatei | Bibliothek | Lizenz |", "|---|---|---|---|"]
    for r in rows: o.append(f"| {r.get('anzeigename') or r['name']} | `{r['datei']}` | {r['repo']} | {r['lizenz']} |")
    open(os.path.join(ROOT, "docs", "Klangquellen.md"), "w", encoding="utf-8").write("\n".join(o) + "\n")

if __name__ == "__main__": sys.exit(main())
