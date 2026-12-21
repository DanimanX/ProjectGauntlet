ProjectGauntlet — Thunder Force V (Sega Saturn, Japan) for Nintendo Switch
==========================================================================

Powered by Turbo Switch Vulkan (Mesa 26.2.3 NVK / Turbo v10, kkozhelin/turbo-switch-vulkan)
for hardware-accelerated Vulkan display presentation on Tegra X1 GM20B, with SDL2 audio
and Joy-Con / Pro Controller support.

ProjectGauntlet does NOT include the game: you need your own original Thunder Force V
(Japan, T-1811G, 0KERNEL.BIN crc32 381d7ece) disc dumped to .cue/.bin (or .iso).

Installation (Atmosphere / Homebrew Menu)
-----------------------------------------
1. Copy the `switch/ProjectGauntlet/` folder onto your SD card so you have:
     sdmc:/switch/ProjectGauntlet/ProjectGauntlet.nro
     sdmc:/switch/ProjectGauntlet/assets/bezel/...
2. Copy your Thunder Force V (Japan, T-1811G) .cue + .bin files into:
     sdmc:/switch/ProjectGauntlet/disc/
3. (Optional) Place your own 512 KB Saturn BIOS dump (saturn_bios.bin) in:
     sdmc:/switch/ProjectGauntlet/bios/
4. Launch ProjectGauntlet via **Title Takeover (hold R while launching a game)** for full
   RAM access — required for Vulkan (NVK) and large disc buffers. Do NOT run in applet mode.

Controls
--------
  D-Pad / Left Stick ... Saturn D-Pad
  + (Plus) ............. Start
  B / A / R ............ Saturn A / B / C
  Y / X / L ............ Saturn X / Y / Z
  ZL / ZR .............. Saturn L / R
  - + + (Minus+Plus) ... In-game menu (Video, Audio, Bezel, Input, System)
  HOME ................. Exit cleanly to Homebrew Menu

Build note
----------
CI releases run on the SH-2 interpreter (no copyrighted game code is shipped).
To build with statically recompiled native SH-2 code (AOT) from your own disc:
  FH_DISC=/path/to/disc.cue ./recomp/packaging/switch/build_switch_docker.sh

Credits & Source
----------------
- ProjectGauntlet: https://github.com/DanimanX/ProjectGauntlet
- Turbo Switch Vulkan (MIT): https://github.com/kkozhelin/turbo-switch-vulkan
