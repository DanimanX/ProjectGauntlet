<div align="center">
  <img src="assets/banner.png" alt="ProjectGauntlet — Thunder Force V Decompilation & Recompilation" width="100%" />

  # ProjectGauntlet

  [![Platform](https://img.shields.io/badge/Platform-Sega%20Saturn%20(SH--2)-1E40AF?style=flat-square)](#)
  [![Game](https://img.shields.io/badge/Game-Thunder%20Force%20V-0369A1?style=flat-square)](#)
  [![Language](https://img.shields.io/badge/Language-C%20%2F%20C%2B%2B%20%2F%20SH--2%20ASM-B91C1C?style=flat-square)](#)
  [![Target](https://img.shields.io/badge/Target-0KERNEL.BIN%20(0x06010000)-15803D?style=flat-square)](#)

  **Decompiling and statically recompiling *Thunder Force V* (サンダーフォースV) for the Sega Saturn.**

  [![X](https://img.shields.io/badge/X-%40DanimanX-000000?style=flat-square&logo=x&logoColor=white)](https://x.com/DanimanX)
  [![Web](https://img.shields.io/badge/Web-danimanx.org-1E40AF?style=flat-square&logo=firefoxbrowser&logoColor=white)](https://danimanx.org)
  [![GitHub](https://img.shields.io/badge/GitHub-DanimanX-181717?style=flat-square&logo=github&logoColor=white)](https://github.com/DanimanX)
</div>

---

<div align="center">
  <img src="assets/recomp_demo.gif" alt="ProjectGauntlet recomp: RVR-01 Gauntlet in Stage 1 with the live functional cockpit bezel" width="720" />

  <sub>The native PC recomp (<a href="recomp/"><code>recomp/</code></a>) running Stage 1 ("No Blue") in real time: the RVR-01 Gauntlet cockpit bezel's Shield Core, 5 Weapon Module LEDs, 3 CRAW sockets, Over Weapon Reactor, vertical Speed/Power bars, and Threat Beacon react live to Saturn Work RAM.</sub>

  <br/><br/>

  <img src="assets/recomp_menu.gif" alt="ProjectGauntlet in-app configuration menu" width="540" />

  <sub>In-app menu (VIDEO, AUDIO, BEZEL, INPUT, SYSTEM) over live Stage 1 gameplay.</sub>
</div>

Static decompilation and native PC static recompilation workspace for **Thunder Force V**
on the **Sega Saturn** (Dual Hitachi SH-2, big-endian, 1997, Technosoft).

The project follows the same closed-loop methodology as
[FireHearth](https://github.com/DanimanX/FireHearth): static analysis in
**Ghidra 12.1.4** (`SuperH:BE:32:SH-2`) feeding an iterative decompilation and
verification loop, paired with a native PC static SH-2 recompiler and modern
SDL3/Vulkan Saturn host (`recomp/`).

> **Status: 100.0% of `0KERNEL.BIN` decompiled to C · 0 errors in SHC 5.0r32 and GCC · reproducible SH-2 link · `GAME.BIN` analyzed in Ghidra · native PC recomp playable.**
> Ghidra recovers **283 functions** (`25 622` code bytes) in the Japan boot kernel
> (`0KERNEL.BIN`, loaded at `0x06010000`) and **825 functions** (`119 918` code bytes)
> in `GAME.BIN` (`0x06020000`, exported to [`config/game_symbols.txt`](config/game_symbols.txt)
> and documented in [`docs/SUBSYSTEMS.md`](docs/SUBSYSTEMS.md)). All **283 / 283**
> `0KERNEL.BIN` functions compile with **0 errors** under both modern `sh-elf-gcc 13`
> (`make verify`) and Hitachi **SHC 5.0r32** (`make verify SHC=1`), and `make build`
> links them reproducibly into `build/1ST_READ.elf` and `build/1ST_READ.BIN`.
>
> **Compiler identification ([`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md)):** Fingerprinting
> all 283 functions of `0KERNEL.BIN` confirms **Hitachi SHC** linked against
> **`GFS_SBL Version 2.10`** (`r3` is the first scratch register in **57.7%** of functions,
> **83.9%** of `rts` delay slots are filled, `r14` frame pointers are 0, and
> `tools/find_tu_bounds.py` recovers **76 translation units** with 1023/1023 pool
> references inside their own TU). Verified `MATCHING` functions from `src/core/` are
> also wired into [`recomp/src/machine/decomp_bridge.c`](recomp/src/machine/decomp_bridge.c)
> and checked block-by-block against the SH-2 interpreter (`fhrun --verify`, **0 divergences**).
>
> The native PC recompilation (`recomp/`) statically recompiles `0KERNEL.BIN` plus
> the major game overlays (`TITLE.BIN`, `OPENING.BIN`, `GAME.BIN`, `RVR01.BIN`,
> `S00.BIN`, `S01.BIN`) — over **244 000 SH-2 instructions** — running **87.3%** of
> Master SH-2 instructions and **99.85%** of Slave SH-2 instructions as native C code.
>
> No game binary is in the repository: `baserom/` is git-ignored by construction.
> Supply your own legally dumped disc image.

<!-- coverage:start -->
### Decompilation progress — Thunder Force V

**100.0% decompiled to C · 15 functions verified byte-exact**

`########################################`

| | functions | code bytes | % of code in functions |
|---|---:|---:|---:|
| Decompiled to C | 283 / 283 | 25622 / 25622 | **100.0%** |
| …of which byte-exact (MATCHING) | 15 | 194 | 0.8% |
| **Remaining** | 0 | 0 | **0.0%** |

Verifier: 15 byte-identical · 102 need review (DIFFERS) · 0 errors.
<!-- coverage:end -->

---

## Disc versions

| `VERSION` | Disc | Boot Executable | Load Address |
|---|---|---|---|
| `japan` | Technosoft, 1997 (`T-1811G`, `V1.002`) | `0KERNEL.BIN` (`crc32 381d7ece`, `28c991b6…`) | `0x06010000` |

## Functional 16:9 Cockpit Bezel

`recomp/assets/bezel/gauntlet_16x9.jpg` + `gauntlet_16x9.ini` frames the 4:3 Saturn
display inside an illustrated **RVR-01 Gauntlet** cockpit HUD whose side panels are
**fully functional** and driven by live Saturn Work RAM every frame (`recomp/src/host/telemetry.h`):

| Panel Element | Live RAM Signal | Behavior |
|---|---|---|
| **Shield / Ship Core** (top-left) | `0x060C57DC` (Lives) | Glows electric cyan at 3+ lives, cobalt at 2, pulsing red critical warning at 1 life, with orbital life pips |
| **5 Weapon Module Sockets** (mid-left) | `0x060C57DE` (Weapon) | Distinct LED colors for Twin Shot, Back Shot, Wave, Free Range, and Hunter; active weapon wears a glowing halo and flares on switch |
| **3 CRAW Satellite Sockets** (bottom-left) | `0x060BCF1E` (CRAW) | Illuminate with orbiting cyan plasma rings matching active CRAW units |
| **Over Weapon Reactor Core** (top-right) | `0x060C57E0` / `0x0608BE1C` | Amber-cyan reactor core that surges with expanding golden-white plasma rings during Over Weapon / high combat energy |
| **Vertical Telemetry Bar Bay** (mid-right) | `0x060C57E8` (Speed) & Energy | Dual 12-segment glowing LED gauges displaying Ship Speed (25%–100%) and Reactor Power |
| **Threat / Boss Beacon** (bottom-right) | Alert / Damage state | Calm amber standby during normal flight; intense crimson hazard strobe on hit or critical alert |

## Native Recomp Enhancements (`recomp/`)

All host improvements from FireHearth are included out of the box:

- **Native SH-2 Static Recompilation** (`sh2recomp.py`): recompiles `0KERNEL.BIN` and overlays (`TITLE.BIN`, `OPENING.BIN`, `GAME.BIN`, `RVR01.BIN`, `S00.BIN`, `S01.BIN`) to C at build time for both Master and Slave SH-2 CPUs.
- **Full Saturn Hardware Fidelity for Thunder Force V**:
  - **SCU DSP**: accurate `JMP` 1-instruction branch delay slot and `CT0..CT3` post-increment suppression on explicit D1 writes so 3D polygon models (RVR-01 Gauntlet and carrier ships) transform and render cleanly.
  - **VDP1 & VDP2**: VBlank Erase (`VBE`) during manual-change VBlank, 704×240 hi-res titles and 352×224 gameplay, and 16.16 fixed-point `RBG0` with `KTCTL` coefficient tables (in both software and Vulkan GPU shaders).
  - **Dual SH-2 HLE Boot**: built-in Slave SH-2 boot (`CMD_SSHON`, Slave VBR `0x06000400`) and `SINIT`/`MINIT` synchronization (no BIOS required; real Saturn BIOS optional).
- **GPU Compute Video (SDL_GPU / Vulkan SPIR-V & optional Metal MSL)**: VDP1/VDP2 redrawn at **1×–8×** internal resolution, optional **xBR** upscaler, **HD texture packs** (`textures/<hash>.png`, `--dump-textures DIR`), **CRT** shader, and **FMV smoothing**; automatic software fallback (`--software-video`).
- **Audio Remaster DSP Engine**: optional mastering chain on the SCSP mix (DC block, 3-band EQ, exciter, bass-safe stereo widening, light plate reverb, soft-clipping limiter) loudness-matched to Original SCSP with 20 ms crossfade, plus **CD-DA soundtrack replacement** (`music/trackNN.flac|ogg|wav`).
- **Modern UX**: 4:3 / Integer / Full Screen / 16:9 Widescreen aspect modes, Fast CD Loading toggle, 10 Save State slots (`F2`/`F4`, `F6`/`F7`), full keyboard + 2-gamepad input rebinding, FPS overlay, and in-app configuration menu (`Esc`/`Tab`).

## Architecture

```
baserom/japan/ (user-owned .cue/.bin)
   │  tools/extract_disc.py          system area → IP.BIN
   │                                 ISO root    → 0KERNEL.BIN (1ST_READ.BIN @ 0x06010000)
   ▼
baserom/japan/1ST_READ.BIN
   │  tools/ghidra/bootstrap.sh      Ghidra import + Saturn memory map
   ▼
Ghidra project ──► config/symbols.txt ──► tools/split_binary.py ──► asm/
   │
   ▼
src/ (283 C functions) ──► sh-elf-gcc ──► build/1ST_READ.elf ──► tools/verify_func.py
   │
   └──► recomp/ (CMake + sh2recomp.py) ──► recomp/build/projectgauntlet (Native PC App)
```

## Target hardware

| Component | Detail |
|---|---|
| Main CPUs | 2 × Hitachi **SH7604** (SH-2), 32-bit RISC, big-endian, 16-bit opcodes, delay slots |
| Sound CPU | MC68EC000 + SCSP (512 KB sound RAM) + 28 CD-DA tracks |
| Work RAM | Low 1 MB @ `0x00200000`, High 1 MB @ `0x06000000` |
| CD Block | `0x05800000` |
| VDP1 / VDP2 | `0x05C00000` / `0x05E00000` |
| SCU (+DSP) | `0x05FE0000` |
| Boot image | `IP.BIN` (system area) → `0KERNEL.BIN` loaded at **`0x06010000`** |

## Quick start

```bash
# 1. Extract IP.BIN + 0KERNEL.BIN from your own Thunder Force V (Japan) disc
make extract DISC="baserom/japan/Thunder Force V (Japan).cue" VERSION=japan
make check   VERSION=japan

# 2. Build and verify the SH-2 C decompilation
make build
make verify
make coverage

# 3. Build the native PC recompilation (recomp/)
cmake -S recomp -B recomp/build -G Ninja \
  -DFH_DISC="$(pwd)/baserom/japan/Thunder Force V (Japan).cue"
cmake --build recomp/build -j4

# 4. Run Thunder Force V natively on PC
recomp/build/projectgauntlet "baserom/japan/Thunder Force V (Japan).cue"
```

See [`recomp/README.md`](recomp/README.md) for all runtime options, controls, bezel preview flags, and GPU/Audio configuration.

## Repository language

Everything in this repository is written in **English**: documentation, code comments,
identifiers, UI menus, tool output, and commit messages.

## Legal notice

> [!IMPORTANT]
> This project contains no game code, ROMs, or assets. *Thunder Force V* is
> © Technosoft / Sega. All target binaries must be dumped by the end user from
> their own legally acquired disc, exclusively for preservation, study, and
> research. Do not commit disc images or extracted binaries: `baserom/` is
> git-ignored by construction.
>
> `assets/banner.png` and `recomp/assets/bezel/gauntlet_16x9.jpg` are original
> AI-generated illustrations created for this repository; they are not extracted
> from the game and contain no game data.
