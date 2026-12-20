#!/bin/sh
# Build a private mount namespace in which wine's compiled-in paths exist,
# then run wine under a static qemu. No root: this runs inside
# `unshare -Ur -m`.
#
# Why: Debian's wine hardcodes /usr/lib/<arch>-linux-gnu/wine for its module
# directory and /usr/lib/wine for its loader. The packages are unpacked into
# a sysroot rather than installed, so those paths do not exist on the host.
#
# The overlay is assembled in a staging directory and bound over /usr only at
# the end, so there is never a moment where /usr lacks the dynamic loader
# (which would break the native commands this script still needs).
set -eu

SYSROOT=${SHC_SYSROOT:?}
QEMU=${SHC_QEMU:?}
STAGE=/tmp/wine-stage.$$

# The real /usr is bind-mounted at $REAL first: the stage must point *there*,
# not at /usr, or every symlink resolves back into the stage (ELOOP).
REAL=/tmp/usr.real
mkdir -p "$REAL" "$STAGE"
mount --bind /usr "$REAL"
for e in "$REAL"/*; do
    ln -s "$e" "$STAGE/$(basename "$e")"
done
rm -f "$STAGE/lib"
mkdir -p "$STAGE/lib/i386-linux-gnu" "$STAGE/lib/x86_64-linux-gnu" "$STAGE/lib/wine"
for e in "$REAL"/lib/*; do
    ln -s "$e" "$STAGE/lib/$(basename "$e")"
done
ln -sfn "$SYSROOT/usr/lib/i386-linux-gnu/wine" "$STAGE/lib/i386-linux-gnu/wine"
ln -sfn "$SYSROOT/usr/lib/wine" "$STAGE/lib/wine"
if [ -d "$SYSROOT/usr/lib/x86_64-linux-gnu/wine" ]; then
    ln -sfn "$SYSROOT/usr/lib/x86_64-linux-gnu/wine" \
            "$STAGE/lib/x86_64-linux-gnu/wine"
fi

mount --bind "$STAGE" /usr
# The guest loader lives in the sysroot, not on the host.
QEMU_LD_PREFIX="$SYSROOT"
export QEMU_LD_PREFIX
exec "$QEMU" "$SYSROOT/usr/lib/wine/${SHC_LOADER:-wine}" "$@"
