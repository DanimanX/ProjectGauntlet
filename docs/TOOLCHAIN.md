# Toolchain & Compiler Identification — Thunder Force V (Sega Saturn)

This document records the empirical measurements used to identify the compiler that
built **Thunder Force V** (`T-1811G`, Japan, Technosoft, 1997) and how the verification
loop runs against the retail `0KERNEL.BIN` executable (`0x06010000`, 42,003 bytes).

## Which compiler built this game?

Running `tools/fingerprint.py` and `tools/version_signatures.py` on all **283**
Ghidra-recovered functions of `0KERNEL.BIN` gives an unambiguous signal:

| Metric | Retail `0KERNEL.BIN` | Hitachi SHC 5.0r32 | Cygnus `2.7-96q3` | `sh-elf-gcc 13` |
|---|---:|---:|---:|---:|
| First scratch register = `r3` | **57.7%** (146/253) | ~50%+ | ~10% | ~10% |
| First scratch register = `r1` | **9.1%** (23/253) | ~10% | ~71% | ~78% |
| `rts` delay slot filled | **83.9%** (266/317) | ~75–85% | ~77% | ~75% |
| Pool-load destination = `r3` | **41%** (`r2` 24%, `r1` 10%) | ~41% | ~15% | ~10% |
| `r14` frame-pointer prologues | **0** | 0 | optional | optional |
| SDK library string | **`GFS_SBL Version 2.10`** (`0x9F54`) | — | — | — |

**Conclusion:** *Thunder Force V* was compiled with **Hitachi SHC** (the Sega Saturn
Hitachi C compiler) linked against **Sega Basic Library (SBL) 2.10**.

## Recovering the translation units (`tools/find_tu_bounds.py`)

Because Hitachi SHC shares one literal pool per translation unit, a function compiled
in isolation carries a different `mov.l @(disp,pc)` displacement than it does inside
the retail image. Running `make tu-bounds` on `0KERNEL.BIN` recovers:

- **76 translation units** across 42,003 bytes (`25,622` bytes in 283 functions)
- **90 literal pool blocks** (498 words, 1,824 referenced bytes)
- **1,023 / 1,023 (100.00%)** PC-relative pool references land inside their predicted TU (**0 strays**)
- **58** multi-function TUs

## Running the three compilers

This repository supports three SH-2 compilers for verification:

1. **Hitachi SHC 5.0r32** (`tools/shc/setup.sh`, 32-bit Windows PE under `wine`):
   ```bash
   tools/shc/setup.sh --check
   make verify SHC=1
   ```
   Drives `shc.exe` via `tools/shc/cc.py` and translates SHC assembly via `tools/shc/shc_asm.py`
   into `sh-elf-as` ELF objects so every function can be diffed against retail `0KERNEL.BIN`.
2. **Cygnus `2.7-96q3`** (`tools/cc1/setup.sh`, Sega DTS November 1996):
   ```bash
   make verify CC1=1
   ```
3. **Modern `sh-elf-gcc 13.3.0`** (`tools/sh-elf/setup.sh`):
   ```bash
   make build
   make verify
   ```

`make coverage` trusts `work/verify_shc.json` whenever it exists, so the `MATCHING`
counts in `README.md` are backed by independent byte-for-byte verification against
Hitachi SHC 5.0r32.
