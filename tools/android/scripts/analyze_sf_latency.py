"""Resume la salida de `dumpsys SurfaceFlinger --latency <capa>`.

Formato: la primera linea es el periodo de refresco de la pantalla en ns; despues hasta 127
lineas con tres columnas (ns, reloj monotonico):
    desiredPresentTime  actualPresentTime  frameReadyTime
Un cuadro con actualPresentTime = 0 o enorme (INT64_MAX) aun no se presento.

Lo que importa es el intervalo entre `actualPresentTime` de cuadros consecutivos, expresado en
periodos de refresco: un waveform estable a 60 fps sobre 120 Hz debe dar siempre 2.
"""
import statistics
import sys


def main(path):
    rows = []
    period = None
    with open(path) as f:
        for line in f:
            parts = line.split()
            if len(parts) == 1 and period is None:
                try:
                    period = int(parts[0])
                except ValueError:
                    pass
                continue
            if len(parts) == 3:
                try:
                    desired, actual, ready = (int(x) for x in parts)
                except ValueError:
                    continue
                if 0 < actual < 2**62:
                    rows.append((desired, actual, ready))
    if not period or len(rows) < 3:
        print("sin datos de SurfaceFlinger (capa equivocada, o la app no esta dibujando)")
        return

    rows.sort(key=lambda r: r[1])
    present = [r[1] for r in rows]
    iv = [(b - a) / 1e6 for a, b in zip(present, present[1:])]
    period_ms = period / 1e6
    span = (present[-1] - present[0]) / 1e9
    hist = {}
    for x in iv:
        n = x / period_ms
        key = "<1" if n < 0.75 else (str(round(n)) if round(n) < 5 else "5+")
        hist[key] = hist.get(key, 0) + 1

    print(f"periodo de pantalla segun SurfaceFlinger: {period_ms:.2f} ms ({1000 / period_ms:.0f} Hz)")
    print(f"cuadros presentados: {len(rows)} en {span:.2f} s  ->  {len(rows) / span:.1f} por segundo")
    print("intervalo entre cuadros (ms): mediana=%.1f  p95=%.1f  max=%.1f"
          % (statistics.median(iv), sorted(iv)[int(len(iv) * 0.95)], max(iv)))
    order = ["<1", "1", "2", "3", "4", "5+"]
    print("en periodos de refresco: " + "  ".join(f"{k}:{hist[k]}" for k in order if k in hist))
    dominant = max(hist, key=hist.get)
    off = sum(v for k, v in hist.items() if k != dominant)
    print(f"cadencia dominante: {dominant} refrescos; cuadros fuera de ella: {off} de {len(iv)} "
          f"({100 * off / len(iv):.0f} %)")
    late = [(r[1] - r[0]) / 1e6 for r in rows if r[0] > 0 and r[1] >= r[0]]
    if late:
        print("retraso presentado vs deseado (ms): mediana=%.1f  max=%.1f"
              % (statistics.median(late), max(late)))


if __name__ == "__main__":
    main(sys.argv[1])
