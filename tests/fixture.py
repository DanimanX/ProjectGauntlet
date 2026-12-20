#!/usr/bin/env python3
"""Synthetic Saturn disc fixtures for the tooling tests.

Builds a minimal ISO9660 image arranged the way a real Saturn disc is:

  * sectors 0..15 hold IP.BIN (the system area), *not* an ISO9660 entry;
  * the boot executable is the first file in the root directory, named "0"
    like the real Magic Knight Rayearth discs;
  * a few extra files exercise directory recursion and ordering.

No game data is involved.
"""

from __future__ import annotations

import os
import struct

SECTOR = 2048
SYNC = b"\x00" + b"\xff" * 10 + b"\x00"
SYSTEM_AREA_SECTORS = 16

# A tiny but genuine SH-2 routine (16-bit opcodes, big-endian):
#   nop ; mov #0,r0 ; mov.l @(6,pc),r0 ; sts.l pr,@-r15 ; rts ; nop (delay)
#   .long 0x06004010 at offset 0x20
# The literal target is ((0x06004004 + 4) & ~3) + 6*4 = 0x06004020.
SH2_PROGRAM = bytes.fromhex(
    "0009"      # nop
    "e000"      # mov #0,r0
    "d006"      # mov.l @(6,pc),r0   -> 0x06004020
    "4f22"      # sts.l pr,@-r15
    "000b"      # rts
    "0009"      # nop (delay slot)
) + bytes(0x20 - 12) + bytes.fromhex("06004010")

BOOT_NAME = "0"                 # real MKR discs name the boot file "0"
EXTRA_FILES = {
    "2NDWIN.BIN": bytes.fromhex("e100000b00090000") * 4,
    "ADV/INITIAL.BIN": bytes.fromhex("4f22" "e200" "000b" "0009") * 8,
    "SOUND/SE01.SND": bytes(range(64)),
}


def make_ipbin(product: str = "T-12706H", area: str = "U",
               maker: str = "SEGA TP T-127", version: str = "V1.000",
               date: str = "19981103", id_field: str = "J",
               title: str = "MAGIC KNIGHT RAYEARTH") -> bytes:
    """Build a 32 KB system area with a Saturn IP header."""
    buf = bytearray(0x8000)
    buf[0:16] = b"SEGA SEGASATURN "
    # Field slices must not bleed into the next one; pad to the field width.
    fields = [
        (0x10, 16, maker),
        (0x20, 10, product),
        (0x2A, 6, version),
        (0x30, 8, date),
        (0x38, 8, "CD-1/1"),
        (0x40, 10, area),
        (0x4A, 6, ""),
        (0x50, 16, id_field),
        (0x60, 96, title),
    ]
    for off, width, text in fields:
        raw = text.encode("ascii")
        buf[off:off + width] = raw.ljust(width, b" ")
    return bytes(buf)


# Matches the real discs closely enough to exercise region detection.
PRESETS = {
    "usa":   dict(product="T-12706H", area="U", maker="SEGA TP T-127",
                  date="19981103", id_field="J"),
    "japan": dict(product="GS-9018", area="JT", maker="SEGA ENTERPRISES",
                  date="19950802", id_field="J", version="V1.007"),
    "undub": dict(product="T-12706H", area="JTUBKAEL", maker="SEGA TP T-127",
                  date="19981103", id_field="JE"),
}

IP_BIN = make_ipbin()


def _both16(value: int) -> bytes:
    return struct.pack("<H", value) + struct.pack(">H", value)


def _both32(value: int) -> bytes:
    return struct.pack("<I", value) + struct.pack(">I", value)


def _dir_record(name: bytes, extent: int, size: int, flags: int) -> bytes:
    rec = bytearray()
    rec += b"\x22"                       # length, patched below
    rec += b"\x00"                       # extended attribute length
    rec += _both32(extent)
    rec += _both32(size)
    rec += bytes(7)                      # recording date
    rec += bytes([flags])
    rec += b"\x00\x00"                   # file unit size, interleave gap
    rec += _both16(1)                    # volume sequence number
    rec += bytes([len(name)]) + name
    if len(name) % 2 == 0:
        rec += b"\x00"                   # pad to even length
    rec[0] = len(rec)
    return bytes(rec)


