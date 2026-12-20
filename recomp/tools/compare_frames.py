#!/usr/bin/env python3
"""Compare fhrun snapshots with Yabause (tools/libretro_run.py) snapshots (phase 4).

Our machine starts the game without running the BIOS boot animation, so the same game
moment comes about 700 frames earlier than in Yabause; and both run the FMV decoder at
its own pace. For every one of our pictures this finds the best-matching oracle picture
within --window frames of (frame + --offset) and reports how many pixels are identical.

Yabause's libretro core outputs RGB565, so the comparison is done at the Saturn's own
5-bit precision per channel (our VDP2 keeps the hardware's 8-bit values, 5-bit colour
entering as c << 3).

Usage:
  fhrun disc.cue --frames 3301 --press 2300-2310:start --press 3005-3015:start \
        --snap-every 50 --out ours
  python3 ../tools/libretro_run.py --disc disc.cue --frames 4400 --snap-every 5 \
        --press 3000-3010:START --press 3700-3710:START --out oracle
  compare_frames.py ours oracle [--offset 700] [--window 150]
Exit status 1 if any picture has no identical oracle picture (--require-exact).
"""
import argparse
import glob
import os
import sys

import numpy as np
from PIL import Image


def load(path):
    return np.asarray(Image.open(path).convert('RGB'), dtype=np.int16) >> 3


def frame_no(path):
    return int(os.path.basename(path)[1:6])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ours')
    ap.add_argument('oracle')
    ap.add_argument('--offset', type=int, default=700)
    ap.add_argument('--window', type=int, default=150)
    ap.add_argument('--require-exact', action='store_true')
    a = ap.parse_args()

    oracle = {frame_no(p): p for p in glob.glob(os.path.join(a.oracle, 'f*.ppm'))}
    cache = {}
    bad = 0
    for p in sorted(glob.glob(os.path.join(a.ours, 'f*.ppm'))):
        f = frame_no(p)
        img = load(p)
        best = None
        for k in sorted(oracle):
            if abs(k - (f + a.offset)) > a.window:
                continue
            if k not in cache:
                cache[k] = load(oracle[k])
            ref = cache[k]
            if ref.shape != img.shape:
                continue
            same = float((np.abs(img - ref).max(axis=2) == 0).mean())
            if best is None or same > best[0]:
                best = (same, k)
            if same == 1.0:
                break
        if best is None:
            print('ours %5d: no oracle picture of the same size' % f)
            bad += 1
            continue
        print('ours %5d ~ oracle %5d: %6.2f%% identical' % (f, best[1], best[0] * 100))
        if best[0] < 1.0:
            bad += 1
    print('%d pictures without an identical oracle picture' % bad)
    return 1 if (a.require_exact and bad) else 0


if __name__ == '__main__':
    sys.exit(main())
