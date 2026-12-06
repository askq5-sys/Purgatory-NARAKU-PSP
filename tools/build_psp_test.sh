#!/usr/bin/env bash
# Test EBOOT for a real PSP: the release (market) configuration plus the
# perf HUD and the diagnostic log (naraku_log.txt next to EBOOT.PBP). It
# reads the same assets as the release build, so it replaces only EBOOT.PBP
# in an installed NARAKU folder. Textures are swizzled as in the release
# (NARAKU_SWIZZLE_TEXTURES=OFF tries plain ones). NARAKU_HUD=OFF keeps the
# log but draws no counter on screen, so frames cost what they cost in the
# release. NARAKU_HALF_TILES=ON (the default here) keeps map tile atlases at
# the 24-pixel size they are drawn at. Usage: tools/build_psp_test.sh [output folder]
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="${1:-/mnt/c/Users/Rgood/Desktop/psp_test}"
SWIZZLE="${NARAKU_SWIZZLE_TEXTURES:-ON}"
HUD="${NARAKU_HUD:-ON}"
HALF_TILES="${NARAKU_HALF_TILES:-ON}"
PALETTE_FOG="${NARAKU_PALETTE_FOG:-ON}"

BUILD_DIR="$ROOT_DIR/build_psp_test"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
psp-cmake -DNARAKU_COMPRESSED_ASSETS=ON -DNARAKU_GAME_DIR=NARAKU \
    -DNARAKU_PERF_HUD=ON -DNARAKU_DIAG_LOG=ON -DNARAKU_DEBUG_DEFAULT_ON=ON -DNARAKU_BOOT_DIAGNOSTICS=OFF \
    -DNARAKU_SWIZZLE_TEXTURES="$SWIZZLE" -DNARAKU_HALF_TILES="$HALF_TILES" -DNARAKU_PALETTE_FOG="$PALETTE_FOG" \
    -DNARAKU_HUD_HIDDEN="$([[ $HUD == OFF ]] && echo ON || echo OFF)" ..
make -B -j"$(nproc)"
test -s EBOOT.PBP
python3 "$ROOT_DIR/tools/check_eboot_imports.py" EBOOT.PBP

mkdir -p "$OUT_DIR"
cp EBOOT.PBP "$OUT_DIR/EBOOT.PBP"
echo "Test EBOOT (swizzled textures: $SWIZZLE, half tiles: $HALF_TILES, palette fog: $PALETTE_FOG, counter on screen: $HUD) written to $OUT_DIR/EBOOT.PBP"
echo "Replace EBOOT.PBP in PSP/GAME/NARAKU; the log is PSP/GAME/NARAKU/naraku_log.txt."
