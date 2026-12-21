# ProjectGauntlet — TODO & Goals

## Active Goals (Next Milestone — v0.0.4)

### Goal 1: Fix Audio When FPS Is Not Synchronized (Audio Resampling / Underrun Smoothing)
- **Problem:** When emulation runs below 60 FPS (e.g., 48–55 FPS on heavy boss scenes on 1.7 GHz handhelds) or display refresh doesn't match 59.94 Hz, the fixed 44.1 kHz SCSP audio queue underruns or stutters/crackles.
- **Tasks:**
  - Implement dynamic rate control / adaptive audio resampling (adjusting playback rate gently by ±1–5% based on SDL audio queue fill level) so audio stays smooth without pops/underruns when FPS fluctuates.
  - Add soft fade-out/fade-in (zero-crossing / ramp) on buffer underrun instead of hard silence clicks.
  - Decouple audio pacing cleanly on `RG_SDL2` handhelds so minor frame-time spikes never drop frames or starve the SCSP ring buffer.
  - Verify 0 audio underruns / clicks across Stages 1–7, Sub-Bosses, and Deep Purple on Anbernic RG34XX (1.704 GHz) and TrimUI Smart Pro (2.0 GHz).

### Goal 2: Further Optimize Boss & Sub-Boss FPS Drops (Lock 60 FPS even @ 1.7 GHz)
- **Baseline measured on Anbernic RG34XX (Allwinner H700, 4× Cortex-A53 @ 1704 MHz, AOT):**
  - Boot/Title/Course (`704x480`): **121.3 FPS** (`8.25 ms/f`)
  - Stage 1 Combat (normal): **96.2 FPS** (`10.40 ms/f`)
  - Stage 1 Underwater: **65.4 FPS** (`15.28 ms/f`)
  - Stage 1 Boss (`Deep Purple`): **55.3 FPS** (`18.07 ms/f`) — VDP1 `3.29–3.40 ms/f`, VDP2 `4.04–4.06 ms/f` (async)
  - Stage 1 Sub-Boss (water serpent + splash): **50.5 FPS** (`19.79 ms/f`) — VDP1 `3.14 ms/f`, VDP2 `3.71 ms/f` (async)
- **Tasks:**
  - Profile the remaining ~14–15 ms of SH-2 time during Stage 1 Sub-Boss and Deep Purple via `fhrun --interp-map` and hot-PC sampling:
    - Detect any uncaught SH-2 spin-wait / VBlank polling loops in `check_sgl_idle()` ([recomp/src/machine/native.c](recomp/src/machine/native.c)) so `sh2_cpl = 1020` never wastes cycles spinning.
    - Add missing AOT seeds for the remaining ~0.9% interpreted code in `S01.BIN..S07.BIN` (`recomp/data/native_seeds_jp.txt`).
    - Optimize hot SH-2 block dispatch / memory access / SCU DSP / SCSP paths to shave ~3.5 ms/frame and lock 60+ FPS on Sub-Boss and all 7 Stage Bosses even at 1.704 GHz.

## Completed in v0.0.3
- [x] **Fixed VDP1 boss/polygon visual glitches** ([recomp/src/machine/vdp1_raster.c](recomp/src/machine/vdp1_raster.c), [recomp/src/machine/vdp1.c](recomp/src/machine/vdp1.c)):
  - Replaced buggy `x_acc >> 20` / `y_acc >> 20` / `u_acc >> 20` / `gr_s` fixed-point approximations with 100% bit-exact integer quotient-remainder DDA/Bresenham stepping (fixed **5,759 corrupted pixels/frame** on Stage 1 sub-boss & Deep Purple -> 0 pixels different from reference `4d21223`).
  - Fixed VDP1 VBE (`TVMR & 8`) in `vdp1_vblank_in` so it only erases `draw_fb` on an actual framebuffer swap (`changed == 1`), eliminating the lower-framebuffer (`y=45..223`) cutout bug on heavy boss frames.
  - Raised ARM64 `sh2_cpl` from `638` to `1020` (`(cpl * 3) / 5`) so heavy bosses never miss VBlank submission deadlines while maximizing ARM64 FPS headroom.
  - Fixed `#ifdef FH_SDL2` -> `#ifdef RG_SDL2` typo in [recomp/src/host/main.cpp](recomp/src/host/main.cpp) so VSync is actually disabled on SDL2 handhelds (preventing 45–59 FPS from snapping down to 30 FPS).
