#!/usr/bin/env python3
"""Calibrate the compiler fingerprint against compilers we can actually run.

Compiles a corpus of the project's own C files with each available SH-2
compiler and measures the same code-shape signals ``tools/fingerprint.py``
extracts from the retail binary. The result is an empirical baseline instead
of an anecdote: if the retail binary looks like the corpus built by compiler
X, it was probably built by X.

Usage
  tools/calibrate.py                    # corpus shape per compiler
  tools/calibrate.py --matrix           # whole-tree matrix vs the ROM
  tools/calibrate.py --compilers gcc    # one of: gcc, cygnus, shc
  tools/calibrate.py --json

``--matrix`` answers the question that decides the project: for each
compiler (and each real SHC flag combination), how many of the decompiled
functions become byte-identical, what register does it load literals into,
and what share of `rts` slots does it fill. The retail binary's own numbers
are printed alongside as the target.
"""

from __future__ import annotations

import argparse
import collections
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
sys.path.insert(0, HERE)

import fingerprint  # noqa: E402
import verify_func as V  # noqa: E402

BASE = 0x06004000

# A corpus wide enough to show register allocation and scheduling habits:
# stores, loads, loops, calls and branches.
CORPUS = """
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
typedef signed char s8; typedef signed short s16; typedef signed long s32;

extern void callee(u32);
extern u32  getter(void);
extern u8   table[];

void c_store_zero(u32 *p) { *p = 0; }
void c_store_byte(u8 *p, u8 v) { p[3] = v; }
u32  c_load(u32 *p) { return *p; }
void c_clear_global(void) { *(u8 *)0x06083F69 = 0; }
u32  c_add(u32 a, u32 b) { return a + b; }
u32  c_mul(u32 a, u32 b) { return a * b; }
u32  c_shift(s32 a) { return a << 4; }
s32  c_sign(s8 v) { return v; }
void c_call(u32 a) { callee(a); }
u32  c_index(u32 i) { return table[i]; }
u32  c_index4(u32 i) { return ((u32 *)table)[i]; }
int  c_cmp(u32 a, u32 b) { return a == b; }
int  c_lt(u32 a, u32 b) { return a < b; }
u32  c_loop(u32 n) { u32 s = 0; while (n--) s += n; return s; }
void c_copy(u32 *d, u32 *s, u32 n) { while (n--) *d++ = *s++; }
u32  c_nested(u32 a, u32 b) { if (a) { if (b) return 1; return 2; } return 3; }
void c_two_calls(u32 a) { callee(a); callee(a + 1); }
u32  c_struct(u32 *p) { return *p + p[1]; }
void c_byte_loop(u8 *p, u32 n) { while (n--) *p++ = 0; }
u32  c_call_ret(void) { return getter() + 1; }
"""


SHC_MATRIX = [
    # cc.py supplies -cpu=sh2 -endian=big itself; these are the real knobs.
    ("shc -O1 -speed", ["-optimize=1", "-speed"]),
    ("shc -O1 -size",  ["-optimize=1", "-size"]),
    ("shc -O0",        ["-optimize=0"]),
]


def build(compiler: str, outdir: str) -> str:
    """Compile CORPUS with ``compiler`` and return the object path."""
    src = os.path.join(outdir, "corpus.c")
    with open(src, "w") as f:
        f.write(CORPUS)
    flags = SHC_MATRIX[0][1] if compiler == "shc" else []
    ok, obj, err = compile_with(compiler, flags, src, outdir)
    if not ok:
        raise SystemExit("%s failed:\n%s" % (compiler, err))
    return obj


import re as _re

# Labels that are not functions: SHC names its literal-pool slots `L<n>`, and
# GNU as keeps them as local symbols. Bounding a size-0 function at the next
# symbol would cut it off at its own pool, understating every SHC function
# (this cost 5 byte-identical results before it was noticed).
POOL_LABEL = _re.compile(r"^_?L\d+$")


def _is_function_name(name: str) -> bool:
    return not POOL_LABEL.match(name)


def analyse_object(obj: str) -> dict:
    """Run the fingerprint metrics over one object file."""
    text = V.section_bytes(obj)
    symbols = V.function_symbols(obj)
    bounds = sorted(o for n, (o, _s) in symbols.items() if _is_function_name(n))
    funcs = []
    for name, (off, size) in symbols.items():
        if not _is_function_name(name):
            continue
        if size == 0:
            # cygnus/SHC objects carry no .size; bound by the next function
            nxt = min((o for o in bounds if o > off), default=len(text))
            size = nxt - off
        funcs.append((BASE + off, name, size))
    return fingerprint.analyse(text, funcs, len(funcs))


