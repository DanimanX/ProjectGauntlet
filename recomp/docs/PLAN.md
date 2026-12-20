# Recompilation plan — FireHearth recomp (Magic Knight Rayearth, Saturn → PC)

Native PC build of Magic Knight Rayearth (USA, T-12706H) that runs the FireHearth
decompilation as native code, in the same spirit as ReplicantGaiden, but with
**new native engines** instead of emulator cores. Decompilation (`../src`) and
recompilation (`recomp/`) live in the same repository.

## Engine decisions (2026-12-12)

| Area | Decision | Why |
|---|---|---|
| Main SH-2 (game code) | **Native C from a static SH-2 → C recompiler** (`tools/sh2recomp.py`), using the decomp's function boundaries (`../config/symbols.txt`) and interpreter profiles as seeds. The decompiled C in `../src` cannot be linked as is (absolute Saturn addresses, pointers stored in 32-bit fields, big-endian layouts); its functions get swapped in one by one as they are made portable | Native code for the whole boot program now, independent of decomp progress |
| SH-2 safety net | **Own SH-2 interpreter** (MIT), generated from the same instruction-semantics table as the recompiler. Unknown/unverified code falls back to it; a write journal with rollback lets `--verify` run native and interpreted side by side and report the first divergence | Same differential model as ReplicantGaiden, but without GPL code |
| Video | **New VDP1 + VDP2 engine, GPU first** (RT64-style): every frame the VDP1 command list and VDP2 register/VRAM state are turned into GPU draws through SDL_GPU (Vulkan / D3D12 / Metal), GLES2 path for handhelds. A software renderer at native resolution is kept as the reference that is compared pixel by pixel with Yabause | Real 1×–4× re-rasterisation (not upscaling), HD texture replacement, widescreen hacks become possible |
| Sound | **Emulated**: 68000 (Musashi, MIT) running the disc's `SDDRVS.BIN` + a new SCSP implementation (32 slots, FM, DSP, PCM streaming for FMV), CD-DA mixed from the disc or from replacement files | The sound driver is small and must be sample-exact; nothing to gain recompiling it |
| CD | **HLE**: the CD block / GFS calls are served from the user's `.cue/.bin`/`.iso` through `src/disc` (instant loads by default, original timing optional) | No CD-block firmware, no BIOS needed |
| BIOS | **None by default**: the BIOS services the game calls (SMPC, interrupt vectors, `SYS_*` routines) are reimplemented natively. **Optional**: `--bios` / `bios=` boots through the user's own BIOS ROM instead (power-on, Saturn logo, the BIOS loads the disc itself; slave SH-2 enabled) | BYOD only for the disc; the original BIOS is there for exact comparisons |
| Licences | Everything in `recomp/` is MIT; no Ymir (GPL-3) or MAME (mixed) code is copied | Same licence as the other recomp projects |

## Target picture

```
disc image (user's own, BYOD) ──> src/disc ──> CD block HLE (GFS/CDC commands)
                                                     │
main SH-2: decompiled C + recompiled overlays ──┬─> work RAM / VDP / SCU / SMPC registers (memory map)
            └─ fallback: SH-2 interpreter       │
slave SH-2: recompiled jobs / interpreter      ─┘
                                                     │
VDP1 command list + VDP2 state ──> GPU renderer (SDL_GPU, N×)  |  software reference (1×)
68000 + SDDRVS.BIN ──> SCSP ──> mixer (+CD-DA) ──> Audio Remaster DSP ──> boost/limiter ──> SDL audio
host: window, input (Saturn pad), menu, settings.ini, 16:9 bezel, headless/CI
```

## Enhancements (same set as the other recomp projects)

- Internal resolution 1×–4× (VDP1 polygons/sprites and VDP2 planes re-rasterised).
- HD textures: live xBR on decoded VDP1 sprites and VDP2 cells (hash cache), plus
  PNG dump/replace packs.
