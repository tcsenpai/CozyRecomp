#!/bin/bash
# tools/android/ondevice/cozy_newgame.sh [tag] [wait_after=60]: launch, tap PLAY, A x3 from the title (touch A button), wait, screenshots g<tag>_1..3 + log
set -euo pipefail
cd "$(dirname "$0")/../../.."
TAG=${1:-ng}; W=${2:-60}; P=com.cozyrecomp.android; F=/sdcard/Android/data/$P/files
exec flock /tmp/thor.lock bash -c "
adb shell am force-stop $P; adb shell monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
sleep 6; adb shell input tap 170 584; sleep 24
for i in 1 2 3; do adb shell input swipe 1775 675 1775 675 300; sleep 8; done
for i in 1 2 3; do sleep \$(( $W / 3 )); adb exec-out screencap -p > out/runs/${TAG}_\$i.png; done
adb shell cat $F/eowrecomp.log > out/runs/$TAG.log; echo done $TAG"