def shc_available() -> bool:
    """True when SHC and the runtime that executes its 32-bit PE are present."""
    cc = os.path.join(ROOT, "tools", "shc", "cc.py")
    exe = os.path.join(ROOT, "tools", "shc", "bin", "shc.exe")
    if not (os.path.exists(cc) and os.path.exists(exe)):
        return False
    for runner in ("wine", "wine32"):
        if shutil.which(runner):
            return True
    return False


def compile_with(compiler: str, flags: list[str], src: str,
                 outdir: str) -> tuple[bool, str, str]:
    """Compile one file with a named compiler/flag set into an object."""
    if compiler == "shc":
        # cc.py preprocesses, runs shc.exe and converts SYSROF -> ELF; the
        # object it returns already holds SHC's own assembled bytes.
        shc = os.path.join(ROOT, "tools", "shc", "cc.py")
        obj = os.path.join(outdir, os.path.basename(src) + ".o")
        # --route as: SHC emits assembly, sh-elf-as assembles it. That route
        # covers every file SHC accepts, where elfcnv.exe covers only the 226
        # whose objects carry no relocation.
        route = os.environ.get("SHC_ROUTE", "as")
        proc = subprocess.run([sys.executable, shc, *flags, "--route", route,
                               src, "-o", obj],
                              capture_output=True, text=True)
        if proc.returncode != 0 or not os.path.exists(obj):
            return False, "", (proc.stderr or proc.stdout or "").strip()
        return True, obj, (proc.stderr or "").strip()
    return V.compile_file(src, outdir, compiler)


def _capstone():
    from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2
    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    return md


POOL_DISP = re.compile(r"@\(0x[0-9a-f]+,pc\)")


def _insn_stream(data: bytes) -> list[str]:
    """Instruction text with PC-relative literal displacements masked.

    SHC shares one literal pool per translation unit, so the same function
    compiled on its own carries a different ``mov.l @(disp,pc)``
    displacement than it does inside the retail build (measured: the pool
    word for 0x06006036 sits 0xA0 bytes ahead in the ROM, 4 bytes ahead when
    the function is compiled alone). Masking the displacement separates
    "the code is different" from "the pool is elsewhere in the unit".
    """
    return [POOL_DISP.sub("@(pc)", (i.mnemonic + " " + i.op_str).strip())
            for i in _capstone().disasm(data, 0)]


