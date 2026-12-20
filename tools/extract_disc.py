#!/usr/bin/env python3
"""Extract IP.BIN and the boot executable from a Sega Saturn disc image.

Usage:
    tools/extract_disc.py --disc baserom/mkr.cue                 # auto-detect
    tools/extract_disc.py --disc baserom/mkr.cue --version usa
    tools/extract_disc.py --disc baserom/mkr.cue --list

Writes into --out (default baserom/<version>):

    IP.BIN         the 32 KB system area (sectors 0..15)
    1ST_READ.BIN   the boot executable, whatever it is called on the disc
    extract.json   provenance: disc, detected version, real ISO name, hashes

The image must be the user's own dump. Nothing is downloaded.
"""

from __future__ import annotations

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import saturn_disc  # noqa: E402

BOOT_OUT_NAME = "1ST_READ.BIN"   # canonical project name for the boot image


def extract(disc: str, out_dir: str, version: str = "auto",
            versions_path: str | None = None, force: bool = False) -> dict:
    versions = saturn_disc.load_versions(versions_path)
    track, mode = saturn_disc.open_disc(disc)
    try:
        ipbin = saturn_disc.read_system_area(track)
        ip_info = saturn_disc.parse_ipbin(ipbin)
        if not ip_info["magic_ok"]:
            raise saturn_disc.DiscError(
                "sector 0 does not start with 'SEGA SEGASATURN'; this is not a "
                "Saturn data track (or the dump is misaligned)")

        key, entry = saturn_disc.resolve_version(version, ip_info, versions)

        iso = saturn_disc.Iso9660(track)
        boot_name, boot_rec = saturn_disc.find_boot_executable(
            iso, entry.get("iso_name"))
        boot = iso.read_extent(boot_rec["extent"], boot_rec["size"])

        os.makedirs(out_dir, exist_ok=True)
        ip_path = os.path.join(out_dir, "IP.BIN")
        bin_path = os.path.join(out_dir, BOOT_OUT_NAME)
        for path, blob in ((ip_path, ipbin), (bin_path, boot)):
            if os.path.exists(path) and not force:
                raise saturn_disc.DiscError(
                    "%s already exists; use --force to overwrite" % path)
            with open(path, "wb") as f:
                f.write(blob)

        exec_sha = saturn_disc.sha256_file(bin_path)
        ip_sha = saturn_disc.sha256_file(ip_path)
        expected_exec = entry.get("exec_sha256")
        exec_ok = (expected_exec is None) or (exec_sha == expected_exec)
        expected_ip = entry.get("ip_sha256")
        ip_ok = (expected_ip is None) or (ip_sha == expected_ip)

        manifest = {
            "disc": os.path.abspath(disc),
            "track": track.path,
            "track_mode": mode,
            "sectors": track.sector_count,
            "volume_id": iso.volume_id,
            "version": key,
            "version_label": entry.get("label", key),
            "product_number": ip_info.get("product_number", ""),
            "area_codes": ip_info.get("area_codes", ""),
            "release_date": ip_info.get("release_date", ""),
            "iso_boot_name": boot_name,
            "boot_size": len(boot),
            "boot_sha256": exec_sha,
            "boot_hash_expected": expected_exec,
            "boot_hash_ok": exec_ok,
            "ip_sha256": ip_sha,
            "ip_hash_expected": expected_ip,
            "ip_hash_ok": ip_ok,
            "same_exec_as": entry.get("same_exec_as"),
        }
        with open(os.path.join(out_dir, "extract.json"), "w", encoding="utf-8") as f:
            json.dump(manifest, f, indent=2)
            f.write("\n")

        manifest["_paths"] = {"ip": ip_path, "boot": bin_path}
        manifest["_ip_info"] = ip_info
        return manifest
    finally:
        track.close()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--disc", required=True, help=".cue, .iso or .bin image")
    ap.add_argument("--out", default=None,
                    help="output directory (default: baserom/<version>)")
    ap.add_argument("--version", default="auto",
                    help="usa | japan | undub | auto (default: auto)")
    ap.add_argument("--versions", default=None,
                    help="path to config/versions.json")
    ap.add_argument("--list", action="store_true", help="list ISO9660 files and exit")
    ap.add_argument("--force", action="store_true", help="overwrite existing outputs")
    args = ap.parse_args(argv)

    try:
        track, mode = saturn_disc.open_disc(args.disc)
    except saturn_disc.DiscError as exc:
        print("error: %s" % exc, file=sys.stderr)
        return 2

    try:
        ipbin = saturn_disc.read_system_area(track)
        ip_info = saturn_disc.parse_ipbin(ipbin)
        if not ip_info["magic_ok"]:
            print("error: sector 0 does not start with 'SEGA SEGASATURN'; this is "
                  "not a Saturn data track (or the dump is misaligned)",
                  file=sys.stderr)
            return 2
        iso = saturn_disc.Iso9660(track)
        print("disc      : %s" % args.disc)
        print("track     : %s (%s)" % (track.path, mode))
        print("sectors   : %d x %d bytes" % (track.sector_count, track.raw_size))
        print("volume id : %r" % iso.volume_id)
        print()
        print(saturn_disc.format_ipbin(ip_info))
        print()

        versions = saturn_disc.load_versions(args.versions)
        try:
            key, entry = saturn_disc.resolve_version(args.version, ip_info, versions)
            print("version   : %s — %s" % (key, entry.get("label", key)))
            if entry.get("note"):
                print("note      : %s" % entry["note"])
        except saturn_disc.DiscError as exc:
            print("version   : unresolved (%s)" % exc)
            key = None
        print()

        if args.list:
            for path, rec in iso.list_files():
                print("  %10d  %s" % (rec["size"], path))
            return 0

        files = iso.list_files()
        print("ISO9660 (%d files), first 25:" % len(files))
        for path, rec in files[:25]:
            print("  %10d  %s" % (rec["size"], path))
        if len(files) > 25:
            print("  ... %d more" % (len(files) - 25))
        print()
    except saturn_disc.DiscError as exc:
        print("error: %s" % exc, file=sys.stderr)
        return 2
    finally:
        track.close()

    if key is None:
        print("error: cannot choose an output directory without a known version; "
              "pass --version or add the disc to config/versions.json",
              file=sys.stderr)
        return 2

    out_dir = args.out or os.path.join("baserom", key)
    try:
        res = extract(args.disc, out_dir, key, args.versions, force=args.force)
    except saturn_disc.DiscError as exc:
        print("error: %s" % exc, file=sys.stderr)
        return 2

    print("extracted into %s/" % out_dir)
    print("  IP.BIN        %8d bytes  sha256=%s" % (len(ipbin), res["ip_sha256"]))
    print("  1ST_READ.BIN  %8d bytes  sha256=%s" % (res["boot_size"], res["boot_sha256"]))
    print("  (ISO name of the boot file was %r)" % res["iso_boot_name"])
    print("  extract.json  provenance manifest")
    print()

    rc = 0
    if res["boot_hash_ok"]:
        print("boot executable matches the published hash for '%s'." % res["version"])
    else:
        rc = 1
        print("error: boot executable hash does NOT match config/versions.json "
              "for '%s'." % res["version"], file=sys.stderr)
        print("       expected %s" % res["boot_hash_expected"], file=sys.stderr)
        print("       got      %s" % res["boot_sha256"], file=sys.stderr)
        print("       the dump is a different build (or a modified/undub disc "
              "not yet registered).", file=sys.stderr)
    if res["same_exec_as"]:
        print("this build shares its executable with '%s'." % res["same_exec_as"])
    print()
    print("next: make check VERSION=%s" % res["version"])
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
