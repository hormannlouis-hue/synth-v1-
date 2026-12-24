"""Impulsantworten fuer "Eigener Raum" vorbereiten. Rechenvorlage, 48 kHz fest.
raum(x):       eigene Raumaufnahme (Klatscher): je Oktave Rauschboden finden und den Ausklang darueber hinaus fortsetzen, auf Wunsch dehnen.
klang_raum(x): ein Werkklang als Raum, wie gehoert: Klangfarbe halb einebnen, ausblenden, Hochpass, Energie 1, auf Wunsch rueckwaerts."""
import numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt
SR = 48000

BAND = [(180, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 24000)]
def _tief(f, x): return sosfiltfilt(butter(2, f, 'low', fs=SR, output='sos'), x)
def _band(x, a, b): return (x if b >= 24000 else _tief(b, x)) - _tief(a, x)          # die Baender ergeben zusammen wieder das Signal ueber 180 Hz

def _zerfall(y, blk=240):
    """Gerade durch den Ausklang bis 8 dB ueber dem Rauschen: Nachhall in s, Anfangspegel, Ende des Brauchbaren in Proben."""
    e = np.array([(y[i:i+blk]**2).mean() for i in range(0, len(y)-blk, blk)])+1e-14; d = 10*np.log10(e/e.max()); boden = 10*np.log10(np.median(e[-len(e)//3:])/e.max())
    i0 = int(np.argmax(e))+3; i1 = i0+int(np.argmax(np.convolve(d[i0:], np.ones(3)/3, 'same') < boden+8)); k = np.arange(i0, max(i1, i0+5)); m, c = np.polyfit(k*blk/SR, d[k], 1)
    return -60/m, c, e.max(), i1*blk

def raum(x, laenge_s, dehnen=1.0, saat=0):
    """x: ab dem Klatscher, mono. Je Oktave getrennt: Hoehen klingen frueher aus als Tiefen, ein gemeinsamer Zerfall waere oben zu lang und unten zu kurz.
    dehnen > 1 macht den Raum groesser, ohne ihn abzuschneiden oder das Rauschen mitzuheben."""
    r = np.random.default_rng(saat); n = int(laenge_s*SR); t = np.arange(n)/SR; o = np.zeros(n); zeiten = []
    for a, b in BAND:
        y = _band(x, a, b); T, c, e, s = _zerfall(y); s = max(490, min(s, n-1)); zeiten.append(T)
        z = np.zeros(n); k = min(n, len(y)); z[:k] = y[:k]; w = _band(r.normal(0, 1, n), a, b); w *= np.sqrt(e*10**((c-60*t/T)/10))/w.std()
        z[s:] = w[s:]; u = np.linspace(0, 1, 480); z[s-480:s] = z[s-480:s]*np.sqrt(1-u)+w[s-480:s]*np.sqrt(u); o += z*10**((60*t/T-60*t/(T*dehnen))/20)
    return o, zeiten

def klang_raum(x, laenge_s, rueckwaerts=False):
    e = np.abs(x).max(1); s = max(0, int(np.argmax(e > .05*e.max()))-20); x = x[s:s+int(laenge_s*SR)]
    N = len(x); X = np.fft.rfft(x, axis=0); f = np.fft.rfftfreq(N, 1/SR); m = np.sqrt((np.abs(X)**2).sum(1)); lf = np.log2(np.maximum(f, 20)); g = np.arange(np.log2(20), np.log2(24000), 1/12)
    P = np.array([np.sqrt((m[(lf >= a-1/6) & (lf < a+1/6)]**2).mean()) if ((lf >= a-1/6) & (lf < a+1/6)).any() else 0 for a in g]); sm = np.interp(lf, g, P)+1e-9     # Drittel-Oktav-Mittel
    x = np.fft.irfft(X*((sm/sm[(f > 300) & (f < 4000)].mean())**-.6)[:, None], N, axis=0)*np.exp(-6.9*np.arange(N)/N*.9)[:, None]
    x = sosfilt(butter(2, 180, 'high', fs=SR, output='sos'), x, axis=0); a = int(.03*SR); x[-a:] *= np.linspace(1, 0, a)[:, None]
    if rueckwaerts: x = x[::-1].copy()
    return x/np.sqrt((x**2).sum(0))      # jede Seite fuer sich: sonst steht der Raum schief

if __name__ == '__main__':
    r = np.random.default_rng(1); n = 2*SR; t = np.arange(n)/SR; wahr = [.6, .5, .4, .36, .33, .3, .25]
    x = sum(_band(r.normal(0, .3, n), a, b)*np.exp(-6.908*t/T) for (a, b), T in zip(BAND, wahr)) + r.normal(0, .3*10**(-60/20), n)
    y, T = raum(x, 2.0); print('Nachhall je Band, wahr    ', wahr); print('Nachhall je Band, gefunden', [round(float(v), 2) for v in T])
    y, _ = raum(x, 4.0, 4.0); print('gedehnt mal 4             ', [round(float(_zerfall(_band(y, a, b))[0]), 2) for a, b in BAND])
