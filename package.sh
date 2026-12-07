#!/bin/bash
# ============================================================
# package.sh — builds the mod and bundles it into a .levipack
# Run from the casa-builder/ root after xmake succeeds.
# ============================================================

set -e

SO_PATH="build/android/arm64-v8a/release/libcasabuilder.so"
OUT_DIR="dist"
PACK_NAME="casabuilder.levipack"

echo "==> Checking build..."
if [ ! -f "$SO_PATH" ]; then
    echo "ERROR: $SO_PATH not found. Run xmake first."
    exit 1
fi

echo "==> Stripping debug symbols..."
# Use NDK strip for arm64
NDK="${NDK:-$HOME/android-ndk-r28c}"
STRIP="$NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip"
if [ -f "$STRIP" ]; then
    "$STRIP" --strip-unneeded "$SO_PATH"
    echo "    Stripped: $(du -sh $SO_PATH | cut -f1)"
else
    echo "    (strip not found, skipping)"
fi

echo "==> Bundling .levipack..."
mkdir -p "$OUT_DIR"
rm -f "$OUT_DIR/$PACK_NAME"

# .levipack is a zip containing:
#   manifest.json
#   libcasabuilder.so
zip -j "$OUT_DIR/$PACK_NAME" manifest.json "$SO_PATH"

echo ""
echo "==> Done: $OUT_DIR/$PACK_NAME"
echo ""
echo "Install steps:"
echo "  1. Transfer $PACK_NAME to your Realme C75"
echo "     adb push $OUT_DIR/$PACK_NAME /sdcard/Download/"
echo "     — or — share via any file manager"
echo ""
echo "  2. Open LeviLauncher → Package Management tab"
echo "  3. Import package → select casabuilder.levipack"
echo "  4. Enable it, launch Minecraft"
echo ""
echo "In-game:"
echo "  - Tap the top-right button to open the mod menu"
echo "  - Browse to your .mcstructure file and load it"
echo "  - Use +X/Y/Z buttons to position the ghost outline"
echo "  - Tap LOCK & CONFIRM when positioned"
echo "  - PLACE ONE = manual, AUTO BUILD = fill everything"
