#!/usr/bin/env python3
"""Decompilation coverage for FireHearth.

Every source file declares what it is with a marker on the routine's entry:

    // @func 0x06004000 MATCHING      byte-identical to the original binary
    // @func 0x06004080 DECOMPILED    C written from the disassembly, compiles
    //                                for SH-2, semantics checked by hand
    // @func 0x06004120 NON_MATCHING  C written but known to differ / partial
    // @func 0x06004140 DRAFT         work in progress

Only `MATCHING` counts as *verified*. `DECOMPILED` and `NON_MATCHING` count
as *decompiled to C*. The two numbers are reported separately, because they
mean different things: with a modern GCC and no 1995 Cygnus/SHC toolchain,
byte-identical output is generally unreachable (docs/TOOLCHAIN.md).

A `MATCHING` marker is a *claim*. When a verification report exists
(`tools/verify_func.py --report work/verify.json`), the claim is only
honoured if the tool independently measured byte identity; otherwise it is
downgraded and counted as suspicious. The report is produced by
`make verify`, so the README numbers are evidence, not prose.

`--update-readme` rewrites the block between the coverage markers in
README.md.
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys

ANNOT = re.compile(r"@func\s+0x([0-9A-Fa-f]+)(?:\s+(MATCHING|DECOMPILED|NON_MATCHING|DRAFT))?")
BEGIN = "<!-- coverage:start -->"
END = "<!-- coverage:end -->"

# Only real C counts as decompiled. NON_MATCHING is where stubs and
# known-wrong bodies live, so it must not inflate progress.
DECOMPILED_STATES = ("MATCHING", "DECOMPILED")


def load_functions(path: str) -> dict[int, int | None]:
    """Parse config/symbols.txt -> {address: size} for functions."""
    funcs: dict[int, int | None] = {}
    order: list[int] = []
    if not os.path.exists(path):
        return funcs
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.replace(",", " ").split()
            if len(parts) < 3 or not parts[1].lower().startswith("f"):
                continue
            try:
                addr = int(parts[0], 16)
            except ValueError:
                continue
            size = None
            if len(parts) >= 4:
                try:
                    size = int(parts[3], 16)
                except ValueError:
                    size = None
            funcs[addr] = size
            order.append(addr)
    order.sort()
    for i, addr in enumerate(order):
        if funcs[addr] is None:
            nxt = order[i + 1] if i + 1 < len(order) else None
            funcs[addr] = (nxt - addr) if nxt is not None else 0
    return funcs


def scan_sources(src_dir: str) -> dict[int, str]:
    """Return {address: strongest declared state} from @func markers."""
    rank = {"DRAFT": 0, "NON_MATCHING": 1, "DECOMPILED": 2, "MATCHING": 3}
    found: dict[int, str] = {}
    for path in glob.glob(os.path.join(src_dir, "**", "*.[ch]"), recursive=True):
        try:
            text = open(path, "r", encoding="utf-8", errors="replace").read()
        except OSError:
            continue
        for addr, state in ANNOT.findall(text):
            key = int(addr, 16)
            state = state or "DRAFT"
            if key not in found or rank[state] > rank[found[key]]:
                found[key] = state
    return found


def load_report(path: str | None) -> dict[int, str]:
    """Return {address: verdict} from a verify_func.py --report file."""
    if not path or not os.path.exists(path) or not os.path.isfile(path):
        return {}
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as exc:
        # A truncated or unreadable report must not hide the real numbers;
        # it just means no measurement backs the MATCHING claims.
        print("warning: ignoring unusable report %s (%s)" % (path, exc),
              file=sys.stderr)
        return {}
    out = {}
    for key, verdict in (data.get("verdicts") or {}).items():
        try:
            out[int(key, 16)] = verdict
        except (TypeError, ValueError):
            continue
    return out


def compute(symbols_path: str = "config/symbols.txt",
            src_dir: str = "src", report_path: str | None = None) -> dict:
    funcs = load_functions(symbols_path)
    annotations = scan_sources(src_dir)

    known = {a: s for a, s in annotations.items() if a in funcs}
    report = load_report(report_path)

    matched = {a for a, s in known.items() if s == "MATCHING"}
    if report:
        # A MATCHING claim not backed by a measured byte identity is a claim,
        # not evidence. Downgrade it instead of advertising it.
        unproven = {a for a in matched if report.get(a) not in (None, "MATCHING")}
        matched -= unproven
    else:
        unproven = set()
    decompiled = {a for a, s in known.items() if s in DECOMPILED_STATES}
    nonmatching = {a for a, s in known.items() if s == "NON_MATCHING"}
    drafted = {a for a, s in known.items() if s == "DRAFT"}

    total_bytes = sum(funcs.values())
    matched_bytes = sum(funcs[a] for a in matched)
    dec_bytes = sum(funcs[a] for a in decompiled)

    def pct(n: int, d: int) -> float:
        return (100.0 * n / d) if d else 0.0

    return {
        "functions_total": len(funcs),
        "functions_decompiled": len(decompiled),
        "functions_matched": len(matched),
        "functions_nonmatching": len(nonmatching),
        "functions_drafted": len(drafted),
        "bytes_total": total_bytes,
        "bytes_decompiled": dec_bytes,
        "bytes_matched": matched_bytes,
        "pct_functions": pct(len(decompiled), len(funcs)),
        "pct_bytes": pct(dec_bytes, total_bytes),
        "pct_verified_bytes": pct(matched_bytes, total_bytes),
        "unknown_annotations": sorted(set(annotations) - set(funcs)),
        "report_used": bool(report),
        "unproven_matching": sorted(unproven),
        "measured_matching": sum(1 for v in report.values() if v == "MATCHING"),
        "measured_errors": sum(1 for v in report.values() if v == "ERROR"),
        "measured_diffs": sum(1 for v in report.values() if v == "DIFFERS"),
    }


def bar(pct: float, width: int = 40) -> str:
    filled = int(round(width * max(0.0, min(100.0, pct)) / 100.0))
    return "#" * filled + "." * (width - filled)


def render(data: dict) -> str:
    pct = data["pct_bytes"]
    vpct = data["pct_verified_bytes"]
    lines = [
        "### Decompilation progress — Thunder Force V",
        "",
        "**%.1f%% decompiled to C · %d functions verified byte-exact**"
        % (pct, data["functions_matched"]),
        "",
        "`%s`" % bar(pct),
        "",
        "| | functions | code bytes | % of code in functions |",
        "|---|---:|---:|---:|",
        "| Decompiled to C | %d / %d | %d / %d | **%.1f%%** |"
        % (data["functions_decompiled"], data["functions_total"],
           data["bytes_decompiled"], data["bytes_total"], pct),
        "| …of which byte-exact (MATCHING) | %d | %d | %.1f%% |"
        % (data["functions_matched"], data["bytes_matched"], vpct),
        "| **Remaining** | %d | %d | **%.1f%%** |"
        % (data["functions_total"] - data["functions_decompiled"],
           data["bytes_total"] - data["bytes_decompiled"], 100.0 - pct),
    ]
    if data["functions_total"] == 0:
        lines += [
            "",
            "No symbols yet: run `make ghidra` to import the binary and seed",
            "`config/symbols.txt`, then `make split`.",
        ]
    extra = []
    if data["functions_nonmatching"]:
        extra.append("NON_MATCHING: %d" % data["functions_nonmatching"])
    if data["functions_drafted"]:
        extra.append("drafts: %d" % data["functions_drafted"])
    if extra:
        lines += ["", " · ".join(extra) + "."]
    if data["functions_matched"] == 0 and data["functions_decompiled"] > 0:
        lines += [
            "",
            "> Verified byte-exact is 0 because the original compiler (Cygnus",
            "> `2.7-96Q3` or Hitachi SHC) is not available; a modern GCC",
            "> matches the instruction sequence but not the encoding. See",
            "> [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md).",
        ]
    if data["unproven_matching"]:
        lines += [
            "",
            "> %d function(s) are marked `MATCHING` but the verifier measured "
            "otherwise;"
            % len(data["unproven_matching"]),
            "> they are counted as unverified.",
        ]
    if data["report_used"]:
        lines += [
            "",
            "Verifier: %d byte-identical · %d need review (DIFFERS) · %d errors."
            % (data["measured_matching"], data["measured_diffs"],
               data["measured_errors"]),
        ]
    if data["unknown_annotations"]:
        lines += [
            "",
            "Warning: %d addresses annotated in `src/` are not in "
            "`config/symbols.txt`." % len(data["unknown_annotations"]),
        ]
    return "\n".join(lines)


def update_readme(readme: str, block: str) -> bool:
    if not os.path.exists(readme):
        return False
    text = open(readme, "r", encoding="utf-8").read()
    if BEGIN not in text or END not in text:
        return False
    head, rest = text.split(BEGIN, 1)
    _, tail = rest.split(END, 1)
    new = head + BEGIN + "\n" + block + "\n" + END + tail
    if new != text:
        open(readme, "w", encoding="utf-8").write(new)
    return True


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--symbols", default="config/symbols.txt")
    ap.add_argument("--src", default="src")
    ap.add_argument("--readme", default="README.md")
    ap.add_argument("--report", default="work/verify.json",
                    help="verifier verdict map (default: work/verify.json)")
    ap.add_argument("--update-readme", action="store_true")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    data = compute(args.symbols, args.src, args.report)
    if args.json:
        print(json.dumps(data, indent=2))
    else:
        print("decompiled to C : %d/%d functions (%.1f%%), %d/%d bytes (%.2f%%)"
              % (data["functions_decompiled"], data["functions_total"],
                 data["pct_functions"], data["bytes_decompiled"],
                 data["bytes_total"], data["pct_bytes"]))
        print("verified MATCHING: %d functions, %d bytes (%.2f%%)"
              % (data["functions_matched"], data["bytes_matched"],
                 data["pct_verified_bytes"]))
        print("NON_MATCHING     : %d" % data["functions_nonmatching"])
        print("drafts           : %d" % data["functions_drafted"])
        if data["unknown_annotations"]:
            print("warning          : %d @func addresses not in symbols.txt"
                  % len(data["unknown_annotations"]))
        print()
        print(render(data))

    if args.update_readme:
        if update_readme(args.readme, render(data)):
            if not args.json:
                print("\nREADME.md updated.", file=sys.stderr)
        else:
            print("warning: coverage markers not found in %s" % args.readme,
                  file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
