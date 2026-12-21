#!/usr/bin/env python3
"""Static SH-2 -> C recompiler for the FireHearth recomp (phase 3).

Reads the boot program (disc file `0`) from the user's own disc image, finds code by
recursive descent from seed addresses, splits it into basic blocks and writes C: one
function per block, each instruction a call with constant opcode and PC into the shared
instruction semantics (src/machine/sh2_ops.h). The output is generated into the build
directory and never committed: it is derived from the game.

Seeds:
  * function entries from the decomp's config/symbols.txt ("0xADDR f NAME 0xSIZE")
  * block entries observed while running the interpreter (fhrun --profile), one hex
    address per line (recomp/data/native_seeds_usa.txt)

Usage:
  sh2recomp.py --disc game.cue --symbols ../config/symbols.txt --seeds seeds.txt \
               --out build/gen --files 32
"""
import argparse
import os
import struct
import sys
import zlib

# ------------------------------------------------------------------ disc


def open_disc(path):
    """Return a function reading 2048-byte user data of a sector (LBA)."""
    if path.lower().endswith('.cue'):
        base = os.path.dirname(path)
        binfile, mode = None, 2352
        with open(path, 'r', errors='replace') as f:
            for line in f:
                t = line.strip()
                if t.upper().startswith('FILE') and binfile is None:
                    q = t.split('"')
                    binfile = os.path.join(base, q[1] if len(q) > 2 else t.split()[1])
                elif t.upper().startswith('TRACK') and 'MODE1/2048' in t.upper():
                    mode = 2048
                if binfile and t.upper().startswith('TRACK'):
                    break
        fh = open(binfile, 'rb')
    else:
        fh, mode = open(path, 'rb'), 2048
    hdr = 16 if mode == 2352 else 0

    def read(lba, n=1):
        out = bytearray()
        for i in range(n):
            fh.seek((lba + i) * mode + hdr)
            out += fh.read(2048)
        return bytes(out)
    return read


