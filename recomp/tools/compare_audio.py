#!/usr/bin/env python3
"""Compare our SCSP output (fhrun --wav) with Yabause's (tools/libretro_run.py --wav).

Both files are 16-bit stereo 44.1 kHz. They are mixed to mono and cut into blocks; for each
block the best normalised correlation against the oracle within +-lag ms is reported (the two
machines pace the CD and the movie slightly differently, so a small drifting lag is normal).
A summary per window of seconds shows where the sound matches and where it does not.

    python3 tools/compare_audio.py ours.wav yabause.wav [--block-ms 50] [--lag-ms 300]
"""
import argparse
import wave

import numpy as np


def load(path):
    with wave.open(path) as w:
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, w.getnchannels())
        return a.astype(np.float64).mean(axis=1), w.getframerate()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("ours")
    p.add_argument("oracle")
    p.add_argument("--block-ms", type=int, default=50)
    p.add_argument("--lag-ms", type=int, default=300)
    p.add_argument("--window-s", type=float, default=5.0)
    p.add_argument("--min-rms", type=float, default=200.0, help="blocks quieter than this in both are skipped")
    a = p.parse_args()

    x, rate = load(a.ours)
    y, _ = load(a.oracle)
    blk = rate * a.block_ms // 1000
    lag = rate * a.lag_ms // 1000
    n = min(len(x), len(y)) - blk - lag
    rows = []
    for start in range(lag, n, blk):
        u = x[start:start + blk]
        if np.sqrt((u ** 2).mean()) < a.min_rms and np.sqrt((y[start:start + blk] ** 2).mean()) < a.min_rms:
            continue
        seg = y[start - lag:start + blk + lag]
        # normalised cross-correlation of u against every offset of seg
        c = np.correlate(seg, u, mode="valid")
        e = np.sqrt(np.convolve(seg ** 2, np.ones(blk), mode="valid") * (u ** 2).sum()) + 1e-9
        r = c / e
        k = int(np.argmax(r))
        rows.append((start / rate, float(r[k]), (k - lag) * 1000.0 / rate,
                     float(np.sqrt((u ** 2).mean())), float(np.sqrt((y[start:start + blk] ** 2).mean()))))
    if not rows:
        print("no audible blocks")
        return
    t = np.array([r[0] for r in rows])
    cor = np.array([r[1] for r in rows])
    lagms = np.array([r[2] for r in rows])
    ro = np.array([r[3] for r in rows])
    ry = np.array([r[4] for r in rows])
    w = a.window_s
    print(f"{'window':>12} {'blocks':>6} {'corr med':>8} {'>0.7':>6} {'lag ms':>7} {'rms ours':>8} {'rms orc':>8}")
    for lo in np.arange(0, t.max() + w, w):
        m = (t >= lo) & (t < lo + w)
        if not m.any():
            continue
        print(f"{lo:5.0f}-{lo + w:5.0f}s {m.sum():6d} {np.median(cor[m]):8.3f} {np.mean(cor[m] > 0.7) * 100:5.0f}% "
              f"{np.median(lagms[m]):7.1f} {np.median(ro[m]):8.0f} {np.median(ry[m]):8.0f}")
    print(f"all: {len(rows)} blocks, median correlation {np.median(cor):.3f}, {np.mean(cor > 0.7) * 100:.0f}% above 0.7")


if __name__ == "__main__":
    main()
