#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SOURCE_GAME="${1:-${NARAKU_GAME:-$HOME/Documents/PPSSPP/PSP/GAME/NARAKU}}"
DEST_GAME="${2:-${SOURCE_GAME%/}_MARKET}"

test -d "$SOURCE_GAME/assets"
test -f "$SOURCE_GAME/EBOOT.PBP"
source_real="$(realpath "$SOURCE_GAME")"
dest_real="$(realpath -m "$DEST_GAME")"
if [[ "$source_real" == "$dest_real" ]]; then
    echo "Source and market destination must be different directories." >&2
    exit 2
fi
case "$dest_real/" in
    "$source_real/"*)
        echo "Market destination cannot be inside the source game folder." >&2
        exit 2
        ;;
esac
case "$source_real/" in
    "$dest_real/"*)
        echo "Market destination cannot contain the source game folder." >&2
        exit 2
        ;;
esac

BUILD_DIR="$ROOT_DIR/build_market"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
# Release builds carry the diagnostic log and perf HUD switched off
# (Options > Debug mode turns them on); every option is passed so nothing an
# earlier build left in the CMake cache leaks in.
psp-cmake -DNARAKU_COMPRESSED_ASSETS=ON -DNARAKU_GAME_DIR=NARAKU \
    -DNARAKU_PERF_HUD=ON -DNARAKU_DIAG_LOG=ON -DNARAKU_DEBUG_DEFAULT_ON=OFF \
    -DNARAKU_SWIZZLE_TEXTURES="${NARAKU_SWIZZLE_TEXTURES:-ON}" \
    -DNARAKU_HALF_TILES="${NARAKU_HALF_TILES:-ON}" -DNARAKU_PALETTE_FOG="${NARAKU_PALETTE_FOG:-ON}" ..
if ! grep -q 'NARAKU_GAME_DIR' CMakeFiles/naraku_psp.dir/flags.make; then
    echo "CMake did not embed the game folder name in the EBOOT. Update CMakeLists.txt before building." >&2
    exit 1
fi
make -B -j"$(nproc)"
test -s EBOOT.PBP
python3 "$ROOT_DIR/tools/check_eboot_imports.py" EBOOT.PBP

mkdir -p "$DEST_GAME"
STAGE="$(mktemp -d "$DEST_GAME/.market-stage.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT
python3 "$ROOT_DIR/tools/pack_market_assets.py" "$SOURCE_GAME/assets" "$STAGE/assets"
# One archive instead of ~1000 files: each file opened on a memory stick
# costs 10-50 ms (runtime/asset_pack.h).
python3 "$ROOT_DIR/tools/prepare_title.py" "$STAGE/assets" "$ROOT_DIR/xmb/TITLE.PNG"
python3 "$ROOT_DIR/tools/build_asset_pack.py" "$STAGE/assets" --remove-loose
cp EBOOT.PBP naraku_led.prx "$STAGE/"

# Replace generated assets and executable only; saves/config are untouched.
OLD_ASSETS="$DEST_GAME/.market-assets-old.$$"
if [[ -e "$DEST_GAME/assets" ]]; then
    mv "$DEST_GAME/assets" "$OLD_ASSETS"
fi
if ! mv "$STAGE/assets" "$DEST_GAME/assets"; then
    if [[ -e "$OLD_ASSETS" ]]; then mv "$OLD_ASSETS" "$DEST_GAME/assets"; fi
    echo "Could not install compressed assets." >&2
    exit 1
fi
rm -rf "$OLD_ASSETS"
mv -f "$STAGE/naraku_led.prx" "$DEST_GAME/naraku_led.prx"
mv -f "$STAGE/EBOOT.PBP" "$DEST_GAME/EBOOT.PBP"
echo "Compressed market build deployed to: $DEST_GAME"