def build_iso(files: dict[str, bytes], volume_id: str = "MKR_TEST",
              system_area: bytes | None = None) -> bytes:
    """Build a flat ISO9660 image from ``files`` (name -> bytes).

    ``files`` keeps insertion order: the first entry is what
    ``find_boot_executable`` picks when no hint is given.
    """
    system = system_area if system_area is not None else IP_BIN
    root_lba = 18
    data_lba = 19
    placements = {}
    cursor = data_lba
    for name, data in files.items():
        placements[name] = (cursor, len(data))
        cursor += max(1, (len(data) + SECTOR - 1) // SECTOR)
    total_sectors = cursor + 1

    image = bytearray(total_sectors * SECTOR)
    image[0:len(system)] = system

    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[8:40] = b"FIREHEARTH TEST".ljust(32)
    pvd[40:72] = volume_id.encode("ascii").ljust(32)
    pvd[80:88] = _both32(total_sectors)
    pvd[120:124] = _both16(1)
    pvd[124:128] = _both16(1)
    pvd[128:132] = _both16(SECTOR)
    root = _dir_record(b"\x00", root_lba, SECTOR, 0x02)
    pvd[156:156 + len(root)] = root
    image[16 * SECTOR:17 * SECTOR] = pvd

    term = bytearray(SECTOR)
    term[0] = 0xFF
    term[1:6] = b"CD001"
    term[6] = 1
    image[17 * SECTOR:18 * SECTOR] = term

    dirdata = bytearray(SECTOR)
    pos = 0
    entries = [(b"\x00", root_lba, SECTOR, 0x02),
               (b"\x01", root_lba, SECTOR, 0x02)]
    for name, data in files.items():
        extent, size = placements[name]
        # ISO9660 identifiers are NAME;1 with a '.' before the version.
        iso_ident = name.upper().encode("ascii")
        if "." in name:
            base, ext = iso_ident.rsplit(b".", 1)
            iso_ident = base + b"." + ext
        else:
            iso_ident = iso_ident + b"."
        entries.append((iso_ident + b";1", extent, size, 0x00))
    for name, extent, size, flags in entries:
        rec = _dir_record(name, extent, size, flags)
        if pos + len(rec) > SECTOR:
            raise ValueError("directory does not fit one sector")
        dirdata[pos:pos + len(rec)] = rec
        pos += len(rec)
    image[root_lba * SECTOR:(root_lba + 1) * SECTOR] = dirdata

    for name, data in files.items():
        extent, _ = placements[name]
        image[extent * SECTOR:extent * SECTOR + len(data)] = data

    return bytes(image)


def _bcd(value: int) -> int:
    return ((value // 10) << 4) | (value % 10)


def wrap_2352(iso: bytes, mode: int = 1) -> bytes:
    """Wrap 2048-byte sectors into 2352-byte raw sectors (mode 1 or 2)."""
    header = 16 if mode == 1 else 24
    out = bytearray()
    for lba in range(len(iso) // SECTOR):
        msf = lba + 150
        hdr = SYNC + bytes([_bcd(msf // 4500), _bcd((msf // 75) % 60), _bcd(msf % 75)])
        hdr += bytes([mode])
        if mode == 2:
            hdr += b"\x00\x00\x08\x00"     # subheader: form 1, data
        sector = bytearray(2352)
        sector[0:len(hdr)] = hdr
        chunk = iso[lba * SECTOR:(lba + 1) * SECTOR]
        sector[header:header + len(chunk)] = chunk
        out += sector
    return bytes(out)


def default_files(boot: bytes | None = None) -> dict[str, bytes]:
    """Boot executable first (root order decides discovery), then extras."""
    files = {BOOT_NAME: boot if boot is not None else SH2_PROGRAM}
    files.update(EXTRA_FILES)
    return files


def write_fixture(directory: str, kind: str = "mode1_2352",
                  with_cue: bool = True, volume_id: str = "MKR_TEST",
                  preset: str | None = None, system_area: bytes | None = None,
                  files: dict[str, bytes] | None = None) -> dict:
    """Write a fixture image and return its paths.

    kind:   'mode1_2352' | 'mode1_2048' | 'mode2_2352'
    preset: 'usa' | 'japan' | 'undub' (or None for the default header)
    """
    os.makedirs(directory, exist_ok=True)
    if system_area is None:
        system_area = make_ipbin(**PRESETS[preset]) if preset else IP_BIN
    iso = build_iso(files or default_files(), volume_id=volume_id,
                    system_area=system_area)
    result = {"dir": directory, "kind": kind, "system_area": system_area}
    if kind == "mode1_2048":
        path = os.path.join(directory, "game.iso")
        with open(path, "wb") as f:
            f.write(iso)
        result.update(disc=path, mode="MODE1/2048", bin=None)
        return result

    mode = 2 if kind == "mode2_2352" else 1
    path = os.path.join(directory, "game.bin")
    with open(path, "wb") as f:
        f.write(wrap_2352(iso, mode))
    result.update(bin=path, mode="MODE%d/2352" % mode)
    if with_cue:
        cue = os.path.join(directory, "game.cue")
        with open(cue, "w") as f:
            f.write('FILE "game.bin" BINARY\n')
            f.write('  TRACK 01 %s\n' % result["mode"])
            f.write("    INDEX 01 00:00:00\n")
        result["disc"] = cue
    else:
        result["disc"] = path
    return result
