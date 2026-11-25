#!/bin/sh
# Captura de rendimiento del waveform en el celular, con Mixxx ya abierto y sonando.
#
#   ./measure-frames.sh <ip:puerto> [segundos]        (por defecto 10 s)
#
# Reune tres fuentes, que miden cosas distintas:
#   1. wfprobe  : lo que mide la propia app (etapas de cada cuadro de Qt Quick), 1 linea/s.
#   2. SurfaceFlinger --latency : cuando el sistema PRESENTO realmente cada cuadro en pantalla.
#   3. dumpsys display : frecuencia real de la pantalla (HyperOS la cambia entre 60/90/120 Hz).
# Deja todo en ./captures/<fecha>/ y imprime un resumen.
set -e
T="$1"; SECS="${2:-10}"
[ -n "$T" ] || { echo "uso: $0 <ip:puerto> [segundos]"; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/captures/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"

adb() {
  docker run --rm --network host -v "$HERE/adbkeys:/root/.android" mixxx-android-emulator \
    sh -c "adb connect $T >/dev/null 2>&1; adb -s $T $*"
}

echo "== conectando a $T"
adb "shell getprop ro.product.model" | head -1

echo "== activando la sonda (debug.mixxx.frameprobe=1)"
adb "shell setprop debug.mixxx.frameprobe 1"
sleep 2   # la app relee la propiedad cada segundo

echo "== capa de Mixxx en SurfaceFlinger"
LAYER=$(adb "shell dumpsys SurfaceFlinger --list" | grep -F 'SurfaceView[org.mixxx' | grep -F 'BLAST' | tail -1 | tr -d '\r')
[ -n "$LAYER" ] || LAYER=$(adb "shell dumpsys SurfaceFlinger --list" | grep -F 'org.mixxx/org.mixxx.MainActivity#' | head -1 | tr -d '\r')
echo "   $LAYER"
echo "$LAYER" > "$OUT/layer.txt"

adb "shell dumpsys display" > "$OUT/display-inicio.txt" || true
adb "shell dumpsys SurfaceFlinger --latency-clear" >/dev/null 2>&1 || true
adb "logcat -c"

echo "== midiendo $SECS s (deja la cancion sonando, sin tocar la pantalla)"
sleep "$SECS"

adb "logcat -d -s wfprobe mixxx" > "$OUT/logcat.txt" || true
adb "shell \"dumpsys SurfaceFlinger --latency '$LAYER'\"" > "$OUT/sf-latency.txt" || true
adb "shell dumpsys display" > "$OUT/display-fin.txt" || true
adb "shell dumpsys SurfaceFlinger" | grep -E 'activeMode|VSYNC period|refresh rate' | head -8 > "$OUT/sf-modo.txt" || true
adb "shell setprop debug.mixxx.frameprobe 0"

echo
echo "================ wfprobe (lo que mide la app, por segundo) ================"
grep -a 'wfprobe' "$OUT/logcat.txt" | sed 's/^.*wfprobe *: *//' | tail -"$SECS" || true
echo
echo "================ presentacion real en pantalla (SurfaceFlinger) ============"
python3 -I "$HERE/analyze_sf_latency.py" "$OUT/sf-latency.txt" || true
echo
echo "================ pantalla ================"
cat "$OUT/sf-modo.txt" 2>/dev/null || true
grep -h 'mActiveRenderFrameRate' "$OUT/display-inicio.txt" "$OUT/display-fin.txt" | sort -u | head -3
echo
echo "Todo guardado en $OUT"
