#!/usr/bin/env python3
"""Lift Ghidra decompiled C files from work/decomp/ into compilable SH-2 C in src/."""
import glob
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DECOMP_DIR = os.path.join(ROOT, "work", "decomp")
SRC_CORE = os.path.join(ROOT, "src", "core")
SRC_BOOT = os.path.join(ROOT, "src", "boot")
INC_SYMS = os.path.join(ROOT, "include", "kernel_syms.h")
LINKER_LD = os.path.join(ROOT, "config", "linker.ld")

os.makedirs(SRC_CORE, exist_ok=True)
os.makedirs(SRC_BOOT, exist_ok=True)

files = sorted(glob.glob(os.path.join(DECOMP_DIR, "*.c")))
print(f"Found {len(files)} decompiled files")

raw_items = []
func_names = set()
all_code = ""

for path in files:
    txt = open(path, "r", encoding="utf-8", errors="replace").read()
    m = re.match(r"/\*\s*ROM\s+(0x[0-9A-Fa-f]+)\s+(\S+)\s+size=(0x[0-9A-Fa-f]+)\s*\*/", txt)
    if not m:
        continue
    addr, name, size = m.group(1), m.group(2), m.group(3)
    func_names.add(name)
    body = txt[m.end():].strip()
    raw_items.append((addr, name, size, body))
    all_code += "\n" + body

# Detect which void functions have their return value used by callers
used_as_value = set()
for m in re.finditer(r'(?:=|return|[,(])\s*(FUN_[0-9a-fA-F]+)\s*\(', all_code):
    used_as_value.add(m.group(1))

# Detect external symbols
ext_syms = {}
sym_is_ptr = set()
sym_is_u8ptr = set()
sym_is_func = set()
sym_is_funcptr = set()

for sym in set(re.findall(r'\b(_?(?:PTR_|DAT_|LAB_|s_|u_|FUN_|UNK_|BYTE_|WORD_|DWORD_)[A-Za-z0-9_]+)\b', all_code)):
    if sym in func_names:
        continue
    hm = re.search(r'([0-9a-fA-F]{8})$', sym)
    if not hm:
        continue
    ext_syms[sym] = int(hm.group(1), 16)
    esc = re.escape(sym)
    if sym.startswith("LAB_") or sym.startswith("FUN_") or sym.startswith("_LAB_"):
        sym_is_func.add(sym)
    elif re.search(r'\(\s*\*\s*' + esc + r'\s*\)\s*\(', all_code):
        sym_is_funcptr.add(sym)
    elif sym.startswith("PTR_") or sym.startswith("_PTR_") or sym.startswith("s_") or sym.startswith("u_"):
        sym_is_u8ptr.add(sym)
    else:
        if re.search(r'(?:\*\s*' + esc + r'\b|\b' + esc + r'\s*\[)', all_code):
            sym_is_ptr.add(sym)
        elif re.search(r'(?:puVar\d+\s*=\s*' + esc + r'\b)', all_code):
            sym_is_u8ptr.add(sym)

