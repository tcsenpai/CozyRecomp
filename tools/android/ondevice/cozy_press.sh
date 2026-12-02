#!/bin/bash
# tools/android/ondevice/cozy_press.sh <tag> <button=A|B|X|Y|PLUS> <count> [gap=4]: long-press a touch-overlay button count times, screenshot at the end (out/runs/<tag>.png)
set -euo pipefail
cd "$(dirname "$0")/../../.."
case ${2:-A} in A) XY="1775 675";; B) XY="1640 830";; X) XY="1640 520";; Y) XY="1507 675";; PLUS) XY="1152 128";; *) echo bad button; exit 1;; esac
exec flock /tmp/thor.lock bash -c "for i in \$(seq 1 ${3:-1}); do adb shell input swipe $XY $XY 250; sleep ${4:-4}; done; adb exec-out screencap -p > out/runs/$1.png; echo done $1"
