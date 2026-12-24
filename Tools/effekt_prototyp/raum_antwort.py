"""Impulsantworten fuer "Eigener Raum" vorbereiten. Rechenvorlage, 48 kHz fest.
raum(x):       eigene Raumaufnahme (Klatscher): Rauschboden finden, Ausklang darueber hinaus fortsetzen.
klang_raum(x): ein Werkklang als Raum, wie gehoert: Klangfarbe halb einebnen, ausblenden, Hochpass, Energie 1, auf Wunsch rueckwaerts."""
import numpy as np
from scipy.signal import butter, sosfilt
SR = 48000

def raum(x, blk=480, saat=5):
    r = np.random.default_rng(saat)
    e = np.array([(x[i:i+blk]**2).mean() for i in range(0, len(x)-blk, blk)]); boden = e[-len(e)//10:].mean()
    db = 10*np.log10(e/e.max()+1e-12); nb = 10*np.log10(boden/e.max()); i1 = np.argmax(db < nb+10); i0 = np.argmax(db < -5)   # Gerade von -5 dB bis 10 dB ueber dem Rauschen
    m, c = np.polyfit(np.arange(i0, i1)*blk/SR, db[i0:i1], 1); s = i1*blk; f = min(2400, s)
    huelle = lambda t: np.sqrt(e.max()*10**((m*t+c)/10)); y = x.copy()
    y[s:] = r.normal(0, 1, len(x)-s)*huelle(np.arange(s, len(x))/SR)
    u = np.linspace(0, 1, f); y[s-f:s] = x[s-f:s]*np.sqrt(1-u) + r.normal(0, 1, f)*huelle(np.arange(s-f, s)/SR)*np.sqrt(u)
    return y, -60/m, s/SR

def klang_raum(x, laenge_s, rueckwaerts=False):
    e = np.abs(x).max(1); s = max(0, int(np.argmax(e > .05*e.max()))-20); x = x[s:s+int(laenge_s*SR)]
    N = len(x); X = np.fft.rfft(x, axis=0); f = np.fft.rfftfreq(N, 1/SR); m = np.sqrt((np.abs(X)**2).sum(1)); lf = np.log2(np.maximum(f, 20)); g = np.arange(np.log2(20), np.log2(24000), 1/12)
    P = np.array([np.sqrt((m[(lf >= a-1/6) & (lf < a+1/6)]**2).mean()) if ((lf >= a-1/6) & (lf < a+1/6)).any() else 0 for a in g]); sm = np.interp(lf, g, P)+1e-9     # Drittel-Oktav-Mittel
    x = np.fft.irfft(X*((sm/sm[(f > 300) & (f < 4000)].mean())**-.6)[:, None], N, axis=0)*np.exp(-6.9*np.arange(N)/N*.9)[:, None]
    x = sosfilt(butter(2, 180, 'high', fs=SR, output='sos'), x, axis=0); a = int(.03*SR); x[-a:] *= np.linspace(1, 0, a)[:, None]
    if rueckwaerts: x = x[::-1].copy()
    return x/np.sqrt((x**2).sum(0))      # jede Seite fuer sich: sonst steht der Raum schief

if __name__ == '__main__':
    r = np.random.default_rng(1); n = 3*SR; t = np.arange(n)/SR; wahr = .3*r.normal(0, 1, n)*np.exp(-6.908*t/1.4)
    y, T, s = raum(wahr + r.normal(0, .3*10**(-35/20), n)); a = slice(int(1.45*SR), int(1.55*SR))
    print('Nachhall %.2f s (wahr 1.40), fortgesetzt ab %.2f s, Pegel bei 1.5 s %+.1f dB gegen wahr' % (T, s, 20*np.log10(y[a].std()/wahr[a].std())))
