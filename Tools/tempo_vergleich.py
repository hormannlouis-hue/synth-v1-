#!/usr/bin/env python3
"""Compares the speed of two builds of WTSynthMeasure on the same machine, in turns (base, new, base, new ...).

    python3 -I Tools/tempo_vergleich.py <WTSynthMeasure of the base> <WTSynthMeasure of the new state> <folder for the results>
        [--runden 4] [--laeufe 15] [--faelle cpu16,...] [--seiten 0,1,...] [--programme 283] [--kerne 4] [--ohne-ui] [--nur-summen "title"]

Writes bericht.md (tables) and roh.txt (every line the programs printed). Exit code 1 if the two builds do not sound the same or a
measurement of the sound is missing; a failed window measurement ("ui") is only reported. Used by .github/workflows/tempo-vergleich.yml.
The sound library (WT-Synth-Klaenge.wtlib) has to lie next to both programs.
"""
import argparse
import concurrent.futures
import itertools
import os
import re
import statistics
import subprocess
import sys
import time

CASES = "cpu16,fx136-3,fx219-1,fx219-4,cpu16-tog,steal,one-voice,one-uni7,uni1-16,uni2-16,cpu16-96k,cpu16-b17,cpu16-b1"
LINE = re.compile(r"^tempo;([^;]+);runs \d+;heaviest ([\d.]+);p99 ([\d.]+);mean ([\d.]+);block (\d+);([0-9a-f]{16})(;RUNS DIFFER)?", re.M)


def processor_seconds(proc):
    """User and kernel time of a finished child. The programs cannot tell it themselves on Windows: std::clock() is wall time there."""
    if os.name == "nt":
        import ctypes
        from ctypes import wintypes
        t = [wintypes.FILETIME() for _ in range(4)]
        k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.GetProcessTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
        if not k.GetProcessTimes(int(proc._handle), *[ctypes.byref(x) for x in t]):
            raise OSError(ctypes.get_last_error())
        return sum((x.dwHighDateTime << 32 | x.dwLowDateTime) * 1e-7 for x in t[2:])
    return proc.rusage.ru_utime + proc.rusage.ru_stime


class Bench:
    def __init__(self, out):
        self.number = itertools.count()      # names the temporary files: the clock of Windows is too coarse for calls that start together
        self.out, self.raw = out, open(os.path.join(out, "roh.txt"), "w", encoding="utf-8")

    def call(self, exe, *args, timeout=1800):
        """Output and processor time of one call; raises if it fails."""
        with open(os.path.join(self.out, "stdout-%d.tmp" % next(self.number)), "w+", encoding="utf-8", errors="replace") as f:
            proc = subprocess.Popen([exe, self.out, *map(str, args)], stdout=f, stderr=subprocess.DEVNULL)
            if os.name == "nt":
                try:
                    proc.wait(timeout)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    raise
            else:
                end = time.monotonic() + timeout
                while True:
                    pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
                    if pid:
                        proc.returncode, proc.rusage = os.waitstatus_to_exitcode(status), usage
                        break
                    if time.monotonic() > end:
                        proc.kill()
                        raise subprocess.TimeoutExpired(proc.args, timeout)
                    time.sleep(0.02)
            f.seek(0)
            text, name = f.read(), f.name
        os.remove(name)
        if proc.returncode != 0:
            raise RuntimeError("%s %s: exit code %s" % (exe, " ".join(map(str, args)), proc.returncode))
        return text, processor_seconds(proc)

    def log(self, who, text):
        for line in text.splitlines():
            self.raw.write("%s;%s\n" % (who, line))
        self.raw.flush()


def tempo(bench, builds, rounds, runs, cases, report):
    got = {}
    for r in range(rounds):
        for case in cases:
            for who in ("basis", "neu") if r % 2 == 0 else ("neu", "basis"):       # the order changes from round to round, so that a slow drift of the machine hits both
                text, _ = bench.call(builds[who], "tempo", runs, case)
                bench.log(who, text)
                m = LINE.search(text)
                if m is None or m.group(1) != case:
                    raise RuntimeError("no result for the case %s (%s)" % (case, who))
                got.setdefault((case, who), []).append(([float(m.group(k)) for k in (2, 3, 4)], m.group(6), m.group(7)))
        print("Runde %d von %d fertig" % (r + 1, rounds), flush=True)
    report.append("## Zeit je Block\n\nProzent der Zeit, die ein Block dauern darf: je Fall das Minimum aus %d Runden zu je %d Läufen, abwechselnd gemessen. "
                  "Streuung: größter Unterschied zwischen zwei Runden desselben Standes (Mittel), in Prozent.\n" % (rounds, runs))
    report.append("| Fall | Mittel Basis | Mittel neu | Änderung | 99 % Basis | 99 % neu | Änderung | schwerster Block Basis | neu | Änderung | Streuung | Ton |\n|---|---|---|---|---|---|---|---|---|---|---|---|")
    same_all, ratios = True, []
    for case in cases:
        b, n = got[(case, "basis")], got[(case, "neu")]
        lo = lambda rows, k: min(x[0][k] for x in rows)
        cells = []
        for k in (2, 1, 0):
            x, y = lo(b, k), lo(n, k)
            cells.append("%.2f | %.2f | %+.1f %%" % (x, y, 100.0 * (y / x - 1.0) if x > 0 else 0.0))
            if k == 2 and x > 0 and y > 0:
                ratios.append(y / x)
        spread = max(100.0 * (max(x[0][2] for x in rows) / max(1e-9, lo(rows, 2)) - 1.0) for rows in (b, n))
        sums = {x[1] for x in b + n}
        same = len(sums) == 1 and not any(x[2] for x in b + n)
        same_all &= same
        report.append("| %s | %s | %.1f | %s |" % (case, " | ".join(cells), spread, "gleich" if same else "**VERSCHIEDEN**"))
    if ratios:
        report.append("\nMittel über alle Fälle (geometrisch): %+.1f %%.\n" % (100.0 * (statistics.geometric_mean(ratios) - 1.0)))
    return same_all


