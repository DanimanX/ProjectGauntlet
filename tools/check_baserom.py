#!/usr/bin/env python3
"""Validate an extracted boot executable / IP.BIN before touching Ghidra.

Checks size, SHA-256 against config/versions.json, the IP header, the
offsets where "SEGA SEGASATURN" appears (to decide the real entry point) and
basic SH-2 instruction statistics. Read-only: no files are written.
"""

from __future__ import annotations

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import saturn_disc  # noqa: E402

MAGIC_SCAN = 0x4000
STATS_BYTES = 0x2000


def sh2_stats(data: bytes, base: int) -> dict:
    try:
        from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2
    except ImportError:
        return {"available": False}
    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    stats = {"available": True, "instructions": 0, "nop": 0, "rts": 0,
             "calls": 0, "branches": 0, "invalid": 0}
    for insn in md.disasm(data, base):
        stats["instructions"] += 1
        m = insn.mnemonic
        if m == "nop":
            stats["nop"] += 1
        elif m == "rts":
            stats["rts"] += 1
        elif m in ("jsr", "bsr", "bsrf", "jsr/n"):
            stats["calls"] += 1
        elif m in ("jmp", "bra", "braf", "bt", "bf", "bt/s", "bf/s"):
            stats["branches"] += 1
        elif m == ".byte":
            stats["invalid"] += 1
    return stats


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bin", default=None, help="boot executable (1ST_READ.BIN)")
    ap.add_argument("--ip", default=None, help="IP.BIN (32 KB system area)")
    ap.add_argument("--version", default=None,
                    help="usa | japan | undub (default: from path or auto-detect)")
    ap.add_argument("--versions", default=None, help="path to config/versions.json")
    ap.add_argument("--base", default="0x06004000", help="load address of the executable")
    args = ap.parse_args(argv)

    versions = saturn_disc.load_versions(args.versions)

    version = args.version
    if version in (None, "auto"):
        guess = None
        for part in (args.bin or "").replace("\\", "/").split("/"):
            if part in versions:
                guess = part
        version = guess

    bin_path = args.bin or os.path.join("baserom", version or "usa", "1ST_READ.BIN")
    ip_path = args.ip or os.path.join(os.path.dirname(bin_path), "IP.BIN")

    if not os.path.exists(bin_path):
        print("error: %s not found." % bin_path, file=sys.stderr)
        print("       put your own Saturn dump in baserom/ and run:", file=sys.stderr)
        print("       make extract DISC=baserom/<game>.cue VERSION=usa|japan|undub",
              file=sys.stderr)
        return 2

    base = int(args.base, 16)
    size = os.path.getsize(bin_path)
    sha = saturn_disc.sha256_file(bin_path)

    print("binary    : %s" % bin_path)
    print("size      : %d bytes (0x%X)" % (size, size))
    print("sha256    : %s" % sha)
    print("load base : 0x%08X" % base)

    rc = 0

    # ---------------------------------------------------------- version table
    entry = versions.get(version) if version else None
    if version is None:
        match = [k for k, v in versions.items() if v.get("exec_sha256") == sha]
        if match:
            version = match[0]
            entry = versions[version]
            print("version   : %s (matched by executable hash)" % version)
            if len(match) > 1:
                print("            also valid for: %s" % ", ".join(sorted(match[1:])))
    elif entry is None:
        print("version   : %r is not in config/versions.json" % version)
    else:
        expected = entry.get("exec_sha256")
        ok = sha == expected
        print("version   : %s — %s" % (version, entry.get("label", version)))
        print("exec hash : %s" % ("MATCH" if ok else "MISMATCH"))
        if not ok:
            print("            expected %s" % expected, file=sys.stderr)
            print("            this dump is a different build than '%s'" % version,
                  file=sys.stderr)
            rc = 1
        if entry.get("same_exec_as"):
            print("            shares its executable with '%s'" % entry["same_exec_as"])

    # -------------------------------------------------------------- IP header
    print()
    if os.path.exists(ip_path):
        with open(ip_path, "rb") as f:
            ip = saturn_disc.parse_ipbin(f.read(4096))
        print(saturn_disc.format_ipbin(ip))
        if not ip["magic_ok"]:
            print("warning: IP.BIN magic is missing; the dump may be misaligned.",
                  file=sys.stderr)
            rc = 1
        detected = None
        try:
            detected = saturn_disc.detect_version(ip, versions)
        except saturn_disc.DiscError:
            detected = None
        if detected and version and detected != version:
            print("warning: IP header looks like '%s' but the binary is '%s'"
                  % (detected, version), file=sys.stderr)
    else:
        print("IP.BIN not present at %s (optional once the executable is extracted)."
              % ip_path)

    # ------------------------------------------------------------ entry point
    print()
    with open(bin_path, "rb") as f:
        head = f.read(MAGIC_SCAN)
    offsets = []
    pos = 0
    while True:
        pos = head.find(saturn_disc.SATURN_MAGIC, pos)
        if pos < 0:
            break
        offsets.append(pos)
        pos += 16

    if offsets:
        print("magic 'SEGA SEGASATURN' found at: %s"
              % ", ".join("0x%X" % o for o in offsets))
        candidates = [base + o for o in offsets if o in (0, 0x1000)]
        if candidates:
            print("entry candidates: %s" % ", ".join("0x%08X" % c for c in candidates))
        else:
            print("entry candidates: 0x%08X (offset 0, no 0x1000 header detected)" % base)
    else:
        print("magic 'SEGA SEGASATURN' not found in the first 0x%X bytes." % MAGIC_SCAN)
        print("This file looks like raw SH-2 code; entry candidate: 0x%08X." % base)

    # ------------------------------------------------------------- SH-2 stats
    print()
    with open(bin_path, "rb") as f:
        stats = sh2_stats(f.read(STATS_BYTES), base)
    if not stats.get("available"):
        print("SH-2 stats: capstone not installed, skipped (pip install capstone)")
    else:
        print("SH-2 stats (first 0x%X bytes):" % STATS_BYTES)
        print("  instructions : %d" % stats["instructions"])
        print("  nop          : %d" % stats["nop"])
        print("  rts          : %d" % stats["rts"])
        print("  calls        : %d" % stats["calls"])
        print("  branches     : %d" % stats["branches"])
        print("  undecodable  : %d" % stats["invalid"])

    print()
    print("verdict: %s" % ("OK" if rc == 0 else "WARNINGS"))
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
