#!/bin/bash
# tools/android/ondevice/cozy_slot.sh <tag> : launch, go from the selected slot to the NEXT one (Continue/load crashes: new games only), start, skip intro. env.txt honoured at launch.
set -euo pipefail
cd "$(dirname "$0")/../../.."
D=${2:-3}
p() { adb shell input swipe $1 $1 ${2:-220}; sleep ${3:-1.5}; }  # long-press at x y
flock /tmp/thor.lock bash -c "
adb shell am force-stop com.cozyrecomp.android; adb shell monkey -p com.cozyrecomp.android -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; sleep 6
adb shell input tap 170 584; sleep 55
p() { adb shell input swipe \$1 \$1 \${2:-220}; sleep \${3:-1.5}; }
p '163 530'; p '1775 675' 250 3          # DOWN (Save Slot), A: dialog
p '163 530'; p '1775 675' 250 3          # dialog cursor starts on the current slot: DOWN, A selects the next one
p '1640 830' 250 3                        # B: close dialog
p '163 390'; p '1775 675' 250 70          # UP to Start, A: new game, loading
for i in 1 2 3 4 5 6; do p '1775 675' 250 4; done
adb exec-out screencap -p > out/runs/$1.png"
echo done $1
