#!/usr/bin/env python3
"""pace_stats.py <tag> <file.sf> <file.log>: frame pacing numbers from cozy_pace.sh output.

.sf: `dumpsys SurfaceFlinger --latency <layer>` samples (refresh period, then rows of desired / actual present /
frame ready in ns); the actual present times of all samples are merged and their gaps sorted into display
refreshes (1 = 16.7 ms at 60 Hz, 2 = 33.3 ms, ...). .log: the game log with EOWRECOMP_LOG_PACE lines
("[pace] period P blocked W busy B ms") and the once-a-second "[vk] t=.. frame N F fps" lines.
"""
import re
import statistics as st
import sys

tag, sf, log = sys.argv[1:4]
period_ns, pres, refresh = None, {}, ''
for line in open(sf, errors='replace'):
    p = line.split()
    if line.startswith('layer') or 'Mode' in line or 'FrameRate' in line:
        refresh += line.strip()[:160] + ' | ' if 'refreshRate' in line or 'FrameRate' in line else ''
        continue
    if len(p) == 1 and p[0].isdigit() and period_ns is None:
        period_ns = int(p[0])
    elif len(p) == 3 and all(x.isdigit() for x in p):
        a = int(p[1])
        if 0 < a < (1 << 62):
            pres[a] = int(p[0])  # actual present -> desired present (= the app's queue time: the frame's content time)
shown = sorted(pres)
gaps = [(b - a) / 1e6 for a, b in zip(shown, shown[1:]) if 0 < b - a < 100e6]  # (sample holes: not a frame gap)
qs = [(pres[b] - pres[a]) / 1e6 for a, b in zip(shown, shown[1:]) if 0 < b - a < 100e6]
vs = (period_ns or 16666667) / 1e6
m = re.search(r'refreshRate=([\d.]+)', refresh)
out = [f'{tag}: display {m.group(1) if m else "?"} Hz, vsync {vs:.2f} ms']
if gaps:
    n = len(gaps)
    k = [round(g / vs) for g in gaps]
    share = {r: sum(1 for x in k if x == r) / n for r in (1, 2, 3)}
    more = sum(1 for x in k if x > 3) / n
    out.append(f'  SF present gaps: n={n} mean {st.mean(gaps):.2f} ms ({1000 / st.mean(gaps):.1f} fps) sd {st.pstdev(gaps):.2f} ms; '
               f'1 vsync {share[1]:.1%}, 2 {share[2]:.1%}, 3 {share[3]:.1%}, >3 {more:.1%}')
    # evenness: how often the gap changes from one frame to the next (each change = visible judder)
    ch = sum(1 for a, b in zip(k, k[1:]) if a != b) / max(1, n - 1)
    out.append(f'  gap changes frame to frame: {ch:.1%}')
    # the content side: time between the queueing of consecutive SHOWN frames (mailbox drops the others); even
    # motion needs this to match the display gaps, not just the display gaps to be 1 vsync
    near = sum(1 for q, g in zip(qs, gaps) if abs(q - g) < 2.0) / n
    out.append(f'  queue gaps of shown frames: mean {st.mean(qs):.2f} sd {st.pstdev(qs):.2f} ms; within 2 ms of the display gap {near:.1%}')
L = open(log, errors='replace').read().splitlines()
pace = [tuple(float(x) for x in m.groups()) for l in L
        for m in [re.search(r'\[pace\] period ([\d.]+) blocked ([\d.]+) busy ([\d.]+)', l)] if m][-1200:]  # the last ~20 s
if pace:
    per = [p[0] for p in pace]
    busy = [p[2] for p in pace]
    out.append(f'  pace log (last {len(pace)}): period mean {st.mean(per):.2f} sd {st.pstdev(per):.2f} ms, busy mean {st.mean(busy):.2f} ms, '
               f'period > 17.5 ms {sum(1 for x in per if x > 17.5) / len(per):.1%}')
fps = [float(m.group(1)) for l in L if '[vk] t=' in l for m in [re.search(r'frame \d+ ([\d.]+) fps', l)] if m]
if fps:
    out.append(f'  fps (game log, last 10 s): mean {st.mean(fps[-10:]):.1f} min {min(fps[-10:]):.1f}')
dyn = [l for l in L if '[dynres]' in l]
out.append(f'  dynres changes: {len(dyn)}' + (f', last: {dyn[-1].split("] ", 1)[-1][:70]}' if dyn else ''))
out.append(f'  pace governor drops: {sum(1 for l in L if "30 fps mode" in l)}; crashes: {sum(1 for l in L if l.startswith("*** signal"))}')
print('\n'.join(out))
