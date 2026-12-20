#!/usr/bin/env python3
"""Compile decompiled C for SH-2 and compare it against the original binary.

For every function defined in the given sources this tool:

  1. compiles the file with the SH-2 compiler (``sh-elf-gcc -m2 -mb -O2``),
  2. extracts the bytes that function produced in ``.text``,
  3. compares them with the same-range bytes of the reference binary,
  4. reports an instruction-level similarity when they differ.

Verdicts
  MATCHING    identical bytes
  CLOSE       same length, same operations (register numbering differs)
  PARTIAL     recognisable overlap; review the first difference
  DIFFERS     compiles, but too little similarity to be trusted
  ERROR       does not compile, or the expected symbol is missing
  STUB        a documented NON_MATCHING stub that defines no body on purpose

Only ERROR is a hard failure. MATCHING is the only verdict that *proves*
equivalence; CLOSE/PARTIAL/DIFFERS are review aids, not certificates. This
tool compares bytes and instruction streams — it cannot prove that the C
means what the original meant.

Usage
  tools/verify_func.py src/boot/_start.c
  tools/verify_func.py src/boot/            # whole directory
  tools/verify_func.py --all                # everything in src/
  tools/verify_func.py --json --all
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_BIN = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")
DEFAULT_BASE = 0x06004000
TOOLCHAIN = os.path.join(ROOT, "tools", "sh-elf", "bin")
CFLAGS = ["-m2", "-mb", "-O2", "-fomit-frame-pointer", "-fno-builtin",
          "-nostdlib", "-ffreestanding", "-I", os.path.join(ROOT, "include")]

ANNOT = re.compile(r"@func\s+0x([0-9A-Fa-f]+)\s+(\w+)")
SYMBOL = re.compile(r"^0x([0-9A-Fa-f]+)\s+f\s+(\S+)\s+0x([0-9A-Fa-f]+)\s*$")


def load_symbols(path: str) -> dict[int, tuple[str, int]]:
    out = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = SYMBOL.match(line.split("#")[0].strip())
            if m:
                out[int(m.group(1), 16)] = (m.group(2), int(m.group(3), 16))
    return out


def tool(name: str) -> str:
    path = os.path.join(TOOLCHAIN, name)
    if os.path.exists(path):
        return path
    raise SystemExit(
        "error: %s not found. Run tools/sh-elf/setup.sh to fetch the SH-2 "
        "toolchain." % path)


def env() -> dict:
    e = dict(os.environ)
    e["PATH"] = TOOLCHAIN + os.pathsep + e.get("PATH", "")
    return e


CC1 = os.path.join(ROOT, "tools", "cc1", "bin", "cc1")
# Optimisation flags for the original compiler. -fomit-frame-pointer is what
# the shipping code uses (no r14 frame in the prologues).
CC1_OPT = ["-quiet", "-O2", "-fomit-frame-pointer", "-m2", "-mb"]
# SHC flags for the verifier: the combination the calibration matrix found
# closest to the retail code shape (see docs/TOOLCHAIN.md).
SHC_FLAGS = ["-optimize=1", "-speed"]
# How SHC's output becomes an ELF object: "as" asks SHC for assembly and
# assembles it with sh-elf-as, which handles relocations where elfcnv.exe
# cannot (177 of 406 files). See tools/shc/cc.py:ROUTES.
SHC_ROUTE = os.environ.get("SHC_ROUTE", "as")
# Sources that only compiled after disabling the buggy scheduler pass.
_CC1_DEGRADED: set[str] = set()


def cc1_available() -> bool:
    return os.path.exists(CC1) and os.access(CC1, os.X_OK)


def compile_file(src: str, outdir: str,
                 frontend: str = "gcc") -> tuple[bool, str, str]:
    """Compile ``src`` to an object.

    frontend="gcc"    modern sh-elf-gcc (approximation)
    frontend="cygnus" the original 1996 cc1: preprocess with the modern
                      driver, compile with cygnus-2.7-96q3, assemble with
                      the modern binutils.
    frontend="shc"    Hitachi SHC through wine (tools/shc/cc.py), which
                      assembles with its own back end and hands back an ELF
                      object via elfcnv.
    """
    obj = os.path.join(outdir, os.path.basename(src) + ".o")
    if frontend == "shc":
        sys.path.insert(0, os.path.join(ROOT, "tools", "shc"))
        import cc as shc_cc
        try:
            shc_cc.build(src, obj, SHC_FLAGS, route=SHC_ROUTE)
        except shc_cc.ShcError as exc:
            return False, obj, str(exc)
        return True, obj, ""
    if frontend == "gcc":
        proc = subprocess.run([tool("sh-elf-gcc"), *CFLAGS, "-c", src, "-o", obj],
                              capture_output=True, text=True, env=env())
        return proc.returncode == 0, obj, (proc.stderr or "").strip()

    # cygnus: three explicit stages, as the 1996 toolchain did.
    base = os.path.join(outdir, os.path.basename(src))
    pre = base + ".i"
    asm = base + ".s"
    stage = subprocess.run([tool("sh-elf-gcc"), *CFLAGS, "-E", src, "-o", pre],
                           capture_output=True, text=True, env=env())
    if stage.returncode != 0:
        return False, obj, (stage.stderr or "").strip()
    stage = subprocess.run([CC1, *CC1_OPT, pre, "-o", asm],
                           capture_output=True, text=True, env=env())
    if stage.returncode != 0:
        # cc1 2.7 segfaults in its delayed-branch scheduler on some loop
        # shapes (`while (*p) p++;` is the smallest reproducer, at every
        # optimisation level). Retrying with -fno-delayed-branch compiles the
        # same C, but the routine's delay slots will be emitted as `nop`, so
        # the comparison is only indicative. The caller records that.
        retry = subprocess.run([CC1, *CC1_OPT, "-fno-delayed-branch", pre,
                                "-o", asm],
                               capture_output=True, text=True, env=env())
        if retry.returncode != 0:
            return False, obj, (stage.stderr or retry.stderr or "").strip()
        global _CC1_DEGRADED
        _CC1_DEGRADED.add(src)
    stage = subprocess.run([tool("sh-elf-as"), "-o", obj, asm],
                           capture_output=True, text=True, env=env())
    if stage.returncode != 0:
        return False, obj, (stage.stderr or "").strip()
    return True, obj, ""


def section_bytes(obj: str, section: str = ".text") -> bytes:
    raw = os.path.join(obj + "." + section.strip(".") + ".bin")
    proc = subprocess.run([tool("sh-elf-objcopy"), "-O", "binary",
                           "--only-section=" + section, obj, raw],
                          capture_output=True, text=True, env=env())
    if proc.returncode != 0 or not os.path.exists(raw):
        return b""
    with open(raw, "rb") as f:
        return f.read()


def function_symbols(obj: str) -> dict[str, tuple[int, int]]:
    """Return {name: (offset_in_text, size)} for defined functions."""
    proc = subprocess.run([tool("sh-elf-nm"), "-S", "--defined-only", obj],
                          capture_output=True, text=True, env=env())
    out = {}
    for line in proc.stdout.splitlines():
        parts = line.split()
        # `nm -S` prints "off size T name", but cygnus-built objects have no
        # symbol size, so the line is just "off T name".
        if len(parts) >= 4 and parts[2].lower() == "t":
            try:
                off, size = int(parts[0], 16), int(parts[1], 16)
            except ValueError:
                continue
            out[parts[3]] = (off, size)
        elif len(parts) == 3 and parts[1].lower() == "t":
            try:
                out[parts[2]] = (int(parts[0], 16), 0)
            except ValueError:
                continue
    return out


def disassemble(data: bytes, base: int) -> list[str]:
    try:
        from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2
    except ImportError:
        return []
    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    out = []
    for insn in md.disasm(data, base):
        out.append((insn.mnemonic + " " + insn.op_str).strip())
    return out


def disassemble_objdump(obj: str, start: int, size: int) -> list[str]:
    """Disassemble [start, start+size) of the object with objdump.

    objdump knows which words GCC emitted as data (literal pools), so it will
    not turn a pool entry into a fake instruction the way a flat decoder
    does.
    """
    proc = subprocess.run([tool("sh-elf-objdump"), "-d", "--section=.text", obj],
                          capture_output=True, text=True, env=env())
    out = []
    # Bytes are two hex digits followed by whitespace; the mnemonic never is.
    # `(?:[0-9a-f]{2}\s+)+` used to swallow short mnemonics such as `bf`,
    # `bt`, `nop` when the tab immediately followed the hex pair.
    line_re = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2}[ \t]+)+(.*)$")
    for line in proc.stdout.splitlines():
        m = line_re.match(line)
        if not m:
            continue
        off = int(m.group(1), 16)
        if off < start or off >= start + size:
            continue
        text = m.group(2).strip()
        if not text or text.startswith(".word") or text.startswith(".byte"):
            out.append(".data")
            continue
        # drop the symbolic comment objdump appends (! 6083f69)
        text = re.sub(r"\s*!.*$", "", text)
        text = re.sub(r"^[0-9a-f]+ <[^>]+>\s*", "", text)
        out.append(text.strip())
    return out


def normalise_insns(insns: list[str]) -> list[str]:
    """Blank out absolute addresses and register numbers.

    A different compiler picks different scratch registers; that is not a
    semantic difference. Register *classes* are kept (r0, r15, pr stay
    literal because they carry meaning).
    """
    keep = {"r0", "r15", "pr", "sr", "gbr", "mach", "macl", "vbr"}
    out = []
    for i in insns:
        i = re.sub(r"0x[0-9a-fA-F]{4,8}", "ADDR", i)
        # objdump renders a pool target as `18 <_FUN_x+0x18>` or `c <sym>`,
        # i.e. an unprefixed hex offset plus a bracketed address expression.
        i = re.sub(r"\b[0-9a-f]{1,4}\s*<[^>]*>", "ADDR", i)
        i = re.sub(r"(?<=\s)[0-9a-f]{1,4}(?=[,\s]|$)", "ADDR", i)

        def reg(m):
            r = m.group(0)
            return r if r in keep else "rN"

        i = re.sub(r"\br(?:[1-9]|1[0-4])\b", reg, i)
        i = re.sub(r"\s+", " ", i).strip()
        out.append(i)
    return out


def mnemonic_of(insn: str) -> str:
    return insn.split(" ", 1)[0] if insn else ""


def index_sources(paths: list[str]) -> dict[int, tuple[str, str]]:
    """Map annotation address -> (source file, declared state)."""
    out = {}
    files = []
    for p in paths:
        if os.path.isdir(p):
            files += glob.glob(os.path.join(p, "**", "*.c"), recursive=True)
        else:
            files.append(p)
    for f in sorted(set(files)):
        with open(f, encoding="utf-8", errors="replace") as fh:
            text = fh.read()
        for addr, state in ANNOT.findall(text):
            out[int(addr, 16)] = (f, state)
    return out


def text_relocations(obj: str) -> dict[int, str]:
    """Return {offset_in_text: c_symbol_name} for R_SH_DIR32 relocations in .text."""
    proc = subprocess.run([tool("sh-elf-objdump"), "-r", obj],
                          capture_output=True, text=True, env=env())
    relocs: dict[int, str] = {}
    in_text = False
    rel_re = re.compile(r"^([0-9a-fA-F]+)\s+R_SH_DIR32\s+(\S+)$")
    for line in proc.stdout.splitlines():
        if line.startswith("RELOCATION RECORDS FOR ["):
            in_text = line.startswith("RELOCATION RECORDS FOR [.text]:")
            continue
        if not in_text:
            continue
        m = rel_re.match(line.strip())
        if not m:
            continue
        off = int(m.group(1), 16)
        sym = m.group(2)
        if "+" in sym or "-" in sym:
            continue
        if sym.startswith("_"):
            sym = sym[1:]
        relocs[off] = sym
    return relocs


def _reloc_matches_word(p_ours: int, ours_word: bytes, orig_word: bytes,
                        relocs: dict[int, str] | None,
                        sym_addrs: dict[str, int] | None) -> bool:
    """Return True if an unrelocated 0x00000000 slot has a DIR32 relocation
    whose symbol resolves to the retail 32-bit address in ``orig_word``."""
    if not relocs or not sym_addrs or ours_word != b"\x00\x00\x00\x00":
        return False
    sym = relocs.get(p_ours)
    if not sym:
        return False
    expected = int.from_bytes(orig_word, "big")
    if sym_addrs.get(sym) == expected:
        return True
    m = re.match(r"^FUN_(060[0-9a-fA-F]{5})$", sym)
    return bool(m and int(m.group(1), 16) == expected)


def pool_literals_match(code: bytes, off: int, text: bytes,
                        addr: int, base: int, binary: bytes,
                        relocs: dict[int, str] | None = None,
                        sym_addrs: dict[str, int] | None = None) -> bool:
    """Verify that every PC-relative literal load in ``code`` resolves to the
    exact same bytes in ``text`` as it does in ``binary``.

    Without this check, a function whose instructions are byte-identical to
    retail could still point at a different constant in the shared literal
    pool (or an unrelocated 0x00000000 slot). When ``relocs`` and ``sym_addrs``
    are provided, an unrelocated 0x00000000 pool slot with an R_SH_DIR32
    relocation to the exact retail symbol address also counts as matching.
    """
    orig_off = addr - base
    for i in range(0, len(code) - 1, 2):
        word = (code[i] << 8) | code[i + 1]
        op = word & 0xF000
        disp = word & 0x00FF
        if op == 0x9000:  # mov.w @(disp, PC), Rn
            p_ours = off + i + 4 + disp * 2
            p_orig = orig_off + i + 4 + disp * 2
            if (p_ours + 2 > len(text) or p_orig + 2 > len(binary)
                    or text[p_ours:p_ours + 2] != binary[p_orig:p_orig + 2]):
                return False
        elif op == 0xD000:  # mov.l @(disp, PC), Rn
            if ((off + i) & 3) != ((addr + i) & 3):
                return False
            p_ours = ((off + i) & ~3) + 4 + disp * 4
            p_orig = (((addr + i) & ~3) - base) + 4 + disp * 4
            if p_ours + 4 > len(text) or p_orig + 4 > len(binary):
                return False
            w_ours = text[p_ours:p_ours + 4]
            w_orig = binary[p_orig:p_orig + 4]
            if w_ours != w_orig and not _reloc_matches_word(
                    p_ours, w_ours, w_orig, relocs, sym_addrs):
                return False
    return True


def verify_one(src: str, addr: int, name: str, size: int, binary: bytes,
               base: int, outdir: str, state: str = "DECOMPILED",
               frontend: str = "gcc",
               compile_cache: dict | None = None,
               sym_addrs: dict[str, int] | None = None) -> dict:
    cache_key = (os.path.abspath(src), frontend)
    if compile_cache is not None and cache_key in compile_cache:
        ok, obj, err = compile_cache[cache_key]
    else:
        ok, obj, err = compile_file(src, outdir, frontend)
        if compile_cache is not None:
            compile_cache[cache_key] = (ok, obj, err)
    if not ok:
        return {"addr": addr, "name": name, "verdict": "ERROR",
                "reason": "compile error", "detail": err.splitlines()[:6],
                "src": src}
    syms = function_symbols(obj)
    # sh-elf assembles a leading underscore on C symbols (SH ABI), so the
    # object name is _NAME while symbols.txt has NAME.
    key = name if name in syms else "_" + name
    if key not in syms:
        if state == "NON_MATCHING":
            # A documented stub: the file carries the evidence that this
            # address is not a coherent function and deliberately defines
            # nothing. Not an error, and not progress.
            return {"addr": addr, "name": name, "verdict": "STUB",
                    "reason": "documented stub (no body by design)", "src": src}
        return {"addr": addr, "name": name, "verdict": "ERROR",
                "reason": "no %r symbol in the object (have: %s)"
                          % (name, ", ".join(sorted(syms))[:120]),
                "src": src}
    off, csize = syms[key]
    text = section_bytes(obj)
    relocs = text_relocations(obj) if sym_addrs else None
    unsized = (csize == 0)
    if unsized:
        # SHC (as route) and cygnus-2.7-96q3 emit no .size directive, so the
        # assembler records a 0-size NOTYPE symbol. In a multi-function TU
        # stop at the next function symbol (ignoring SHC's local L<n> branch
        # and pool labels); for the last function in .text extend to the end
        # of .text (which includes any trailing literal pool).
        next_offs = [o for sym_n, (o, _) in syms.items()
                     if o > off and not re.match(r"^L\d+$", sym_n)]
        csize = (min(next_offs) - off) if next_offs else (len(text) - off)
    ours = text[off:off + csize]
    orig = binary[addr - base:addr - base + size]

    # The assembler pads .text to a 4-byte boundary with `nop` (0x0009), and
    # a function that ends with `rts`/+2 bytes is padded. That padding is not
    # part of the routine: drop it while we are longer than the original.
    while (len(ours) > len(orig) and len(ours) - len(orig) >= 2
           and ours[-2:] in (b"\x00\x09", b"\x00\x00")):
        ours = ours[:-2]

    # For the last function of an unsized TU (SHC / cygnus), `ours` includes
    # the TU's trailing literal pool. If the function bytes match retail and
    # the trailing pool bytes also match retail (allowing a 2-byte alignment
    # pad right before a 4-byte aligned pool, where gas writes 0x0000 and
    # older Sega libraries sometimes have 0xFFFF), trim `ours` to `orig`.
    if unsized and len(ours) > len(orig) and ours[:len(orig)] == orig:
        tail_ours = ours[len(orig):]
        tail_orig = binary[addr - base + len(orig):addr - base + len(ours)]
        pool_matches = (tail_ours == tail_orig)
        if not pool_matches and len(tail_ours) == len(tail_orig) and (len(tail_ours) & 1) == 0:
            # Allow 2-byte alignment pad differences (gas 0x0000/0x0009 vs
            # retail 0xFFFF) at 2-mod-4 boundaries inside/before the pool, and
            # 4-byte R_SH_DIR32 relocations matching retail symbol addresses.
            ok_pad = True
            j = 0
            while j < len(tail_ours):
                abs_off = off + len(orig) + j
                if ((abs_off & 3) == 0 and j + 4 <= len(tail_ours)
                        and _reloc_matches_word(
                            abs_off, tail_ours[j:j + 4], tail_orig[j:j + 4],
                            relocs, sym_addrs)):
                    j += 4
                    continue
                a2 = tail_ours[j:j + 2]
                b2 = tail_orig[j:j + 2]
                if a2 == b2:
                    j += 2
                    continue
                if ((abs_off & 3) == 2
                        and a2 in (b"\x00\x00", b"\x00\x09")
                        and b2 in (b"\x00\x00", b"\x00\x09", b"\xff\xff")):
                    j += 2
                    continue
                ok_pad = False
                break
            pool_matches = ok_pad
        if pool_matches:
            ours = ours[:len(orig)]

    res = {"addr": addr, "name": name, "src": src,
           "orig_size": size, "our_size": len(ours)}
    if src in _CC1_DEGRADED:
        res["cc1_degraded"] = True

    if (ours == orig
            and pool_literals_match(ours, off, text, addr, base, binary,
                                    relocs=relocs, sym_addrs=sym_addrs)):
        res.update(verdict="MATCHING", identical=len(orig),
                   similarity=1.0, instructions=0)
        if src in _CC1_DEGRADED:
            res["note"] = "cc1 crashed on this source; compiled with "\
                          "-fno-delayed-branch"
        return res

    def trim(seq):
        """Drop trailing nops: GCC pads .text to a 4-byte boundary, and the
        literal pool that follows a function decodes as junk."""
        while seq and seq[-1] in ("nop", ".byte 0x00", ".data"):
            seq.pop()
        return seq

    raw_a = disassemble(orig, addr)
    if frontend == "shc":
        # elfcnv 1.0D writes a *little-endian* ELF container around
        # big-endian SH-2 code (EI_DATA=1, e_machine=0x2A), so objdump
        # decodes every word backwards (`not r6,r3` for `67 63`).
        # Capstone in big-endian mode reads the same bytes correctly.
        raw_b = disassemble(ours, base)
    else:
        raw_b = disassemble_objdump(obj, off, csize) or disassemble(ours, base)
    a = normalise_insns(trim(list(raw_a)))
    b = normalise_insns(trim(list(raw_b)))
    raw_a, raw_b = a, b

    import difflib

    # GCC emits a per-function literal pool *inside* the symbol's extent,
    # so `ours` can be longer than the original even when the code matches.
    # The original is the reference: compare against its instruction count
    # and report anything we emit past the end separately, instead of
    # scoring pool words as extra instructions.
    extra_tail = max(0, len(b) - len(a))
    if extra_tail:
        b = b[:len(a)]
    longest = max(len(a), len(b)) or 1
    # Longest common subsequence, not positional comparison: a different
    # compiler may reorder independent instructions without changing meaning.
    mnem_same = sum(blk.size for blk in
                    difflib.SequenceMatcher(None,
                                            [mnemonic_of(x) for x in a],
                                            [mnemonic_of(x) for x in b],
                                            autojunk=False).get_matching_blocks())
    full_same = sum(blk.size for blk in
                    difflib.SequenceMatcher(None, a, b,
                                            autojunk=False).get_matching_blocks())
    # Half the weight on "same operation", half on "same operation on the
    # same kind of operand".
    sim = 0.5 * (mnem_same / longest) + 0.5 * (full_same / longest)

    if extra_tail:
        res["extra_tail"] = extra_tail
    res.update(instructions=len(a), our_instructions=len(b),
               similarity=round(sim, 3),
               mnemonic_match=round(mnem_same / longest, 3),
               operand_match=round(full_same / longest, 3),
               byte_identical=sum(1 for x, y in zip(orig, ours) if x == y))

    same_ops = mnem_same == longest and full_same == longest
    if len(a) == len(b) and same_ops:
        res["verdict"] = "CLOSE"
        if raw_a != raw_b:
            res["note"] = "identical operations; only register numbering differs"
    elif mnem_same == longest and len(a) == len(b):
        # Same instructions in a different order: same semantics, different
        # scheduling. Report as PARTIAL but flag it.
        res["verdict"] = "PARTIAL"
        res["note"] = "same operations, different order"
    elif sim >= 0.5:
        res["verdict"] = "PARTIAL"
    else:
        res["verdict"] = "DIFFERS"

    diff = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), None)
    if diff is not None:
        res["first_diff"] = {"insn": diff,
                             "original": a[diff] if diff < len(a) else None,
                             "ours": b[diff] if diff < len(b) else None}
    return res


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("paths", nargs="*", help="source files or directories")
    ap.add_argument("--all", action="store_true", help="verify every src/**/*.c")
    ap.add_argument("--bin", default=DEFAULT_BIN)
    ap.add_argument("--symbols", default=os.path.join(ROOT, "config", "symbols.txt"))
    ap.add_argument("--base", default=hex(DEFAULT_BASE))
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--frontend", choices=("gcc", "cygnus", "shc"),
                    default="gcc",
                    help="gcc = modern sh-elf-gcc (default); "
                         "cygnus = original 1996 cc1 (tools/cc1/setup.sh); "
                         "shc = Hitachi SHC under wine (tools/shc/setup.sh)")
    ap.add_argument("--report", default=None,
                    help="write a machine-readable verdict map here "
                         "(consumed by tools/coverage.py)")
    ap.add_argument("--quiet", action="store_true", help="only print failures")
    args = ap.parse_args(argv)

    paths = list(args.paths)
    if args.all or not paths:
        paths = [os.path.join(ROOT, "src")]

    base = int(args.base, 16)
    if not os.path.exists(args.bin):
        print("error: %s not found (extract a disc first)" % args.bin, file=sys.stderr)
        return 2
    with open(args.bin, "rb") as f:
        binary = f.read()

    try:
        tool("sh-elf-gcc")
    except SystemExit as exc:
        print(exc, file=sys.stderr)
        return 2
    if args.frontend == "cygnus" and not cc1_available():
        print("error: the original compiler is not installed. Run "
              "tools/cc1/setup.sh", file=sys.stderr)
        return 2
    if args.frontend == "shc":
        shc_exe = os.path.join(ROOT, "tools", "shc", "bin", "shc.exe")
        if not os.path.exists(shc_exe):
            print("error: SHC is not installed. Run tools/shc/setup.sh",
                  file=sys.stderr,)
            return 2
        if not (shutil.which("wine") or shutil.which("wine32")):
            print("error: no wine on this host; SHC ships as a 32-bit "
                  "Windows PE (see docs/TOOLCHAIN.md)", file=sys.stderr)
            return 2

    symbols = load_symbols(args.symbols)
    sym_addrs = {name: addr for addr, (name, _) in symbols.items()}
    index = index_sources(paths)
    if not index:
        print("no @func annotations found in the given paths", file=sys.stderr)
        return 2

    results = []
    compile_cache: dict = {}
    with tempfile.TemporaryDirectory() as outdir:
        for addr, (src, state) in sorted(index.items()):
            if addr not in symbols:
                results.append({"addr": addr, "name": "?", "src": src,
                                "verdict": "ERROR",
                                "reason": "address not in symbols.txt"})
                continue
            name, size = symbols[addr]
            results.append(verify_one(src, addr, name, size, binary, base,
                                      outdir, state, args.frontend,
                                      compile_cache=compile_cache,
                                      sym_addrs=sym_addrs))

    counts = {}
    for r in results:
        counts[r["verdict"]] = counts.get(r["verdict"], 0) + 1

    if args.report:
        report = {
            "binary": os.path.abspath(args.bin),
            "checked": len(results),
            "counts": counts,
            "verdicts": {("0x%08X" % r["addr"]): r["verdict"] for r in results},
        }
        os.makedirs(os.path.dirname(os.path.abspath(args.report)), exist_ok=True)
        with open(args.report, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
            f.write("\n")

    if args.json:
        print(json.dumps({"counts": counts, "results": results}, indent=2))
    else:
        for r in results:
            if args.quiet and r["verdict"] in ("MATCHING", "CLOSE", "PARTIAL"):
                continue
            line = "%-8s 0x%08X %-22s %-9s" % (
                r["verdict"], r["addr"], r["name"], r["src"].replace(ROOT + "/", ""))
            extra = ""
            if r["verdict"] == "MATCHING":
                extra = "%d bytes" % r["identical"]
            elif "similarity" in r:
                extra = "%.0f%% (mnem %.0f%%, operands %.0f%%) of %d insns" % (
                    100 * r["similarity"], 100 * r.get("mnemonic_match", 0),
                    100 * r.get("operand_match", 0), r["instructions"])
            elif r.get("reason"):
                extra = r["reason"]
            print(line + " " + extra)
            if r.get("detail"):
                for d in r["detail"]:
                    print("        " + d)
            if r.get("cc1_degraded"):
                print("        note: cc1 crashed on this source; compiled "
                      "with -fno-delayed-branch (delay slots not filled)")
            fd = r.get("first_diff")
            if fd and fd.get("original"):
                print("        first diff #%d: original %-24r ours %r"
                      % (fd["insn"], fd["original"], fd["ours"]))
        print()
        print("summary: " + ", ".join("%s=%d" % (k, v)
                                      for k, v in sorted(counts.items())))
        total = sum(counts.values())
        if total:
            print("byte-identical: %d/%d (%.1f%%) · needs review (DIFFERS): %d"
                  % (counts.get("MATCHING", 0), total,
                     100.0 * counts.get("MATCHING", 0) / total,
                     counts.get("DIFFERS", 0)))
            print("note: only MATCHING proves equivalence; the other verdicts "
                  "are review aids.")

    return 0 if counts.get("ERROR", 0) == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
