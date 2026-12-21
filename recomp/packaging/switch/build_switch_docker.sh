#!/usr/bin/env bash
# Local Docker wrapper to build ProjectGauntlet for Nintendo Switch (.nro)
# using devkitpro/devkita64 + kkozhelin/turbo-switch-vulkan.
#
# Usage:
#   ./recomp/packaging/switch/build_switch_docker.sh [OUT_DIR]
#   FH_DISC=baserom/japan/"Thunder Force V (Japan).cue" ./recomp/packaging/switch/build_switch_docker.sh dist
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="${1:-dist}"
ENV_ARGS=()
if [ -n "${FH_DISC:-}" ]; then
  ENV_ARGS+=(-e "FH_DISC=/w/$FH_DISC" -e "JOBS=2")
fi
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$REPO:/w" -w /w \
  "${ENV_ARGS[@]}" \
  devkitpro/devkita64:latest \
  bash -lc "recomp/packaging/switch/make_nro.sh '$OUT'"
