# Android — building and running

> **State (2026-12-04): two APKs build** — the game and the **UI Lab** test app (`apps/uilab`), as Gradle
> flavors that install side by side. Both contain the native libraries, assets and the Java activity
> (verified with `unzip -l` / `dexdump`). Neither has been **launched on a device** yet: the UI Lab exists
> to do exactly that and report back.

## What the port consists of

| Piece | Where |
|---|---|
| Compile-time platform flags | `engine/platform/Platform.hpp` — `Platform::IsAndroid` / `IsDesktop` |
| APK-aware file access | `engine/platform/FileSystem.{hpp,cpp}` — `ReadFile`, `Exists`, `ResolvePath`, `WritablePath` |
| Touch input | `engine/input/PointerTracker` (Android input hook, finger ids, capture), UI widgets (`UIJoystick`, …), `TouchBind` + virtual axes on `InputManager` |
| Screen adaptation | `InitWindow(0, 0)` = native resolution; game world letterboxed by `Renderer2D`; UI drawn full screen at native res (`BeginUI`); `Window::GetSafeArea()` from Java insets |
| Java side | `android/java/com/zhenzhu/engine/ZhenzhuActivity.java` (extends `NativeActivity`): immersive full screen, draws under the cutout, safe insets, share sheet, save to Downloads, text dialog, device info. C++ calls it through `engine/platform/AndroidBridge` (JNI). |
| Logging | spdlog → logcat (`adb logcat -s Zhenzhu`), file sink in internal storage |
| Lifecycle | `Scene::HandleBack()`, `SceneManager::{PauseTop,ResumeTop,HandleBack}`, focus-change handling in `Application::Run()` |
| Packaging | `SConstruct` `platform=android` branch, `android/` gradle project, `scripts/build-android.sh` |

On Android the engine and game compile together into a single `libgame.so` — there is no static library
step, unlike the Linux build.

## Prerequisites

| Requirement | State on this machine |
|---|---|
| Android SDK | `~/Android/Sdk` |
| NDK | `~/Android/Sdk/ndk/30.0.14904198`; `SConstruct` auto-detects the newest NDK under the SDK if `ANDROID_NDK_HOME` is unset, and fails with an explicit error if the toolchain is missing |
| `android/local.properties` | present, pointing at SDK + NDK 30 |
| Gradle | wrapper pinned to **8.14** (already on this machine), AGP **8.2.2**, `compileSdk`/`targetSdk` **36**, `minSdk` 26 |
| raylib for arm64-v8a | built: `vendor/raylib/android/arm64-v8a/libraylib.a` |
| Box2D | nothing to prebuild: SCons compiles `vendor/box2d/src/*.c` into `build/android/libbox2d.a` |

If `local.properties` is missing, copy `android/local.properties.template` and fill in `sdk.dir` and
`ndk.dir`.

## Build

```bash
export ANDROID_NDK_HOME=~/Android/Sdk/ndk/30.0.14904198

# one-time — cross-compile raylib (already done on this machine; Box2D is built by SCons)
bash scripts/build-deps-android.sh

# native library per app → android/jni/<app>/arm64-v8a/libgame.so
scons platform=android app=game  debug=0
scons platform=android app=uilab debug=0
scons platform=android app=animlab debug=0
scons platform=android app=animproto debug=0

# APKs (Gradle flavors) → android/build/outputs/apk/<app>/debug/MyGame-<app>-debug.apk
cd android && ./gradlew assembleGameDebug assembleUilabDebug assembleAnimlabDebug assembleAnimprotoDebug

# or the whole pipeline for one app, with an optional adb install at the end
bash scripts/build-android.sh debug uilab

# install + launch + follow the log
adb install -r android/build/outputs/apk/uilab/debug/MyGame-uilab-debug.apk
adb shell am start -n com.zhenzhu.uilab/com.zhenzhu.engine.ZhenzhuActivity
adb logcat -s ZhenzhuUILab Zhenzhu
adb pull /sdcard/Android/data/com.zhenzhu.uilab/files/   # reports saved by the UI Lab
# Anim Lab: same with animlab / com.zhenzhu.animlab / adb logcat -s ZhenzhuAnimLab Zhenzhu
# Anim Proto: animproto / com.zhenzhu.animproto / adb logcat -s Zhenzhu
```

