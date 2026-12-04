# Android — building and running

> **State: the APK builds.** `scons platform=android` and `./gradlew assembleDebug` both succeed, and the
> resulting APK contains the native libraries and assets in the right places (verified 2026-09-20).
> It has **never been launched on a device** — everything below the build step is still unproven.

## What the port consists of

| Piece | Where |
|---|---|
| Compile-time platform flags | `engine/platform/Platform.hpp` — `Platform::IsAndroid` / `IsDesktop` |
| APK-aware file access | `engine/platform/FileSystem.{hpp,cpp}` — `ReadFile`, `Exists`, `ResolvePath`, `WritablePath` |
| Touch input | `engine/input/Touch.hpp`, `engine/input/VirtualJoystick.{hpp,cpp}`, `TouchBind` on `InputAction` |
| Screen adaptation | `Renderer2D` letterboxing (`GetScale`, `GetViewportOffset`), `Window::GetSafeArea()`, `UICanvas` inset handling, `UIContext::touchPoints` |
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
| raylib + box2d for arm64-v8a | built: `vendor/{raylib,box2d}/android/arm64-v8a/lib*.a` |

If `local.properties` is missing, copy `android/local.properties.template` and fill in `sdk.dir` and
`ndk.dir`.

## Build

```bash
export ANDROID_NDK_HOME=~/Android/Sdk/ndk/30.0.14904198

# one-time — cross-compile the vendor libraries (already done on this machine)
bash scripts/build-deps-android.sh

# native library → android/jni/arm64-v8a/libgame.so
scons platform=android debug=0

# APK
cd android && ./gradlew assembleDebug

# or the whole pipeline, with an optional adb install at the end
bash scripts/build-android.sh debug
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

### Still unproven
Everything after "the APK exists": first launch, touch input, safe-area insets, letterboxing on a real
aspect ratio, and placeholder baking into internal storage. None of it has run.

### Still missing
**No soft keyboard.** raylib 5.0 exposes no `ShowSoftKeyboard()`, so `UITextInput` cannot be typed into on
a device. Needs a JNI call through NativeActivity or an on-screen keyboard widget.

### Note on the emulator
The AVD on this machine (`Medium_Phone_API_36.1`) is **x86_64**, and the build produces **arm64-v8a**
only. Test on a physical phone, or add a second ABI to `SConstruct` and the `abiFilters` in
`build.gradle`.

## Writing Android-safe code

- Never use `std::ifstream` / `std::filesystem` in engine or game code — go through `FileSystem`.
  Inside an APK the files are not on a normal filesystem. `Serializer::LoadFile` already routes through
  `FileSystem::ReadFile`, so config loading works on both platforms unchanged.
- Anything written at runtime (baked placeholders, saved settings) must use `FileSystem::WritablePath`.
- UI hit-tests use `UIContext::mouseGame` and `UIContext::touchPoints`, which are already converted to
  game space. Only calls that talk to raylib directly (e.g. `BeginScissorMode`) need screen space:
  `screen = game * Renderer2D::GetScale() + Renderer2D::GetViewportOffset()`.
- A touch binding is declared in `keybinds.json` alongside the keyboard and gamepad ones:
  ```json
  { "action": "move_left", "keyboard": "A", "gamepad": "LEFT_STICK_LEFT", "touch": "joystick_x_negative" }
  ```
  Supported values: `joystick_x_positive`, `joystick_x_negative`, `joystick_y_positive`,
  `joystick_y_negative`, or a tap zone.
- Debug overlays have no F-keys on a phone: a **3-finger tap** cycles them.
