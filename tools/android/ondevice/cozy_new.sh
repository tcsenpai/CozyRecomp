#!/bin/bash
# tools/android/ondevice/cozy_new.sh <tag> [ENV=val ...]: fresh save dir (EOWRECOMP_SAVE_DIR=save_<tag>), launch, PLAY, Start, skip intro dialogue.
# Leaves out/runs/<tag>.png/.log; env.txt is removed at the end.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=$1; shift
F=/sdcard/Android/data/com.cozyrecomp.android/files
{ echo "EOWRECOMP_SAVE_DIR=save_$T"; for e in "$@"; do echo "$e"; done; } > /tmp/cz_env.txt
flock /tmp/thor.lock bash -c "
adb push /tmp/cz_env.txt $F/env.txt >/dev/null
adb shell am force-stop com.cozyrecomp.android; adb shell monkey -p com.cozyrecomp.android -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; sleep 6
adb shell input tap 170 584; sleep 60
p() { adb shell input swipe \$1 \$1 250; sleep \${2:-4}; }
p '1775 675' 150
for i in 1 2 3 4 5 6; do p '1775 675' 4; done
adb exec-out screencap -p > out/runs/$T.png
adb shell cat $F/eowrecomp.log > out/runs/$T.log
adb shell rm -f $F/env.txt"
grep -c '^\*\*\* signal' out/runs/$T.log | sed "s/^/crashes in $T: /"