- [x] **Implemented VDP2 Line Color Screen (`LNCLEN`) & GPU shader sync** ([recomp/src/machine/vdp2.c](recomp/src/machine/vdp2.c), [recomp/src/gpu/shaders/vdp2_compose.comp](recomp/src/gpu/shaders/vdp2_compose.comp)):
  - Implemented `LNCLEN` (`0xE8`) + `LCTAU/LCTAL` (`0xA8/0xAA`) in CPU VDP2 and Vulkan `vdp2_compose.comp` (restores atmospheric horizon mist gradient on RBG0 ocean in Stage 1, Deep Purple, and Stage 2).
  - Synced unsigned `KAst` RBG0 coefficient table fix into `vdp2_compose.comp` and added `vdp2_sync()` in `fhgpu.cpp` (0 GPU vs CPU pixel differences in gameplay).
- [x] **Optimized VDP1 rasterization (16-strip 4-thread parallel, ~3.1–3.4 ms/f on RG34XX H700)**:
  - Enabled 1x fast paths for User Clipping Inside (`cmd_mode & 0x400`), Gouraud shading (with per-command flat-Gouraud pre-shaded 16-entry LUT), half-luminance (`ccalc == 2`), half-transparent (`ccalc == 3`), and `memset` solid rectangles.
  - Added direct command-level `v1_draw_cmd_1x()` + 16-strip work-stealing 4-thread VDP1 pool (`emu_thr` + 3 workers) with 100% bit-exact painter's order.
- [x] **Optimized VDP2 compositor (~2.9–4.0 ms/f async on RG34XX H700, bit-exact)**:
  - Replaced `/ 32` with SWAR `>> 5` blending, skipped no-op `ratio == 0` blends and `(0,0,0)` color offsets, and tracked `cram_dirty` to skip redundant `vdp2_build_cram_lut()`.
  - Shrunk `px_t` from 12 bytes to 8 bytes with compact `width` stride (`16.5 KB` for 6 layers at 352px, fitting in Cortex-A53's 32 KB L1D cache), plus empty tile-row skipping, 64-bit sprite zero-skipping, and empty-layer omission.
- [x] **Knulli / Anbernic RG34XX PortMaster support & Docker ARM64 cross-build script** ([recomp/packaging/portmaster/ProjectGauntlet.sh](recomp/packaging/portmaster/ProjectGauntlet.sh), [recomp/packaging/portmaster/build_arm64_docker.sh](recomp/packaging/portmaster/build_arm64_docker.sh)).

## Completed in v0.0.2
- [x] Full AOT SH-2 recompilation of all 15 overlays (`0KERNEL`, `TITLE`, `GAME`, `OPENING`, `ENDING`, `RANKING`, `RVR01`, `RVR02`, `S00..S07`) with 4-offset overlay fingerprinting (0 stale blocks, 99.3%–100% native).
- [x] Fixed VDP2 Double-Density Interlace (`704x480`) rendering for Title, Course Select, and Ranking menus.
- [x] Fixed VDP2 RBG0 unsigned `KAst` coefficient table addressing (restored 3D perspective water surface in Stage 1).
- [x] Fixed `vram_dirty` tracking + 3-worker async VDP2 pool + dedicated async `emu_thr` on SDL2 handhelds.
- [x] Added SCSP half-rate mix with compensated phase/envelope steps and 100 ms audio prefill.
- [x] Added SpruceOS / TrimUI Smart Pro `performance @ 2.0 GHz` governor unlock in `ProjectGauntlet.sh`.
- [x] Automated 10-scene full-game verification harness (Boot/Course Select, Stages 1–7, `ENDING.BIN`, `RANKING.BIN`).