def root_files(read):
    """(name, lba, size) of the files in the root directory, in directory order."""
    pvd = read(16)
    root_lba = struct.unpack('<I', pvd[156 + 2:156 + 6])[0]
    root_len = struct.unpack('<I', pvd[156 + 10:156 + 14])[0]
    data = read(root_lba, (root_len + 2047) // 2048)
    entries = []
    for s in range(0, len(data), 2048):
        i = s
        while i < s + 2048 and data[i]:
            ln = data[i]
            lba = struct.unpack('<I', data[i + 2:i + 6])[0]
            size = struct.unpack('<I', data[i + 10:i + 14])[0]
            flags = data[i + 25]
            name = data[i + 33:i + 33 + data[i + 32]]
            if name not in (b'\0', b'\1') and not flags & 2:
                entries.append((name.split(b';')[0].decode('ascii', 'replace'), lba, size))
            i += ln
    return entries


def read_file(read, entry):
    name, lba, size = entry
    return read(lba, (size + 2047) // 2048)[:size]


def boot_program(read):
    ip = read(0, 2)
    first_read = struct.unpack('>I', ip[0xF0:0xF4])[0]
    entries = root_files(read)
    # the BIOS boots the first file of the root directory
    return entries[0][0], first_read, read_file(read, entries[0])

# ------------------------------------------------------------------ decoder

NORMAL, INVALID, BRANCH, END_AFTER = range(4)


def classify(op):
    """(kind, has_delay_slot, static_target_or_None, falls_through)"""
    n = (op >> 8) & 0xF
    lo = op & 0xFF
    top = op >> 12
    if top == 0x0:
        low = op & 0xF
        m = (op >> 4) & 0xF
        if low == 0x2: return (NORMAL, 0, None, 1) if m <= 2 else (INVALID, 0, None, 0)
        if low == 0x3:
            if m == 0: return (BRANCH, 1, None, 1)     # bsrf: returns here
            if m == 2: return (BRANCH, 1, None, 0)     # braf
            return (INVALID, 0, None, 0)
        if low in (4, 5, 6, 7, 0xC, 0xD, 0xE, 0xF): return (NORMAL, 0, None, 1)
        if low == 0x8: return (NORMAL, 0, None, 1) if (op & 0xFF0F) == 0x0008 and m <= 2 and n == 0 else (INVALID, 0, None, 0)
        if low == 0x9:
            if op in (0x0009, 0x0019): return (NORMAL, 0, None, 1)
            if m == 2: return (NORMAL, 0, None, 1)    # movt
            return (INVALID, 0, None, 0)
        if low == 0xA: return (NORMAL, 0, None, 1) if m <= 2 else (INVALID, 0, None, 0)
        if low == 0xB:
            if op == 0x000B: return (BRANCH, 1, None, 0)   # rts
            if op == 0x001B: return (BRANCH, 0, None, 1)   # sleep: resumes after it
            if op == 0x002B: return (BRANCH, 1, None, 0)   # rte
            return (INVALID, 0, None, 0)
        return (INVALID, 0, None, 0)
    if top == 0x1: return (NORMAL, 0, None, 1)
    if top == 0x2: return (INVALID, 0, None, 0) if (op & 0xF) == 3 else (NORMAL, 0, None, 1)
    if top == 0x3: return (INVALID, 0, None, 0) if (op & 0xF) in (1, 9) else (NORMAL, 0, None, 1)
    if top == 0x4:
        if (op & 0xF) == 0xF: return (NORMAL, 0, None, 1)    # mac.w
        valid = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x08, 0x09, 0x0A,
                 0x10, 0x11, 0x12, 0x13, 0x15, 0x16, 0x18, 0x19, 0x1A, 0x1B,
                 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2A,
                 0x17, 0x27, 0x1E, 0x2E}
        if lo == 0x0B: return (BRANCH, 1, None, 1)      # jsr
        if lo == 0x2B: return (BRANCH, 1, None, 0)      # jmp
        if lo in (0x07, 0x0E): return (END_AFTER, 0, None, 1)  # ldc(.l) to SR: unmask point
        return (NORMAL, 0, None, 1) if lo in valid else (INVALID, 0, None, 0)
    if top in (0x5, 0x6, 0x7, 0x9, 0xD, 0xE): return (NORMAL, 0, None, 1)
    if top == 0x8:
        if n in (0, 1, 4, 5, 8): return (NORMAL, 0, None, 1)
        if n in (9, 0xB, 0xD, 0xF):
            d = lo - 256 if lo & 0x80 else lo
            return (BRANCH, 1 if n in (0xD, 0xF) else 0, ('pc4', d * 2), 1)
        return (INVALID, 0, None, 0)
    if top in (0xA, 0xB):
        d = op & 0xFFF
        if d & 0x800: d -= 0x1000
        return (BRANCH, 1, ('pc4', d * 2), 1 if top == 0xB else 0)
    if top == 0xC:
        if n == 3: return (BRANCH, 0, None, 1)          # trapa: the handler returns after it
        return (NORMAL, 0, None, 1)
    return (INVALID, 0, None, 0)                        # 0xF: undefined on SH-2 (HLE traps)


def is_branch_op(op):
    k = classify(op)[0]
    return k == BRANCH

# ------------------------------------------------------------------ analysis


def analyse(image, base, seeds):
    size = len(image)

    def op_at(a):
        o = a - base
        return struct.unpack('>H', image[o:o + 2])[0]

    def inside(a):
        return base <= a < base + size - 1 and not a & 1

    # mov.l @(disp,PC) literals that point into the program are likely call/jump targets
    # (jsr @Rn after loading the address). A wrong guess costs nothing: a block only runs
    # when execution actually arrives at its address.
    extra = set()
    for o in range(0, size - 1, 2):
        op = struct.unpack('>H', image[o:o + 2])[0]
        if op >> 12 == 0xD:
            lit = ((base + o + 4) & ~3) + (op & 0xFF) * 4 - base
            if 0 <= lit < size - 3:
                v = struct.unpack('>I', image[lit:lit + 4])[0]
                if inside(v):
                    extra.add(v)
    seeds = set(seeds) | extra

    leaders = set()
    insn = {}           # addr -> (op, kind, slot, target, falls)
    work = [a for a in seeds if inside(a)]
    leaders.update(work)
    seen = set()
    while work:
        a = work.pop()
        while inside(a) and a not in seen:
            seen.add(a)
            op = op_at(a)
            kind, slot, tgt, falls = classify(op)
            if kind == INVALID:
                break
            if kind == BRANCH and slot:
                if not inside(a + 2) or is_branch_op(op_at(a + 2)) or classify(op_at(a + 2))[0] == INVALID:
                    break                               # illegal slot: leave it to the interpreter
            insn[a] = (op, kind, slot, tgt, falls)
            if kind == BRANCH:
                if tgt:
                    t = a + 4 + tgt[1]
                    if inside(t):
                        leaders.add(t)
                        work.append(t)
                nxt = a + (4 if slot else 2)
                if falls and inside(nxt):
                    leaders.add(nxt)
                    work.append(nxt)
                if slot and op >> 12 == 0x8 and inside(a + 2):
                    # bt/s, bf/s not taken: the slot then runs as an ordinary instruction
                    # (sh2_ops.h), so execution arrives at a + 2
                    leaders.add(a + 2)
                    work.append(a + 2)
                break
            if kind == END_AFTER:
                if inside(a + 2):
                    leaders.add(a + 2)
                    work.append(a + 2)
                break
            a += 2

    blocks = []
    for start in sorted(leaders):
        if start not in insn:
            continue
        ops, a = [], start
        while a in insn:
            op, kind, slot, tgt, falls = insn[a]
            ops.append((a, op))
            if kind == BRANCH:
                end = a + (4 if slot else 2)
                break
            if kind == END_AFTER or len(ops) >= 256:
                end = a + 2
                break
            a += 2
            end = a
            if a in leaders:
                break
        blocks.append((start, end - start, ops))
    return blocks

# ------------------------------------------------------------------ output


def emit(images, out_dir, files):
    """images: [(tag, file, base, image, blocks)]; tag '' is the boot program, 'oNN_' an overlay."""
    os.makedirs(out_dir, exist_ok=True)
    allb = [(tag, start, ln, ops) for tag, _, _, _, blocks in images for start, ln, ops in blocks]
    per = (len(allb) + files - 1) // files
    head = ('/* Generated by tools/sh2recomp.py from the user\'s disc. Do not edit, do not commit. */\n'
            '#include "sh2_ops.h"\n#define X(op, pc) sh2_exec_body(c, (op), (pc), 0)\n'
            '/* stop where the interpreter would (end of the slice, interrupt state changed) */\n'
            '#ifdef FH_EXACT_SLICE\n'
            '#define STOP(a, k) if (c->cycles >= sh2_slice_until || sh2_irq_dirty) '
            '{ c->pc = (a) + 2; sh2_native_ran = (k); return; }\n'
            '#define Y(op, a, k) X(op, a); STOP(a, k)\n'
            '#define Z(op, a, k) X(op, a); sh2_irq_dirty = 1; STOP(a, k)\n'
            '#else\n'
            '#define Y(op, a, k) X(op, a)\n'
            '#define Z(op, a, k) do { X(op, a); sh2_irq_dirty = 1; c->pc = (a) + 2; sh2_native_ran = (k); return; } while (0)\n'
            '#endif\n\n')
    for fi in range(files):
        chunk = allb[fi * per:(fi + 1) * per]
        path = os.path.join(out_dir, 'native_%02d.c' % fi)
        lines = [head]
        for tag, start, ln, ops in chunk:
            lines.append('void fhn_%s%08x(sh2_t *c)\n{\n' % (tag, start))
            for k, (a, op) in enumerate(ops):
                if k == len(ops) - 1:
                    lines.append('    X(0x%04x, 0x%08xu);\n' % (op, a))
                elif op & 0xF0FF in (0x400E, 0x4007):     # ldc Rm,SR / ldc.l @Rm+,SR
                    lines.append('    Z(0x%04x, 0x%08xu, %d);\n' % (op, a, k + 1))
                else:
                    lines.append('    Y(0x%04x, 0x%08xu, %d);\n' % (op, a, k + 1))
            lines.append('}\n\n')
        write_if_changed(path, ''.join(lines))
    tab = ['/* Generated by tools/sh2recomp.py from the user\'s disc. Do not edit, do not commit. */\n',
           '#include "native.h"\n\n']
    for tag, start, ln, ops in allb:
        tab.append('void fhn_%s%08x(sh2_t *c);\n' % (tag, start))
    ovl = []
    for tag, fname, base, image, blocks in images:
        arr = 'fh_native_blocks' if not tag else 'fh_native_%sblocks' % tag
        tab.append('\n%sconst fh_native_block_t %s[] = {\n' % ('' if not tag else 'static ', arr))
        for start, ln, ops in blocks:
            tab.append('    {0x%08xu, %d, %d, fhn_%s%08x},\n' % (start, ln, len(ops), tag, start))
        if not blocks:
            tab.append('    {0, 0, 0, 0},\n')
        tab.append('};\n')
        crc = zlib.crc32(image) & 0xFFFFFFFF
        if not tag:
            tab.append('const int fh_native_block_count = %d;\n' % len(blocks))
            tab.append('const uint32_t fh_native_image_addr = 0x%08xu, fh_native_image_size = %du, '
                       'fh_native_image_crc = 0x%08xu;\n' % (base, len(image), crc))
        else:
            ovl.append('    {"%s", 0x%08xu, %du, 0x%08xu, %s, %d},\n' % (fname, base, len(image), crc, arr, len(blocks)))
    tab.append('\nconst fh_native_overlay_t fh_native_overlays[] = {\n')
    tab += ovl or ['    {0, 0, 0, 0, 0, 0},\n']
    tab.append('};\nconst int fh_native_overlay_count = %d;\n' % len(ovl))
    write_if_changed(os.path.join(out_dir, 'native_table.c'), ''.join(tab))


def write_if_changed(path, text):
    if not os.path.exists(path) or open(path).read() != text:
        with open(path, 'w') as f:
            f.write(text)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--disc', required=True)
    ap.add_argument('--symbols', action='append', default=[])
    ap.add_argument('--seeds', action='append', default=[])
    ap.add_argument('--out', required=True)
    ap.add_argument('--files', type=int, default=32)
    ap.add_argument('--overlay', action='append', default=[], metavar='FILE@ADDR',
                    help='also recompile this disc file as code loaded at ADDR (repeatable)')
    a = ap.parse_args()

    read = open_disc(a.disc)
    name, base, image = boot_program(read)
    ovl_seeds = {}
    seeds = set()
    for p in a.symbols:
        if not os.path.exists(p):
            continue
        for line in open(p):
            t = line.split()
            if len(t) >= 2 and t[1] == 'f' and t[0].startswith('0x'):
                seeds.add(int(t[0], 16))
    for p in a.seeds:
        if not os.path.exists(p):
            continue
        for line in open(p):
            t = line.split('#')[0].split()
            if len(t) == 1:
                seeds.add(int(t[0], 16))
            elif len(t) == 2:                       # "FILE ADDR": an entry seen in an overlay
                ovl_seeds.setdefault(t[0].upper(), set()).add(int(t[1], 16))
    blocks = analyse(image, base, seeds)
    images = [('', name, base, image, blocks)]
    n = sum(len(b[2]) for b in blocks)
    print('sh2recomp: %s at %08x, %d bytes: %d seeds, %d blocks, %d instructions'
          % (name, base, len(image), len(seeds), len(blocks), n))
    files = {e[0].upper(): e for e in root_files(read)}
    for k, spec in enumerate(a.overlay):
        fname, addr = spec.split('@')
        e = files.get(fname.upper())
        if not e:
            print('sh2recomp: overlay %s not on this disc, skipped' % fname)
            continue
        img = read_file(read, e)
        ob = int(addr, 16)
        # the first word is the overlay's id (0x80000000 | n); code starts after it
        sd = {ob + 4} | ovl_seeds.get(fname.upper(), set())
        # a jump table may open the file: mov.l @(disp,PC),Rn; jmp @Rn; nop, every 6 bytes
        o = 4
        while o + 6 <= len(img):
            w = struct.unpack('>3H', img[o:o + 6])
            if w[0] >> 12 != 0xD or w[1] != (0x402B | (w[0] & 0x0F00)) or w[2] != 0x0009:
                break
            sd.add(ob + o)
            o += 6
        # overlay functions are mostly reached through pointer tables in its data: take every
        # aligned word that points inside the file at a valid instruction
        for o in range(4, len(img) - 3, 4):
            v = struct.unpack('>I', img[o:o + 4])[0]
            if ob + 4 <= v < ob + len(img) - 1 and not v & 1:
                if classify(struct.unpack('>H', img[v - ob:v - ob + 2])[0])[0] != INVALID:
                    sd.add(v)
        bl = analyse(img, ob, sd)
        images.append(('o%02d_' % k, fname.upper(), ob, img, bl))
        print('sh2recomp: %s at %08x, %d bytes: %d seeds, %d blocks, %d instructions'
              % (fname, ob, len(img), len(sd), len(bl), sum(len(b[2]) for b in bl)))
    emit(images, a.out, a.files)


if __name__ == '__main__':
    sys.exit(main())
