#!/usr/bin/env python3
"""Show one function from the reference binary with literals resolved.

Prints the SH-2 disassembly of a function and, for every PC-relative
literal load, the 32-bit value stored at that pool slot — with a symbolic
hint when it lands in a known Saturn region. This is what a human (or an
agent) needs to write correct C.

Usage:
  tools/inspect_func.py 0x06006036
  tools/inspect_func.py 0x06006036 0x06005410
  tools/inspect_func.py --all-small 30       # every function <= 0x30 bytes
"""

from __future__ import annotations

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))

import saturn_disc  # noqa: E402

DEFAULT_BIN = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")
BASE = 0x06004000

REGIONS = [
    (0x00000000, 0x00080000, "BIOS"),
    (0x00200000, 0x00300000, "LOW_WORK_RAM"),
    (0x05800000, 0x05801000, "CD_BLOCK"),
    (0x05A00000, 0x05A80000, "SCSP_RAM"),
    (0x05B00000, 0x05B01000, "SCSP_REGS"),
    (0x05C00000, 0x05C80000, "VDP1_VRAM"),
    (0x05C80000, 0x05CC0000, "VDP1_FB"),
    (0x05D00000, 0x05D00100, "VDP1_REGS"),
    (0x05E00000, 0x05E80000, "VDP2_VRAM"),
    (0x05F00000, 0x05F80000, "VDP2_COLOR"),
    (0x05F80000, 0x05F80100, "VDP2_REGS"),
    (0x05FE0000, 0x05FE1000, "SCU_REGS"),
    (0x06000000, 0x06100000, "HIGH_WORK_RAM"),
]


def region_of(addr: int) -> str:
    for lo, hi, name in REGIONS:
        if lo <= addr < hi:
            return name
    return "?"


def load_symbols() -> dict[int, tuple[str, int]]:
    path = os.path.join(ROOT, "config", "symbols.txt")
    out = {}
    if not os.path.exists(path):
        return out
    pat = re.compile(r"^0x([0-9A-Fa-f]+)\s+f\s+(\S+)\s+0x([0-9A-Fa-f]+)\s*$")
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = pat.match(line.split("#")[0].strip())
            if m:
                out[int(m.group(1), 16)] = (m.group(2), int(m.group(3), 16))
    return out


def rd32(binary: bytes, addr: int) -> int | None:
    off = addr - BASE
    if 0 <= off <= len(binary) - 4:
        return int.from_bytes(binary[off:off + 4], "big")
    return None


def show(binary: bytes, addr: int, name: str, size: int,
         symbols: dict[int, tuple[str, int]]) -> None:
    from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2
    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    body = binary[addr - BASE:addr - BASE + size]
    print("=== 0x%08X %s  (%d bytes / 0x%X) ===" % (addr, name, size, size))
    for insn in md.disasm(body, addr):
        note = ""
        # capstone prints a PC-relative literal load as `mov.l 0xADDR,rn`
        # (the address is the resolved pool slot, not an immediate).
        pool_load = re.match(r"^0x([0-9a-fA-F]+),\s*r\d+$", insn.op_str)
        if insn.mnemonic in ("mov.l", "mova") and pool_load:
            pool = int(pool_load.group(1), 16)
            val = rd32(binary, pool)
            if val is not None:
                if val in symbols:
                    hint = " -> %s" % symbols[val][0]
                elif any(lo <= val < hi for lo, hi, _ in REGIONS):
                    hint = " -> %s" % region_of(val)
                else:
                    hint = ""
                note = "   ; pool[0x%08X] = 0x%08X%s" % (pool, val, hint)
        elif insn.mnemonic in ("jsr", "jmp", "bsr", "bra"):
            m = re.search(r"0x([0-9a-fA-F]+)", insn.op_str)
            if m:
                tgt = int(m.group(1), 16)
                if tgt in symbols:
                    note = "   ; -> %s" % symbols[tgt][0]
        print("  %08X  %-10s %-24s%s" % (insn.address, insn.mnemonic,
                                         insn.op_str, note))
    print()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("addrs", nargs="*")
    ap.add_argument("--all-small", type=lambda s: int(s, 0), default=None,
                    help="dump every function up to this size in bytes")
    ap.add_argument("--bin", default=DEFAULT_BIN)
    args = ap.parse_args(argv)

    if not os.path.exists(args.bin):
        print("error: %s not found" % args.bin, file=sys.stderr)
        return 2
    with open(args.bin, "rb") as f:
        binary = f.read()
    symbols = load_symbols()

    if args.all_small is not None:
        for addr, (name, size) in sorted(symbols.items()):
            if size <= args.all_small:
                show(binary, addr, name, size, symbols)
        return 0

    if not args.addrs:
        print("give an address, or --all-small N", file=sys.stderr)
        return 2

    rc = 0
    for a in args.addrs:
        addr = int(a, 16)
        if addr not in symbols:
            print("error: 0x%08X is not a known function" % addr, file=sys.stderr)
            rc = 2
            continue
        name, size = symbols[addr]
        show(binary, addr, name, size, symbols)
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
