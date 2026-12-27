#!/usr/bin/env python3
"""Zielmessung zu o_fund ("Grundton weg", Hybrid-Plan 4.8) an den fertigen Presets: Spitze minus Lautheit bei einem gehaltenen A1 und in der
Basslinie der Hörprobe, dazu der Grundton neben dem Sub allein.
Aufruf: ofund_messen.py WTSynthMeasure    (daneben muss WT-Synth-Klaenge.wtlib liegen)
Ziele: gehaltenes A1 höchstens 10,6 dB, Basslinie höchstens 11,9 dB, Grundton höchstens 1 dB neben dem Sub allein."""
import os, re, subprocess, sys, tempfile
import numpy as np
sys.dont_write_bytecode = True; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hybrid_vergleich as V

LINIE = [(0.00000, 0.64615, 36), (0.69231, 0.20769, 36), (0.92308, 0.41538, 48), (1.38462, 0.20769, 36), (1.61538, 0.20769, 36), (1.84615, 0.64615, 32), (2.53846, 0.20769, 32), (2.76923, 0.41538, 44), (3.23077, 0.20769, 32), (3.46154, 0.20769, 32), (3.69231, 0.64615, 29), (4.38462, 0.20769, 29), (4.61538, 0.41538, 41), (5.07692, 0.20769, 29), (5.30769, 0.20769, 29), (5.53846, 0.64615, 31), (6.23077, 0.20769, 31), (6.46154, 0.41538, 43), (6.92308, 0.20769, 31), (7.15385, 0.20769, 31)]      # Beginn und Länge in Sekunden, Note; Anschlag 110
A1 = [(0, 6, 33)]


def main():
    tool = os.path.abspath(sys.argv[1]); root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    names = re.findall(r'^    \{ "([^"]+)", \d+, p\d+', open(os.path.join(root, "Source", "FactoryPresets.cpp"), encoding="utf-8").read(), re.M)
    with tempfile.TemporaryDirectory() as d:
        def play(name, notes, sec, over):
            n, f = os.path.join(d, "n.txt"), os.path.join(d, "x.f32")
            open(n, "w").write("".join(f"{a} {b} {k} 110\n" for a, b, k in notes))
            subprocess.run([tool, d, "notes", str(3 + names.index(name)), n, f, str(sec), ",".join(f"{k}={v}" for k, v in over.items())], check=True, capture_output=True)
            return V.load(f)

        def crest(x): return 20 * np.log10(np.abs(x).max()) - V.lufs(x)

        def fund(x):
            y = x[V.SR:5 * V.SR].mean(1); return 20 * np.log10(np.abs(np.sum(y * np.hanning(len(y)) * np.exp(-2j * np.pi * 55.0 * np.arange(len(y)) / V.SR))) + 1e-12)
        for label, name, over in (("mit Hochpass (BAS Raubtier)", "BAS Raubtier", {}), ("mit o_fund (BAS Raubtier Tiefgang)", "BAS Raubtier Tiefgang", {}), ("ohne beides", "BAS Raubtier Tiefgang", {"o_fund": 0})):
            a, b = play(name, A1, 6, over), play(name, LINIE, 8.4, over); sub = play(name, A1, 6, {**over, "osc1_level": 0, "m5_amt": 0})
            print(f"{label:36s} A1 {crest(a):5.1f} dB, Basslinie {crest(b):5.1f} dB, Grundton {fund(a) - fund(sub):+.2f} dB neben dem Sub allein")


if __name__ == "__main__":
    main()
