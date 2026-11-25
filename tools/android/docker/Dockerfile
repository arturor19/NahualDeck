# Entorno para compilar el APK de Mixxx (Android arm64, API 35).
# Replica los pasos de tools/android_buildenv.sh y del CI de Mixxx (Ubuntu 24.04).
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        sudo ca-certificates curl wget unzip git zip \
        ccache cmake make ninja-build build-essential '^libxcb.*-dev' autoconf autoconf-archive \
        bison flex google-android-cmdline-tools-13.0-installer libasound2-dev libegl1-mesa-dev \
        libghc-resolv-dev libglu1-mesa-dev libltdl-dev libx11-xcb-dev libxi-dev libxkbcommon-dev \
        libxkbcommon-x11-dev libxrender-dev linux-libc-dev openjdk-17-jdk pkg-config python3-jinja2 \
    && rm -rf /var/lib/apt/lists/*
ARG ANDROID_API=35
ARG ANDROID_VERSION=35.0.0
ARG ANDROID_NDK=27.2.12479018
RUN (yes | sdkmanager --licenses || true) \
    && sdkmanager "platforms;android-${ANDROID_API}" "platform-tools" "build-tools;${ANDROID_VERSION}" "ndk;${ANDROID_NDK}"
ENV BUILDENV_BASEPATH=/buildenv
WORKDIR /work

# Las herramientas de Qt del host (qmlimportscanner, etc.) enlazan librerias graficas basicas
RUN apt-get update && apt-get install -y --no-install-recommends \
        libsm6 libice6 libxext6 libxrender1 libx11-6 libxcb1 libfontconfig1 libfreetype6 \
        libglib2.0-0t64 libdbus-1-3 libgl1 libegl1 libxkbcommon0 libxkbcommon-x11-0 \
    && rm -rf /var/lib/apt/lists/*
