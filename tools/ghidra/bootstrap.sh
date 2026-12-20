#!/usr/bin/env bash
# FireHearth — import 1ST_READ.BIN into Ghidra with the Saturn memory map,
# run auto-analysis and export the function list to config/symbols.txt.
#
# Usage: tools/ghidra/bootstrap.sh [projdir] [projname]
# Env:   GHIDRA_INSTALL_DIR, FIREHEARTH_PY (python with pyghidra installed)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJDIR="${1:-${FIREHEARTH_PROJ:-$ROOT/ghidra_proj}}"
PROJNAME="${2:-projectgauntlet}"
G="${GHIDRA_INSTALL_DIR:-$HOME/opt/ghidra_12.1.4_PUBLIC}"
PY="${FIREHEARTH_PY:-$ROOT/tools/.venv/bin/python}"
BIN="${FIREHEARTH_BIN:-$ROOT/baserom/1ST_READ.BIN}"
SYMBOLS="${FIREHEARTH_SYMBOLS:-$ROOT/config/symbols.txt}"
LANG_ID="SuperH:BE:32:SH-2"
BASE_ADDR="${FIREHEARTH_BASE:-0x06010000}"

export FIREHEARTH_ROOT="$ROOT"
if [[ -d "$HOME/opt/jdk-21" ]]; then
  export JAVA_HOME="${JAVA_HOME:-$HOME/opt/jdk-21}"
elif [[ -d "/usr/lib/jvm/default" ]]; then
  export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/default}"
fi
export GHIDRA_INSTALL_DIR="$G"

if [[ ! -x "$PY" ]]; then
  echo "error: python with pyghidra not found at $PY" >&2
  echo "       create it with: uv venv tools/.venv && uv pip install --python tools/.venv/bin/python pyghidra" >&2
  exit 2
fi
if [[ ! -f "$BIN" ]]; then
  echo "error: $BIN not found." >&2
  echo "       put your own disc image in baserom/ and run:" >&2
  echo "         make extract DISC=baserom/<game>.cue" >&2
  exit 2
fi

LAUNCHER="$G/Ghidra/Features/PyGhidra/support/pyghidra_launcher.py"
if [[ ! -f "$LAUNCHER" ]]; then
  echo "error: pyghidra_launcher.py not found under $G" >&2
  exit 2
fi

mkdir -p "$PROJDIR"
echo "== import  $BIN @ $BASE_ADDR ($LANG_ID) =="
"$PY" "$LAUNCHER" "$G" -H "$PROJDIR" "$PROJNAME" \
  -import "$BIN" \
  -loader BinaryLoader -loader-baseAddr "$BASE_ADDR" \
  -processor "$LANG_ID" \
  -scriptPath "$ROOT/tools/ghidra" \
  -preScript setup_saturn.py \
  -overwrite

echo
echo "== export symbols =="
"$PY" "$LAUNCHER" "$G" -H "$PROJDIR" "$PROJNAME" \
  -process 1ST_READ.BIN -noanalysis \
  -scriptPath "$ROOT/tools/ghidra" \
  -postScript export_symbols.py "$SYMBOLS"

echo
echo "== summary =="
count=$(grep -c ' f ' "$SYMBOLS" 2>/dev/null || true)
printf "functions in %s: %s\n" "$SYMBOLS" "${count:-0}"
if [[ "${count:-0}" == "0" ]]; then
  echo "warning: no functions exported; check the entry point and analysis log" >&2
fi
echo "next: make split"
