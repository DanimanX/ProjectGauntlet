#!/usr/bin/env python3
"""Translate Hitachi SHC assembly (``-code=asmcode``) into GNU as syntax.

Why this exists: SHC's own back end writes SYSROF objects, and the
``elfcnv.exe`` converter that ships with it refuses any object that carries a
relocation ("Unknown relocation type"), which is 177 of the 406 files in this
tree. The compiler's *assembly* output, however, is ordinary text: it names
every instruction, every literal-pool slot and every section. Translating that
text and assembling it with ``sh-elf-as`` gives a real ELF object with proper
relocations, so every file can be compared instead of 226.

What is translated (measured against shc 5.0r32 / 5.1r13 output):

    .IMPORT name              -> .extern name
    .EXPORT name              -> .global name
    .SECTION P,CODE,ALIGN=4   -> .section .text / .align 2
    .SECTION D,DATA,ALIGN=4   -> .section .data / .align 2
    .SECTION B,BSS,ALIGN=4    -> .section .bss  / .align 2
    .DATA.L / .DATA.W / .DATA.B -> .long / .word / .byte
    .RES.L n / .RES.W n / .RES.B n -> .space n*4 / n*2 / n
    H'1234'                   -> 0x1234
    ; comment                 -> dropped (GNU as uses `!`)
    .END                      -> .end

Instructions, register names, labels, local label arithmetic (``L242+2``) and
pc-relative pool references are already valid GNU syntax and are passed
through untouched, so the encoder sees exactly what SHC decided to emit.

``tools/shc/cc.py`` uses this when ``elfcnv.exe`` cannot convert an object;
:func:`translate` is pure text-in/text-out and is unit-tested.
"""

from __future__ import annotations

import re

# Sections, keyed by the single letter SHC uses.
SECTIONS = {
    "P": ".text",   # program (code)
    "C": ".text",   # constant data placed with the code
    "D": ".data",
    "B": ".bss",
}

# .DATA.<size> and .RES.<size> payload widths.
WIDTH = {"L": 4, "W": 2, "B": 1}
DATA_DIRECTIVE = {".DATA.L": ".long", ".DATA.W": ".word", ".DATA.B": ".byte"}

_SECTION_RE = re.compile(r"\.SECTION\s+([A-Za-z]+)\s*,\s*([A-Za-z]+)"
                         r"\s*(?:,\s*ALIGN\s*=\s*(\d+))?", re.IGNORECASE)
_RES_RE = re.compile(r"\.RES\.([LWB])\s+(\d+)", re.IGNORECASE)
_HEX_RE = re.compile(r"H'([0-9A-Fa-f]+)'?")


def translate(text: str) -> str:
    """Return ``text`` rewritten from Hitachi SHC syntax to GNU as syntax."""
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    out: list[str] = []
    for raw in text.split("\n"):
        line = re.sub(r";.*$", "", raw)          # SHC comment character
        line = _HEX_RE.sub(lambda m: "0x" + m.group(1), line)
        stripped = line.strip()
        if stripped.startswith("+") and out:
            out[-1] = out[-1].rstrip() + " " + stripped[1:].strip()
            continue

        m = _SECTION_RE.search(stripped)
        if m:
            letter = m.group(1).upper()
            out.append("\t.section %s" % SECTIONS.get(letter, ".text"))
            align = m.group(3)
            if align and int(align) > 1:
                out.append("\t.align %d" % (int(align).bit_length() - 1))
            continue

        upper = stripped.upper()
        if upper.startswith(".EXPORT"):
            out.append(re.sub(r"\.EXPORT", ".global", line, count=1,
                              flags=re.IGNORECASE))
            continue
        if upper.startswith(".IMPORT"):
            out.append(re.sub(r"\.IMPORT", ".extern", line, count=1,
                              flags=re.IGNORECASE))
            continue
        if upper.startswith(".END"):
            out.append("\t.end")
            continue

        body = stripped.upper()
        directive = next((d for d in DATA_DIRECTIVE if body.startswith(d)), None)
        if directive:
            out.append(re.sub(re.escape(directive), DATA_DIRECTIVE[directive],
                              line, count=1, flags=re.IGNORECASE))
            continue

        m = _RES_RE.search(line)
        if m:
            count = int(m.group(2)) * WIDTH[m.group(1).upper()]
            label = line[:m.start()].rstrip()
            out.append("%s\t.space %d" % (label + " " if label else "", count))
            continue

        out.append(line)
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    import sys

    argv = list(sys.argv[1:] if argv is None else argv)
    if len(argv) != 2:
        print("usage: shc_asm.py <in.src> <out.s>", file=sys.stderr)
        return 2
    with open(argv[0], encoding="utf-8", errors="replace") as f:
        text = f.read()
    with open(argv[1], "w", encoding="utf-8") as f:
        f.write(translate(text))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
