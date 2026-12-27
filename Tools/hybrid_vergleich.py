#!/usr/bin/env python3
"""Vergleicht zwei Aufnahmen (float32, stereo, 48 kHz): Lautheit nach ITU-R BS.1770 und Terzbänder von 100 Hz bis 8 kHz.
Aufruf: hybrid_vergleich.py prototyp.f32 preset.f32 [baender]
Ziel aus docs/Hybrid-Plan.md 12: Lautheit auf 1 LU, mittlere Abweichung der Terzbänder höchstens 2 dB (nach Pegelausgleich)."""
import sys
import numpy as np
SR = 48000


def load(path): return np.fromfile(path, dtype=np.float32).reshape(-1, 2).astype(np.float64)


def kweight(f):
    """|H|² der beiden K-Filter, aus den 48-kHz-Koeffizienten der Norm"""
    z = np.exp(-2j * np.pi * f / SR)
    a = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z**2) / (1 - 1.69065929318241 * z + 0.73248077421585 * z**2)
    b = (1 - 2 * z + z**2) / (1 - 1.99004745483398 * z + 0.99007225036621 * z**2)
    return np.abs(a * b) ** 2


def lufs(x):
    """integriert, mit absolutem und relativem Gatter"""
    n = 2 ** int(np.ceil(np.log2(len(x) + SR))); f = np.fft.rfftfreq(n, 1 / SR)
    z = np.exp(-2j * np.pi * f / SR)
    h = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z**2) / (1 - 1.69065929318241 * z + 0.73248077421585 * z**2) \
        * (1 - 2 * z + z**2) / (1 - 1.99004745483398 * z + 0.99007225036621 * z**2)
    y = np.stack([np.fft.irfft(np.fft.rfft(x[:, c], n) * h, n)[:len(x)] for c in (0, 1)], 1)
    e = (y**2).sum(1); win, hop = int(.4 * SR), int(.1 * SR); c = np.concatenate([[0], np.cumsum(e)])
    ms = np.array([(c[i + win] - c[i]) / win for i in range(0, len(e) - win + 1, hop)]); db = lambda v: -0.691 + 10 * np.log10(v + 1e-20)
    ms = ms[db(ms) > -70]
    if len(ms) == 0: return -200.0
    ms = ms[db(ms) > db(ms.mean()) - 10]
    return float(db(ms.mean()))


CENTRES = [1000 * 2 ** (k / 3) for k in range(-10, 10)]             # 99 Hz bis 8,06 kHz


def bands(x):
    p = sum(np.abs(np.fft.rfft(x[:, c])) ** 2 for c in (0, 1)); f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.array([10 * np.log10(p[(f >= c * 2 ** (-1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-20) for c in CENTRES])


if __name__ == "__main__":
    a, b = load(sys.argv[1]), load(sys.argv[2]); n = min(len(a), len(b)); a, b = a[:n], b[:n]
    la, lb = lufs(a), lufs(b); d = bands(b) - bands(a) - (lb - la)
    print(f"Lautheit {la:.1f} / {lb:.1f} LUFS, Unterschied {lb - la:+.1f} LU; Terzbänder im Mittel {np.abs(d).mean():.2f} dB daneben, höchstens {np.abs(d).max():.1f} dB bei {CENTRES[int(np.abs(d).argmax())]:.0f} Hz")
    if len(sys.argv) > 3: print("  " + " ".join(f"{c:.0f}:{v:+.1f}" for c, v in zip(CENTRES, d)))
