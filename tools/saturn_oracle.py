#!/usr/bin/env python3
"""Headless Sega Saturn dynamic oracle using RetroArch + Yabause libretro core.

Boots a user-supplied Sega Saturn .cue disc image headlessly (null video/audio/
input drivers, no GUI/X11 required) using the user's Saturn BIOS in
~/.config/retroarch/system/saturn_bios.bin, saves an emulator state snapshot at
frame N, and reports deterministic state metrics (state size, SHA-256, and
whether the retail 1ST_READ.BIN boot signature is present in Saturn Work RAM).

Usage:
  python3 tools/saturn_oracle.py \\
    --disc "baserom/Magic Knight Rayearth (USA)/Magic Knight Rayearth (USA).cue" \\
    --frames 600
"""

from __future__ import annotations

import argparse
import glob
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

DEFAULT_CORE = "/usr/lib/libretro/yabause_libretro.so"
DEFAULT_SYSDIR = os.path.expanduser("~/.config/retroarch/system")


def check_environment(
    core_path: str = DEFAULT_CORE,
    sysdir: str = DEFAULT_SYSDIR,
) -> tuple[bool, list[str]]:
    """Return (ok, messages) checking retroarch, libretro core, and Saturn BIOS."""
    msgs: list[str] = []
    ok = True
    ra = shutil.which("retroarch")
    if ra:
        msgs.append(f"retroarch : {ra}")
    else:
        msgs.append("retroarch : NOT FOUND")
        ok = False
    if os.path.exists(core_path):
        msgs.append(f"core      : {core_path}")
    else:
        msgs.append(f"core      : NOT FOUND ({core_path})")
        ok = False
    bios = os.path.join(sysdir, "saturn_bios.bin")
    if os.path.exists(bios):
        msgs.append(f"BIOS      : {bios} ({os.path.getsize(bios)} B)")
    else:
        msgs.append(f"BIOS      : NOT FOUND ({bios})")
        ok = False
    return ok, msgs


def build_retroarch_config(sysdir: str, statedir: str) -> str:
    """Return a minimal headless RetroArch config string."""
    return "\n".join([
        'video_driver = "null"',
        'audio_driver = "null"',
        'input_driver = "null"',
        'midi_driver = "null"',
        'microphone_driver = "null"',
        'desktop_menu_enable = "false"',
        'fastforward_frameskip = "false"',
        'audio_sync = "false"',
        'video_vsync = "false"',
        'savestate_auto_save = "true"',
        'savestate_auto_load = "false"',
        'savestate_file_compression = "false"',
        'sort_savestates_enable = "false"',
        f'system_directory = "{os.path.abspath(sysdir)}"',
        f'savestate_directory = "{os.path.abspath(statedir)}"',
        "",
    ])


def run_oracle(
    disc_path: str,
    frames: int = 600,
    core_path: str = DEFAULT_CORE,
    sysdir: str = DEFAULT_SYSDIR,
    boot_bin: str = "baserom/usa/1ST_READ.BIN",
    dump_state: str = "",
) -> dict:
    ok, msgs = check_environment(core_path, sysdir)
    if not ok:
        raise RuntimeError("oracle environment incomplete:\n  " + "\n  ".join(msgs))
    if not os.path.exists(disc_path):
        raise FileNotFoundError(f"disc not found: {disc_path}")

    with tempfile.TemporaryDirectory() as tmp:
        statedir = os.path.join(tmp, "states")
        os.makedirs(statedir, exist_ok=True)
        cfg = os.path.join(tmp, "ra_headless.cfg")
        with open(cfg, "w") as f:
            f.write(build_retroarch_config(sysdir, statedir))

        cmd = [
            shutil.which("retroarch"),
            "--config", cfg,
            "-L", core_path,
            f"--max-frames={frames}",
            os.path.abspath(disc_path),
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        if proc.returncode != 0:
            raise RuntimeError(f"retroarch failed (rc={proc.returncode}): {proc.stderr[-500:]}")

        states = sorted(glob.glob(os.path.join(statedir, "**", "*.state*"), recursive=True))
        state_size = 0
        state_sha256 = ""
        boot_in_ram = False
        if states:
            with open(states[0], "rb") as f:
                raw = f.read()
            state_size = len(raw)
            state_sha256 = hashlib.sha256(raw).hexdigest()
            if dump_state:
                with open(dump_state, "wb") as out:
                    out.write(raw)
            if os.path.exists(boot_bin):
                with open(boot_bin, "rb") as bf:
                    sig = bf.read(64)
                sig_swap16 = b"".join(sig[i:i + 2][::-1] for i in range(0, len(sig), 2))
                boot_in_ram = (sig in raw) or (sig_swap16 in raw)

        return {
            "core": core_path,
            "frames_run": frames,
            "state_size": state_size,
            "state_sha256": state_sha256,
            "boot_in_ram": boot_in_ram,
        }


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--check", action="store_true", help="Check RetroArch, core, and BIOS")
    p.add_argument("--disc", default="", help="Path to Saturn .cue disc image")
    p.add_argument("--frames", type=int, default=600, help="Frames to run (default 600)")
    p.add_argument("--core", default=DEFAULT_CORE)
    p.add_argument("--sysdir", default=DEFAULT_SYSDIR)
    p.add_argument("--dump-state", default="", help="Optional path to save state snapshot")
    args = p.parse_args()

    if args.check:
        ok, msgs = check_environment(args.core, args.sysdir)
        for m in msgs:
            print(m)
        return 0 if ok else 1

    if not args.disc:
        print("error: --disc is required (or pass --check)", file=sys.stderr)
        return 2
    res = run_oracle(args.disc, args.frames, args.core, args.sysdir, dump_state=args.dump_state)
    for k, v in res.items():
        print(f"{k:16s}: {v}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