**Always use `./gradlew`, never a system-wide `gradle`** — AGP 8.2 does not work with Gradle 9.x, and
Gradle 9.5.1 is installed on this machine.

## Things that were wrong, and why they matter

Four problems had to be fixed before the APK would build or would have launched. They are worth knowing
because three of them fail in ways that do not look like their cause.

1. **spdlog vs the NDK's clang.** NDK 30 ships clang 21, which rejects the `consteval` format-string
   checking in spdlog 1.13's bundled fmt: *"call to consteval function … is not a constant expression"*
   in `details/fmt_helper.h`. The Android branch defines `FMT_CONSTEVAL=` (empty), which takes fmt's own
   fallback path — format strings are checked at runtime instead of compile time. Remove it when spdlog
   moves to 1.15+.
2. **The entry point was not linked in.** `NativeActivity` loads the `.so` and looks for
   `ANativeActivity_onCreate`. That symbol lives in `android_native_app_glue.c.o` inside `libraylib.a`,
   and nothing in engine or game code references it — so the linker never pulled that archive member in.
   The build succeeded and the app would have died at launch. Fixed with `-u ANativeActivity_onCreate`
   in `LINKFLAGS`. Check it with:
   `llvm-nm -D --defined-only android/jni/arm64-v8a/libgame.so | grep ANativeActivity_onCreate`
3. **`libc++_shared.so` is not on the device.** `libgame.so` links against it, so it has to ship in the
   APK. SCons now copies it from the NDK sysroot into `android/jni/arm64-v8a/`, where Gradle picks it up.
4. **Asset paths did not match the APK layout.** The engine resolves `game/config/settings.json` and
   `game/assets/textures/x.png` on every platform. Pointing `assets.srcDirs` at `../game/assets` and
   `../game/config` merged their *contents* into the assets root, so every lookup would have missed and
   the game would have silently booted with default config and re-baked every placeholder. A
   `stageGameAssets` copy task now stages them under `game/assets` and `game/config` first. Verify with:
   `unzip -l <apk> | grep assets/game/config`

5. **The window was not native resolution.** `InitWindow(1280, 720)` on Android renders at 1280×720 and
   lets the system stretch it (blurry, wrong aspect). Android now uses `InitWindow(0, 0)`.
