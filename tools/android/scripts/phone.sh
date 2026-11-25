#!/bin/sh
# usage: phone.sh "<adb shell command>"   |  phone.sh shot <name>
if [ "$1" = "shot" ]; then
  docker run --rm --privileged -v /dev/bus/usb:/dev/bus/usb -v /home/arturo/android-build/adbkeys:/root/.android -v /home/arturo/android-build/shots:/shots mixxx-android-emulator sh -c "adb exec-out screencap -p > /shots/$2.png"
else
  docker run --rm --privileged -v /dev/bus/usb:/dev/bus/usb -v /home/arturo/android-build/adbkeys:/root/.android mixxx-android-emulator adb shell "$1"
fi
