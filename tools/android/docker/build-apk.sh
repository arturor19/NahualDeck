#!/usr/bin/env bash
# Se ejecuta DENTRO del contenedor: configura y compila el APK.
# Fuente montada en /src (solo lectura), compilacion en /work/build, dependencias en /buildenv.
set -eo pipefail
cd /src
# Prepara las variables (SDK, NDK, JAVA_HOME, MIXXX_VCPKG_ROOT...) igual que el CI
source tools/android_buildenv.sh setup
cd /work/build
echo "=== CONFIGURE $(date)"
cmake \
  -DBULK=ON -DQT6=ON -DQML=ON -DHID=ON \
  -DVCPKG_TARGET_TRIPLET=arm64-android -DVCPKG_DEFAULT_HOST_TRIPLET=x64-linux-release \
  -DCMAKE_SYSTEM_NAME=Android -DBUILD_TESTING=OFF -DBUILD_BENCH=OFF \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DWARNINGS_FATAL=OFF -DDEBUG_ASSERTIONS_FATAL=OFF \
  -DBATTERY=ON -DBROADCAST=ON -DDOWNLOAD_MANUAL=OFF -DKEYFINDER=ON -DLILV=ON -DOPUS=ON \
  -DQTKEYCHAIN=ON -DVINYLCONTROL=ON -DCMAKE_VERBOSE_MAKEFILE=OFF -L \
  ${OPT_FLAGS:+"-DCMAKE_C_FLAGS_RELWITHDEBINFO=$OPT_FLAGS"} \
  ${OPT_FLAGS:+"-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=$OPT_FLAGS"} \
  ${OPT_LINK:+"-DCMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO=$OPT_LINK"} \
  ${OPT_LINK:+"-DCMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO=$OPT_LINK"} \
  /src
echo "=== BUILD $(date)"
cmake --build . --parallel "$(nproc)"
echo "=== DONE $(date)"
find . -name '*.apk' -print
