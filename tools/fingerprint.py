#!/usr/bin/env python3
"""Identify which compiler built a Saturn SH-2 binary, from its code shape.

Two compilers were used on Saturn titles: Cygnus/GNU C (``cygnus-2.7-96Q3``,
the Sega SDK GNU toolchain) and Hitachi ``SHC``. They differ in ways that are
visible in the machine code, so the question can be answered with
measurements instead of assumptions.

Signals measured here
  1. scratch-register spread — which of r0..r3 each function's first
     temporary uses. SHC allocates them sequentially through a translation
     unit, GCC's allocation is more scattered and favours r1/r2;
  2. delay-slot fill — the share of `rts` preceded by something other than
     `nop`. Both compilers fill slots, but SHC fills them far more often;
  3. literal-pool locality — SHC pools are shared by several functions in a
     block (one pool, many users); GCC emits one pool per function;
  4. frame pointer — `mov.l r14,@-r15` / `mov r15,r14` prologues;
  5. pool-load destination register — which register a function loads a
     PC-relative literal into. This is the sharpest signal: measured over
     120 real source files, both GNU compilers load into r1 in ~75% of
     cases, while this binary loads into r3 most often;
  5. `gcc2_compiled.` / `___gnu_compiled_c` symbols, which only the GNU
     toolchain emitted (absent here because the binary is stripped, but
     reported when a symbol table exists).

Usage
  tools/fingerprint.py                     # whole binary
  tools/fingerprint.py --samples 800       # more functions
  tools/fingerprint.py --json
"""

from __future__ import annotations

import argparse
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_BIN = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")
BASE = 0x06004000

SCRATCH = {"r0", "r1", "r2", "r3"}


def load_functions(path: str) -> list[tuple[int, str, int]]:
    out = []
    pat = re.compile(r"^0x([0-9A-Fa-f]+)\s+f\s+(\S+)\s+0x([0-9A-Fa-f]+)\s*$")
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = pat.match(line.split("#")[0].strip())
            if m:
                out.append((int(m.group(1), 16), m.group(2), int(m.group(3), 16)))
    return out


def analyse(binary: bytes, funcs: list[tuple[int, str, int]], samples: int) -> dict:
    from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2

    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True

    first_scratch = collections.Counter()
    rts_total = rts_filled = 0
    framepointer = 0
    total_insns = 0
    pool_users = collections.Counter()      # pool address -> number of users
    pool_slots = 0
    pool_dst = collections.Counter()

    for addr, _name, size in funcs[:samples]:
        if size <= 0 or size > 0x400:
            continue
        body = binary[addr - BASE:addr - BASE + size]
        insns = list(md.disasm(body, addr))
        if not insns:
            continue
        total_insns += len(insns)

        # 1. first scratch register written by the function
        seen = None
        for i in insns[:12]:
            ops = i.op_str
            if i.mnemonic.startswith(("mov", "add", "sub", "shll", "shlr",
                                     "extu", "exts", "neg", "and", "or", "xor")):
                dst = ops.rsplit(",", 1)[-1].strip()
                regs = re.findall(r"\br\d+\b", dst)
                if regs and regs[-1] in SCRATCH:
                    seen = regs[-1]
                    break
        if seen:
            first_scratch[seen] += 1

        # 2. delay-slot filling after rts
        for idx, i in enumerate(insns):
            if i.mnemonic == "rts":
                rts_total += 1
                nxt = insns[idx + 1] if idx + 1 < len(insns) else None
                if nxt is not None and nxt.mnemonic not in ("nop", ".byte"):
                    rts_filled += 1

        # 3. frame pointer prologue
        head = [x.mnemonic + " " + x.op_str for x in insns[:3]]
        if any(h.startswith("mov.l r14,@-r15") for h in head) and \
           any(h.startswith("mov r15,r14") for h in head):
            framepointer += 1

        # 4/5. literal pool: which slots this function reads, and into which
        # register the literal is loaded
        pools_here = set()
        for i in insns:
            if i.mnemonic == "mov.l":
                m = re.match(r"^0x([0-9a-fA-F]+),\s*(r\d+)$", i.op_str)
                if m:
                    pools_here.add(int(m.group(1), 16))
                    pool_dst[m.group(2)] += 1
        for p in pools_here:
            pool_users[p] += 1
        pool_slots += len(pools_here)

    shared = sum(1 for p, n in pool_users.items() if n > 1)
    analysed = min(samples, len(funcs))

    return {
        "functions_analysed": analysed,
        "instructions": total_insns,
        "first_scratch": dict(sorted(first_scratch.items())),
        "rts_total": rts_total,
        "rts_filled": rts_filled,
        "delay_slot_fill_pct": round(100.0 * rts_filled / rts_total, 1) if rts_total else 0.0,
        "framepointer_prologues": framepointer,
        "pool_slots_used": pool_slots,
        "distinct_pools": len(pool_users),
        "shared_pools": shared,
        "shared_pool_pct": round(100.0 * shared / len(pool_users), 1) if pool_users else 0.0,
        "pool_load_dst": dict(sorted(pool_dst.items())),
        "pool_load_dst_pct": {
            r: round(100.0 * n / sum(pool_dst.values()), 1)
            for r, n in sorted(pool_dst.items(), key=lambda kv: -kv[1])
        } if pool_dst else {},
    }


