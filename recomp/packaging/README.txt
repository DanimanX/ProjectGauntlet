FireHearth — Magic Knight Rayearth (Sega Saturn, USA) for PC
=============================================================

FireHearth runs Magic Knight Rayearth. It does NOT include the game: you need your own
original disc, dumped to a .cue/.bin (or .iso) image. Only the USA release
(T-12706H) is supported. Do not share disc images.

First start
-----------
Start FireHearth. If it cannot find the disc it asks for the .cue file and remembers
it (disc= in settings.ini). You can also put the image in the disc/ folder of the
FireHearth data folder, or pass the .cue on the command line.

Data folder (settings.ini, save states, backup RAM, disc/):
  - Windows zip and PortMaster: next to the program (portable.txt is there).
  - Linux AppImage: ~/.local/share/FireHearth/FireHearth/
  - macOS: ~/Library/Application Support/FireHearth/FireHearth/
Delete portable.txt to use the per-user folder instead.

A Saturn BIOS is optional: with your own 512 KB dump (saturn_bios.bin, mpr-17933.bin
or sega1003.bin) in the data folder or its bios/ folder the game boots through it;
otherwise the built-in HLE BIOS runs it.

Controls
--------
  Arrows / D-pad / left stick ... D-pad
  Enter / Start ................. Start
  Z X C / South East R1 ......... A B C   (C casts the selected spell)
  A S D / West North L1 ......... X Y Z   (hold X to charge magic)
  Q W / L2 R2 ................... L R
  Esc / Tab / Select+Start ...... menu (video, audio, bezel, INPUT rebinding, system)
  F2 / F4 ....................... save / load state, F6 / F7 change slot
  F11 ........................... fullscreen

This package runs the game's code on FireHearth's SH-2 interpreter: the native code
is generated from your own disc, so it cannot be shipped. Building from source with
-DFH_DISC=<your .cue> adds it (same picture and sound, checked over the whole game).

Source, licence and notes: https://github.com/DanimanX/FireHearth
