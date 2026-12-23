"""Melodie-Echo, so wie Louis die zweite Fassung zu hoeren bekam: Echos sind echte Noten desselben Klangs, kein verstimmtes Audio.
Nur die Notenlogik; der Klang kommt aus der Engine. Beispiel d-Moll, Zeiten in Sechzehnteln (bei 120 BPM 0,125 s)."""
SKALA, GRUND = [0, 2, 3, 5, 7, 8, 10], 62
STUFEN, ANSCHLAG = (2, 4, 7, -3), (80, 66, 54, 44)      # Skalenstufen je Echo, Anschlagstaerke
PAN, TIEFPASS, PEGEL = (-.55, .55, -.3, .3), (7000, 5000, 3600, 2600), (.8, .64, .5, .38)
TAKT = 3                                                 # Abstand der Echos: 3/16, wie gehoert

def stufe(note, k):
    """k Skalenstufen weiter. Leiterfremde Noten: von der naechsten Leiternote darunter rechnen, Abstand behalten."""
    okt, rest = divmod(note - GRUND, 12); i = max(j for j, s in enumerate(SKALA) if s <= rest); fremd = rest - SKALA[i]
    return GRUND + 12 * (okt + (i + k) // 7) + SKALA[(i + k) % 7] + fremd

def echos(noten, wiederholungen=2):
    """noten: (start, laenge, note). Liefert (start, laenge, note, anschlag, pan, tiefpass_hz, pegel)."""
    for start, laenge, note in noten:
        for w in range(wiederholungen):
            for k in range(4):
                yield (start + TAKT * (k + 1) + 4 * TAKT * w, laenge, stufe(note, STUFEN[k]), ANSCHLAG[k] - 10 * w, PAN[k], TIEFPASS[k], PEGEL[k] * (.33 if w else 1))

if __name__ == "__main__":
    for e in sorted(echos([(0, 3, 62), (6, 3, 65), (12, 5, 69)])): print(e)
