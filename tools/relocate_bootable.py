#!/usr/bin/env python3
"""Assemble build/1ST_READ_BOOTABLE.BIN from a linked SH-2 ELF + retail data.

Combines the recompiled `.text` image (`build/1ST_READ.BIN`) with the retail
read-only data (`0x06056800..0x060A9B00`) and initialized `.data`
(`0x060BFB00..end`) sections, then relocates 32-bit big-endian function
pointers inside those spliced regions from retail addresses to their linked
ELF addresses.
"""

from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
from pathlib import Path

BASE_ADDR = 0x06004000
RODATA_START = 0x06056800
RODATA_END = 0x060A9B00
DATA_START = 0x060BFB00

_FUN_ADDR_RE = re.compile(r"^FUN_(060[0-9a-fA-F]{5})$")


def load_elf_symbols(elf_path: str | Path, nm_bin: str = "tools/sh-elf/bin/sh-elf-nm") -> dict[str, int]:
    """Return {c_symbol_name: linked_addr} for all defined text symbols in ELF."""
    out = subprocess.check_output([nm_bin, str(elf_path)], text=True)
    syms: dict[str, int] = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in ("T", "t"):
            name = parts[2]
            if name.startswith("_"):
                name = name[1:]
            syms[name] = int(parts[0], 16)
    return syms


def load_retail_symbols(symbols_path: str | Path) -> dict[int, str]:
    """Return {retail_addr: symbol_name} for function entries in config/symbols.txt."""
    result: dict[int, str] = {}
    with open(symbols_path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            if len(parts) >= 3 and parts[1] == "f" and parts[0].startswith("0x"):
                result[int(parts[0], 16)] = parts[2]
    return result


def build_relocation_map(
    retail_syms: dict[int, str],
    elf_syms: dict[str, int],
) -> dict[int, int]:
    """Map retail function addresses to linked ELF addresses.

    Covers both functions listed in config/symbols.txt and unlisted helper
    functions named `FUN_060xxxxx` present in the ELF symbol table.
    """
    reloc: dict[int, int] = {}
    for retail_addr, name in retail_syms.items():
        if name in elf_syms:
            reloc[retail_addr] = elf_syms[name]
    for name, elf_addr in elf_syms.items():
        m = _FUN_ADDR_RE.match(name)
        if m:
            retail_addr = int(m.group(1), 16)
            reloc.setdefault(retail_addr, elf_addr)
    return reloc


def relocate_region(
    buf: bytearray,
    base_addr: int,
    start_addr: int,
    end_addr: int,
    reloc_map: dict[int, int],
) -> int:
    """Rewrite 4-byte aligned big-endian retail code pointers in [start_addr, end_addr)."""
    start_off = start_addr - base_addr
    end_off = min(end_addr - base_addr, len(buf) - (len(buf) % 4))
    count = 0
    for off in range(start_off, end_off, 4):
        val = struct.unpack_from(">I", buf, off)[0]
        new_val = reloc_map.get(val)
        if new_val is not None:
            struct.pack_into(">I", buf, off, new_val)
            count += 1
    return count


def assemble_bootable(
    rebuilt_bin: bytes,
    retail_bin: bytes,
    reloc_map: dict[int, int],
) -> tuple[bytearray, int, int]:
    """Splice retail .rodata/.data into rebuilt_bin and relocate function pointers."""
    ro_off = RODATA_START - BASE_ADDR
    ro_end = RODATA_END - BASE_ADDR
    data_off = DATA_START - BASE_ADDR

    if len(rebuilt_bin) > ro_off:
        raise ValueError(f"rebuilt .text ({len(rebuilt_bin)} B) overlaps .rodata at +0x{ro_off:x}")
    if len(retail_bin) < ro_end:
        raise ValueError(f"retail binary too small ({len(retail_bin)} B < 0x{ro_end:x})")

    out = bytearray(rebuilt_bin.ljust(len(retail_bin), b"\x00"))
    out[ro_off:ro_end] = retail_bin[ro_off:ro_end]
    if len(retail_bin) > data_off:
        out[data_off:] = retail_bin[data_off:]

    ro_relocs = relocate_region(out, BASE_ADDR, RODATA_START, RODATA_END, reloc_map)
    data_relocs = 0
    if len(retail_bin) > data_off:
        data_relocs = relocate_region(out, BASE_ADDR, DATA_START, BASE_ADDR + len(out), reloc_map)
    return out, ro_relocs, data_relocs


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bin", default="build/1ST_READ.BIN")
    p.add_argument("--elf", default="build/1ST_READ.elf")
    p.add_argument("--retail", default="baserom/usa/1ST_READ.BIN")
    p.add_argument("--symbols", default="config/symbols.txt")
    p.add_argument("--nm", default="tools/sh-elf/bin/sh-elf-nm")
    p.add_argument("--out", default="build/1ST_READ_BOOTABLE.BIN")
    args = p.parse_args()

    rebuilt = Path(args.bin).read_bytes()
    retail = Path(args.retail).read_bytes()
    elf_syms = load_elf_symbols(args.elf, nm_bin=args.nm)
    retail_syms = load_retail_symbols(args.symbols)
    reloc_map = build_relocation_map(retail_syms, elf_syms)

    out, ro_relocs, data_relocs = assemble_bootable(rebuilt, retail, reloc_map)
    Path(args.out).write_bytes(out)
    print(
        f"built: {args.out} ({len(out)} B, .text={len(rebuilt)} B, "
        f".rodata relocs={ro_relocs}, .data relocs={data_relocs})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