def matrix(binary: bytes, symbols: dict, srcs: list[str],
           entries: list[tuple[str, str, list[str]]]) -> list[dict]:
    """Compile the whole tree with each entry and measure against the ROM."""
    out = []
    for label, compiler, flags in entries:
        row = {"label": label, "compiler": compiler, "functions": 0,
               "identical": 0, "identical_bytes": 0, "code_same": 0,
               "errors": 0,
               "pool_load_dst": {}, "rts_fill": 0.0, "rts_total": 0}
        if compiler == "shc" and not shc_available():
            row["skipped"] = "SHC runtime unavailable (see docs/TOOLCHAIN.md)"
            out.append(row)
            continue
        stats = collections.Counter()
        rts_total = rts_filled = 0
        with tempfile.TemporaryDirectory() as tmp:
            for src in srcs:
                ok, obj, err = compile_with(compiler, flags, src, tmp)
                if not ok:
                    row["errors"] += 1
                    continue
                text = V.section_bytes(obj)
                syms = V.function_symbols(obj)
                offs = sorted(o for n, (o, _s) in syms.items()
                              if _is_function_name(n))
                for name, (off, size) in syms.items():
                    if not _is_function_name(name):
                        continue
                    if size == 0:
                        nxt = next((o for o in offs if o > off), len(text))
                        size = nxt - off
                    our = text[off:off + size]
                    addr = None
                    for a, (n, _sz) in symbols.items():
                        if n == name.lstrip("_"):
                            addr = a
                            break
                    if addr is None:
                        continue
                    row["functions"] += 1
                    orig = binary[addr - BASE:addr - BASE + symbols[addr][1]]
                    while (len(our) > len(orig) and len(our) - len(orig) >= 2
                           and our[-2:] in (b"\x00\x09", b"\x00\x00")):
                        our = our[:-2]
                    if our == orig:
                        row["identical"] += 1
                        row["identical_bytes"] += len(orig)
                    orig_insns = _insn_stream(orig)
                    if _insn_stream(our)[:len(orig_insns)] == orig_insns:
                        row["code_same"] += 1
                    # register + delay-slot habits of the produced code
                    md = _capstone()
                    insns = list(md.disasm(our, 0))
                    for i, ins in enumerate(insns):
                        if ins.mnemonic == "mov.l":
                            lhs = ins.op_str.split(",")[0]
                            if lhs.startswith("0x"):
                                dst = ins.op_str.rsplit(",", 1)[-1].strip()
                                stats[dst] += 1
                        if ins.mnemonic == "rts":
                            rts_total += 1
                            if i + 1 < len(insns) and insns[i + 1].mnemonic != "nop":
                                rts_filled += 1
        total_dst = sum(stats.values())
        row["pool_load_dst"] = {
            r: round(100.0 * n / total_dst, 1)
            for r, n in sorted(stats.items(), key=lambda kv: -kv[1])[:4]
        } if total_dst else {}
        row["rts_total"] = rts_total
        row["rts_fill"] = round(100.0 * rts_filled / rts_total, 1) if rts_total else 0.0
        out.append(row)
        print("  %-16s %3d/%3d identical (%3d same code), pool->%s, "
              "rts fill %.0f%%"
              % (label, row["identical"], row["functions"],
                 row["code_same"], row["pool_load_dst"], row["rts_fill"]),
              flush=True)
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--compilers", default="gcc,cygnus")
    ap.add_argument("--matrix", action="store_true",
                    help="run the whole src/ tree through every compiler and "
                         "measure byte-identical functions against the ROM")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    if args.matrix:
        return run_matrix(args)

    wanted = [c.strip() for c in args.compilers.split(",") if c.strip()]
    results = {}
    with tempfile.TemporaryDirectory() as tmp:
        for compiler in wanted:
            if compiler == "cygnus" and not V.cc1_available():
                print("skip cygnus: tools/cc1/setup.sh not run", file=sys.stderr)
                continue
            print("building corpus with %s ..." % compiler, flush=True)
            obj = build(compiler, tmp)
            stats = analyse_object(obj)
            kind, reasons = fingerprint.verdict(stats)
            stats["verdict"] = kind
            stats["reasons"] = reasons
            results[compiler] = stats

    if args.json:
        print(json.dumps(results, indent=2))
        return 0

    print()
    print("%-8s %-22s %-8s %-9s %-8s %s" % (
        "compiler", "first scratch", "rts fill", "shared", "framep", "verdict"))
    for name, s in results.items():
        fs = s["first_scratch"]
        tot = max(1, sum(fs.values()))
        top = ", ".join("%s %d%%" % (r, round(100 * n / tot))
                        for r, n in sorted(fs.items(), key=lambda kv: -kv[1])[:2])
        print("%-8s %-22s %-8.0f%% %-9.0f%% %-8d %s" % (
            name, top, s["delay_slot_fill_pct"], s["shared_pool_pct"],
            s["framepointer_prologues"], s["verdict"]))
    return 0


def run_matrix(args) -> int:
    bin_path = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")
    sym_path = os.path.join(ROOT, "config", "symbols.txt")
    if not os.path.exists(bin_path):
        print("error: %s missing (extract the disc first)" % bin_path,
              file=sys.stderr)
        return 2
    with open(bin_path, "rb") as f:
        binary = f.read()
    symbols = V.load_symbols(sym_path)
    srcs = sorted(glob.glob(os.path.join(ROOT, "src", "**", "*.c"),
                            recursive=True))
    print("%d source files, %d symbols in the table" % (len(srcs), len(symbols)))

    entries = [("gcc-13", "gcc", []), ("cygnus-2.7-96q3", "cygnus", [])]
    entries += [("shc", "shc", flags) for _, flags in SHC_MATRIX]
    rows = matrix(binary, symbols, srcs,
                  [(label, comp, flags) for label, comp, flags in entries])

    # The retail binary's own numbers, the target to match.
    funcs = [(a, s) for a, (n, s) in sorted(symbols.items())][:600]
    retail = fingerprint.analyse(binary, [(a, "", s) for a, s in funcs],
                                 len(funcs))
    print()
    print("%-18s %-11s %-7s %-9s %s" % ("compiler", "identical", "samecode",
                                        "rts fill", "pool loads"))
    for r in rows:
        if r.get("skipped"):
            print("%-18s %s" % (r["label"], r["skipped"]))
            continue
        print("%-18s %3d/%-6d %3d %8.0f%%  %s"
              % (r["label"], r["identical"], r["functions"], r["code_same"],
                 r["rts_fill"], r["pool_load_dst"]))
    print("%-18s %-14s %-10.0f%% %s" % ("RETAIL BINARY", "-",
                                        retail["delay_slot_fill_pct"],
                                        retail["pool_load_dst_pct"]))
    if args.json:
        print(json.dumps({"matrix": rows, "retail": retail}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
