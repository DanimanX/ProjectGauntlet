# ProjectGauntlet recomp — Thunder Force V (Sega Saturn) for PC

Native PC static recompilation of **Thunder Force V** (Sega Saturn, Japan `T-1811G`),
built on the ProjectGauntlet decompilation in this repository.

> **Bring your own disc.** Nothing from the game is included. You need your own
> original disc dumped to `.cue/.bin` (or `.iso`). Target release: Japan `T-1811G`
> (`0KERNEL.BIN`, crc32 `381d7ece`).

<p align="center"><img src="../assets/recomp_demo.gif" alt="Thunder Force V running natively with the live M2 ShotTriggers functional gadget bezel" width="720" /></p>

## Features & Enhancements

- **Host & Display**: SDL3 desktop window (SDL2 handheld & Nintendo Switch options via `-DFH_SDL2=ON` + Turbo Switch Vulkan),
  in-game configuration menu (`Esc`/`Tab`), 4:3 Original / Integer / Full Screen / 16:9
  Widescreen aspect modes, FPS overlay, 2-gamepad support, and automatic disc identification.
- **Functional 16:9 M2 ShotTriggers Gadget Bezel (`gauntlet_16x9`)**: procedurally generated dark industrial chassis (`tools/gen_m2_bezel.py`)
  with 10 live RAM & controller telemetry gadgets (`src/host/bezel.cpp`, `src/host/telemetry.h`):
  - **Left Wing**: `MISSION` (`0x0608BE0C`/`18`/`24`: stage, codename, timer, `BOSS`/phase), `ARMAMENT` (`0x060C57E0`: 5 color-coded weapon cards), `THRUST` (`0x060BCF36`: 25%–100% engine LEDs), `CRAW UNIT` (`0x060BCF1E`/`0x060C57FC`: 3 pod cores), and `SHIP STOCK` (`0x060C57DC`: vector RVR-01 silhouettes + integrity bar).
  - **Right Wing**: `SCORE / RATE` (`0x0608BE1C`/`20`: 9-digit live score, Hi-Score, `/S` rate + 32-bar sparkline), `OVER WEAPON` (`0x060C57DE` + surge: 16-segment reactor + `OVER DRIVE!`), `THREAT / BOSS` (animated hazard-striped `BOSS ALERT`/`CRITICAL!` banner), `INPUT MONITOR` (live 8-way arcade stick + Saturn 6-button + L/R/ST display), and `SYSTEM` status.
- **Saturn Machine**: dual Hitachi SH-2 (Master + Slave SH-2 with full HLE boot and `MINIT`/`SINIT`
  synchronization), SCU + DSP, SMPC, CD block HLE (with Fast CD Loading toggle), VDP1/VDP2
  software reference renderer (including 704×240 hi-res titles and 352×224 gameplay), SCSP +
  Musashi 68000 sound driver, and 28-track CD-DA playback — no BIOS required (real BIOS optional).
- **Native Recompiled Code**: `tools/sh2recomp.py` statically recompiles `0KERNEL.BIN` plus
  overlays (`TITLE.BIN`, `OPENING.BIN`, `GAME.BIN`, `RVR01.BIN`, `S00.BIN`, `S01.BIN`) to C at
  build time for both SH-2 CPUs.
- **GPU Compute Video & Re:Frame Next-Gen Pipeline (SDL_GPU / Vulkan SPIR-V & Metal MSL)**:
  - **Original Mode (bit-exact)**: VDP1 and VDP2 redrawn at **1×–8×** internal resolution on compute shaders, optional **xBR**, **CRT** shader, and **FMV smoothing**; falls back automatically to software rendering (`--software-video`).
  - **Per-Primitive HD PBR Texture Packs**: VDP1 sprites/polygons hashed individually (`textures/<hash>.png`, `_albedo.png`, `_normal.png`, `_roughness.png`, `_metallic.png`, `_emissive.png` + optional `textures/materials.ini`), automatic heuristic PBR material classifier + procedural Sobel normal synthesis, and per-sprite RGBA PNG dumper (`--dump-textures DIR` with `manifest.csv`).
  - **Real-Time HD PBR, Ray Tracing & Path Tracing**: 2.5D/3D scene & dynamic emissive light extraction from VDP1/VDP2 + Work RAM telemetry, `32×24` spatial acceleration grid, Cook-Torrance GGX PBR, ray-traced soft shadows & glossy reflections, 1–2 bounce stochastic Path Traced Global Illumination, SVGF-lite temporal/spatial denoiser, emissive bloom, and ACES filmic tonemapping (`F8` toggles Original vs Next-Gen, `F9` cycles modes).
- **Adaptive PI Audio & Remaster DSP**: smooth PI dynamic rate resampling + click-free underrun recovery ramps (`0` underruns), optional mastering chain on the SCSP mix (DC block, 3-band EQ, exciter,
  bass-safe stereo widening, light plate reverb, soft limiter) with 20 ms crossfade, plus
  `music/trackNN.flac|ogg|wav` CD-DA soundtrack replacement.
- **Save States & Rebinding**: 10 save state slots (`F2`/`F4`, `F6`/`F7`) stored in
  `states/gauntlet-{bios|hle}-N.pgs`, and full keyboard + gamepad rebinding in the `INPUT` tab.

## Building

```bash
cmake -S recomp -B recomp/build -G Ninja \
  -DFH_DISC="/path/to/Thunder Force V (Japan).cue"
cmake --build recomp/build -j4
```

`FH_DISC` statically recompiles the boot kernel and game overlays to C from your disc;
without it the app falls back to the SH-2 interpreter.

## Running

```bash
recomp/build/projectgauntlet "/path/to/Thunder Force V (Japan).cue"
recomp/build/projectgauntlet --check disc.cue
recomp/build/projectgauntlet --bezel-preview out.bmp --lives 4 --weapon 2 --speed 3 --craw 3 --overweapon 0.88 --boss --score 1285400 --stage 3 --pad 6A7F
recomp/build/projectgauntlet disc.cue --interpret
recomp/build/projectgauntlet disc.cue --software-video
recomp/build/fhrun disc.cue --frames 2800 --verify
```

## Default Controls

| Key / Button | Saturn Pad / Action |
|---|---|
| Arrows, D-pad, Left Stick | D-pad |
| Enter, Start | Start |
| Z / X / C, South / East / R1 | A / B / C |
| A / S / D, West / North / L1 | X / Y / Z |
| Q / W, L2 / R2 | L / R |
| Esc / Tab, Select+Start, Guide | In-game menu |
| Q / E, L1 / R1 | Menu tabs |
| F11 | Fullscreen |
| F2 / F4 | Save / Load state (current slot) |
| F6 / F7 | Previous / Next state slot (0–9) |
| F8 / F9 | Toggle Original vs Next-Gen / Cycle Render Mode (Original, HD PBR, RT, PT) |
