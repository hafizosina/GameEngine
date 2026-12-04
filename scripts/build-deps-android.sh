#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# build-deps-android.sh — Cross-compile raylib and box2d for Android arm64-v8a
#
# Run once. Output goes to vendor/*/android/arm64-v8a/
# Requires: ANDROID_NDK_HOME set, cmake, make
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

API=26        # min API level matching build.gradle minSdk
ABI=arm64-v8a

if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
    echo "ERROR: ANDROID_NDK_HOME is not set."
    exit 1
fi

TOOLCHAIN="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
if [[ ! -f "$TOOLCHAIN" ]]; then
    echo "ERROR: NDK toolchain file not found at $TOOLCHAIN"
    exit 1
fi

# ── raylib ────────────────────────────────────────────────────────────────────

echo "=== Building raylib for Android arm64-v8a ==="

RAYLIB_SRC="$ROOT/vendor/raylib"
RAYLIB_OUT="$ROOT/vendor/raylib/android/$ABI"
mkdir -p "$RAYLIB_OUT"

cmake -S "$RAYLIB_SRC" -B "$RAYLIB_SRC/build-android" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_PLATFORM="android-$API" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF \
    -DPLATFORM=Android \
    -DOPENGL_VERSION="ES 2.0" \
    -DBUILD_EXAMPLES=OFF

cmake --build "$RAYLIB_SRC/build-android" --parallel

cp "$RAYLIB_SRC/build-android/raylib/libraylib.a" "$RAYLIB_OUT/"
echo "  → $RAYLIB_OUT/libraylib.a"

# ── box2d ─────────────────────────────────────────────────────────────────────

echo "=== Building box2d for Android arm64-v8a ==="

BOX2D_SRC="$ROOT/vendor/box2d"
BOX2D_OUT="$ROOT/vendor/box2d/android/$ABI"
mkdir -p "$BOX2D_OUT"

cmake -S "$BOX2D_SRC" -B "$BOX2D_SRC/build-android" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_PLATFORM="android-$API" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBOX2D_BUILD_UNIT_TESTS=OFF \
    -DBOX2D_BUILD_TESTBED=OFF

cmake --build "$BOX2D_SRC/build-android" --parallel

# Box2D 2.4.1 outputs libbox2d.a in the build root (not bin/).
# The find handles any layout variation across Box2D minor versions.
BOX2D_LIB=$(find "$BOX2D_SRC/build-android" -name "libbox2d.a" | head -1)
if [[ -z "$BOX2D_LIB" ]]; then
    echo "ERROR: libbox2d.a not found after build — check CMake output above."
    exit 1
fi
cp "$BOX2D_LIB" "$BOX2D_OUT/"
echo "  → $BOX2D_OUT/libbox2d.a"

echo ""
echo "Done. Run scripts/build-android.sh to build the APK."