- FMV: Cinepak upscale + deblocking for the movies.
- CRT scanlines, nearest/bilinear, 4:3 / integer / stretch.
- Audio Remaster DSP, +dB boost with soft limiter, CD-DA replacement
  (`music/trackNN.flac|ogg`).
- Fast CD loading, backup RAM saved to file, save states, 2 pads, rebinding.
- **Illustrated 16:9 bezel** (`assets/bezel/rayearth_16x9.jpg`): the layout lives
  in `rayearth_16x9.ini` (screen opening, gem and magic-circle positions, particle
  areas). The gems glow with Hikaru/Umi/Fuu HP and the circles flare on spells
  once the party RAM is mapped (`GameTelemetry`); until then only the idle
  animation plays.
  - The current artwork's opening is `457,0,2229,1511` (full height); the 4:3 game
    fills it with thin side bars.
- Headless mode and `--bezel-preview` for CI; `--verify` differential testing.
- Builds: Linux/Windows/macOS (SDL3) and PortMaster (SDL2/GLES2, `-DFH_SDL2=ON`).

## Phases

| # | Phase | Done when |
|---|---|---|
| 1 | Host: CMake, disc reader, settings, menu, bezel, BYOD check | ✅ 2026-12-12: window + bezel + menu; `--check` identifies the USA disc (boot `0`, crc32 `7fb0c226`); ctest green |
| 2 | Machine core: memory map, SH-2 interpreter, SMPC/SCU/interrupts, BIOS HLE, CD HLE; game boots from the disc's `0` under the interpreter | ✅ 2026-12-12: boots without a BIOS through intro, title and main menu. Work RAM at the title vs Yabause (START pressed on the same movie frame): **all 1 MB identical except 45 bytes outside the BIOS area**, each explained: SMPC real-time clock (wall time of each run), CPU-speed timing (FRT latch, frame counter since boot, Cinepak player time/drop statistics: neither machine is cycle-exact), and the CD status after the game's `seek 0xFFFFFF` (= pause where you are, per the CD block manual; Yabause reports track 2 / FAD 0x0FFFFF instead). The BIOS area 0x06000000–0x06003FFF holds the real BIOS's own code and stack, which this BIOS-less design cannot reproduce; its interrupt entry points are mirrored at the real addresses (0x06000840…, 0x0600094A, 0x0600083C) so the handler values games save match |
| 3 | Native code: dispatch table (address → C), journal + rollback, `--verify` | ✅ 2026-12-12: 21 212 recompiled blocks (112 905 instructions) run 99.6 % of the instructions to the menu; `fhrun --verify` checked 677 M block executions against the interpreter with **0 divergences** (8.4 M touched MMIO and are not replayable); title and menu pictures bit-identical to the interpreter |
| 4 | Software VDP1/VDP2 reference renderer | ✅ 2026-12-12, at the Saturn's 5-bit colour precision (`tools/compare_frames.py`): **attract** — every 10th frame from 0 to 2290 (230 pictures, 215 with real content, intro movie and title logo) has an identical Yabause frame, in the same order (Yabause captured at every frame); **title and main menu** — every 50th frame from 2600 to 3700 identical |
| 5 | Sound: Musashi + SCSP + CD-DA + Cinepak PCM | ✅ 2026-12-12: 40 s of boot, intro movie and title against Yabause (`tools/compare_audio.py`, 50 ms blocks): **median correlation 0.990, 97 % of blocks above 0.7**; movie and title 0.99 with matching loudness; the BIOS jingle 0.75–0.80 (see below) |
| 6 | GPU renderer (SDL_GPU) N×, xBR, CRT, FMV upscale | ✅ 2026-12-13 (BIOS shards exact vs Yabause; 108/114 BIOS pictures identical, the rest is VDP1/VDP2 frame pairing): at 1× the GPU picture and both VDP1 framebuffers are **bit-identical** to the software renderer on every frame checked (3701 game frames to the main menu, 800 BIOS frames); at 4× the VDP1 framebuffers equal the CPU replay (3701 game frames, 800 BIOS frames with movie smoothing off). In the app at 4× with bezel: **2.5 ms per frame** (about 390 fps without vsync) |
| 7 | Static SH-2 → C recompiler for overlays and slave code | ✅ 2026-12-13: the 16 stage overlays (OL00–OL15.BIN at 0x060D0000) recompiled from the user's disc, the slave SH-2 on native code; over a gameplay stretch (New Game, opening movie, Tokyo Tower, dialogue, walking into the next room, 9001 frames) `fhrun --verify` checked **2 097 M** block executions (HLE boot) and **2 469 M** (original BIOS) with **0 divergences**; the game's code runs **99.99 %** native, the slave's 100 %; pictures bit-identical to the interpreter's |
| 8 | Bezel telemetry (party HP/MP, spells), Audio Remaster, save states, rebinding | ✅ 2026-12-13. Save states ✅ 2026-12-13: after a load the game continues byte for byte as an uninterrupted run (work RAM after 1500 more frames identical except the 2 RTC bytes, which differ between any two runs; HLE and BIOS boots); the VDP1 replay stays exact at 1× and 3×. Rebinding ✅: menu INPUT tab, keyboard key and gamepad input per Saturn button in `settings.ini`. Bezel telemetry ✅: party table at 0x060BFC4A (decomp tu_0601cf08/tu_0601d082), checked by poking it in a save state against the game's own gauges; HP, MP, knight in play, spells as MP spent. Audio Remaster ✅: optional pass (ReplicantGaiden's processor retuned for the SCSP), off = the plain mix bit for bit; on 50 s of intro/title audio: correlation 0.98 with the Original, 1.5× the treble energy, loudness within 0.05 dB of the Original at 0 and +12 dB boost, 0 underruns in the app |
| 9 | Packages: Linux/Windows/macOS + PortMaster | Tested on a handheld. 2026-12-13: packaging scripts in `packaging/` and CI (`.github/workflows/packages.yml`) build the AppImage, Windows zip, macOS app and PortMaster zip, all on the interpreter (no code generated from the game). CI builds all four (AppImage glibc ≥ Ubuntu 22.04, macOS universal arm64+x86_64, PortMaster glibc 2.29). Checked here on the CI artifacts: the AppImage from a clean HOME (Vulkan GPU picture) and the Windows zip under Wine (Vulkan GPU picture, disc found in `disc/`) boot the game; the SDL2 build runs headless. **Still to do: a run on a real handheld (PortMaster) and on a Mac** |

