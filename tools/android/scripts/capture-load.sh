#!/bin/sh
# Graba el momento exacto de cargar una pista (sin reproducir) y busca saltos del waveform.
#
#   ./capture-load.sh <ip:puerto>
#
# Requisitos: celular desbloqueado, Mixxx abierto en la VISTA PRINCIPAL (no en Library) y SIN
# pista en el deck 1 (o con otra distinta a la que se va a cargar).
# Hace: abre Library, graba 14 s, doble toque en una pista, vuelve a la vista principal.
set -e
T="$1"
[ -n "$T" ] || { echo "uso: $0 <ip:puerto>"; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/captures/load-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
ROW="${2:-704}"   # fila de la pista en la biblioteca (y, 2400x1080): 704 = 1a, 787 = 2a

docker run --rm --network host -v "$HERE/adbkeys:/root/.android" -v "$OUT:/out" mixxx-android-emulator sh -c "
  adb connect $T >/dev/null 2>&1
  adb -s $T shell setprop debug.mixxx.frameprobe 1
  adb -s $T shell input tap 165 50; sleep 3                    # abre Library
  adb -s $T logcat -c
  adb -s $T shell screenrecord --time-limit 14 --bit-rate 12000000 --size 1200x540 /sdcard/load.mp4 &
  sleep 3
  adb -s $T shell 'input tap 768 $ROW; sleep 0.1; input tap 768 $ROW'   # carga la pista
  sleep 1.5
  adb -s $T shell input tap 165 50                              # vuelve a la vista principal
  sleep 11
  adb -s $T pull /sdcard/load.mp4 /out/load.mp4 >/dev/null
  adb -s $T logcat -d -s wfprobe > /out/probe.txt
  adb -s $T shell setprop debug.mixxx.frameprobe 0
"
cd "$OUT"
ffmpeg -v error -i load.mp4 -vsync 0 -vf "crop=1200:130:0:40" f_%04d.png
ffprobe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp_time -of csv=p=0 load.mp4 > pts.txt
python3 -I "$HERE/analyze_load.py" "$OUT"
echo "Todo en $OUT"
