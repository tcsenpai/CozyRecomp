#!/bin/bash
# tools/android/ondevice/cozy_cont.sh <tag> [ENV=val ...]: launch, PLAY, Continue (the imported / existing save), wait for the world, log fps.
# Writes out/runs/<tag>.{log,png}; prints the mean of the last 10 fps samples. Leaves env.txt in place (remove it at the end of a series).
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=$1; shift
F=/sdcard/Android/data/com.cozyrecomp.android/files
{ echo "EOWRECOMP_X=1"; for e in "$@"; do echo "$e"; done; } > /tmp/cz_env.txt
flock /tmp/thor.lock bash -c "
adb push /tmp/cz_env.txt $F/env.txt >/dev/null
adb shell am force-stop com.cozyrecomp.android; adb shell monkey -p com.cozyrecomp.android -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; sleep 6
adb shell input tap 170 584; sleep 70
adb shell input swipe 1775 675 1775 675 250; sleep 110
adb exec-out screencap -p > out/runs/$T.png
adb shell cat $F/eowrecomp.log > out/runs/$T.log"
python3 - <<P
import re
L=open('out/runs/$T.log',errors='replace').read().splitlines()
f=[float(m.group(1)) for l in L if '[vk] t=' in l for m in [re.search(r'frame \d+ ([\d.]+) fps',l)] if m]
print('$T', 'fps last10 mean', round(sum(f[-10:])/max(1,len(f[-10:])),1), f[-10:], [l[:60] for l in L if l.startswith('***')][:1])
P