6. **`GetApplicationDirectory()` is not writable on Android** (it returns the process binary's folder).
   `FileSystem::WritablePath` now uses the activity's `internalDataPath`; the log file sink is wrapped in
   a `try` so a bad path cannot take the app down.
7. **Loaders used `std::filesystem::exists`**, which is always false for files inside the APK; they use
   `FileSystem::Exists` now.

Found on the first real device (Samsung SM-A175F, Android 16, 2026-12-04):

8. **Crash on launch: config read before the window existed.** raylib's `LoadFileData` uses an asset
   manager that raylib only sets up inside `InitWindow()`, but the engine reads `settings.json` first
   (it decides the window size). Null mutex in `AAssetManager_open` → SIGSEGV. `FileSystem` now reads
   the APK through the activity's `AAssetManager` directly.
9. **Blank / stretched screen when the first surface is portrait.** raylib 5.0 sizes its framebuffer
   from the first surface and never follows a resize. Launched with the phone upright, that surface can
   be 1080×2340 for a moment before the rotation lands. `ZhenzhuActivity` holds the surface back until
   it matches the requested orientation (0.5 s fallback); `Window::Create` logs an error if a portrait
   surface still gets through.
10. **raylib rewrites write paths on Android.** Its `fopen` prefixes `internalDataPath/` to every write
    (and to reads not found in the APK), so absolute `WritablePath()` results failed
    (`ExportImage` / `ExportWave` → "Failed to bake"). Pass raylib `FileSystem::RaylibPath(path)`;
    `ResolvePath` returns the relative path and lets raylib find APK or internal-storage files.
11. **16 KB page size warning (Android 15+/16).** The `.so` files are 16 KB-aligned already (NDK 30),
    but AGP 8.2 stores them uncompressed at 4 KB zip alignment. `useLegacyPackaging = true` in
    `build.gradle` until AGP is 8.5.1+.
12. **No vibration on button taps (2026-12-14, Galaxy A17).** `View.performHapticFeedback` asks for a
    predefined effect; a basic motor has none (`dumpsys vibrator_manager`: `supportedEffects = []`),
    and every tap was logged `ignored_unsupported`. `ZhenzhuActivity.zzHaptic` now calls the
    `Vibrator`: predefined click where supported, else a one-shot of 40 ms (tap) / 60 ms (heavy) / 30 ms (tick) — 25 ms was too short to feel, usage `TOUCH` so the
    phone's touch-feedback setting still applies.
    **Vibration is off by default**: a game turns it on with theme `touch.haptics: true` or
    `AndroidBridge::SetHapticsEnabled(true)` (e.g. from its own settings screen).
13. **Abort on exit in the audio thread (2026-12-14).** raylib 5.0's `CloseAudioDevice` destroyed the
    mutex before stopping the device, so a last AAudio callback hit "pthread_mutex_lock called on a
    destroyed mutex". Patched in `vendor/raylib/src/raudio.c` (upstream fixed in 5.5).

**Local raylib patches.** `vendor/` is not in this repo's git, so the raylib edits (13 above, and
`ALooper_pollAll` → `ALooper_pollOnce` in `rcore_android.c`) are kept in `scripts/raylib-patches.diff`;
`build-deps-android.sh` applies it to a fresh checkout. Rebuild both libraries after changing it:
`make -C vendor/raylib/src PLATFORM=PLATFORM_DESKTOP` and `bash scripts/build-deps-android.sh`.

### Still unproven
Both apps now launch on a real phone; safe insets (camera cutout) and placeholder baking into internal
storage work. UI Lab device run (2026-12-14): all 16 screens rated Works by hand (multi-touch included),
button vibration confirmed in the vibrator log. Still to be confirmed: share sheet / Downloads and the
text dialog.

### Text input
raylib 5.0 has no soft keyboard call. `UITextInput` opens a native `AlertDialog` with an `EditText`
(through `AndroidBridge::RequestTextInput`) and polls for the result.

### Note on the emulator
The AVD on this machine (`Medium_Phone_API_36.1`) is **x86_64**, and the build produces **arm64-v8a**
only. Test on a physical phone, or add a second ABI to `SConstruct` and the `abiFilters` in
`build.gradle`.

## Writing Android-safe code

- Never use `std::ifstream` / `std::filesystem` in engine or game code — go through `FileSystem`.
  Inside an APK the files are not on a normal filesystem. `Serializer::LoadFile` already routes through
  `FileSystem::ReadFile`, so config loading works on both platforms unchanged.
- Anything written at runtime (baked placeholders, saved settings) must use `FileSystem::WritablePath`.
- UI code works in UI units (full screen, height 720) and gets pointer events from the canvas — see
  [ui.md](ui.md). Game-world code that reads the mouse still converts through the letterbox:
  `game = (screen - Renderer2D::GetViewportOffset()) / Renderer2D::GetScale()`.
- Java-side features go through `AndroidBridge` (desktop fallbacks included); add a `zz*` method to
  `ZhenzhuActivity` and a JNI call in `AndroidBridge.cpp`, matching the signature exactly.
- A touch binding is declared in `keybinds.json` alongside the keyboard and gamepad ones:
  ```json
  { "action": "move_left", "keyboard": "A", "gamepad": "LEFT_STICK_LEFT", "touch": "joystick_x_negative" }
  ```
  Supported values: `joystick_x_positive`, `joystick_x_negative`, `joystick_y_positive`,
  `joystick_y_negative`, or a tap zone.
- Debug overlays have no F-keys on a phone: a **3-finger tap** cycles them.