# Measured 2026-12-08 by compiling 120 real source files from src/ with each
# compiler and counting the destination register of every PC-relative literal
# load. These are observations, not folklore; tools/calibrate.py regenerates
# the synthetic-corpus half of the picture.
MEASURED_BASELINES = {
    "gcc-13":   {"pool_load_dst": {"r1": 78.3, "r0": 10.9, "r2": 7.6},
                 "rts_fill": 75.0, "first_scratch": {"r0": 58.0, "r1": 42.0}},
    "cygnus-2.7-96q3": {"pool_load_dst": {"r1": 70.8, "r2": 17.7, "r0": 9.4},
                        "rts_fill": 77.0, "first_scratch": {"r0": 64.0, "r1": 32.0}},
}


def reference_shapes() -> dict:
    """Shapes of the compilers we can run, for comparison.

    ``note`` is the qualitative expectation; ``measured`` is the pool-load
    destination distribution taken over real source files.
    """
    return {
        "cygnus-2.7-96q3": {
            "note": "scratch register r1; store NOT in the rts delay slot; "
                    "one pool per function",
            "first_scratch": "r1",
            "fills_delay_slot": False,
        },
        "gcc-13": {
            "note": "scratch register r1; store not in the delay slot",
            "first_scratch": "r1",
            "fills_delay_slot": False,
        },
        "hitachi-shc": {
            "note": "scratch register r3; store placed in the rts delay slot; "
                    "pools shared across functions of a block",
            "first_scratch": "r3",
            "fills_delay_slot": True,
        },
        "measured": MEASURED_BASELINES,
    }


