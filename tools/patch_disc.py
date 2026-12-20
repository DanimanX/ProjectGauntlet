#!/usr/bin/env python3
"""Create a patched copy of the retail Sega Saturn disc in work/patched_disc/.

Never modifies baserom/. Copies Track 1 into the output directory, splices
build/1ST_READ_BOOTABLE.BIN into the exact ISO-9660 LBA of the boot executable,
symlinks any additional audio tracks, and writes a ready-to-boot .cue file
compatible with Yabause/RetroArch and Ymir.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import saturn_disc  # noqa: E402


def parse_cue_files(cue_path: Path) -> list[tuple[str, list[str]]]:
    """Return [(filename, [track_lines...])] for each FILE block in a .cue sheet."""
    blocks: list[tuple[str, list[str]]] = []
    cur_file: str | None = None
    cur_lines: list[str] = []
    file_re = re.compile(r'^\s*FILE\s+"([^"]+)"\s+(\S+)', re.IGNORECASE)
    for raw_line in cue_path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = file_re.match(raw_line)
        if m:
            if cur_file is not None:
                blocks.append((cur_file, cur_lines))
            cur_file = m.group(1)
            cur_lines = []
        elif cur_file is not None:
            cur_lines.append(raw_line)
    if cur_file is not None:
        blocks.append((cur_file, cur_lines))
    return blocks


def patch_full_disc(
    retail_cue: Path,
    bootable_bin: Path,
    out_dir: Path,
) -> Path:
    """Build a full patched disc copy in out_dir and return the new .cue path."""
    out_dir.mkdir(parents=True, exist_ok=True)

    track, _mode = saturn_disc.open_disc(str(retail_cue))
    try:
        iso = saturn_disc.Iso9660(track)
        boot_name, rec = saturn_disc.find_boot_executable(iso)
        lba = rec["extent"]
        retail_size = rec["size"]
        raw_track1 = Path(track.path)
        sector_size = track.raw_size
        data_offset = track.data_offset
    finally:
        track.close()

    new_exec = bootable_bin.read_bytes()
    if len(new_exec) > retail_size:
        raise ValueError(
            f"{bootable_bin} ({len(new_exec)} B) exceeds retail {boot_name} ({retail_size} B)"
        )
    padded = new_exec.ljust(retail_size, b"\x00")

    out_track1 = out_dir / "track01.bin"
    if not out_track1.exists() or out_track1.stat().st_size != raw_track1.stat().st_size:
        shutil.copyfile(raw_track1, out_track1)

    n_sectors = (retail_size + 2047) // 2048
    with open(out_track1, "r+b") as dst:
        for i in range(n_sectors):
            sec_off = (lba + i) * sector_size + data_offset
            chunk = padded[i * 2048 : (i + 1) * 2048].ljust(2048, b"\x00")
            dst.seek(sec_off)
            dst.write(chunk)

    blocks = parse_cue_files(retail_cue)
    cue_out = out_dir / "firehearth.cue"
    cue_lines: list[str] = []
    for idx, (fname, tlines) in enumerate(blocks):
        if idx == 0:
            cue_lines.append('FILE "track01.bin" BINARY')
        else:
            src_track = (retail_cue.parent / fname).resolve()
            dst_name = f"track{idx + 1:02d}.bin"
            dst_link = out_dir / dst_name
            if dst_link.is_symlink() or dst_link.exists():
                dst_link.unlink()
            os.symlink(src_track, dst_link)
            cue_lines.append(f'FILE "{dst_name}" BINARY')
        cue_lines.extend(tlines)

    cue_out.write_text("\n".join(cue_lines) + "\n", encoding="utf-8")
    return cue_out


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--disc",
        default="baserom/Magic Knight Rayearth (USA)/Magic Knight Rayearth (USA).cue",
    )
    p.add_argument("--bin", default="build/1ST_READ_BOOTABLE.BIN")
    p.add_argument("--out-dir", default="work/patched_disc")
    args = p.parse_args()

    retail_cue = Path(args.disc)
    bootable_bin = Path(args.bin)
    if not retail_cue.is_file():
        print(f"error: retail disc not found: {retail_cue}", file=sys.stderr)
        return 2
    if not bootable_bin.is_file():
        print(f"error: bootable binary not found: {bootable_bin} (run `make build-bootable`)", file=sys.stderr)
        return 2

    cue_out = patch_full_disc(retail_cue, bootable_bin, Path(args.out_dir))
    print(f"patched disc ready: {cue_out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
