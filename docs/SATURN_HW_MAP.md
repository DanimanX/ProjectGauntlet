# Sega Saturn — hardware and memory map (decompilation reference)

> Primary source: the project configuration and the observed binary.
> Addresses marked *(verify)* are the commonly documented ones but have
> **not** been cross-checked against the Sega hardware manual; do not build
> structures on them until the binary confirms them.

## 1. CPU

| | |
|---|---|
| Core | Hitachi **SH7604** (SH-2), two units (master/slave) |
| ISA | SH-2, 32-bit RISC, **big-endian**, 16-bit opcodes |
| Registers | `r0`–`r15`, `pr`, `gbr`, `sr`, `mach/macl`, `vbr` |
| Memory | 32-bit address space; the Saturn bus decodes 29 significant bits |
| Cache | 4 KB per CPU; *cache-through* mirror at `0x20000000` |
| Quirk | **delay slots** on `bra`, `bsr`, `bt/s`, `bf/s`, `jmp`, `jsr`, `rts` |

### Calling convention (Sega SDK)

- `r4`–`r7`: arguments 1–4; the rest on the stack.
- `r0`: return value; also the implicit index register for `@(r0,rn)` and
  `gbr`-relative addressing.
- `r1`–`r3`: volatile scratch.
- `r8`–`r13`: *callee-saved*.
- `r14`: frame pointer (when not built with `-fomit-frame-pointer`).
- `r15`: stack pointer.
- `pr`: return address; typical prologue `sts.l pr,@-r15` … epilogue
  `lds.l @r15+,pr` + `rts` + delay slot.

### Addressing patterns worth recognising in a disassembly

| Pattern | Meaning |
|---|---|
| `mov.l @(disp,pc),rn` | load a literal from the pool (offset = `disp*4 + 4` from the instruction's PC) |
| `mov.l rn,@(disp,pc)` | write into a literal pool (rare in game code) |
| `mov.l @(r0,rn),rm` | array/struct access indexed by `r0` |
| `mov.l @(disp,gb),rm` | `gbr`-relative access (globals) |
| `bra` / `bf` / `bt` | 12-bit relative branch (`disp*2 + 4`) |
| `braf` / `bsrf` | branch relative to `rn` (28 bits) |

Literal pools are 4-byte aligned; a disassembler must stop at the pool and
emit it as `.long`, not as instructions.

## 2. Physical memory map

| Range | Block | Notes |
|---|---|---|
| `0x00000000`–`0x0007FFFF` | BIOS ROM (512 KB) | Saturn vectors and bootstrap |
| `0x00100000`–`0x0010007F` | SMPC | *(verify)* register window size |
| `0x00200000`–`0x002FFFFF` | Low Work RAM (1 MB) | 16-bit bus |
| `0x05800000`–`0x05800FFF` | CD Block | *(verify)* window extent |
| `0x05A00000`–`0x05A7FFFF` | SCSP sound RAM (512 KB) | |
| `0x05B00000`–`0x05B00FFF` | SCSP registers | *(verify)* |
| `0x05C00000`–`0x05C7FFFF` | VDP1 VRAM (512 KB) | |
| `0x05C80000`–`0x05CBFFFF` | VDP1 frame buffer (256 KB) | |
| `0x05D00000`–`0x05D000FF` | VDP1 registers | 16-bit |
| `0x05E00000`–`0x05E7FFFF` | VDP2 VRAM (512 KB) | |
| `0x05F00000`–`0x05F7FFFF` | VDP2 color RAM | 4 KB real, mirrored |
| `0x05F80000`–`0x05F800FF` | VDP2 registers | 16-bit |
| `0x05FE0000`–`0x05FE0FFF` | SCU + SCU DSP | *(verify)* |
| `0x06000000`–`0x060FFFFF` | High Work RAM (1 MB) | 32-bit bus |
| `0x20000000`+ | *cache-through* mirror | mask with `addr & 0x1FFFFFFF` to resolve |

The boot executable is loaded at **`0x06004000`** by the `IP.BIN`
bootstrap. Its cache-through mirror is `0x26004000`; when normalising
symbols and references, always apply `addr & 0x1FFFFFFF`.

### Usage notes

- VDP1/VDP2 are 16-bit peripherals: their registers are read and written as
  `u16`.
- The SCU and its DSP are 32-bit.
- Low Work RAM is visible to both CPUs; slave access needs SCU
  synchronisation (semaphores/IRQ), and nothing wider than an aligned
  32-bit access is atomic in hardware.

## 3. Boot chain (how the entry point is found)

1. The BIOS reads sector 0 of the disc → the `IP.BIN` header
   (`SEGA SEGASATURN`, see [`DISC_FORMAT.md`](DISC_FORMAT.md)).
2. The `IP.BIN` bootstrap loads the boot executable from ISO9660 to
   `0x06004000` and jumps to its entry.
3. Two layouts are seen on Saturn titles — which one applies is decided by
   `make check` on the real disc:
   - code from byte 0, entry `0x06004000`;
   - a `0x1000`-byte header (often a copy of the IP header) and real code at
     `0x06005000`.
4. The game normally installs its own SH-2 vector table in `VBR` (often
   inside High Work RAM) and configures SCU/VDP interrupts.

Do not assume either layout: `tools/check_baserom.py` reports the offsets
where the magic appears and the instruction density.

Measured for this title: no `SEGA SEGASATURN` copy in the first `0x4000`
bytes, so the entry is `0x06004000`.

## 4. Interrupts and peripherals relevant to decompilation

- **V-Blank / H-Blank / V-Blank-IN**: the game's main timing; the handler
  usually advances frame counters and kicks VDP work.
- **SCU DSP**: sprite transform/sort routines; if the game uses it, the DSP
  runs its own microcode (document separately).
- **SMPC**: reset, clock, controllers; commanded through `COMREG`.
- **CD Block**: overlay loading and audio streaming; the entry point for
  locating modules that are loaded into RAM and are not in the boot
  executable.

## 5. Checking that the map is right

Before trusting the Ghidra blocks, confirm in the binary:

1. References to `0x05C…` / `0x05E…` / `0x05F…` with small displacements
   (VDP register accesses).
2. `mov.l @(disp,pc)` literals in `0x0600xxxx` (RAM pointers).
3. Writes to `0x05FE…` near the entry (SCU initialisation).
4. Any `0x2xxxxxxx` value: normalise with `SAT_PHYS` before labelling.
