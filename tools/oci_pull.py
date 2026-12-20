#!/usr/bin/env python3
"""Pull an OCI image from a registry and extract it, without docker/podman.

Usage: tools/oci_pull.py <registry> <repository> <tag> <destdir>
Example:
  tools/oci_pull.py ghcr.io decompme/compilers/dreamcast/shc-v5.0r32 latest /tmp/img

Layers are applied in order; whiteouts are honoured. Only the pieces this
project needs (a compiler binary and its support files) are recovered, so
there is no attempt to build a runnable rootfs.
"""

from __future__ import annotations

import json
import os
import sys
import tarfile
import urllib.request

ACCEPT = ", ".join([
    "application/vnd.oci.image.index.v1+json",
    "application/vnd.docker.distribution.manifest.list.v2+json",
    "application/vnd.oci.image.manifest.v1+json",
    "application/vnd.docker.distribution.manifest.v2+json",
])


def get(url: str, token: str | None = None) -> bytes:
    req = urllib.request.Request(url)
    if token:
        req.add_header("Authorization", "Bearer " + token)
    with urllib.request.urlopen(req, timeout=120) as r:
        return r.read()


def anonymous_token(registry: str, repo: str) -> str:
    url = ("https://%s/token?scope=repository:%s:pull&service=%s"
           % (registry, repo, registry))
    return json.loads(get(url)).get("token", "")


def fetch_manifest(registry: str, repo: str, ref: str, token: str) -> dict:
    url = "https://%s/v2/%s/manifests/%s" % (registry, repo, ref)
    req = urllib.request.Request(url)
    req.add_header("Authorization", "Bearer " + token)
    req.add_header("Accept", ACCEPT)
    with urllib.request.urlopen(req, timeout=120) as r:
        return json.loads(r.read())


def pick_manifest(index: dict) -> str:
    """Return the digest of the linux/amd64 image inside an index."""
    for m in index.get("manifests", []):
        plat = m.get("platform") or {}
        if plat.get("os") == "linux" and plat.get("architecture") == "amd64":
            return m["digest"]
    raise SystemExit("no linux/amd64 manifest in this index")


def main(argv: list[str]) -> int:
    if len(argv) != 5:
        print(__doc__, file=sys.stderr)
        return 2
    registry, repo, ref, dest = argv[1:]
    token = anonymous_token(registry, repo)
    if not token:
        print("error: registry refused an anonymous pull token", file=sys.stderr)
        return 2

    man = fetch_manifest(registry, repo, ref, token)
    if "manifests" in man:
        digest = pick_manifest(man)
        man = fetch_manifest(registry, repo, digest, token)
    if "layers" not in man:
        print("error: manifest has no layers", file=sys.stderr)
        return 2

    os.makedirs(dest, exist_ok=True)
    total = 0
    for i, layer in enumerate(man["layers"]):
        dg = layer["digest"]
        size = layer.get("size", 0)
        total += size
        print("layer %d/%d %s (%.1f MB)" % (i + 1, len(man["layers"]), dg[:19],
                                            size / 1048576), flush=True)
        blob = get("https://%s/v2/%s/blobs/%s" % (registry, repo, dg), token)
        path = os.path.join(dest, "_layer_%02d.tar.gz" % i)
        with open(path, "wb") as f:
            f.write(blob)
        with tarfile.open(path) as tf:
            for member in tf.getmembers():
                name = member.name.lstrip("./")
                if not name or name.startswith("_layer_"):
                    continue
                # Whiteouts delete a path from the layer below.
                if os.path.basename(name).startswith(".wh."):
                    target = os.path.join(dest, os.path.dirname(name),
                                          os.path.basename(name)[4:])
                    if os.path.isdir(target):
                        import shutil
                        shutil.rmtree(target, ignore_errors=True)
                    elif os.path.exists(target):
                        os.unlink(target)
                    continue
                tf.extract(member, dest, filter="data")
        os.unlink(path)
    print("extracted %d layers (%.1f MB) into %s"
          % (len(man["layers"]), total / 1048576, dest))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
