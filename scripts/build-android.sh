#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# build-android.sh — Full Android build pipeline for Zhenzhu Engine
#
# Usage:
#   ./scripts/build-android.sh [debug|release] [game|uilab]   (default: debug game)
#
# Prerequisites (run once — see SETUP section below):
#   1. Android SDK + NDK installed
#   2. ANDROID_NDK_HOME exported
#   3. android/local.properties created from template
#   4. Gradle wrapper bootstrapped  (cd android && gradle wrapper)
#   5. raylib built for Android arm64-v8a
#   6. box2d built for Android arm64-v8a
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_TYPE="${1:-debug}"
APP="${2:-game}"
case "$APP" in
    game)  PACKAGE="com.zhenzhu.mygame" ;;
    uilab) PACKAGE="com.zhenzhu.uilab"  ;;
    *) echo "ERROR: unknown app '$APP' (game | uilab)"; exit 1 ;;
esac
FLAVOR="$(tr '[:lower:]' '[:upper:]' <<< "${APP:0:1}")${APP:1}"   # game → Game

# ── Validate prerequisites ────────────────────────────────────────────────────

# ANDROID_NDK_HOME is optional: SConstruct picks the newest NDK under ~/Android/Sdk/ndk.

if [[ ! -f "$ROOT/android/local.properties" ]]; then
    echo "ERROR: android/local.properties not found."
    echo "  cp android/local.properties.template android/local.properties"
    echo "  Then fill in sdk.dir and ndk.dir."
    exit 1
fi

RAYLIB_SO="$ROOT/vendor/raylib/android/arm64-v8a/libraylib.a"
BOX2D_SO="$ROOT/vendor/box2d/android/arm64-v8a/libbox2d.a"

if [[ ! -f "$RAYLIB_SO" ]]; then
    echo "ERROR: Android raylib not found at $RAYLIB_SO"
    echo "  See scripts/build-deps-android.sh to cross-compile vendor libs."
    exit 1
fi

if [[ ! -f "$BOX2D_SO" ]]; then
    echo "ERROR: Android box2d not found at $BOX2D_SO"
    echo "  See scripts/build-deps-android.sh to cross-compile vendor libs."
    exit 1
fi

# ── Step 1: Compile .so via SCons ─────────────────────────────────────────────

echo ""
echo "=== [1/3] Compiling libgame.so (platform=android, app=${APP}, ${BUILD_TYPE}) ==="
cd "$ROOT"

SCONS_DEBUG=0
[[ "$BUILD_TYPE" == "debug" ]] && SCONS_DEBUG=1

scons platform=android app="$APP" debug=$SCONS_DEBUG -j"$(nproc)"

echo "  → android/jni/${APP}/arm64-v8a/libgame.so"

# ── Step 2: Package APK via Gradle ───────────────────────────────────────────

echo ""
echo "=== [2/3] Packaging APK via Gradle ==="
cd "$ROOT/android"

if [[ ! -f "gradlew" ]]; then
    echo "ERROR: android/gradlew not found."
    echo "  cd android && gradle wrapper   (requires Gradle installed system-wide)"
    exit 1
fi

chmod +x gradlew

if [[ "$BUILD_TYPE" == "release" ]]; then
    ./gradlew "assemble${FLAVOR}Release"
    APK_PATH="$(ls "$ROOT"/android/build/outputs/apk/"$APP"/release/*.apk | head -1)"
else
    ./gradlew "assemble${FLAVOR}Debug"
    APK_PATH="$(ls "$ROOT"/android/build/outputs/apk/"$APP"/debug/*.apk | head -1)"
fi

echo "  → $APK_PATH"

# ── Step 3: Install (optional) ────────────────────────────────────────────────

echo ""
echo "=== [3/3] Install to connected device? ==="
if [ -t 0 ] && command -v adb &>/dev/null && adb devices | grep -q "device$"; then
    read -rp "  Device found. Install now? [y/N] " REPLY
    if [[ "$REPLY" =~ ^[Yy]$ ]]; then
        adb install -r "$APK_PATH"
        echo "  Installed. Launch: adb shell am start -n ${PACKAGE}/com.zhenzhu.engine.ZhenzhuActivity"
    fi
else
    echo "  No adb device detected. Install manually:"
    echo "  adb install -r $APK_PATH"
fi

echo ""
echo "Done."