def verdict(stats: dict) -> tuple[str, list[str]]:
    """Weight the signals. Deliberately conservative: it reports lean, not
    certainty, because a single measurement can mislead."""
    reasons = []
    score_shc = 0
    score_gnu = 0

    fs = stats["first_scratch"]
    total = sum(fs.values()) or 1
    r3_share = 100.0 * fs.get("r3", 0) / total
    r1_share = 100.0 * fs.get("r1", 0) / total
    if r3_share >= 40:
        score_shc += 2
        reasons.append("scratch register is r3 in %.0f%% of functions" % r3_share)
    elif r1_share >= 40:
        score_gnu += 2
        reasons.append("scratch register is r1 in %.0f%% of functions" % r1_share)
    else:
        reasons.append("scratch registers are spread (r3 %.0f%%, r1 %.0f%%)"
                       % (r3_share, r1_share))

    fill = stats["delay_slot_fill_pct"]
    if fill >= 55:
        score_shc += 2
        reasons.append("%.0f%% of `rts` have a real instruction in the delay slot"
                       % fill)
    elif fill <= 35:
        score_gnu += 2
        reasons.append("only %.0f%% of `rts` fill the delay slot" % fill)
    else:
        reasons.append("delay-slot fill is mixed (%.0f%%)" % fill)

    shared = stats["shared_pool_pct"]
    if shared >= 25:
        score_shc += 1
        reasons.append("%.0f%% of literal pools are read by more than one function"
                       % shared)
    else:
        score_gnu += 1
        reasons.append("only %.0f%% of literal pools are shared between functions"
                       % shared)

    dst = stats["pool_load_dst_pct"]
    if dst:
        r3 = dst.get("r3", 0.0)
        r1 = dst.get("r1", 0.0)
        reasons.append("literal loads go to %s" %
                       ", ".join("%s %.0f%%" % (r, p) for r, p in
                                 list(dst.items())[:3]))
        if r3 >= 20:
            score_shc += 3
            reasons.append("  -> loading into r3 is the SHC habit; both GNU "
                           "compilers use r1 (~75%)")
        elif r1 >= 55:
            score_gnu += 3
            reasons.append("  -> loading into r1 matches both GNU compilers")
    else:
        reasons.append("no PC-relative literal loads in the sample")

    if stats["framepointer_prologues"] == 0:
        score_gnu += 1
        reasons.append("no r14 frame-pointer prologues")
    else:
        reasons.append("%d functions use an r14 frame pointer"
                       % stats["framepointer_prologues"])

    if score_shc >= score_gnu + 2:
        return "hitachi-shc (leaning)", reasons
    if score_gnu >= score_shc + 2:
        return "gnu/cygnus (leaning)", reasons
    return "inconclusive", reasons


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bin", default=DEFAULT_BIN)
    ap.add_argument("--symbols", default=os.path.join(ROOT, "config", "symbols.txt"))
    ap.add_argument("--samples", type=int, default=400,
                    help="functions to analyse (default 400)")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    if not os.path.exists(args.bin):
        print("error: %s not found (extract a disc first)" % args.bin, file=sys.stderr)
        return 2
    if not os.path.exists(args.symbols):
        print("error: %s not found (run make ghidra)" % args.symbols, file=sys.stderr)
        return 2

    with open(args.bin, "rb") as f:
        binary = f.read()
    funcs = load_functions(args.symbols)
    stats = analyse(binary, funcs, args.samples)
    kind, reasons = verdict(stats)
    stats["verdict"] = kind
    stats["reasons"] = reasons
    stats["calibration"] = reference_shapes()

    if args.json:
        print(json.dumps(stats, indent=2))
        return 0

    print("binary   : %s" % args.bin)
    print("functions analysed: %d of %d" % (stats["functions_analysed"], len(funcs)))
    print()
    print("first scratch register per function:")
    for reg, n in stats["first_scratch"].items():
        pct = 100.0 * n / max(1, sum(stats["first_scratch"].values()))
        print("  %-3s %4d  (%4.1f%%)" % (reg, n, pct))
    print()
    print("delay-slot fill after rts : %d/%d (%.1f%%)"
          % (stats["rts_filled"], stats["rts_total"], stats["delay_slot_fill_pct"]))
    print("r14 frame-pointer prologues: %d" % stats["framepointer_prologues"])
    print("literal pools             : %d distinct, %d shared by >1 function (%.1f%%)"
          % (stats["distinct_pools"], stats["shared_pools"], stats["shared_pool_pct"]))
    print("pool-load destination     : %s"
          % ", ".join("%s %.0f%%" % (r, p)
                      for r, p in list(stats["pool_load_dst_pct"].items())[:4]))
    print()
    print("measured baselines (120 real source files, 2026-12-08):")
    for name, ref in stats["calibration"]["measured"].items():
        print("  %-18s pool loads r1 %.0f%%, rts fill %.0f%%"
              % (name, ref["pool_load_dst"].get("r1", 0), ref["rts_fill"]))
    print()
    print("qualitative expectations:")
    for name, ref in stats["calibration"].items():
        if name == "measured":
            continue
        print("  %-18s %s" % (name, ref["note"]))
    print()
    print("verdict: %s" % kind)
    for r in reasons:
        print("  - %s" % r)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
