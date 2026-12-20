#!/usr/bin/env bash
# FireHearth — fetch the ORIGINAL Saturn compiler (Cygnus 2.7-96Q3) and make
# it runnable on any Linux host, including ARM machines.
#
# The compiler is `cc1-native64` from sozud/saturn-compiler-repro: a
# reconstruction of GNU C version cygnus-2.7-96q3 SOA-960904, the SH compiler
# shipped on the November 1996 Sega DTS CD. That repository verifies its
# output against the historical stripped COFF payload, so this is the real
# compiler, not an approximation.
#
# cc1-native64 is an x86-64 ELF. On an ARM host it is executed through
# qemu-user with an x86-64 glibc extracted next to it. Nothing is installed
# system-wide and no root is needed.
#
# Usage:
#   tools/cc1/setup.sh            # download and verify everything
#   tools/cc1/setup.sh --check     # report what is present
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REL="https://github.com/sozud/saturn-compiler-repro/releases/download/v1.0.0"
CC1_SHA="67f8072355ea2860decb48df87001badbad180008044be1181c1178b65163320"
LIBC_DEB="libc6_2.41-12+deb13u5_amd64.deb"
LIBC_URL="http://deb.debian.org/debian/pool/main/g/glibc/$LIBC_DEB"

if [[ "${1:-}" == "--check" ]]; then
  ok=1
  [[ -x "$HERE/bin/cc1-native64" ]] || { echo "missing: cc1-native64"; ok=0; }
  # The sysroot and the emulator are only needed off x86-64: on an x86-64
  # host cc1-native64 is an ELF this machine runs directly.
  if [[ "$(uname -m)" != "x86_64" ]]; then
    [[ -x "$HERE/bin/qemu-x86_64" ]] || { echo "missing: qemu-x86_64"; ok=0; }
    [[ -d "$HERE/x86root/usr"     ]] || { echo "missing: x86-64 glibc sysroot"; ok=0; }
  fi
  if [[ "$ok" == "1" ]]; then
    echo "compiler present:"
    "$HERE/bin/cc1" -quiet -O2 -m2 -mb /dev/null -o /dev/null 2>&1 | head -3
    echo "OK"
  fi
  exit $((1 - ok))
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$HERE/bin" "$HERE/x86root"

echo "== compiler (cygnus-2.7-96q3 SOA-960904) =="
curl -sSL --max-time 300 -o "$tmp/cc1.tar.gz" "$REL/cc1-native64.tar.gz"
got="$(sha256sum "$tmp/cc1.tar.gz" | cut -d' ' -f1)"
if [[ "$got" != "$CC1_SHA" ]]; then
  echo "error: checksum mismatch for cc1-native64.tar.gz" >&2
  echo "  expected $CC1_SHA" >&2
  echo "  got      $got" >&2
  exit 1
fi
echo "checksum OK ($CC1_SHA)"
tar xzf "$tmp/cc1.tar.gz" -C "$HERE/bin"
chmod +x "$HERE/bin/cc1-native64"

host_arch_now="$(uname -m)"
if [[ "$host_arch_now" == "x86_64" ]]; then
  echo "== x86-64 glibc: not needed, this host runs cc1-native64 directly =="
else
  echo "== x86-64 glibc (execution only, for qemu-user) =="
  curl -sSL --max-time 300 -o "$tmp/libc6.deb" "$LIBC_URL"
  if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb -x "$tmp/libc6.deb" "$tmp/libc"
  else
    ( cd "$tmp" && ar p libc6.deb data.tar.xz > data.tar.xz && \
      mkdir -p libc && tar -xJf data.tar.xz -C libc )
  fi
  cp -a "$tmp/libc/usr" "$HERE/x86root/usr"
  ln -sfn usr/lib   "$HERE/x86root/lib"
  ln -sfn usr/lib64 "$HERE/x86root/lib64"
fi

echo "== qemu-user (x86-64 on this host) =="
host_arch="$(uname -m)"
if [[ "$host_arch" == "x86_64" ]]; then
  echo "host is x86-64: no emulator needed"
else
  ( cd "$tmp" && apt-get download qemu-user >/dev/null 2>&1 )
  dpkg-deb -x "$tmp"/qemu-user_*.deb "$tmp/qemu"
  cp "$tmp/qemu/usr/bin/qemu-x86_64" "$HERE/bin/"
  chmod +x "$HERE/bin/qemu-x86_64"
fi

echo
"$HERE/bin/cc1" -quiet -O2 -m2 -mb /dev/null -o /dev/null 2>&1 | head -3
echo
echo "ready: $HERE/bin/cc1"
echo "verify with: make verify CC1=1"
