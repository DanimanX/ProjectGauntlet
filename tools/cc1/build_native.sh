#!/bin/sh
# FireHearth — build the Saturn SH compiler (cygnus-2.7-96q3 SOA-960904)
# natively for the host architecture, from the released source archive.
#
# Why: the upstream prebuilt `cc1-native64` is an x86-64 ELF. Emulating it
# under qemu-user works (tools/cc1/setup.sh) but makes every compile ~6x
# slower. On aarch64 we can build the same compiler from source instead.
#
# The recipe deliberately copies upstream's `native64` mode, which keeps
# `--host=i386-pc-linux` so that GCC 2.7's host-wide integer model stays
# 32-bit, while compiling and linking with the modern native compiler. Only
# the *building* compiler changes; the target stays sh-hms.
#
# GCC 2.7's config.sub predates aarch64, which is why an explicit host
# triple is not needed here: we keep i386-pc-linux as upstream does.
#
# Usage: tools/cc1/build_native.sh [repo-dir] [output]
set -eu

REPO=${1:-/tmp/screpro}
OUT=${2:-}
HERE=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
OUT=${OUT:-$HERE/bin/cc1-native-$([ "$(uname -m)" = "x86_64" ] && echo x86_64 || echo aarch64)}

jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}
archive="$REPO/source/SOA-960904.src.tar.gz"
patch_dir="$REPO/patches"

[ -f "$archive" ] || { echo "missing $archive" >&2; exit 1; }

expected_sha=c72a3786b106aff42deb37510a520c13d3b7e30d838ea4645fe223ccecab593e
actual_sha=$(sha256sum "$archive" | awk '{print $1}')
[ "$actual_sha" = "$expected_sha" ] || {
    echo "unexpected source archive checksum: $actual_sha" >&2; exit 1; }
echo "source archive verified ($actual_sha)"

stage=$(mktemp -d "$REPO/build.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT HUP INT TERM

tar -xzf "$archive" -C "$stage"
cp -a "$stage/src" "$stage/target"

apply_patches() {
    tree=$1
    while IFS= read -r name; do
        case "$name" in ''|'#'*) continue ;; esac
        patch -s -d "$tree" -p1 < "$patch_dir/$name"
    done < "$patch_dir/series"
}
apply_patches "$stage/target"
# same extra CSE fix upstream applies for every non-bootstrap build
patch -s -d "$stage/target" -p1 < "$patch_dir/0003-fix-cse-grouped-canonicalization.patch"

echo "== building byacc =="
( cd "$stage/target/byacc" && ./configure >/dev/null && \
  make -j"$jobs" CC=cc CFLAGS="-O2 -std=gnu89 -fcommon" >/dev/null )

echo "== configuring cc1 (host=i386-pc-linux, native compiler) =="
( cd "$stage/target/gcc" && \
  CC=cc ./configure --target=sh-hms --host=i386-pc-linux --build=i386-pc-linux \
  > "$stage/configure.log" 2>&1 ) || { tail -30 "$stage/configure.log"; exit 1; }

echo "== compiling cc1 =="
( cd "$stage/target/gcc" && \
  make -j"$jobs" cc1 CC=cc CFLAGS="-O2 -std=gnu89 -fcommon" \
  > "$stage/make.log" 2>&1 ) || { tail -40 "$stage/make.log"; exit 1; }

mkdir -p "$(dirname "$OUT")"
cp "$stage/target/gcc/cc1" "$OUT.new"
chmod +x "$OUT.new"
mv "$OUT.new" "$OUT"
echo "built: $OUT"
echo "sha256: $(sha256sum "$OUT" | cut -d' ' -f1)"