## Original BIOS (2026-12-12, default when found since 2026-12-13)

`firehearth --bios saturn_bios.bin` (or `bios=` in `settings.ini`) and
`fhrun --bios` power the machine on from the user's own 512 KB BIOS ROM instead of
the HLE BIOS: the master SH-2 resets from the ROM vectors, nothing is preloaded, and
the BIOS plays its animation, authenticates and reads the disc (IP.BIN, then the
first file through the CD block's file system) as on the console. Since 2026-12-13
(user decision) `firehearth` boots this way by default whenever it finds the user's
BIOS (`settings.ini`, the working folder, `bios/`, `system/`, RetroArch's system
folder); the HLE BIOS is the fallback (`bios=hle`, `--hle-bios`) and is unchanged. Backup RAM is kept raw in `backup-bios.ram`, apart from
the HLE format in `backup.ram`.

What the BIOS needed that the game alone never used: the file ID in *get file info*
(0x73), the file scope starting after `.` and `..` (0x72, first ID 2; the BIOS issues
*read file* only then), CD-XA file numbers from the directory, the MASTER bit of BCR1,
and the **slave SH-2**: SSHON/SSHOFF/SINIT now run a second SH-2 (interpreter) in this
mode. The game switches it on around frame 720 and installs its own handlers.

Measured against Yabause running the same BIOS, frame for frame **with no offset**
(every frame 0–800 captured on both):

- game pictures (SEGA licence screen, intro movie, title) are **pixel-identical**, at
  most 0–8 frames apart (the CD read pacing of the boot differs slightly);
- the BIOS's own animation lines up to 3 frames: **108 of 114** sampled pictures are
  identical, the mean is **99.9 %** of the pixels (70 and 99.7 % before the edge rule
  below, 58 and 98.4 % before the walk; the shards were 82–99 % before phase 6).
  Matched frame by frame, every Yabause picture from 340 to 441 outside 353–386 has
  an identical picture of ours. These renderer fixes made it so: a
  manual VDP1 erase (FBCR FCM=1, FCT=0) clears the display buffer during the *next*
  field, so that field still shows it (the logo used to vanish); VDP2 takes 5-bit
  colour in as `c << 3`, so a colour offset of −1 darkens it as on the console;
  distorted sprites and polygons got their own walk (`raster_dda` in
  `vdp1_raster.c`), fitted from Yabause's output alone (no code read) on the shards'
  draw lists (`fhrun --replay-check 1 --dump-video F` writes a frame's decoded draw
  lists and VRAM): n + 1 lines, n the longer edge; line i joins point
  i·(e+1)/(n+1) of each edge (e that edge's own length, so the shorter edge is
  walked as a line of its own); edge and line points start + trunc(d·k/length);
  the corner pixel of a diagonal step at (new x, old y) when dx and dy share a sign
  and (old x, new y) otherwise; texture row i·h/(n+1); and the column stepped on
  every drawn pixel (u = q·w/P). On the drawn pixels of frames 327, 329 and 341 the
  match went from 62 % to **100 %**, on every shard, textured or flat. It also fixed
  a game picture: the title at frame 2450 went from 93.3 % to identical. All other
  game pictures checked (attract, title, menu) are unchanged, so they stay identical
  to Yabause. VDP2 now latches a line's registers at the end of its active part
  (HBlank-IN) instead of its start, so a write the CPU makes during the line reaches
  it as on the console. Yabause had line 0 of the colour-offset fade (frames
  410–424) one step ahead; that now matches too.

  What is left, frames 353–386, is not drawing. In those frames the BIOS fades the
  shards with the VDP2 colour offset and with NBG1 colour calculation, at a ratio
  that changes every two frames, while the VDP1 picture changes on its own cadence.
  Each Yabause picture there is our VDP1 picture of one frame with our VDP2 ratio or
  offset of another: `vdp2.c` dumps of the blend inputs reproduce Yabause's 357 from
  our VDP1 picture of 359 and our ratio of 357. Yabause's capture also repeats
  frames in that window (341 = 342, 343 = 344, …), and its phase against ours moves
  from +2 to −1 around frame 361. The pixel rules match there as well; the two
  emulators just pair VDP1 and VDP2 states from different frames. Composing after
  the VDP1 swap, and seven blend roundings, were tried: none matches better than
  the current order and `(a·(32−r) + b·r) / 32`;
- work RAM at frame 2400: the BIOS work area 0x06000000–0x06001FFF differs in 9 bytes
  (the last CD position the BIOS recorded, and stack leftovers), against 2 415 bytes
  in the BIOS area in HLE mode; the rest differs where the movie is a few frames apart
  (Cinepak buffers and statistics);
- phase 3 under the BIOS: `fhrun --bios … --verify` checked 325 M block executions
  with **0 divergences** to frame 2400; 68.8 % of the instructions run native (the
  BIOS code and the slave stay on the interpreter); the native picture is
  bit-identical to the interpreter's.

## Phase 7 in detail: overlays and the slave SH-2

- The stretch: `tests/gameplay_inputs.txt` (pad presses by frame; `fhrun --inputs`,
  `--input-offset 700` for the original-BIOS boot, which reaches the game 700 frames
  later). It skips the attract movie, starts a New Game, sits through the opening
  movie, talks through the Tokyo Tower dialogue, walks down, left, up and right into
  the next room and talks to the vending machine.
- What was not native: `fhrun --interp-map FILE` lists every address the interpreter
  ran, per CPU, with counts. Before phase 7, over the stretch:
  - the master's game code missed loop entries the descent never reached, and every
    not-taken `bt/s`/`bf/s` fell back to the interpreter: in `sh2_ops.h` the slot of a
    not-taken branch then runs as an ordinary instruction, so execution arrives at the
    slot, where no block started. Slots of conditional delayed branches are now block
    starts, and the seeds were profiled over the stretch in both boots (99.76 % to
    99.99 %);
  - the slave SH-2 (original BIOS only) ran its job loop on the interpreter: 2 140 M
    instructions. It runs the same program image, so the dispatch now serves both CPUs;
  - the stage overlay OL01.BIN: the game loads one of OL00–OL15.BIN (96 KiB each) at
    0x060D0000 per stage, its first word `0x80000000 | n` (`tu_060054f4.c` in the
    decomp). 154 161 instructions ran from it.
- `tools/sh2recomp.py --overlay FILE@ADDR` recompiles a disc file as code loaded at
  ADDR; CMake passes the 16 stage overlays. Seeds per overlay: the jump table that
  opens the file (`mov.l; jmp; nop` every 6 bytes), every aligned word in it that
  points inside it at a valid instruction (its functions are mostly reached through
  pointer tables), and `FILE ADDRESS` lines of `data/native_seeds_usa.txt`, which
  `fhrun --profile` now also writes for entries inside a loaded overlay. 21 450
  blocks (103 862 instructions) over the 16 files.
- `native.c` reads the overlay files from the user's disc at attach time and checks
  each against the CRC-32 the code was made from (another disc's file stays on the
  interpreter). In the overlay area a block runs when its file is the one loaded (its
  first word is in RAM at the load address) and its own bytes in RAM still equal the
  file's.
- Original-BIOS boots with no saved backup memory now start with it formatted (the
  format mark, no files), as on a console whose BIOS set-up has run; unformatted, the
  game stops at "The Cartridge RAM is not ready for backup" when Start is pressed.
- Left on the interpreter, by design: the BIOS itself (its ROM, and the routines it
  copies to 0x06000000–0x06003FFF; in HLE the stubs) and code the BIOS runs once from
  low RAM while booting. Under the original BIOS the master runs 91.9 % native over the
  stretch for that reason (the boot is BIOS code); after the boot, all game code is
  native. The 90.9 M stale hits are the BIOS boot running its own code where the game
  program is later loaded.
- ctest (built with `FH_DISC`): `gameplay_verify` (HLE, about 7 minutes) and, with
  `FH_TEST_BIOS`, `bios_gameplay_verify` (about 8 minutes), label `long`; both
  require code run from an overlay and 0 divergences, the latter the slave at 100 %.

## Phase 6 in detail: GPU renderer

- One VDP1 command decoder for both renderers (`src/machine/vdp1_raster.c`): each
  command becomes "jobs" (one line of the hardware's walk each) at a scale N; the
  machine draws them at 1× on the CPU.
- The machine records a per-frame video log (`video_log.c`): VDP1 erases, draw lists
  with the VDP1 VRAM they read, CPU writes to the framebuffers, and the VDP2 state of
  each picture with its per-line registers. `video_replay.c` replays it on the CPU at N
  (the check reference).
- `src/gpu/`: SDL_GPU compute shaders (SPIR-V, built with `glslc` and embedded).
  `vdp1_raster.comp` works in 16×16 tiles; each pixel walks its tile's jobs in draw
  order and inverts the line walk, so blending follows the CPU's order with no races.
  `vdp2_compose.comp` is the whole of `vdp2.c` at N with sub-pixel scroll and rotation
  (64-bit RBG0 math emulated). Then `xbr.comp` and `crt.comp` post passes.
- Intro movie: it is one big RGB distorted sprite on VDP1. At N > 1 it is sampled
  with Catmull-Rom and keeps 8 bits per channel ("FMV Upscale").
- Host: the SDL renderer runs on the same GPU device (`SDL_CreateGPURenderer`), so the
  bezel and the menu are unchanged; the picture is wrapped as an SDL texture.
  "HD Textures" composes at 1× and applies xBR at the chosen scale; "CRT Scanlines"
  becomes a beam and aperture-grille pass at the on-screen size. Without a Vulkan
  device (or `--software-video`, `renderer=software`) the software picture is used.
- Pacing: the machine runs to the audio clock (735 samples per frame): a frame whenever
  less than 60 ms of sound is queued, at most two per shown picture, so the game keeps
  60 fps on any refresh rate (it used to follow vsync, which on a 165 Hz screen ran it
  2.75 times too fast and threw the sound away). Without audio it follows the wall
  clock. `--av-stats` reports it: 30 s at 4× on a 165 Hz screen gave 60.0 machine frames
  per second, 164.5 shown, sound queue 16–60 ms, no underruns, no dropped sound.
  What reached the sound card (40 s recorded from the output monitor, boot to title,
  at 4×) against `fhrun --wav` of the same run: correlation 0.998 (median per second,
  minimum 0.984), the lag constant to the sample over the whole run (no drift, nothing
  lost or repeated), no silent gap.
- `--scale N`, `--benchmark` (no vsync, no pacing, frame times) and `--av-stats` on
  `firehearth`.

## Phase 5 in detail: sound

- `src/machine/scsp.c`: 32 slots (PCM 8/16-bit, loop modes, noise, FM through the
  slot output stack), envelopes, direct pan/level mixing, the 128-step effect DSP
  (ring buffer, 16-bit float memory, coefficients, address registers) and its EFREG
  outputs, CD-DA into the DSP's EXTS inputs, master volume. The 68000 runs 256 cycles
  per sample; the sample clock follows the SH-2 clock (735 samples per frame).
- `src/machine/scu_dsp.c`: the SCU DSP. The original BIOS fills its startup-sound
  stream in sound RAM through a DSP DMA program, so BIOS mode needs it.
- CD-DA sectors go through a 8192-frame ring in the CD block, read at 1x.
- Host: SDL audio at 44.1 kHz, volume and boost settings, soft limiter; the
  remaster DSP and CD-DA replacement files are still to do.
- Evidence (BIOS mode, 2400 frames, `fhrun --wav` against `libretro_run.py --wav`):
  boot, intro movie and title correlate 0.99 from 10 s on, loudness within 3 %,
  Yabause about 21 ms ahead. The BIOS jingle (2–8 s) correlates 0.75–0.80 at about
  half Yabause's level. Yabause outputs that part dry and in mono (L = R on every
  sample). Ours goes through the BIOS's reverb program and EFPAN; with ring writes
  disabled it reaches 0.98.
- One deviation: ring words of 0 unpack to silence instead of +0.5. The game clears
  a new ring area with zeros; read literally, that produces a loud DC thump when the
  movie starts, and Yabause has none.

## Phase 3 in detail: native code

- `tools/sh2recomp.py` reads the boot program from the user's disc **at build time**
  (`-DFH_DISC=disc.cue`), finds code by recursive descent from the seeds (decomp
  function entries, `data/native_seeds_usa.txt` from `fhrun --profile`, and
  program addresses found in PC-relative literals), splits it into basic blocks and
  writes one C function per block into `build/gen/`. Each instruction becomes
  `sh2_exec_body(c, OPCODE, PC, 0)` with constants: the interpreter's own semantics
  (`src/machine/sh2_ops.h`), always inlined and folded by the compiler, so native and
  interpreted code cannot disagree by construction. Nothing generated is committed.
- `src/machine/native.c`: before each instruction the interpreter asks the native
  hook; a block runs when its address is in the table and its bytes in RAM still
  equal the original program (code later replaced by overlays falls back to the
  interpreter). Interrupts are taken between blocks.
- `--verify`: every block runs natively with a journal of its memory writes, the
  machine is rolled back, the same instructions run through the interpreter, and
  CPU state plus every written byte are compared. Blocks that touched MMIO are run
  once and counted as unverifiable.

## Whole game: every stage (2026-12-13)

The gameplay stretch only reaches Tokyo Tower (stages 1, 2, 4; overlay OL01). With the
developers' debug flag `0x060BFBB8` set in a save state taken during the opening movie,
writing a stage number to `0x060BFBCC` makes the game start that stage. The game loads the
stage's overlay itself and sets up the party from its per-stage table (`FUN_0601cd1c`,
`docs/SUBSYSTEMS.md` of the decomp). `tools/stage_sweep.py` does this for the 59 stages listed
in the overlay table at `0x06056AA4`, which cover all 16 overlays:

