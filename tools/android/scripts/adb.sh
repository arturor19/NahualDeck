#!/bin/sh
exec docker run --rm --privileged -v /dev/bus/usb:/dev/bus/usb -v /home/arturo/android-build/adbkeys:/root/.android mixxx-android-emulator adb "$@"
