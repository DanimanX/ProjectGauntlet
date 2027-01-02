<div align="center">
  <img src="assets/banner.png" alt="ProjectGauntlet — Thunder Force V Decompilation & Recompilation" width="100%" />

  # ProjectGauntlet

  [![Version](https://img.shields.io/badge/Release-v0.1.2-00B4D8?style=flat-square)](https://github.com/DanimanX/ProjectGauntlet/releases/tag/v0.1.2)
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
  <img src="assets/recomp_demo.gif" alt="ProjectGauntlet recomp v0.1.0: Stage 1 No Blue live 4K PBR + Path Tracing gameplay with the M2 ShotTriggers-style functional gadget bezel" width="720" />

  <sub>The native recomp (<a href="recomp/"><code>recomp/</code></a>) v0.1.0 running Stage 1 ("No Blue") live with the <strong>Re:Frame 4K PBR + Path Tracing GPU pipeline (60+ FPS)</strong> inside the <strong>M2 ShotTriggers-style 16:9 functional gadget bezel</strong>: Mission/Stage, 5-Weapon Armament cards, Thrust LEDs, 3 CRAW pods, RVR-01 Ship Stock, 9-digit Score + Sparkline, Over Weapon reactor, Boss Alert hazard banner, and live 8-way Arcade Stick + Saturn 6-button Input Monitor react every frame to Saturn Work RAM and controller input.</sub>

  <br/><br/>

  <img src="assets/recomp_menu.gif" alt="ProjectGauntlet v0.1.0 in-app VIDEO configuration menu" width="540" />

  <sub>In-app configuration menu (VIDEO, AUDIO, BEZEL, INPUT, SYSTEM) in <code>v0.1.0</code> cycling live Re:Frame controls: Render Mode, Output Resolution (1080p / 2K / 4K), and PBR Texture Tier.</sub>
</div>

---

## Re:Frame Next-Gen GPU Pipeline (1080p / 2K / 4K PBR, Ray Tracing & Path Tracing @ 60+ FPS)

<div align="center">
  <img src="assets/reframe_before_after.gif" alt="ProjectGauntlet Re:Frame Before vs After 4K Path Tracing wipe on live Stage 1 No Blue gameplay" width="760" />

  <sub>Live Before / After wipe captured directly from native Stage 1 ("No Blue") gameplay comparing <strong>Original 1997 Saturn (352×224)</strong> vs <strong>4K PBR Texture Pack + Path Tracing (97 FPS on Apple Metal)</strong>. Press <strong><code>F8</code></strong> to toggle Original vs Next-Gen or <strong><code>F9</code></strong> to cycle modes live.</sub>

  <br/><br/>

  <img src="assets/reframe_modes_showcase.png" alt="ProjectGauntlet Re:Frame 4-mode live Stage 1 comparison: Original, 1080p PBR, 2K RT, 4K PT" width="840" />

  <sub>Real Stage 1 gameplay across all 4 modes (Original 1997, 1080p HD PBR, 2K Ray Tracing, 4K Path Tracing) running at 60–235 FPS on Apple Metal &amp; Vulkan SPIR-V.</sub>

  <br/><br/>

  <img src="assets/reframe_menu_video.png" alt="ProjectGauntlet VIDEO menu with 4K Output Res, 4K PBR Texture Tier, Path Tracing, RT/PT Quality, Bloom, and Exposure" width="760" />

  <sub>Updated <code>VIDEO</code> tab with live controls for Render Mode (<code>Original</code> / <code>HD PBR</code> / <code>Ray Tracing</code> / <code>Path Tracing</code>), Output Res (<code>1080p</code> / <code>2K</code> / <code>4K</code>), PBR Texture Tier (<code>1080p</code> / <code>2K</code> / <code>4K</code>), RT/PT Quality, PBR Auto-Materials, Bloom/Glow, and Exposure.</sub>

  <br/><br/>

  **🎬 [Watch the 1080p Before &amp; After Next-Gen Trailer with Original Stage 1 OST (`assets/reframe_trailer.mp4`)](assets/reframe_trailer.mp4)**
</div>

### Verified Real-Time Performance (Live Stage 1 Combat, 274 Preloaded PBR Assets, Apple Metal)

| Output Resolution | PBR Texture Tier (GPU Atlas) | Ray Tracing | Path Tracing (GI + SVGF) |
|---|---|---:|---:|
| **1080p** (`1440×1080`) | **1080p** (`2048×2048` 4-layer) | **199.5 FPS** (`5.01 ms`) | **182.3 FPS** (`5.49 ms`) |
| **2K QHD** (`1920×1440`) | **2K** (`4096×4096` 4-layer) | **152.6 FPS** (`6.56 ms`) | **142.1 FPS** (`7.04 ms`) |
| **4K UHD** (`2880×2160`) | **4K** (`4096×4096` 512px Ultra) | **89.9 FPS** (`11.12 ms`) | **97.9 FPS** (`10.22 ms`) |

- **1080p / 2K / 4K Multi-Tier HD PBR Texture Packs (`textures/{1080p,2k,4k}/`)**: VDP1 sprites and 3D polygons are individually hashed (FNV-1a over VRAM + CRAM) and preloaded into a 4-layer GPU PBR atlas (`<hash>.png` / `_albedo.png`, `_normal.png`, `_roughness.png`, `_metallic.png`, `_emissive.png` + `materials.ini`). Use `--dump-textures DIR` to export unique RGBA PNG sprites with `manifest.csv` and [`recomp/tools/build_pbr_pack.py`](recomp/tools/build_pbr_pack.py) to generate 1080p, 2K, and 4K PBR packs from your dumped disc assets.
- **Decoupled Full-Res G-Buffer + Adaptive RT/PT + Joint-Bilateral Composite**: Full 1080p/2K/4K textures, volumetric cloud de-quantization, and animated Gerstner ocean waves run at full output resolution while ray-traced soft shadows, glossy reflections, and 1–2 bounce stochastic Path Traced Global Illumination trace and denoise (SVGF-lite) at adaptive resolution to stay locked above **60 FPS even at 4K**.
- **Cross-Platform & Bit-Exact Safe**: Runs natively on **Vulkan SPIR-V** (Linux, Windows, and Android `arm64-v8a` including Snapdragon Adreno & MediaTek Dimensity Mali/Immortalis) and **Apple Metal MSL** (macOS) via SDL3 `SDL_GPU`, while keeping 1× Original mode bit-exact and `--software-video` / older mobile GPU fallback intact.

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

## Functional 16:9 M2 ShotTriggers-Style Gadget Bezel

<p align="center">
  <img src="assets/bezel_m2_showcase.png" alt="ProjectGauntlet M2 ShotTriggers functional 16:9 gadget bezel during Deep Purple boss fight" width="820" />
</p>

`recomp/assets/bezel/gauntlet_16x9.jpg` + `gauntlet_16x9.ini` (procedurally generated
at 2× supersampling by [`recomp/tools/gen_m2_bezel.py`](recomp/tools/gen_m2_bezel.py))
frames the pure 4:3 Saturn viewport (`1440×1080` inside `1920×1080`) in a matte dark
industrial chassis with **10 modular live gadgets** inspired by **M2 ShotTriggers**
ports (`recomp/src/host/bezel.cpp`, `recomp/src/host/telemetry.h`):

| Wing | Gadget | Live RAM / Input Signal | Behavior |
|---|---|---|---|
| **Left** | **MISSION** | `0x0608BE0C` / `0x0608BE18` / `0x0608BE24` | Displays `STAGE 01..07`, official TF5 codename (`NO BLUE` .. `FATHER`), `LIVE`/`IDLE` badge, mission clock `MM:SS`, `BOSS`/phase indicator, and stage progress rail |
| **Left** | **ARMAMENT** | `0x060C57E0` (Active Weapon) | Stacked cards for all 5 weapons (`TWN`, `BCK`, `WAV`, `FRG`, `HNT`) showing color-coded `> EQUIPPED` / `> OVER WEAPON`, `STANDBY`, and `UNACQUIRED` states |
| **Left** | **THRUST** | `0x060BCF36` (Ship Speed) | Live `25% / 50% / 75% / 100%` engine output with 4 tactile LED blocks (`MAX` lights gold) |
| **Left** | **CRAW UNIT** | `0x060BCF1E` / `0x060C57FC` | Tracks `0/3`–`3/3` satellite pods (`U-01`..`U-03`), glowing emerald normally and gold during Over Weapon |
| **Left** | **SHIP STOCK** | `0x060C57DC` (Lives) | Reserve counter (`xN`), 5 vector RVR-01 Gauntlet fighter silhouettes, and 10-segment `INTEGRITY` bar (`NOMINAL` / `CAUTION` / `CRITICAL!`) |
| **Right** | **SCORE / RATE** | `0x0608BE1C` / `0x0608BE20` | 9-digit tabular live score, WRAM Hi-Score, real-time `SCORE RATE` (`/S`), and 32-bar rolling sparkline graph |
| **Right** | **OVER WEAPON** | `0x060C57DE` + Combat Surge | `STANDBY` / `CHARGING` / `OVER DRIVE!` badge, percentage readout, 16-segment color-graded reactor bar, and `POWER CLASS` |
| **Right** | **THREAT / BOSS** | `0x0608BE18` / Critical State | Animated yellow/black hazard-striped `BOSS ALERT` / `CRITICAL!` M2 warning banner + 12-segment `THREAT INDEX` meter |
| **Right** | **INPUT MONITOR** | Live Saturn Pad Word | Signature M2 8-way arcade stick (moving ball-top knob + directional LEDs) + Sega Saturn 6-button (`X Y Z` / `A B C` + `L`, `R`, `ST`) real-time display |
| **Right** | **SYSTEM** | Live Host State | `RAM FEED` lock status, `4:3 60HZ` video, `44.1K PI` adaptive audio, live `FRAME` counter, and activity strip |

Automatically hides on 4:3 / 3:2 displays (`aspect < 1.48`) and scales cleanly from 720p handhelds (Nintendo Switch) to 1080p/4K desktop monitors.

## Native Recomp Enhancements (`recomp/`)

All host improvements from FireHearth plus Thunder Force V-specific hardware & platform work are included out of the box:

- **Multi-Platform Builds (GitHub Releases)**:
  - **Desktop**: Linux `AppImage`, Windows `x64`, and macOS Universal (`arm64 + x86_64`) with SDL3 + Vulkan/Metal GPU compute shaders.
  - **PortMaster ARM64 Handhelds** (`RG_SDL2`, glibc 2.29+): locked **70+ FPS** in Stage 1 Sub-Boss (`71.6 FPS`) and Deep Purple (`76.8 FPS`) on Anbernic RG34XX (4× Cortex-A53 @ 1.704 GHz) via pre-decoded threaded SCU DSP, SCSP optimizations, and SH-2 spin-wait detection.
  - **Nintendo Switch (`.nro`)**: powered by [`turbo-switch-vulkan`](https://github.com/kkozhelin/turbo-switch-vulkan) (Mesa 26.2.3 NVK static `libvulkan.a` + `VK_NN_vi_surface` hardware-scaled `vkCmdBlitImage` presenter) with automatic SDL2 fallback.
- **Native SH-2 Static Recompilation** (`sh2recomp.py`): recompiles `0KERNEL.BIN` and overlays (`TITLE.BIN`, `OPENING.BIN`, `GAME.BIN`, `RVR01.BIN`, `S00.BIN`, `S01.BIN`) to C at build time for both Master and Slave SH-2 CPUs (**0 divergent / 0 stale blocks** across 3.59M verified blocks).
- **Full Saturn Hardware Fidelity for Thunder Force V**:
  - **SCU DSP**: pre-decoded computed-goto engine with accurate `JMP` 1-instruction branch delay slot and `CT0..CT3` post-increment suppression on explicit D1 writes so 3D polygon models (RVR-01 Gauntlet, carriers, and bosses) transform and render cleanly.
  - **VDP1 & VDP2**: bit-exact integer DDA/Bresenham rasterizer, accurate VBlank Erase (`VBE`) on swap, 704×240 hi-res titles and 352×224 gameplay, and 16.16 fixed-point `RBG0` with `KTCTL` coefficient tables (in both software and Vulkan GPU shaders).
  - **Dual SH-2 HLE Boot**: built-in Slave SH-2 boot (`CMD_SSHON`, Slave VBR `0x06000400`) and `SINIT`/`MINIT` synchronization (no BIOS required; real Saturn BIOS optional).
- **GPU Compute Video (SDL_GPU / Vulkan SPIR-V & optional Metal MSL)**: VDP1/VDP2 redrawn at **1×–8×** internal resolution, optional **xBR** upscaler, **HD texture packs** (`textures/<hash>.png`, `--dump-textures DIR`), **CRT** shader, and **FMV smoothing**; automatic software fallback (`--software-video`).
- **Adaptive PI Audio & Remaster DSP**: smooth PI dynamic rate resampling + click-free fade-out/fade-in recovery (**0 underruns** even during unlocked FPS or non-60 Hz displays), optional SCSP mastering chain (DC block, 3-band EQ, exciter, bass-safe stereo widening, light plate reverb, soft-clipping limiter), plus **CD-DA soundtrack replacement** (`music/trackNN.flac|ogg|wav`).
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
> `assets/banner.png` is an original illustration created for this repository, and
> `recomp/assets/bezel/gauntlet_16x9.jpg` is procedurally rendered by
> `recomp/tools/gen_m2_bezel.py`; neither is extracted from the game or contains game data.