- `states`: a save state at frame 5200 of each stage, with a check of the stage and the
  overlay word at `0x060D0000` (57 stages start where asked; 0 and 42 move on by
  themselves to 9 and 41).
- `profile`: an interpreter run from the movie through the stage start and 3000 frames of
  play. The input pattern walks the four ways, talks, attacks, casts (C), charges (X),
  switches knight (L/R) and opens the menu. The block entries it records were added to
  `data/native_seeds_usa.txt` (15 620 new entries, 7 527 of them in overlays). Before
  that, OL02 code like `0x060D314C` ran on the interpreter.
- `verify`: `fhrun --verify` over the same 3000 frames per stage. Result:
  **47.6 G block runs checked, 0 divergences, overlay code native in all 59 stages**,
  master 99.99 %.
- `av`: pictures every 50 frames and the whole sound output, `--native` against the
  interpreter, byte for byte. The first run found 10 stages whose sound (and stage 10's
  pictures) differed, although every block matched and work RAM matched outside the
  stack. A native block ran to its end past the end of the CPU slice, and past a change
  of pending interrupt, where the interpreter stops after the instruction. The SCSP and
  the SCU then saw writes at other times. Blocks now stop where the interpreter would
  (`sh2_slice_until`, `sh2_irq_dirty`, set when SR is written, the SCU interrupt level
  changes or an on-chip interrupt source changes). After that, **all 59 stages are
  identical to the interpreter in pictures and sound**, at the same speed (3000 frames of
  stage 12 in 13.1 s either way).

