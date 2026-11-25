#!/usr/bin/env bash
# Se ejecuta DENTRO del contenedor del emulador. Resultados en /out.
set -u
export ANDROID_SDK_ROOT=/usr/lib/android-sdk ANDROID_AVD_HOME=/root/.android/avd
OUT=/out/smoke; mkdir -p "$OUT"
BT=/usr/lib/android-sdk/build-tools/35.0.0
APK=/out/Mixxx-debug-signed.apk
log() { echo "[$(date +%T)] $*" | tee -a "$OUT/steps.log"; }

ACT=$($BT/aapt dump badging "$APK" | sed -n "s/.*launchable-activity: name='\([^']*\)'.*/\1/p" | head -1)
log "Actividad de arranque: $ACT"

log "Arrancando emulador..."
emulator -avd test -no-window -no-audio -no-boot-anim -no-snapshot -no-metrics \
  -gpu swiftshader_indirect -memory 4096 -cores 4 > "$OUT/emulator.log" 2>&1 &
adb wait-for-device
for i in $(seq 1 180); do
  [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = "1" ] && break
  sleep 5
done
log "Boot completado: $(adb shell getprop sys.boot_completed | tr -d '\r')  ABIs: $(adb shell getprop ro.product.cpu.abilist | tr -d '\r')"
adb shell getprop ro.build.version.release > "$OUT/android_version.txt"

log "Instalando APK..."
adb install -r "$APK" 2>&1 | tee -a "$OUT/steps.log"
adb shell appops set org.mixxx MANAGE_EXTERNAL_STORAGE allow >/dev/null 2>&1
adb shell pm grant org.mixxx android.permission.RECORD_AUDIO >/dev/null 2>&1

adb logcat -c
log "Abriendo la app..."
adb shell am start -W -n "org.mixxx/$ACT" 2>&1 | tee -a "$OUT/steps.log"
sleep 45
PID=$(adb shell pidof org.mixxx | tr -d '\r')
log "PID de la app tras 45 s: '${PID}' (vacío = no está corriendo)"
adb logcat -d > "$OUT/logcat_full.txt"
grep -E "org.mixxx|Mixxx|FATAL|AndroidRuntime|signal [0-9]+|Fatal signal|libmixxx|qt\.|QML|Qt" "$OUT/logcat_full.txt" | head -300 > "$OUT/logcat_mixxx.txt"
adb exec-out screencap -p > "$OUT/screenshot_1.png"
sleep 20
adb exec-out screencap -p > "$OUT/screenshot_2.png"
PID2=$(adb shell pidof org.mixxx | tr -d '\r')
log "PID de la app tras 65 s: '${PID2}'"
echo "$PID/$PID2" > "$OUT/pids.txt"
log "Cerrando el aviso de pantalla completa"; adb shell input tap 1542 528; sleep 20; adb exec-out screencap -p > "$OUT/screenshot_3.png"; adb shell input tap 300 60; sleep 8; adb exec-out screencap -p > "$OUT/screenshot_4.png"; adb logcat -d > "$OUT/logcat_full2.txt"; adb emu kill >/dev/null 2>&1
log "Fin de la prueba"
