#!/bin/bash
# tools/android/ondevice/cozy_run.sh [seconds=20] [tag=run]: restart the app on the Thor, tap PLAY, wait, then save the log
# tail and a screenshot into out/runs/<tag>.{log,png}. Runs under the shared device lock. Env: INSTALL=1 installs the APK first.
set -euo pipefail
cd "$(dirname "$0")/../../.."
SEC=${1:-20}; TAG=${2:-run}; P=com.cozyrecomp.android; F=/sdcard/Android/data/$P/files
mkdir -p out/runs
exec flock /tmp/thor.lock bash -c "
[ \"${INSTALL:-0}\" = 1 ] && adb install -r android/app/build/outputs/apk/debug/app-debug.apk | tail -1
adb shell am force-stop $P; adb shell monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
sleep 6; adb shell input tap 170 584; sleep $SEC
adb exec-out screencap -p > out/runs/$TAG.png
adb shell cat $F/eowrecomp.log > out/runs/$TAG.log
echo done: out/runs/$TAG.{log,png}"