## Verification

- `ctest` in `recomp/build`: no-disc message, bezel preview, and with
  `FH_TEST_DISC=/path/disc.cue`: disc identity, boot to the title under the
  interpreter, the windowed app headless, and (built with `FH_DISC`) `native_verify`
  (0 divergences to the title). With `FH_TEST_BIOS=/path/saturn_bios.bin` as well:
  `bios_boot` (the original BIOS boots the disc into the game's own code) and
  `bios_native_verify` (0 divergences under the BIOS). Phase 7, label `long`:
  `gameplay_verify` and `bios_gameplay_verify` (the gameplay stretch, overlays and
  slave included, 0 divergences). With a Vulkan device:
  `gpu_check_1x` and `gpu_check_4x` (skipped otherwise).
- `tools/fhgpu`: the GPU renderer headless (`--check` against the software renderer
  or the CPU replay, `--scale`, `--xbr`, `--crt`, snapshots, timings).
- `tools/fhrun`: headless machine runner (snapshots, scripted pad, RAM dumps,
  `--native`, `--verify`, `--profile`, `--interp-map`, `--inputs`).
- `tools/compare_frames.py`: our snapshots against Yabause's at 5-bit precision.
- `tools/compare_audio.py`: block cross-correlation of two WAVs with lag search
  (`fhrun --wav`, `libretro_run.py --wav`).
- Oracle: Yabause through `tools/libretro_run.py` (frames, audio, work-RAM dumps,
  scripted pad input).
