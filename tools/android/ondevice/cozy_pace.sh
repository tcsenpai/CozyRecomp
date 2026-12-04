#!/bin/bash
# tools/android/ondevice/cozy_pace.sh <tag> <resolution> <fps_cap> [ENV=val ...]: frame pacing measurement in the camp.
# Runs on a scratch save (save_fc, a copy made once with run-as) and a scratch settings file (fc_settings.ini): the
# player's save and eowrecomp.ini are never opened. Launch, PLAY, Continue, wait for the world, then sample
# `dumpsys SurfaceFlinger --latency` (present times of the game's layer) for ~20 s and keep the EOWRECOMP_LOG_PACE log.
# Writes out/runs/<tag>.{log,png,sf}; prints the analysis (tools/android/ondevice/pace_stats.py). Removes env.txt and
# fc_settings.ini and stops the app at the end. TITLE=1 in the environment: stay on the title screen (no Continue).
# First time: create save_fc:
#   adb shell run-as com.cozyrecomp.android sh -c 'mkdir -p <files>/save_fc/save_0 && cp <files>/save/save_0/cozygrove <files>/save_fc/save_0/'
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=$1; RES=$2; CAP=$3; shift 3
F=/sdcard/Android/data/com.cozyrecomp.android/files
S=/tmp/cz_pace_$$
mkdir -p $S out/runs
{ echo "EOWRECOMP_SAVE_DIR=save_fc"; echo "EOWRECOMP_SETTINGS=fc_settings.ini"; echo "EOWRECOMP_LOG_PACE=1"
  for e in "$@"; do echo "$e"; done; } > $S/env.txt
printf 'aspect = original\nfullscreen = 1\nshow_fps = 1\nresolution = %s\nfps_cap = %s\naspect_asked = 1\nmenu_tip_seen = 1\n' \
    "$RES" "$CAP" > $S/ini
flock /tmp/thor.lock bash -c "
adb push $S/env.txt $F/env.txt >/dev/null
adb push $S/ini $F/fc_settings.ini >/dev/null
adb shell am force-stop com.cozyrecomp.android; adb shell monkey -p com.cozyrecomp.android -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; sleep 6
adb shell input tap 170 584; sleep 70
if [ "${TITLE:-0}" = 1 ]; then sleep 20; else adb shell input swipe 1775 675 1775 675 250; sleep 100; fi
L=\$(adb shell dumpsys SurfaceFlinger --list | grep -i cozyrecomp | grep -F BLAST | grep -i surfaceview | head -1 | tr -d '\r')
{ echo \"layer \$L\"; adb shell dumpsys display | grep -iE 'mActiveSfDisplayMode|renderFrameRate|frameRateOverride' | head -4
  for i in \$(seq 10); do echo '--- sample'; adb shell dumpsys SurfaceFlinger --latency \"'\$L'\"; sleep 2; done; } > out/runs/$T.sf
adb exec-out screencap -p > out/runs/$T.png
adb shell cat $F/eowrecomp.log > out/runs/$T.log
adb shell am force-stop com.cozyrecomp.android
adb shell rm -f $F/env.txt $F/fc_settings.ini"
rm -rf $S
python3 tools/android/ondevice/pace_stats.py $T out/runs/$T.sf out/runs/$T.log
