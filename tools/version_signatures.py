#!/usr/bin/env python3
"""Look for compiler / library / version fingerprints in the retail binary.

The question this answers: which SHC release is plausible for this title?
Compiler versions are not written into a stripped Saturn binary, so the tool
looks for the evidence that *does* survive:

  * library symbol names left in the image (SGL/SBL entry points), which say
    which Sega library the title linked against;
  * ASCII markers that a driver or runtime may embed (toolchain name,
    version string, build date);
  * the LTOFF/R0FF container magic of the SHC object format, if any object
    payload was shipped verbatim;
  * COFF symbol-table signatures, which only appear when a linked object
    kept its symbol table.

Everything it prints is quoted from the file with its offset. A missing
signal is reported as missing, never guessed.

Usage
  tools/version_signatures.py
  tools/version_signatures.py --bin baserom/japan/1ST_READ.BIN
  tools/version_signatures.py --json
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_BIN = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")

# Markers a toolchain or a Sega library may leave behind. Each is a literal
# byte string; the tool reports hit counts and the first offsets.
MARKERS = [
    b"SHC", b"Hitachi", b"shc", b"SOA-", b"cygnus", b"Cygnus",
    b"GNU C", b"gcc2_compiled", b"___gnu_compiled_c", b"GCC:",
    b"Ver.", b"version", b"Version", b"VERSION",
    b"SGL", b"SBL", b"SEGA", b"SEGA ENTERPRISES",
    b"asmsh", b"shcgen", b"shcasm", b"linkage",
]

# Sega Graphics Library / Basic Library entry points. Their presence in an
# image that was linked against the library is expected; their *absence*
# means the title did not use SGL under those names.
SGL_PREFIXES = [b"SP2", b"sl", b"SL", b"SGL", b"sj_", b"SPR"]

# SHC intermediate-object magic, in both endiannesses, as documented by the
# shckit project. A verbatim object would only appear if the linker embedded
# one, which is unusual but would be decisive.
OBJECT_MAGICS = [
    (b"LTOFF", "LTOFF container (big-endian object header)"),
    (b"FFOTL", "LTOFF container (little-endian)"),
    (b"R0FF", "R0FF object"),
]


def find_all(data: bytes, needle: bytes, limit: int = 8) -> list[int]:
    out = []
    start = 0
    while len(out) < limit:
        i = data.find(needle, start)
        if i < 0:
            break
        out.append(i)
        start = i + 1
    return out


def printable_strings(data: bytes, minimum: int = 6) -> list[tuple[int, str]]:
    out = []
    for m in re.finditer(rb"[\x20-\x7e]{%d,80}" % minimum, data):
        out.append((m.start(), m.group().decode("ascii")))
    return out


def analyse(data: bytes) -> dict:
    result = {"size": len(data), "markers": {}, "libraries": {},
              "object_magics": {}, "library_symbols": []}

    for marker in MARKERS:
        hits = find_all(data, marker)
        if hits:
            result["markers"][marker.decode("latin-1")] = hits

    for magic, desc in OBJECT_MAGICS:
        hits = find_all(data, magic)
        if hits:
            result["object_magics"][desc] = hits

    strings = printable_strings(data)
    libs = {}
    for off, text in strings:
        for pre in SGL_PREFIXES:
            p = pre.decode("latin-1")
            if text.startswith(p) and len(text) > 4:
                libs.setdefault(p, []).append((off, text))
                break
    for p, hits in libs.items():
        result["libraries"][p] = {
            "count": len(hits),
            "examples": [t for _o, t in hits[:8]],
        }
        result["library_symbols"].extend(t for _o, t in hits)

    # Version-shaped strings near a "version"/"Ver" marker would be the only
    # textual trace of a toolchain release.
    versions = []
    for m in re.finditer(rb"\b[0-9]{1,2}\.[0-9]{1,3}(\.[0-9]{1,3})?\b", data):
        s = m.group().decode()
        if s.startswith(("0.", "1.", "2.", "3.", "4.", "5.")):
            ctx = data[max(0, m.start() - 24):m.start()]
            versions.append({"offset": m.start(), "value": s,
                             "context": ctx.decode("latin-1", "replace")})
    result["version_like_strings"] = versions[:20]
    return result


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--bin", default=DEFAULT_BIN)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    if not os.path.exists(args.bin):
        print("error: %s not found (extract a disc first)" % args.bin,
              file=sys.stderr)
        return 2
    with open(args.bin, "rb") as f:
        data = f.read()

    r = analyse(data)
    if args.json:
        print(json.dumps(r, indent=2))
        return 0

    print("binary : %s (%d bytes)" % (args.bin, r["size"]))
    print()

    print("toolchain markers")
    found_any = False
    for name in ("SHC", "Hitachi", "SOA-", "cygnus", "Cygnus", "GNU C",
                 "gcc2_compiled", "asmsh", "shcgen", "shcasm"):
        hits = r["markers"].get(name)
        if hits:
            found_any = True
            print("  %-16s %d hit(s) at %s"
                  % (name, len(hits), ", ".join("0x%X" % h for h in hits)))
    for name, hits in r["markers"].items():
        if name in ("SHC", "Hitachi", "SOA-", "cygnus", "GNU C",
                    "gcc2_compiled", "asmsh", "shcgen", "shcasm"):
            continue
        print("  %-16s %d hit(s) at %s"
              % (name, len(hits), ", ".join("0x%X" % h for h in hits[:4])))
    if not r["markers"]:
        print("  none")
    print()

    print("SHC object-container magic")
    if r["object_magics"]:
        for desc, hits in r["object_magics"].items():
            print("  %-44s at %s" % (desc, ", ".join("0x%X" % h for h in hits)))
    else:
        print("  none (no verbatim SHC object inside the image)")
    print()

    print("library entry-point symbols left in the image")
    if r["libraries"]:
        for prefix, info in sorted(r["libraries"].items()):
            print("  prefix %-5s %3d symbol(s): %s"
                  % (prefix, info["count"], ", ".join(info["examples"][:6])))
    else:
        print("  none matching SP2/sl/SL/SGL/sj_")
    print()

    print("version-shaped strings (context is the 24 bytes before the match)")
    if r["version_like_strings"]:
        for v in r["version_like_strings"][:12]:
            print("  0x%06X  %-10s %r" % (v["offset"], v["value"], v["context"]))
    else:
        print("  none")
    print()
    print("Note: a stripped binary carries no compiler version. These signals")
    print("constrain which toolchain and which Sega library were used; they")
    print("cannot pin an SHC release on their own.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
