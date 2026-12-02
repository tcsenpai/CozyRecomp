#!/bin/bash
# tools/android/ondevice/cozy_run.sh [seconds=20] [tag=run]: restart the app on the Thor, tap PLAY, wait taking a screenshot every 5 s
# (out/runs/<tag>_<n>.png), then save the log into out/runs/<tag>.{log,png}. Runs under the shared device lock. Env: INSTALL=1 installs the APK first.
set -euo pipefail
cd "$(dirname "$0")/../../.."
SEC=${1:-20}; TAG=${2:-run}; P=com.cozyrecomp.android; F=/sdcard/Android/data/$P/files
mkdir -p out/runs
exec flock /tmp/thor.lock bash -c "
[ \"${INSTALL:-0}\" = 1 ] && adb install -r android/app/build/outputs/apk/debug/app-debug.apk | tail -1
adb shell am force-stop $P; adb shell monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
sleep 6; adb shell input tap 170 584
for i in \$(seq 1 \$(( $SEC / 5 ))); do sleep 5; for k in ${KEYS_AT:-}; do [ \"\${k%%:*}\" = \$i ] && adb shell input keyevent \${k#*:}; done; adb exec-out screencap -p > out/runs/${TAG}_\$i.png; done
cp out/runs/${TAG}_\$(( $SEC / 5 )).png out/runs/$TAG.png
adb shell cat $F/eowrecomp.log > out/runs/$TAG.log
echo done: out/runs/$TAG.{log,png}"
