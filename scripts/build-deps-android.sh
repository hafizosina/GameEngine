#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# build-deps-android.sh — Cross-compile raylib for Android arm64-v8a
#
# Box2D is not built here: SCons compiles vendor/box2d/src/*.c for Android itself.
#
# Run once. Output goes to vendor/raylib/android/arm64-v8a/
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

# Local raylib patches (vendor/ is not in this repo's git): ALooper_pollOnce on Android, and
# CloseAudioDevice stopping the device before destroying its mutex. Applied once, idempotent.
if git -C "$RAYLIB_SRC" apply --check "$SCRIPT_DIR/raylib-patches.diff" 2>/dev/null; then
    git -C "$RAYLIB_SRC" apply "$SCRIPT_DIR/raylib-patches.diff"
    echo "  raylib patches applied"
fi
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

echo ""
echo "Done. Run scripts/build-android.sh to build the APK."
