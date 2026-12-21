# ProjectGauntlet — TODO & Goals

## Active Goals (Next Milestone — v0.0.8)
- Test & benchmark the Nintendo Switch `.nro` (`Turbo Switch Vulkan` / Mesa 26.2.3 NVK) on real Switch hardware (handheld 720p & docked 1080p) and explore direct Vulkan compute VDP1/VDP2 backend on Switch.
- Profile Stage 2–7 bosses/sub-bosses end-to-end on RG34XX @ 1.704 GHz and TrimUI Smart Pro @ 2.0 GHz.
- Expand gradual SHC 5.0r32 matching decompilation overrides in `recomp/src/machine/decomp_bridge.c`.

## Completed in v0.0.7
- [x] **VDP2 Hi-Res GPU, Line Scroll Hardware Accuracy & Exact 60 FPS Audio Pacing** ([recomp/src/machine/vdp2.c](recomp/src/machine/vdp2.c), [recomp/src/gpu/shaders/vdp2_compose.comp](recomp/src/gpu/shaders/vdp2_compose.comp), [recomp/src/machine/video_log.c](recomp/src/machine/video_log.c), [recomp/src/gpu/gpu_video.cpp](recomp/src/gpu/gpu_video.cpp), [recomp/src/host/main.cpp](recomp/src/host/main.cpp)):
  - Added full `704×240` and `704×480` double-density interlace (`dd_interlace`) support to `video_log`, `GpuVideo`, and `vdp2_compose.comp`, fixing top-left quadrant cropping on title and Course Select screens under Vulkan/Metal GPU video.
  - Fixed VDP2 Line Scroll Table (`LSTA`) hardware semantics in both software (`vdp2.c`) and GPU (`vdp2_compose.comp`) to add (`+=`) `LSTA` `sx`/`sy` offsets to base `SCXIN`/`SCYIN` scroll registers instead of overwriting them, eliminating the Stage 1 ("No Blue") intro sky/caustic band tearing glitch.
  - Updated PI audio rate control in `main.cpp` to measure effective post-put queue depth with a healthy `58–122 ms` deadband that relaxes smoothly to exact `1.000×` pitch and `60.0 FPS` (`due=1.00`, `0 underruns`, `0 dropped frames`), engaging slow-down resampling only on genuine `< 58 ms` starvation.

## Completed in v0.0.6
- [x] **Live M2 Telemetry Fixes & Updated README Showcase Assets** ([recomp/src/host/main.cpp](recomp/src/host/main.cpp), [recomp/src/host/telemetry.h](recomp/src/host/telemetry.h), [recomp/src/host/bezel.cpp](recomp/src/host/bezel.cpp), [recomp/src/host/menu.cpp](recomp/src/host/menu.cpp), [README.md](README.md)):
  - Passed live `padw` to `TelemetryReader::update()` on the desktop SDL3 path so the M2 Input Monitor lights up on Linux, Windows, and macOS as well as SDL2 handhelds/Switch.
  - Fixed active weapon (`0x060C57E0`) vs weapon level (`0x060C57DE`) WRAM mapping and switched `THRUST` readout to live ship speed velocity (`0x060BCF36`), verified live against `fhrun` button inputs.
  - Regenerated `assets/recomp_demo.gif`, `assets/recomp_menu.gif`, and `assets/bezel_m2_showcase.png` from real Deep Purple boss combat and updated `README.md` + `recomp/README.md`.

## Completed in v0.0.5
- [x] **M2 ShotTriggers-Style Functional 16:9 Gadget Bezel** ([recomp/tools/gen_m2_bezel.py](recomp/tools/gen_m2_bezel.py), [recomp/src/host/bezel.cpp](recomp/src/host/bezel.cpp), [recomp/src/host/telemetry.h](recomp/src/host/telemetry.h), [recomp/assets/bezel/gauntlet_16x9.jpg](recomp/assets/bezel/gauntlet_16x9.jpg)):
  - Redesigned the 16:9 bezel from scratch as a clean matte dark industrial chassis framing a pure 4:3 (`1440×1080`) CRT aperture with 10 live functional gadgets inspired by M2 ShotTriggers ports.
  - Left wing: `MISSION` (stage number, official TF5 codename, mission timer, `BOSS`/phase indicator, progress bar), `ARMAMENT` (all 5 weapons with `EQUIPPED`/`OVER WEAPON`/`STANDBY`/`UNACQUIRED` states), `THRUST` (25–100% engine LEDs), `CRAW UNIT` (3 satellite pod cores), and `SHIP STOCK` (vector RVR-01 silhouettes + integrity bar).
  - Right wing: `SCORE / RATE` (9-digit live score, WRAM Hi-Score `0x0608BE20`, score/sec rate + 32-bar sparkline), `OVER WEAPON` (16-segment color-graded reactor bar + `OVER DRIVE!` badge), `THREAT / BOSS` (animated hazard-striped `BOSS ALERT`/`CRITICAL!` banner via WRAM `0x0608BE18`), `INPUT MONITOR` (live 8-way arcade stick + Sega Saturn 6-button + L/R/ST display), and `SYSTEM` status.
  - Added exact pixel-snapped run-length bitmap text at 1080p/4K + padded bilinear glyph atlas for crisp 720p handhelds (Nintendo Switch), and fixed `RG_SDL2` `SDL_RenderTexture` source-rect cropping in `sdl_compat.h`.

