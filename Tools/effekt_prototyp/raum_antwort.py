"""Impulsantworten fuer "Eigener Raum" vorbereiten. Rechenvorlage, 48 kHz fest.
raum(x):       eigene Raumaufnahme (Klatscher): je Oktave Rauschboden finden und den Ausklang darueber hinaus fortsetzen, auf Wunsch dehnen.
klang_raum(x): ein Werkklang als Raum, wie gehoert: Klangfarbe halb einebnen, ausblenden, Hochpass, Energie 1, auf Wunsch rueckwaerts."""
import numpy as np
from scipy.signal import butter, sosfilt
SR = 48000

BAND = [(180, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 24000)]
def _band(x, a, b):
    """Steile Baender (Uebergang 1/6 Oktave, Phase null), zusammen wieder das Signal ab 180 Hz. Flache Filter taugen hier nicht: Nachbarbaender mit kuerzerem Hall lecken herein und bleiben beim Dehnen zu kurz."""
    N = len(x)*2; f = np.maximum(np.fft.rfftfreq(N, 1/SR), 1); auf = lambda g: np.sin(np.pi/2*np.clip(6*np.log2(f/g)+.5, 0, 1))**2
    return np.fft.irfft(np.fft.rfft(x, N)*(auf(a)-(auf(b) if b < 24000 else 0)), N)[:len(x)]

def _zerfall(y, blk=48):
    """Ausklang plus Rauschboden als wahrscheinlichste Kurve A*10^(-6 t/T) + p. Nicht ueber dB-Werte mitteln: das schaetzt den Pegel in schmalen Baendern um etwa 3 dB zu leise.
    Liefert Nachhall in s, Leistung A bei t = 0, Ende des Brauchbaren (8 dB ueber dem Rauschen) in Proben."""
    e = np.array([(y[i:i+blk]**2).mean() for i in range(0, len(y)-blk, blk)])+1e-14; t = (np.arange(len(e))+.5)*blk/SR; p = e[-len(e)//3:].mean(); k = t > np.argmax(e)*blk/SR+.01; e, t = e[k], t[k]; best = None
    for T in np.geomspace(.08, 4, 160):
        if (t < T/6).sum() < 3: continue
        h = 10**(-6*t/T); A = max((e[t < T/6].mean()-p)/h[t < T/6].mean(), 1e-12)
        for _ in range(25): v = A*h+p; A = max(A+((e-v)*h/v**2).sum()/((h/v)**2).sum(), 1e-13)
        v = A*h+p; q = (np.log(v)+e/v).sum()
        if best is None or q < best[0]: best = (q, T, A)
    _, T, A = best; return T, A, int(SR*T/6*max(.5, np.log10(A/p)-.8))

def raum(x, laenge_s, dehnen=1.0, saat=0):
    """x: ab dem Klatscher, mono. Je Oktave getrennt: Hoehen klingen frueher aus als Tiefen, ein gemeinsamer Zerfall waere oben zu lang und unten zu kurz.
    dehnen > 1 macht den Raum groesser, ohne ihn abzuschneiden oder das Rauschen mitzuheben."""
    r = np.random.default_rng(saat); n = int(laenge_s*SR); t = np.arange(n)/SR; o = np.zeros(n); zeiten = []
    for a, b in BAND:
        y = _band(x, a, b); T, A, s = _zerfall(y); s = max(490, min(s, n-1)); zeiten.append(T)
        z = np.zeros(n); k = min(n, len(y)); z[:k] = y[:k]; w = _band(r.normal(0, 1, n), a, b); w *= np.sqrt(A*10**(-6*t/T))/w.std()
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
    def edt(z):      # Nachhall aus der rueckwaerts summierten Energie, -5 bis -30 dB
        d = 10*np.log10(np.cumsum(z[::-1]**2)[::-1]/(z**2).sum()); i, j = np.argmax(d < -5), np.argmax(d < -30); return (j-i)/SR*60/25
    y, _ = raum(x, 4.0, 4.0); print('gedehnt mal 4, soll       ', [round(4*v, 2) for v in wahr]); print('gedehnt mal 4, ist        ', [round(float(edt(_band(y, a, b))), 2) for a, b in BAND])
