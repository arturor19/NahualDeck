#!/bin/sh
# usage: wifi.sh <ip:puerto> <comando adb...>   (depuración inalámbrica, sin cable)
T="$1"; shift
exec docker run --rm --network host -v /home/arturo/android-build/adbkeys:/root/.android -v /home/arturo/android-build/out:/out -v /home/arturo/android-build/shots:/shots mixxx-android-emulator sh -c "adb connect $T >/dev/null; adb -s $T $*"
