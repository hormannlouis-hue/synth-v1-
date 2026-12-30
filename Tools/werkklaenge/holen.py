"""Laedt nur die Dateien, die docs/Klangliste.csv fuer eine Welle nennt (nie eine ganze Bibliothek), in einen Ordner AUSSERHALB des Repos.
GitHub-Repos: einzelne Dateien ueber raw.githubusercontent.com. Release-Zips (epic-choir): nur die Bytes der gesuchten Dateien ueber Range-Anfragen.
Aufruf: python3 -I Tools/werkklaenge/holen.py <welle> <zielordner> [andere liste]"""
import csv, io, os, re, subprocess, sys, urllib.parse, urllib.request, zipfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__)); LISTE = os.path.join(HERE, "..", "..", "docs", "Klangliste.csv")
# Nur diese Quellen sind freigegeben (docs/Klangliste.md); alles andere bricht ab.
FREI = {"sgossner/VSCO-2-CE", "sgossner/VCSL", "sfzinstruments/aliexpress-erhu", "sfzinstruments/ganjo", "sfzinstruments/dsmolken.double-bass", "sfzinstruments/karoryfer-bigcat.cello", "thepok/epic-choir", "sfzinstruments/GregSullivan.E-Pianos"} \
    | {"sfzinstruments/karoryfer." + n for n in "ergo meatbass sneakybass growlybass black-and-blue-basses pastabass swagbass fashionbass horsepulse string-cyborgs scarypiano war-tuba bear-sax weresax shinyguitar black-and-green-guitars caveman-cosmonaut".split()}
LIZENZEN = {"CC0 1.0", "CC BY 4.0", "CC BY 3.0"}

def liste(welle, datei=None):
    with open(datei or LISTE, encoding="utf-8") as f: rows = [r for r in csv.DictReader(f, delimiter=";") if r["welle"] == str(welle)]
    for r in rows:
        m = re.match(r"https://github\.com/([^/ ]+/[^/ ]+)", r["quelle"]); r["repo"] = m.group(1) if m else ""
        if r["repo"] not in FREI or r["lizenz"] not in LIZENZEN: sys.exit(f"nicht freigegeben: {r['name']} aus {r['quelle']} ({r['lizenz']})")
    return rows

def ort(ziel, r): return os.path.join(ziel, r["repo"].replace("/", "__"), *[p for p in r["datei"].split("/") if p not in ("", ".", "..")])

class Fern(io.RawIOBase):        # eine Datei im Netz als lesbare, springende Datei (Range-Anfragen)
    def __init__(self, url):
        q = urllib.request.Request(url, headers={"Range": "bytes=0-0"})
        with urllib.request.urlopen(q, timeout=60) as a: self.url = a.geturl(); self.n = int(a.headers["Content-Range"].split("/")[1])
        self.p = 0; self.geladen = 0
    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.p
    def seek(self, o, w=0): self.p = o if w == 0 else self.p + o if w == 1 else self.n + o; return self.p
    def readinto(self, b):
        n = min(len(b), self.n - self.p)
        if n <= 0: return 0
        with urllib.request.urlopen(urllib.request.Request(self.url, headers={"Range": f"bytes={self.p}-{self.p + n - 1}"}), timeout=120) as a: d = a.read()
        b[:len(d)] = d; self.p += len(d); self.geladen += len(d); return len(d)

def stand(repo):                 # welcher Stand der Bibliothek benutzt wurde
    return subprocess.run(["git", "ls-remote", f"https://github.com/{repo}.git", "HEAD"], capture_output=True, text=True, timeout=60).stdout.split("\t")[0]

def main(welle, ziel, datei=None):
    rows = liste(welle, datei); os.makedirs(ziel, exist_ok=True); staende = {repo: stand(repo) for repo in sorted({r["repo"] for r in rows})}
    offen = [r for r in rows if not os.path.exists(ort(ziel, r))]; einzeln = [r for r in offen if r["repo"] != "thepok/epic-choir"]; summe = 0
    def hol(r):
        u = f"https://raw.githubusercontent.com/{r['repo']}/{staende[r['repo']] or 'HEAD'}/" + urllib.parse.quote(r["datei"])
        with urllib.request.urlopen(u, timeout=120) as a: d = a.read()
        o = ort(ziel, r); os.makedirs(os.path.dirname(o), exist_ok=True)
        with open(o, "wb") as f: f.write(d)
        return len(d)
    with ThreadPoolExecutor(6) as ex: summe += sum(ex.map(hol, einzeln))
    for teil in sorted({r["datei"].split("/")[1] for r in offen if r["repo"] == "thepok/epic-choir"}):
        fern = Fern(f"https://github.com/thepok/epic-choir/releases/download/v1.0/epic-choir-v1.0-{teil}.zip"); z = zipfile.ZipFile(io.BufferedReader(fern, 1 << 18))
        for r in offen:
            if r["repo"] == "thepok/epic-choir" and r["datei"].split("/")[1] == teil:
                name = next(n for n in z.namelist() if n.endswith(r["datei"])); o = ort(ziel, r); os.makedirs(os.path.dirname(o), exist_ok=True)
                with open(o, "wb") as f: f.write(z.read(name))
        summe += fern.geladen
    with open(os.path.join(ziel, "staende.txt"), "w") as f: f.writelines(f"{k} {v}\n" for k, v in staende.items())
    print(f"{len(rows)} Dateien, {len(offen)} neu geladen, {summe / 1e6:.0f} MB")

if __name__ == "__main__": main(*sys.argv[1:4])
