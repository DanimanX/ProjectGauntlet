# ProjectGauntlet — TODO

## High Priority (Next Session)

### 1. Boss & Large-Enemy FPS Drops (TrimUI Smart Pro — Allwinner A133P)
- **Observed:** Normal Stage 1 & Stage 5 combat runs at **57–60 FPS**, but when the Stage 1 sub-boss (water serpent + splash) or large bosses/enemies appear, FPS drops to **~28–45 FPS** (`emu` spikes to `25–35 ms`).
- **Root causes to address:**
  - **VDP1 software rasterization bottleneck** ([recomp/src/machine/vdp1.c](recomp/src/machine/vdp1.c), [recomp/src/machine/vdp1_raster.c](recomp/src/machine/vdp1_raster.c)): large overlapping distorted/Gouraud/half-transparent quads (water spray, boss body segments, explosions) currently run single-threaded on `emu_thr`.
    - Add fast paths for `gouraud` and `ccalc == 3` (half-transparent) in `raster_dda`.
    - Parallelize VDP1 command/scanline rasterization across worker threads (or offload VDP1 raster to GLES2 / tile-binned strips on ARM64).
  - **VDP2 full color-calculation compositor** ([recomp/src/machine/vdp2.c](recomp/src/machine/vdp2.c)): when `CCCTL != 0` across 5 layers (`NBG0..3 + RBG0 + SPR`), replace `/ 32` with `>> 5`, optimize per-pixel priority sorting + blending with NEON/SWAR, and skip `vdp2_build_cram_lut` when CRAM is clean.
  - **Stage 2 (Wood) & Stage 7 (Judgement Sword):** currently 53–57 FPS; profile `vdp2` vs `vdp1` vs `msh2` to lock all 7 stages to 60 FPS with 0 audio underruns.

### 2. Visual Glitches on Bosses & Large Enemies
- **Observed:** Graphical artifacts/cutouts appear when the Stage 1 sub-boss, main bosses, or large multi-part enemies enter the screen.
- **Investigate & fix:**
  - Inspect VDP1 command table & VDP2 registers (`CCCTL`, `CLOFEN`, `LNCLEN`, `SDCTL`, `RPMD`, `WCTLA..D`) on Stage 1 sub-boss / Stage 1 boss (`Deep Purple` / `Iron` / etc.) via `fhrun --dump-video`.
  - Check VDP1 Gouraud + half-transparency + user clipping (`cmd_mode & 0x400`) + end-code handling (`ecd`) on large distorted quads.
  - Check VDP2 Line Color Screen (`LNCLEN`), Shadow (`SDCTL`), and Rotation Parameter B (`RPMD != 0`) during boss fights and underwater transitions.
  - Verify `sh2_cpl` on ARM64 (`638` vs dynamic/higher) during heavy boss VDP1 list submission so no boss polygons are dropped before VBlank.

## Completed in v0.0.2
- [x] Full AOT SH-2 recompilation of all 15 overlays (`0KERNEL`, `TITLE`, `GAME`, `OPENING`, `ENDING`, `RANKING`, `RVR01`, `RVR02`, `S00..S07`) with 4-offset overlay fingerprinting (0 stale blocks, 99.3%–100% native).
- [x] Fixed VDP2 Double-Density Interlace (`704x480`) rendering for Title, Course Select, and Ranking menus.
- [x] Fixed VDP2 RBG0 unsigned `KAst` coefficient table addressing (restored 3D perspective water surface in Stage 1).
- [x] Fixed `vram_dirty` tracking + 3-worker async VDP2 pool + dedicated async `emu_thr` on SDL2 handhelds.
- [x] Added SCSP half-rate mix with compensated phase/envelope steps and 100 ms audio prefill.
- [x] Added SpruceOS / TrimUI Smart Pro `performance @ 2.0 GHz` governor unlock in `ProjectGauntlet.sh`.
- [x] Automated 10-scene full-game verification harness (Boot/Course Select, Stages 1–7, `ENDING.BIN`, `RANKING.BIN`).
