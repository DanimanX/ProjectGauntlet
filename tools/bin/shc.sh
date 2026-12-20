#!/usr/bin/env bash
# FireHearth — compatibility shim. The real driver is tools/shc/cc.py.
#
# This file used to run shc.exe directly and hand its Hitachi-syntax assembly
# to GNU as, which does not work: SHC needs SHC_LIB/SHC_TMP, rejects `//`
# comments and `inline`/`long long`, and writes SYSROF objects, not assembly
# GNU can assemble. tools/shc/cc.py does all of that (preprocess, adapt,
# compile, SYSROF -> ELF with elfcnv.exe). Keep this shim so older commands
# and docs keep working.
#
#   tools/bin/shc.sh --check
#   tools/bin/shc.sh -optimize=1 -speed [shc options] <src.c> -o <out.o>
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"

exec python3 "$ROOT/tools/shc/cc.py" "$@"
