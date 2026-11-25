#!/usr/bin/env bash
# Dentro del contenedor: alinea y firma el APK compilado con la llave de depuracion (se crea si no existe).
set -e
BT=/usr/lib/android-sdk/build-tools/35.0.0
cd /out
[ -f debug.keystore ] || keytool -genkeypair -keystore debug.keystore -alias mixxxdebug -storepass mixxxdebug -keypass mixxxdebug -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Mixxx Debug,O=Local" >/dev/null 2>&1
$BT/zipalign -f -p 4 /work/build/android-build/mixxx.apk aligned.apk
$BT/apksigner sign --ks debug.keystore --ks-pass pass:mixxxdebug --key-pass pass:mixxxdebug --out Mixxx-debug-signed.apk aligned.apk
rm -f aligned.apk Mixxx-debug-signed.apk.idsig
$BT/apksigner verify --print-certs Mixxx-debug-signed.apk | head -2
