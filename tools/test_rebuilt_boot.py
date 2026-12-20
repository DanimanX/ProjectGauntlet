#!/usr/bin/env python3
"""Boot-test the rebuilt build/1ST_READ.BIN in headless Sega Saturn emulation.

Builds a tiny temporary MODE1/2048 Saturn ISO in work/ combining the user's
extracted IP.BIN (baserom/usa/IP.BIN) with either the retail 1ST_READ.BIN or
the freshly compiled build/1ST_READ.BIN as ISO root file "0" (never modifying
baserom/), then boots it via tools/saturn_oracle.py (RetroArch + Yabause +
Saturn BIOS) and checks whether the Saturn BIOS loads and launches the binary
into High Work RAM (0x06004000).
"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))

import fixture  # noqa: E402
import saturn_oracle  # noqa: E402


def _wrap_mode1_2352_msf(iso_bytes: bytes) -> bytes:
    """Wrap 2048-byte ISO sectors into MODE1/2352 raw sectors with BCD MSF headers."""
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    tail = bytes(288)
    out = bytearray()
    n_sectors = (len(iso_bytes) + 2047) // 2048
    for lba in range(n_sectors):
        fad = lba + 150
        mm = fad // (75 * 60)
        ss = (fad // 75) % 60
        ff = fad % 75
        bcd = lambda x: ((x // 10) << 4) | (x % 10)
        hdr = bytes([bcd(mm), bcd(ss), bcd(ff), 0x01])
        sec = iso_bytes[lba * 2048 : (lba + 1) * 2048].ljust(2048, b"\x00")
        out += sync + hdr + sec + tail
    return bytes(out)


def build_test_iso(ip_bin_path: str, exec_bin_path: str, out_iso: str) -> str:
    """Assemble a minimal bootable Saturn MODE1/2352 image + .cue in out_iso."""
    with open(ip_bin_path, "rb") as f:
        system_area = f.read()
    with open(exec_bin_path, "rb") as f:
        boot_exec = f.read()

    # Build a valid ISO9660 with the real IP.BIN system area and boot file "0",
    # wrapped as MODE1/2352 raw sectors with valid BCD MSF headers.
    iso_bytes = fixture.build_iso({"0": boot_exec}, system_area=system_area)
    min_size = max(len(iso_bytes), 512 * 2048)
    if len(iso_bytes) < min_size:
        iso_bytes = iso_bytes + bytes(min_size - len(iso_bytes))
    raw_bin = _wrap_mode1_2352_msf(iso_bytes)
    with open(out_iso, "wb") as f:
        f.write(raw_bin)

    cue_path = os.path.splitext(out_iso)[0] + ".cue"
    with open(cue_path, "w") as f:
        f.write(f'FILE "{os.path.basename(out_iso)}" BINARY\n')
        f.write("  TRACK 01 MODE1/2352\n")
        f.write("    INDEX 01 00:00:00\n")
    return cue_path


def patch_track_prefix(
    retail_cue: str,
    exec_bin_path: str,
    out_bin: str,
    prefix_sectors: int = 1024,
    rodata_from: str = "",
) -> str:
    """Copy the first `prefix_sectors` of retail Track 1 and splice `exec_bin_path`
    into the boot executable's exact MODE1/2352 sectors (never modifying baserom/).

    When `rodata_from` is given (e.g. baserom/usa/1ST_READ.BIN), the retail
    read-only data & tables region (0x06056800..0x060A9B00) is preserved at its
    original offset so rebuilt `.text` can access static tables and BSS bounds.
    """
    import saturn_disc
    track, mode = saturn_disc.open_disc(retail_cue)
    try:
        iso = saturn_disc.Iso9660(track)
        _, rec = saturn_disc.find_boot_executable(iso)
        lba = rec["extent"]
        retail_size = rec["size"]
        raw_path = track.path
        sector_size = track.raw_size
        data_offset = track.data_offset
    finally:
        track.close()

    with open(exec_bin_path, "rb") as f:
        new_exec = f.read()
    if len(new_exec) > retail_size:
        raise ValueError(f"{exec_bin_path} ({len(new_exec)} B) exceeds retail boot size ({retail_size} B)")
    padded = bytearray(new_exec.ljust(retail_size, b"\x00"))
    if rodata_from:
        with open(rodata_from, "rb") as rf:
            retail_img = rf.read()
        ro_off = 0x06056800 - 0x06004000
        ro_end = 0x060A9B00 - 0x06004000
        if len(new_exec) <= ro_off and len(retail_img) >= ro_end:
            padded[ro_off:ro_end] = retail_img[ro_off:ro_end]

    need_sectors = max(prefix_sectors, lba + (retail_size + 2047) // 2048 + 32)
    with open(raw_path, "rb") as src:
        buf = bytearray(src.read(need_sectors * sector_size))

    n_boot_secs = (retail_size + 2047) // 2048
    for i in range(n_boot_secs):
        sec_off = (lba + i) * sector_size + data_offset
        chunk = padded[i * 2048 : (i + 1) * 2048].ljust(2048, b"\x00")
        buf[sec_off : sec_off + 2048] = chunk

    with open(out_bin, "wb") as dst:
        dst.write(buf)

    cue_path = os.path.splitext(out_bin)[0] + ".cue"
    with open(cue_path, "w") as f:
        f.write(f'FILE "{os.path.basename(out_bin)}" BINARY\n')
        f.write(f"  TRACK 01 {mode}\n")
        f.write("    INDEX 01 00:00:00\n")
    return cue_path


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--disc",
        default="baserom/Magic Knight Rayearth (USA)/Magic Knight Rayearth (USA).cue",
    )
    p.add_argument("--bin", default="build/1ST_READ.BIN")
    p.add_argument("--rodata-from", default="", help="Preserve retail .rodata (0x06056800..0x060A9B00)")
    p.add_argument("--frames", type=int, default=900)
    args = p.parse_args()

    if not os.path.exists(args.disc):
        print(f"error: retail disc not found: {args.disc}", file=sys.stderr)
        return 2
    if not os.path.exists(args.bin):
        print(f"error: executable not found: {args.bin} (run `make build`)", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory() as tmp:
        out_bin = os.path.join(tmp, "firehearth_patched.bin")
        cue_path = patch_track_prefix(
            args.disc, args.bin, out_bin, rodata_from=args.rodata_from)
        res = saturn_oracle.run_oracle(
            cue_path, frames=args.frames, boot_bin=args.bin)
        print(f"binary     : {args.bin} ({os.path.getsize(args.bin)} B)")
        print(f"frames_run : {res['frames_run']}")
        print(f"state_size : {res['state_size']}")
        print(f"boot_in_ram: {res['boot_in_ram']}")
        print(f"state_sha  : {res['state_sha256']}")
        return 0 if res["boot_in_ram"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
