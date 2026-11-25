"""Busca saltos del waveform en la grabacion de una carga de pista.

El waveform principal ocupa la franja superior. Mientras la pista esta cargada y en pausa
NO debe cambiar nada entre cuadros. Se reportan los cuadros cuyo contenido cambia, y si el
cambio es un DESPLAZAMIENTO (el contenido se mueve de sitio: un salto de posicion) o un cambio
de forma (la senal se esta generando / cambia de aspecto).
"""
import glob
import sys

import numpy as np
from PIL import Image

out = sys.argv[1]
files = sorted(glob.glob(out + "/f_*.png"))
ts = [float(x.strip().strip(",")) for x in open(out + "/pts.txt").read().split()
      if x.strip().strip(",") not in ("", "N/A")]
n = min(len(files), len(ts))
rows = [np.asarray(Image.open(f).convert("L")).astype(int) for f in files[:n]]
cols = [r.mean(axis=0) for r in rows]


def shift(a, b):
    best = (0, -2.0)
    for s in range(-150, 151):
        if s >= 0:
            x, y = a[s:], b[:len(b) - s]
        else:
            x, y = a[:len(a) + s], b[-s:]
        if x.std() == 0 or y.std() == 0:
            continue
        c = np.corrcoef(x, y)[0, 1]
        if c > best[1]:
            best = (s, c)
    return best


events = []
for i in range(1, n):
    changed = int((np.abs(rows[i] - rows[i - 1]) > 25).sum())
    if changed > 60:
        s, c = shift(cols[i - 1], cols[i])
        events.append((ts[i], changed, s, c))

print(f"cuadros: {n}  duracion: {ts[n - 1] - ts[0]:.1f} s")
if not events:
    print("sin cambios en el waveform: no se reprodujo el problema")
    sys.exit(0)

t0 = events[0][0]
print(f"primer cambio en t={t0:.2f} s (carga de la pista); cambios en total: {len(events)}")
print("  t(s)   desde carga  px_cambiados  desplazamiento(px)  correlacion  tipo")
for t, ch, s, c in events:
    kind = "SALTO de posicion" if abs(s) >= 6 and c > 0.6 else "cambio de forma / senal"
    print(f"  {t:6.2f}  {t - t0:6.2f} s   {ch:8d}      {s:+5d}            {c:5.2f}     {kind}")

late = [e for e in events if e[0] - t0 > 1.5]
print()
print(f"cambios MAS DE 1.5 s despues de la carga (la pista ya deberia estar quieta): {len(late)}")
jumps = [e for e in events if abs(e[2]) >= 6 and e[3] > 0.6]
print(f"saltos de posicion (desplazamientos): {len(jumps)}")
