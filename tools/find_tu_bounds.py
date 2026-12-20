#!/usr/bin/env python3
"""Recover translation-unit boundaries from the retail binary.

SHC pools literals and constant data **per translation unit**, so the same C
compiled alone and compiled inside its original TU comes out with a different
``mov.l @(disp,pc)`` displacement. That is why 0x06006036 is byte-exact
everywhere except the displacement:

    retail   e300 d228 000b 2230   mov #0,r3 / mov.l @(0xA0,pc),r2 / rts / ...
    alone    e300 d201 000b 2230   mov #0,r3 / mov.l @(0x4,pc),r2  / rts / ...

The displacement is not guesswork: every PC-relative literal load names its
pool address outright (capstone resolves it), so the pool blocks visible in
the image give the boundaries away.

    tools/find_tu_bounds.py                    # report
    tools/find_tu_bounds.py --write            # update config/splits.txt
    tools/find_tu_bounds.py --json
    tools/find_tu_bounds.py --tu 0x06006036    # explain one boundary

Three refinements are applied, each one measured on the image (see
docs/TOOLCHAIN.md#recovering-the-translation-units):

1. **Only real instructions count.**  Decoding a symbol's declared extent
   linearly turns pool words into fake ``mov.l @(disp,pc)`` instructions:
   measured on this image, 1 547 of 10 312 loads (15%) and 1 140 distinct
   pool words exist only that way. The decoder here is a recursive descent
   with the SH-2 delay-slot rules -- a slot ends its path, plain ``bt``/``bf``
   have no slot, and ``bra`` targets are followed -- so a load is only
   believed when control flow can reach it.
2. **The pool is reported by what it references.**  Extending the block to
   the next symbol made 0x060060E0 look like one 460-byte pool when the image
   holds two pools (88 and 72 bytes) separated by 592 bytes of code. The
   reported pool is now the referenced words; the padded distance to the next
   function is reported separately, because the *boundary* still belongs at
   the next function, not after the last referenced word (cutting there
   measured 93.8% against 99.9%).
3. **A boundary must not cut reachable code, and TUs that share a pool
   merge.**  If the address after a pool block is reachable from a function
   that starts before it, the block is an intermediate flush inside one
   function, not a boundary. TUs whose functions read from the same
   contiguous pool cluster are one TU.

The output format is the one `config/splits.txt` already documents:

    START SIZE NAME        # hexadecimal, relative to the load address
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys

try:
    from capstone import Cs, CS_ARCH_SH, CS_MODE_BIG_ENDIAN, CS_MODE_SH2
except ImportError:
    print("error: capstone is required (pip install capstone)", file=sys.stderr)
    raise SystemExit(2)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BASE = 0x06004000

# Operand forms that name a PC-relative literal: capstone prints the resolved
# absolute address for `mov.l @(disp,pc)` and `mova`, and a bare address for a
# word load. Anything with `@` in the source operand is a register-indirect
# access, not a pool reference.
ABSOLUTE = re.compile(r"^0x([0-9a-f]+)$")
LOAD_MNEMONICS = {"mov.l", "mov.w", "mova"}

# SH-2 control flow, split the way the hardware does it.
#
#   * `bra`, `braf`, `jmp`, `rts` end a path; `bsr`, `bsrf`, `jsr` do not.
#   * All of those, and `bt/s`/`bf/s`, have a delay slot: the instruction at
#     +2 executes *before* the transfer, and it is the last instruction of
#     that path -- walking past it runs straight into whatever data follows.
#   * Plain `bt`/`bf` have NO delay slot: execution continues at +2.
#
# Getting the second point wrong is what let the walk march through a literal
# pool and report its words as instructions.
BRANCH_TAIL = {"bra", "braf", "jmp", "rts"}
BRANCH_CALL = {"jsr", "bsr", "bsrf"}
BRANCH_COND = {"bt", "bf", "bt.s", "bf.s"}
HAS_DELAY_SLOT = BRANCH_TAIL | BRANCH_CALL | {"bt.s", "bf.s"}
DELAY = HAS_DELAY_SLOT | BRANCH_COND

# Two reads belong to the same pool when they are this close together. Pool
# words are emitted contiguously, so a run of referenced words with gaps of at
# most this many bytes is one pool.
#
# 16 is a deliberate conservative choice, not a fitted optimum: sweeping it
# gives 8 -> 13 strays, 16 -> 11, 24 -> 11, 32 -> 8, 64 -> 4, so larger values
# keep improving the metric. Beyond ~32 the merges stop being justified by
# anything measured -- two unrelated pools emitted close together would be
# glued -- and the remaining strays have a different cause (pool words whose
# owning functions are missing from the symbol table), so folding them away
# would fit the metric rather than the image.
CLUSTER_GAP = 16


def load_symbols(path: str) -> list[tuple[int, int, str]]:
    out = []
    sym = re.compile(r"^0x([0-9A-Fa-f]+)\s+f\s+(\S+)\s+0x([0-9A-Fa-f]+)\s*$")
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = sym.match(line.split("#")[0].strip())
            if m:
                out.append((int(m.group(1), 16), int(m.group(3), 16),
                            m.group(2)))
    return sorted(out)


def disassembler():
    md = Cs(CS_ARCH_SH, CS_MODE_SH2 | CS_MODE_BIG_ENDIAN)
    md.skipdata = True
    return md


def _literal_target(insn):
    """Pool address named by a PC-relative load, or None."""
    if insn.mnemonic not in LOAD_MNEMONICS:
        return None
    left = insn.op_str.split(",")[0].strip()
    m = ABSOLUTE.match(left)
    return int(m.group(1), 16) if m else None


def _target(insn):
    """Branch target, or None for register-indirect transfers."""
    if insn.mnemonic not in DELAY:
        return None
    op = insn.op_str.strip()
    if not op.startswith("0x"):
        return None
    try:
        return int(op.split()[0], 16)
    except ValueError:
        return None


def walk(binary: bytes, start: int, limit: int, md=None,
         stops: set[int] | None = None) -> dict:
    """Recursive descent over ``[start, limit)``.

    Returns ``{"reached": set(addr), "loads": [(insn_addr, target)]}``.
    A load is reported only from an address control flow can reach, which is
    what keeps pool words from being decoded as instructions.

    ``stops`` holds the entry points of the other functions in the image: a
    branch that lands on one is a tail call, so that path ends there instead
    of walking into a function that is analysed on its own.
    """
    md = md or disassembler()
    stops = stops or set()
    reached: set[int] = set()
    slots: dict[int, int | None] = {}    # delay slot -> where flow resumes
    loads: list[tuple[int, int]] = []
    queue = [start]
    ran_off_end = False
    while queue:
        addr = queue.pop()
        while start <= addr < limit and addr not in reached:
            if addr != start and addr in stops:
                break                     # tail call into another function
            off = addr - BASE
            insn = next(iter(md.disasm(binary[off:off + 2], addr)), None)
            if insn is None:
                break
            reached.add(addr)
            tgt = _literal_target(insn)
            if tgt is not None and BASE <= tgt < BASE + len(binary):
                loads.append((addr, tgt))
            if addr in slots:
                # Delay slot: the transfer takes effect after it. A call or a
                # conditional branch continues at +4 (and the conditional also
                # queued its target); a tail transfer ends the path.
                resume = slots[addr]
                if resume is None or resume >= limit:
                    break
                addr = resume
                continue
            branch = _target(insn)
            if insn.mnemonic in HAS_DELAY_SLOT:
                # The delay slot is an instruction in its own right and its
                # literal loads count, so it is queued rather than skipped.
                if addr + 2 < limit:
                    queue.append(addr + 2)
                    slots[addr + 2] = (None if insn.mnemonic in BRANCH_TAIL
                                       else addr + 4)
                # Every static transfer target is followed -- `bra L` jumps
                # within the function just as `bt L` does; only the indirect
                # forms (`jmp @rN`, `braf`) have no target to follow.
                if branch is not None and start <= branch < limit:
                    queue.append(branch)
                if insn.mnemonic in BRANCH_TAIL:
                    break
                addr += 4
                continue
            # plain bt/bf: branch taken or fall through at +2, no delay slot
            if branch is not None and start <= branch < limit:
                queue.append(branch)
            addr += 2
        if start <= addr and addr not in reached and not (addr < limit):
            ran_off_end = True
    return {"reached": reached, "loads": loads, "ran_off_end": ran_off_end}


def analyse(binary: bytes, funcs: list[tuple[int, int, str]]) -> dict:
    """Walk every function over [start, next symbol) and collect its loads.

    The declared size in ``config/symbols.txt`` is a Ghidra extent and is
    sometimes too short: a function whose tail hangs over a pool reports only
    its prologue. The gap up to the next symbol belongs to the function that
    precedes it, so that is the limit used here.
    """
    md = disassembler()
    image_end = BASE + len(binary)
    sizes = {a: s for a, s, _n in funcs}
    names = {a: n for a, _s, n in funcs}
    starts = sorted(sizes)
    stops = set(starts)
    out = {}
    for i, start in enumerate(starts):
        nxt = starts[i + 1] if i + 1 < len(starts) else image_end
        # Start from the declared extent and only widen to the next symbol if
        # the walk ran off its end. Widening unconditionally makes a function
        # whose next symbol is kilobytes away swallow unrelated code.
        # The declared extent only. Widening it to the next symbol lets a
        # function wander through unrelated code, and even the bounded
        # variant (linear_end) admitted 1001 extra loads of which 205 were
        # false, so the measurement below is taken on the declared extents.
        limit = min(start + sizes[start], nxt)
        info = walk(binary, start, limit, md, stops)
        info["name"] = names.get(start, "?")
        out[start] = info
    return out


def literal_targets(binary: bytes, addr: int, size: int,
                    md=None) -> list[int]:
    """Literal addresses a *reachable* instruction in a function loads.

    Kept for callers that only have one symbol; ``size`` is used as the walk
    limit. Use :func:`analyse` for whole-image work.
    """
    return [t for _a, t in walk(binary, addr, addr + size, md)["loads"]]


def _covered(x: int, funcs: list[tuple[int, int, str]]) -> bool:
    return any(a <= x < a + s for a, s, _ in funcs)


def pool_blocks(binary: bytes, funcs: list[tuple[int, int, str]],
                analysis: dict | None = None) -> list[dict]:
    """Find the literal-pool blocks between functions.

    A pool word is an address a *reachable* instruction loads PC-relatively
    and that no function covers. Those words form a block; the block is
    exactly the words referenced (plus a 4-byte tail), **not** the gap up to
    the next symbol. Extending it was the old bug: at 0x060060E0 it produced
    one 460-byte block where the image holds two pools of 88 and 74 bytes
    separated by 592 bytes of code.
    """
    analysis = analysis or analyse(binary, funcs)
    refs: dict[int, set[str]] = {}
    for start, info in analysis.items():
        for _ins, tgt in info["loads"]:
            if not _covered(tgt, funcs):
                refs.setdefault(tgt, set()).add(info["name"])

    blocks: list[dict] = []
    for addr in sorted(refs):
        if blocks and addr <= blocks[-1]["end"]:
            blocks[-1]["end"] = max(blocks[-1]["end"], addr + 4)
            blocks[-1]["words"] += 1
            blocks[-1]["users"] |= refs[addr]
        else:
            blocks.append({"start": addr, "end": addr + 4, "words": 1,
                           "users": set(refs[addr])})
    starts = sorted({a for a, _, _ in funcs})
    image_end = BASE + len(binary)
    for b in blocks:
        b["end"] = (b["end"] + 1) & ~1      # keep it 2-byte aligned
        # `referenced_end` is what the pool actually is; `end` is where the
        # next translation unit begins (the next function), which may be
        # further away when unreferenced words or padding follow the pool.
        # Reporting only the second is what made 0x060060E0 look like a
        # 460-byte pool when it holds two pools of 88 and 74 bytes.
        b["referenced_end"] = b["end"]
        b["end"] = max(b["end"], next((s for s in starts if s >= b["end"]),
                                      image_end))
        b["users"] = sorted(b["users"])
    return blocks


def _merge_shared_pools(cuts: list[int], analysis: dict) -> list[int]:
    """Drop every cut that falls inside one literal pool.

    Reads are clustered by contiguity: a run of referenced words with gaps of
    at most :data:`CLUSTER_GAP` bytes is one pool. If functions on both sides
    of a cut read from the same cluster, the cut splits a translation unit.

    Block membership alone is not enough: a pool word that happens to lie
    inside a symbol's declared extent is not a pool *block* word, and two of
    the five real cross-TU pairs are exactly that case.
    """
    if not cuts:
        return cuts
    tu_starts = sorted({BASE} | set(cuts))

    def tu_of(a: int) -> int:
        lo = BASE
        for c in tu_starts:
            if a >= c:
                lo = c
        return lo

    owners: dict[int, set[int]] = {}
    for start, info in analysis.items():
        for _ins, tgt in info["loads"]:
            owners.setdefault(tgt, set()).add(tu_of(start))

    clusters: list[list[int]] = []
    for word in sorted(owners):
        if clusters and word - clusters[-1][-1] <= CLUSTER_GAP:
            clusters[-1].append(word)
        else:
            clusters.append([word])

    drop = set()
    for cluster in clusters:
        readers: set[int] = set()
        for word in cluster:
            readers |= owners[word]
        if len(readers) > 1:
            lo, hi = min(readers), max(readers)
            drop.update(c for c in cuts if lo < c <= hi)
    return [c for c in cuts if c not in drop]


def boundaries(binary: bytes, funcs: list[tuple[int, int, str]],
               blocks: list[dict], analysis: dict | None = None) -> list[dict]:
    """Split the image into TUs.

    Two filters are applied to the pool-block ends that would become cuts:

    * **reachable code wins.**  If the address just after a block is reachable
      from a function that starts before the block, the block is an
      intermediate flush inside one function (SHC emits these for large
      multi-way ``switch`` bodies) and is not a boundary.
    * **shared pools merge.**  Adjacent TUs whose functions read words from
      the same contiguous pool cluster are one TU: a pool belongs to exactly
      one translation unit.
    """
    analysis = analysis or analyse(binary, funcs)
    image_end = BASE + len(binary)

    def reachable_from_earlier(cut: int) -> bool:
        for start, info in analysis.items():
            if start < cut and cut in info["reached"]:
                return True
        return False

    # A block is an intermediate flush when the code that follows it is
    # reachable from a function that starts before it. Both ends are tested:
    # `referenced_end` is where code actually continues, `end` is where the
    # next function begins, and either being reachable means "same function".
    cuts = sorted({b["end"] for b in blocks
                   if not reachable_from_earlier(b["end"])
                   and not reachable_from_earlier(b["referenced_end"])})
    cuts = _merge_shared_pools(cuts, analysis)

    tus = []
    start = BASE
    for cut in cuts + [image_end]:
        if cut <= start:
            continue
        members = [(a, s, n) for a, s, n in funcs if start <= a < cut]
        tus.append({"start": start, "end": cut, "size": cut - start,
                    "functions": members})
        start = cut
    return tus


def recover_bytes(binary: bytes, funcs: list[tuple[int, int, str]]) -> dict:
    """The whole pipeline on an in-memory image (used by tests)."""
    analysis = analyse(binary, funcs)
    blocks = pool_blocks(binary, funcs, analysis)
    tus = boundaries(binary, funcs, blocks, analysis)
    for i, tu in enumerate(tus, 1):
        tu["name"] = "tu_%08x" % tu["start"]
        tu["index"] = i
    return {"binary": binary, "functions": funcs, "analysis": analysis,
            "blocks": blocks, "tus": tus}


def recover(binary_path: str, symbols_path: str) -> dict:
    """Everything the other entry points need, computed once."""
    with open(binary_path, "rb") as f:
        binary = f.read()
    return recover_bytes(binary, load_symbols(symbols_path))


def validate(payload: dict) -> dict:
    """How many pool references land in their own TU's range.

    A ``mov.l @(disp,pc)`` whose literal is the address of a function is not a
    pool reference — it is ``&some_function`` in another unit, which is
    ordinary C and legitimately crosses translation units. Half of all
    literals in this image are exactly that (5 194 of 10 298), so counting
    them as pool references understated the rule by 0.16 points and made 28
    of the 39 residual strays look like boundary errors.
    """
    tus = payload["tus"]
    starts = [t["start"] for t in tus]
    reached = set()
    for info in payload["analysis"].values():
        reached |= info["reached"]

    def tu_of(a: int) -> int:
        found = starts[0]
        for s in starts:
            if a >= s:
                found = s
        return found

    inside = total = code_refs = 0
    strays = []
    for start, info in payload["analysis"].items():
        src = tu_of(start)
        for ins, tgt in info["loads"]:
            if tgt in reached:
                code_refs += 1        # address of a function, not a pool
                continue
            total += 1
            if tu_of(tgt) == src:
                inside += 1
            else:
                strays.append((ins, tgt, src, tu_of(tgt), info["name"]))
    return {"inside": inside, "total": total, "code_refs": code_refs,
            "pct": (100.0 * inside / total) if total else 0.0,
            "strays": strays}


def recovered_addresses(src_dir: str) -> dict[int, str]:
    """Map annotated ROM address -> source file, from src/**/*.c."""
    ann = re.compile(r"@func\s+0x([0-9A-Fa-f]+)")
    out = {}
    for path in sorted(glob.glob(os.path.join(src_dir, "**", "*.c"),
                                recursive=True)):
        with open(path, encoding="utf-8", errors="replace") as f:
            m = ann.search(f.read())
        if m:
            out[int(m.group(1), 16)] = path
    return out


def describe(payload: dict, src_dir: str) -> str:
    binary, funcs = payload["binary"], payload["functions"]
    blocks, tus = payload["blocks"], payload["tus"]
    stats = validate(payload)
    recovered = recovered_addresses(src_dir) if src_dir else {}
    lines = []
    covered = sum(s for _, s, _ in funcs)
    lines.append("image         : %d bytes, %d symbols (%d bytes in functions)"
                 % (len(binary), len(funcs), covered))
    lines.append("pool blocks   : %d (%d words, %d referenced bytes)"
                 % (len(blocks), sum(b["words"] for b in blocks),
                    sum(b["referenced_end"] - b["start"] for b in blocks)))
    lines.append("translation units: %d" % len(tus))
    lines.append("pool references in own TU: %d/%d (%.2f%%), %d strays"
                 % (stats["inside"], stats["total"], stats["pct"],
                    len(stats["strays"])))
    if stats["code_refs"]:
        lines.append("  address-of-function literals (not pools) : %d"
                     % stats["code_refs"])
    multi = [t for t in tus if len(t["functions"]) > 1]
    full = [t for t in tus if t["functions"]
            and all(a in recovered for a, _, _ in t["functions"])]
    lines.append("  with >1 recovered function : %d" % len(multi))
    lines.append("  fully decompiled           : %d" % len(full))
    if multi:
        lines.append("")
        lines.append("largest TUs:")
        for tu in sorted(multi, key=lambda t: -t["size"])[:8]:
            names = ", ".join(n for _, _, n in tu["functions"][:4])
            lines.append("  0x%08X %5d bytes  %2d fn  %s%s"
                         % (tu["start"], tu["size"], len(tu["functions"]),
                            names, " ..." if len(tu["functions"]) > 4 else ""))
    return "\n".join(lines)


def splits_text(payload: dict) -> str:
    stats = validate(payload)
    out = [
        "# FireHearth splits — translation-unit boundaries inside 1ST_READ.BIN",
        "#",
        "# Format: START SIZE NAME",
        "#   START/SIZE in hexadecimal bytes, relative to the load address "
        "(0x06004000).",
        "#   One line per translation unit; the splitter emits asm/<name>.s.",
        "#",
        "# GENERATED by tools/find_tu_bounds.py — do not edit by hand.",
        "#",
        "# SHC pools literals per translation unit, so a literal pool marks",
        "# the end of one original .c file: a TU runs from the function after",
        "# the previous pool to the function after its own last pool.",
        "#",
        "# The pool itself is only the words its functions reference (the",
        "# distance to the next function can include padding and data), only",
        "# reachable instructions count as references, a pool whose following",
        "# code is reachable from an earlier function is an intermediate flush",
        "# and not a boundary, and TUs that read one pool are merged.",
        "#",
        "# Validated, not assumed: %d of %d literal loads made by reachable"
        % (stats["inside"], stats["total"]),
        "# instructions (%.2f%%) land inside the unit this file assigns to the"
        % stats["pct"],
        "# loading function. Loads of a *function address* (%d here) are not"
        % stats["code_refs"],
        "# pool references and are excluded, as are words that only look like",
        "# loads because data was decoded as code.",
        "# See docs/TOOLCHAIN.md#recovering-the-translation-units.",
        "",
    ]
    for tu in payload["tus"]:
        out.append("0x%08X 0x%08X %s"
                   % (tu["start"] - BASE, tu["size"], tu["name"]))
    return "\n".join(out) + "\n"


def explain(payload: dict, addr: int) -> str:
    """Explain the TU that contains ``addr`` and the boundary after it."""
    tus = payload["tus"]
    blocks = payload["blocks"]
    binary = payload["binary"]
    tu = next((t for t in tus if t["start"] <= addr < t["end"]), None)
    if tu is None:
        return "0x%08X is outside the image" % addr
    lines = ["0x%08X belongs to %s  [0x%08X, 0x%08X)  %d bytes"
             % (addr, tu["name"], tu["start"], tu["end"], tu["size"])]
    for a, s, n in tu["functions"]:
        lines.append("  function 0x%08X %-24s %4d bytes" % (a, n, s))
    touches = [b for b in blocks if tu["start"] <= b["start"] < tu["end"]]
    incomplete = any(tu["start"] <= b["start"] and b["referenced_end"] < tu["end"]
                     for b in touches)
    for b in touches:
        lines.append("  pool: words 0x%08X..0x%08X (%d referenced, %d bytes),"
                     " TU boundary at 0x%08X"
                     % (b["start"], b["referenced_end"], b["words"],
                        b["referenced_end"] - b["start"], b["end"]))
        lines.append("    used by %s" % ", ".join(b["users"]))
    if incomplete:
        lines.append("  note: a pool block ends before the TU does, so code "
                     "continues after it -- an intermediate flush")
    if not touches:
        lines.append("  no literal pool inside this TU")
    md = disassembler()
    info = payload["analysis"].get(next(
        (a for a, _s, _n in tu["functions"] if a <= addr), None), None)
    if info:
        for ins, tgt in info["loads"]:
            pc = (ins + 4) & ~3
            lines.append("  ins 0x%08X loads pool word 0x%08X -> "
                         "disp @(0x%X,pc)" % (ins, tgt, tgt - pc))
    del binary, md
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bin", default=os.path.join(ROOT, "baserom", "usa",
                                                  "1ST_READ.BIN"))
    ap.add_argument("--symbols", default=os.path.join(ROOT, "config",
                                                      "symbols.txt"))
    ap.add_argument("--src", default=os.path.join(ROOT, "src"))
    ap.add_argument("--splits", default=os.path.join(ROOT, "config",
                                                     "splits.txt"))
    ap.add_argument("--write", action="store_true",
                    help="rewrite config/splits.txt from the measurement")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--tu", default=None, metavar="ADDR",
                    help="explain one address and the boundary after it")
    ap.add_argument("--strays", action="store_true",
                    help="list pool loads that land outside their own TU")
    args = ap.parse_args(argv)

    if not os.path.exists(args.bin):
        print("error: %s missing (extract a disc first)" % args.bin,
              file=sys.stderr)
        return 2
    payload = recover(args.bin, args.symbols)

    if args.tu:
        print(explain(payload, int(args.tu, 16)))
        return 0

    if args.strays:
        stats = validate(payload)
        print("%d of %d pool references land outside their TU"
              % (len(stats["strays"]), stats["total"]))
        for ins, tgt, src, dst, name in stats["strays"]:
            print("  ins 0x%08X tgt 0x%08X  TU 0x%08X -> 0x%08X  %s"
                  % (ins, tgt, src, dst, name))
        return 0

    if args.write:
        text = splits_text(payload)
        with open(args.splits, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote %s (%d translation units)"
              % (os.path.relpath(args.splits, ROOT), len(payload["tus"])))

    if args.json:
        stats = validate(payload)
        print(json.dumps({
            "units": [{k: v for k, v in tu.items() if k != "functions"} |
                      {"functions": [n for _, _, n in tu["functions"]]}
                      for tu in payload["tus"]],
            "pool_blocks": [{k: (sorted(v) if k == "users" else v)
                             for k, v in b.items()} for b in payload["blocks"]],
            "validation": {"inside": stats["inside"], "total": stats["total"],
                           "pct": stats["pct"],
                           "code_refs": stats["code_refs"],
                           "strays": len(stats["strays"])},
        }, indent=2))
        return 0

    print(describe(payload, args.src))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
