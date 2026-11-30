#!/usr/bin/env python3
"""Draws melody-contour.png from melody.json and prints per-section range and interval stats."""
import json
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
import numpy as np

d = json.load(open('melody.json')); B = d['beat_s']; mel = d['melody']
NM = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B']
name = lambda p: f"{NM[p % 12]}{p // 12 - 1}"

fig, ax = plt.subplots(figsize=(14, 4.8), dpi=110)
colors = {'Intro': '#eeeeee', 'Verse': '#dbe9f6', 'Chorus': '#fde9cf', 'Bridge': '#e6dcf3', 'Return': '#dff0dc'}
for sec, a, b in d['sections']:
    ax.axvspan(a*4*B, b*4*B, color=colors[sec], zorder=0)
    notes = [n for n in mel if a*4 <= n[0] < b*4]
    label = sec
    if notes:
        ps = [n[1] for n in notes]
        mean = np.average(ps, weights=[n[2] for n in notes])
        label += f"\n{name(min(ps))} to {name(max(ps))}"
        ax.hlines(mean, a*4*B, b*4*B, colors='grey', linestyles=':', zorder=1)
        print(f"{sec:7s} bars {a+1:2d}-{b:2d}: low {name(min(ps))} ({min(ps)}), high {name(max(ps))} ({max(ps)}), "
              f"duration-weighted mean MIDI {mean:.1f}")
    ax.text((a+b)*2*B, 86.3, label, ha='center', va='bottom', fontsize=9)
for s, p, L, _ in mel:
    ax.hlines(p, s*B, (s+L)*B, colors='#1f3b73', linewidth=4, zorder=3)
xs = [n[0]*B for n in mel]; ys = [n[1] for n in mel]
ax.plot(xs, ys, color='#1f3b73', alpha=0.3, linewidth=1, zorder=2)
hi = max(mel, key=lambda n: n[1]); lo = min(mel, key=lambda n: n[1])
ax.annotate('peak C6', (hi[0]*B, hi[1]), (hi[0]*B+3, hi[1]+0.3), fontsize=8)
ax.annotate('low D4', (lo[0]*B, lo[1]), (lo[0]*B+1, lo[1]-1.6), fontsize=8)
ticks = range(60, 87)
ax.set_yticks([t for t in ticks if t % 12 in (0, 2, 4, 5, 7, 9, 11)])
ax.set_yticklabels([name(t) for t in ticks if t % 12 in (0, 2, 4, 5, 7, 9, 11)], fontsize=8)
ax.set_ylim(59, 89); ax.set_xlim(0, d['bars']*4*B)
ax.set_xlabel('time (s)  |  84 BPM, one bar = 2.86 s; dotted line = duration-weighted mean pitch')
ax.set_title('"Snowglobe Morning" lead melody contour (G major, 28 bars, 80 s loop)')
ax.grid(axis='y', alpha=0.25)
fig.tight_layout(); fig.savefig('melody-contour.png')

iv = [abs(b[1]-a[1]) for a, b in zip(mel, mel[1:])]
print('intervals: repeats', iv.count(0), 'steps(1-2)', sum(1 for i in iv if 1 <= i <= 2),
      'thirds(3-4)', sum(1 for i in iv if 3 <= i <= 4), 'fourths/fifths(5-7)', sum(1 for i in iv if 5 <= i <= 7),
      'larger', sum(1 for i in iv if i > 7), 'max', max(iv))
