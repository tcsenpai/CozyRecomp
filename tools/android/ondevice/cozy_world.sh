#!/bin/bash
# tools/android/ondevice/cozy_world.sh <tag> [extra A presses=30]: new game flow, retried while the (known, flaky) early boot crash hits; leaves the game running in the world, screenshot out/runs/<tag>.png, log out/runs/<tag>.log
set -uo pipefail
cd "$(dirname "$0")/../../.."
F=/sdcard/Android/data/com.cozyrecomp.android/files
for try in 1 2 3 4 5; do
  tools/android/ondevice/cozy_newgame.sh $1_try 40 >/dev/null
  if grep -q '^\*\*\*\|FATAL' out/runs/$1_try.log; then echo "try $try crashed"; continue; fi
  tools/android/ondevice/cozy_press.sh $1 A ${2:-30} 2 >/dev/null
  flock /tmp/thor.lock adb shell cat $F/eowrecomp.log > out/runs/$1.log
  if grep -q '^\*\*\*\|FATAL' out/runs/$1.log; then echo "try $try crashed late"; continue; fi
  echo "world reached (try $try)"; exit 0
done
echo "gave up"; exit 1