func_protos = []
for addr, name, size, body in raw_items:
    brace = body.find('{')
    header = body[:brace] if brace != -1 else ""
    rest = body[brace:] if brace != -1 else ""

    sig = " ".join(re.sub(r'/\*.*?\*/', '', header).split())
    ret_type = sig.split(name)[0].strip() if name in sig else "void"
    if name in used_as_value and ret_type == "void":
        ret_type = "u32"
        header = re.sub(r'^\s*void\b', 'u32', header, count=1)
        rest = re.sub(r'\breturn\s*;', 'return 0;', rest)
        idx = rest.rfind('}')
        if idx != -1:
            rest = rest[:idx] + "  return 0;\n}"
    elif ret_type != "void":
        rest = re.sub(r'\breturn\s*;', 'return 0;', rest)

    # Promote narrow parameter types in function definition so K&R prototype `ret fn();` never conflicts
    lp = header.find('(')
    rp = header.rfind(')')
    if lp != -1 and rp != -1:
        params = header[lp+1:rp]
        if params.strip() != "void" and params.strip() != "":
            new_params = []
            for p in params.split(','):
                p = p.strip()
                # Promote narrow non-pointer scalar params to u32
                p = re.sub(r'^(?:byte|ushort|undefined1|undefined2|char|short|unsigned char|unsigned short|signed char|signed short)\s+(?=\w)', 'u32 ', p)
                new_params.append(p)
            header = header[:lp+1] + ", ".join(new_params) + header[rp:]

    # Clean Ghidra sub-piece accesses like `x._1_3_`, `x._0_2_`, `x._2_2_`
    rest = re.sub(r'\._\d+_\d+_', '', rest)
    # Clean Ghidra `_local_XX`, `_uStack_X`, `_iStack_X`, `_auStack_X`
    rest = re.sub(r'\b_((?:local|uStack|iStack|auStack|abStack|acStack|awStack)_[0-9a-fA-F]+)\b', r'\1', rest)
    # Clean empty casts `= (undefined4);`
    rest = re.sub(r'=\s*\((?:undefined\d*|uint|int)\)\s*;', '= 0;', rest)
    # Fix `(DAT_XXXXXXXX | ...)` when DAT_ is a u32* pointer -> cast to (u32)
    for sym in sym_is_ptr:
        if sym in rest:
            esc = re.escape(sym)
            rest = re.sub(r'(?<![*\w])' + esc + r'(\s*[|&^])', r'((u32)' + sym + r')\1', rest)

    # K&R prototype tolerates Ghidra call-site arity variations
    func_protos.append(f"{ret_type} {name}();")

    full_body = header + rest
    out_dir = SRC_BOOT if name == "_start" else SRC_CORE
    out_path = os.path.join(out_dir, f"{name}.c")
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(f"/* ROM {addr}  {name}  size={size} */\n")
        f.write(f"// @func {addr} DECOMPILED\n")
        f.write('#include "ghidra_types.h"\n')
        f.write('#include "saturn_hw.h"\n')
        f.write('#include "kernel_syms.h"\n\n')
        f.write(full_body + "\n")

with open(INC_SYMS, "w", encoding="utf-8") as f:
    f.write("#ifndef PROJECTGAUNTLET_KERNEL_SYMS_H\n")
    f.write("#define PROJECTGAUNTLET_KERNEL_SYMS_H\n\n")
    f.write('#include "ghidra_types.h"\n\n')
    f.write("/* External data and pointer symbols (addresses provided by config/linker.ld) */\n")
    for sym in sorted(ext_syms):
        if sym in sym_is_func:
            f.write(f"extern u32 {sym}();\n")
        elif sym in sym_is_funcptr:
            f.write(f"extern code *{sym};\n")
        elif sym in sym_is_u8ptr:
            f.write(f"extern u8 *{sym};\n")
        elif sym in sym_is_ptr:
            f.write(f"extern u32 *{sym};\n")
        else:
            f.write(f"extern u32 {sym};\n")
    f.write("\n/* Kernel function prototypes */\n")
    for p in func_protos:
        f.write(p + "\n")
    f.write("\n#endif /* PROJECTGAUNTLET_KERNEL_SYMS_H */\n")

ld_base = """/* ProjectGauntlet — Sega Saturn link script for 0KERNEL.BIN
 *
 * The IP bootstrap loads 0KERNEL.BIN at 0x06010000 (High Work RAM).
 */
OUTPUT_FORMAT("elf32-sh", "elf32-sh", "elf32-sh")
OUTPUT_ARCH(sh)
ENTRY(__start)

SECTIONS
{
    . = 0x06010000;

    .text : {
        *_start.o(.text*)
        *(.text._start)
        *(.text*)
    }

    .rodata : ALIGN(4) {
        *(.rodata*)
    }

    .data : ALIGN(4) {
        *(.data*)
    }

    .bss : ALIGN(4) {
        *(.bss*)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}

/* Fixed retail Work RAM / kernel data symbols referenced via extern */
"""
with open(LINKER_LD, "w", encoding="utf-8") as f:
    f.write(ld_base)
    for sym, val in sorted(ext_syms.items()):
        f.write(f"PROVIDE(_{sym} = 0x{val:08X});\n")

print(f"Wrote {len(raw_items)} C files, {len(ext_syms)} extern symbols.")