def sums(bench, exe, who, args, programs, cores):
    """Checksum of every program; args: ("hash",) or ("hashat", block, rate). Several processes side by side."""
    step = max(1, -(-programs // (4 * cores)))
    jobs = [(a, min(programs, a + step)) for a in range(0, programs, step)]
    with concurrent.futures.ThreadPoolExecutor(cores) as pool:
        texts = list(pool.map(lambda j: bench.call(exe, args[0], j[0], j[1], *args[1:])[0], jobs))
    found = {}
    for text in texts:
        bench.log("%s;%s" % (who, " ".join(map(str, args))), text)
        for line in text.splitlines():
            m = re.match(r"^(\d+),(.*),([0-9a-f]{16})$", line)
            if m:
                found[int(m.group(1))] = (m.group(3), m.group(2))
    return found


def checksums(bench, builds, programs, cores, report):
    ok = True
    report.append("## Prüfsummen\n")
    for args, count in ((("hash",), programs), (("hashat", 17, 48000), min(programs, 40)), (("hashat", 64, 96000), min(programs, 40))):
        b, n = (sums(bench, builds[w], w, args, count, cores) for w in ("basis", "neu"))
        wrong = [p for p in range(count) if p not in b or p not in n or b[p][0] != n[p][0]]
        ok &= not wrong
        what = "Block 512, 48 kHz" if len(args) == 1 else "Block %d, %d Hz" % args[1:]
        report.append("- %s, Programme 0 bis %d: %s" % (what, count - 1, "alle gleich" if not wrong else "**%d von %d verschieden oder ohne Ergebnis**: %s" % (
            len(wrong), count, ", ".join("%d %s" % (p, (b.get(p) or n.get(p) or ("", "?"))[1]) for p in wrong[:40]))))
    report.append("")
    return ok


def window(bench, builds, pages, report):
    """Processor time of the open window at rest: the difference of a long and a short call, so that starting the program drops out."""
    short, long_ = 1, 11
    report.append("## Oberfläche in Ruhe\n\nProzessorzeit des offenen Fensters in Prozent eines Kerns (Differenz aus %d und %d s Laufzeit, kleinster Wert aus zwei Messungen).\n" % (long_, short))
    report.append("| Seite | Basis | neu |\n|---|---|---|")
    for page in pages:
        cells = {}
        for _ in range(2):
            for who in ("basis", "neu"):
                try:
                    took = []
                    for seconds in (short, long_):
                        text, cpu = bench.call(builds[who], "ui", page, 0, seconds, timeout=120)
                        bench.log(who, "%s (process: %.2f s, asked for %d s)" % (text.strip(), cpu, seconds))
                        took.append(cpu)
                    cells.setdefault(who, []).append(100.0 * (took[1] - took[0]) / (long_ - short))
                except Exception as e:                      # a runner without a usable desktop must not cost the other results
                    bench.log(who, "ui page %d failed: %s" % (page, e))
        report.append("| %d | %s | %s |" % (page, *("%.1f" % min(cells[w]) if cells.get(w) else "nicht messbar" for w in ("basis", "neu"))))
    report.append("")


def main():
    a = argparse.ArgumentParser()
    a.add_argument("basis"); a.add_argument("neu"); a.add_argument("ordner")
    a.add_argument("--runden", type=int, default=4); a.add_argument("--laeufe", type=int, default=15)
    a.add_argument("--faelle", default=CASES); a.add_argument("--seiten", default="0,1,2,3,11,12")
    a.add_argument("--programme", type=int, default=283); a.add_argument("--kerne", type=int, default=os.cpu_count() or 1)
    a.add_argument("--ohne-ui", action="store_true"); a.add_argument("--nur-summen", metavar="TITEL", help="only the checksums")
    o = a.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    out = os.path.abspath(o.ordner)
    os.makedirs(out, exist_ok=True)
    builds = {"basis": os.path.abspath(o.basis), "neu": os.path.abspath(o.neu)}
    bench, report, ok = Bench(out), ["# %s\n" % (o.nur_summen or "Tempo: Basis gegen neu")], True
    try:
        steps = [("Zeit je Block", lambda: tempo(bench, builds, o.runden, o.laeufe, o.faelle.split(","), report)), ("Prüfsummen", lambda: checksums(bench, builds, o.programme, o.kerne, report))]
        for name, step in steps[1:] if o.nur_summen else steps:
            try:
                if not step():
                    ok = False
                    report.append("**Der Ton ist nicht gleich.**\n")
            except Exception as e:
                ok = False
                report.append("**%s: abgebrochen (%s)**\n" % (name, e))
            print(name, "fertig", flush=True)
        if not o.ohne_ui and not o.nur_summen:
            window(bench, builds, [int(x) for x in o.seiten.split(",")], report)
    finally:
        with open(os.path.join(out, "bericht.md"), "w", encoding="utf-8") as f:
            f.write("\n".join(report) + "\n")
        print("\n" + "\n".join(report), flush=True)      # also in the log of the run
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