## Completed in v0.0.4
- [x] **Fixed Audio When FPS Is Not Synchronized (Adaptive PI Resampling & Click-Free Smoothing)** ([recomp/src/host/main.cpp](recomp/src/host/main.cpp), [recomp/src/host/sdl_compat.h](recomp/src/host/sdl_compat.h), [recomp/src/host/audio_remaster.cpp](recomp/src/host/audio_remaster.cpp)):
  - Implemented critically-damped PI dynamic rate control (`SDL_SetAudioStreamFrequencyRatio` on both SDL3 and `RG_SDL2`), smoothly adapting playback rate (±1–5% in normal play, down to `0.72` under sustained 45–55 FPS drops) around an 85 ms queue target.
  - Replaced allocating SDL2 resampler loop with zero-allocation linear interpolation + unity bypass, and added click-free linear fade-out/fade-in recovery ramps on startup, pause/resume, load-state, and buffer underrun.
  - Decoupled `RG_SDL2` handheld pacing to suppress double-frame catch-up (`due=2`) during heavy frames (`emu_ms_ema >= 13.5 ms`), eliminating frame-skip stutter and audio starvation.
  - Replaced `std::tanh` in `AudioRemaster` exciter with a fast rational soft-clipper.
  - Verified **0 audio underruns and 0 dropped frames** locally (`queue 60-101 ms, rate 0.963-0.997`) and on Anbernic RG34XX (`--av-stats`, even under forced 47 FPS display contention: `rate 0.720-0.817, 0 underruns, 0 dropped frames, aud=0.1 ms/f`).
- [x] **Locked 70+ FPS in Boss & Sub-Boss Fights on Anbernic RG34XX @ 1.704 GHz** ([recomp/src/machine/native.c](recomp/src/machine/native.c), [recomp/src/machine/scu_dsp.c](recomp/src/machine/scu_dsp.c), [recomp/src/machine/scsp.c](recomp/src/machine/scsp.c)):
  - Caught previously unhandled Master SH-2 VBlank/sync spin-wait loops (`0x06026DF0`, `0x06026D6C`, and pure WRAM-HI 4-insn polls `0x060284C0/E6`, `0x0602907E/8A`) in `check_sgl_idle()`, added Slave SH-2 empty Z-sort bucket fast path (`0x060286DE`), and expanded `g_bcache` from 2K to 8K entries (`BCACHE_BITS=13`).
  - Rewrote SCU DSP (`scu_dsp.c`) as a pre-decoded computed-goto threaded engine with specialized opcodes (`DSP_MAC` run loop, `DSP_LOAD_P`, `DSP_SET_CT`, `DSP_AND_TEST`, `DSP_AND_OR_ST`, `DSP_RL8`), inline delay-slot jumps, `next_pc` NOP skipping, and direct WRAM-HI DMA (**2.57× faster** isolated, 100% bit-exact vs `video03500.bin`).
  - Optimized SCSP (`scsp.c`) with pre-decoded active DSP steps, `__builtin_clz` `dsp_pack` (0 diffs across all 16.7M 24-bit values), `eg_inc_lut[64]`, fast `read_sample()`, and zero-DSP `mixs` bypass (100% bit-exact WAV).
  - **Measured on real Anbernic RG34XX (Allwinner H700, 4× Cortex-A53 @ 1704 MHz, AOT, no bezels):**
    - Boot/Title/Course (`704x480`): **148.26 FPS** (`6.75 ms/f`, up from `121.3 FPS`)
    - Stage 1 Combat: **121.80 FPS** (`8.21 ms/f`, up from `96.2 FPS`)
    - Stage 1 Underwater: **79.79 FPS** (`12.53 ms/f`, up from `65.4 FPS`)
    - Stage 1 Boss (`Deep Purple`): **76.75 FPS** (`13.03 ms/f`, up from `55.3 FPS`, **+38.8%**)
    - Stage 1 Sub-Boss: **71.60 FPS** (`13.97 ms/f`, up from `50.5 FPS`, **+41.8%**)
    - `fhrun --verify`: **0 divergent blocks, 0 stale blocks** across 3.59M verified blocks on Sub-Boss & Deep Purple; all `bench_vdp_arm64` checksums bit-exact (`video03500`, `video08400`, `video08800`, `video02100`).
- [x] **Added Nintendo Switch Port (`.nro`) Powered by Turbo Switch Vulkan & GitHub Actions Release** ([recomp/src/host/switch_vk.h](recomp/src/host/switch_vk.h), [recomp/src/host/switch_vk.cpp](recomp/src/host/switch_vk.cpp), [recomp/packaging/switch/make_nro.sh](recomp/packaging/switch/make_nro.sh), [.github/workflows/packages.yml](.github/workflows/packages.yml)):
  - Integrated `kkozhelin/turbo-switch-vulkan` v2.0 (Mesa 26.2.3 NVK static `libvulkan.a` + `stubs/switch_elf_stubs.c`) with `VK_NN_vi_surface` (`nwindowGetDefault()`) hardware-scaled `vkCmdBlitImage` presentation on Tegra X1 GM20B, seamless `SDL_CreateSoftwareRenderer` UI/bezel compositing, and automatic SDL2 fallback.
  - Verified full `devkitpro/devkita64` Docker build producing `ProjectGauntlet.nro` (22 MB) and `ProjectGauntlet-0.0.4-switch.zip` (6.3 MB) with Turbo Switch Vulkan symbols linked ahead of `libEGL.a`.
  - Added `switch` job to `.github/workflows/packages.yml` and wired it into automated GitHub `release` publishing.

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
