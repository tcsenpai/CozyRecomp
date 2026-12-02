#!/bin/bash
# tools/android/ondevice/cozy_setup.sh: install the APK and redo "Set up game files" in the app (needed whenever the game
# code id changes: generator, patches, flags). PLAY opens the Game Files window when the code isn't set up; then SET UP.
set -euo pipefail
cd "$(dirname "$0")/../../.."
P=com.cozyrecomp.android
exec flock /tmp/thor.lock bash -c "
adb install -r android/app/build/outputs/apk/debug/app-debug.apk | tail -1
adb shell am force-stop $P; adb shell monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
sleep 6; adb shell input tap 170 584; sleep 3; adb shell input tap 418 355; sleep 50
adb exec-out screencap -p > out/runs/setup.png; echo setup done"
