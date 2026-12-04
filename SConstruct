import os
import re

env = Environment()

# C++ Standard and Compiler flags
env.Append(CXXFLAGS=['-std=c++20', '-Wall', '-Wextra', '-Wpedantic'])

# Debug / Release flag  —  scons debug=0  for release
debug = ARGUMENTS.get('debug', '1') == '1'
if debug:
    env.Append(CPPDEFINES=['ENGINE_DEBUG'])
    env.Append(CXXFLAGS=['-g'])
else:
    env.Append(CXXFLAGS=['-O2', '-DNDEBUG'])

# Target platform  —  scons platform=android  to cross-compile for Android
platform = ARGUMENTS.get('platform', 'linux')

def find_ndk():
    """ANDROID_NDK_HOME if set, else the newest NDK under the Android SDK."""
    ndk = os.environ.get('ANDROID_NDK_HOME')
    if ndk:
        return ndk
    sdk = (os.environ.get('ANDROID_SDK_ROOT')
           or os.environ.get('ANDROID_HOME')
           or os.path.expanduser('~/Android/Sdk'))
    ndk_root = os.path.join(sdk, 'ndk')
    if os.path.isdir(ndk_root):
        def version_key(name):
            return [int(part) for part in re.findall(r'\d+', name)] or [0]
        installed = sorted(os.listdir(ndk_root), key=version_key)
        if installed:
            return os.path.join(ndk_root, installed[-1])
    return '/opt/android-ndk'

if platform == 'android':
    NDK      = find_ndk()
    API      = '26'   # matches minSdk in build.gradle — keeps native code within API 26 surface
    TOOLCHAIN = NDK + '/toolchains/llvm/prebuilt/linux-x86_64/bin'
    CXX_BIN   = TOOLCHAIN + '/aarch64-linux-android' + API + '-clang++'

    if not os.path.exists(CXX_BIN):
        print('')
        print('  ERROR: Android NDK toolchain not found.')
        print('    looked for: ' + CXX_BIN)
        print('    NDK path:   ' + NDK + ('' if os.path.isdir(NDK) else '   (does not exist)'))
        print('')
        print('  Set the NDK explicitly, e.g.:')
        print('    export ANDROID_NDK_HOME=~/Android/Sdk/ndk/<version>')
        print('')
        Exit(1)

    print('Android build — NDK: ' + NDK + '  (API ' + API + ', arm64-v8a)')

    env.Replace(
        CC  = TOOLCHAIN + '/aarch64-linux-android' + API + '-clang',
        CXX = CXX_BIN,
        AR  = TOOLCHAIN + '/llvm-ar',
    )
    env.Append(CPPDEFINES=['PLATFORM_ANDROID'])
    env.Append(CXXFLAGS=['-fPIC'])

    # spdlog 1.13 bundles fmt 9, whose consteval format-string checking does not compile
    # under the clang the NDK ships (clang 21 in NDK 30): "call to consteval function ...
    # is not a constant expression" in details/fmt_helper.h. Defining FMT_CONSTEVAL empty
    # takes fmt's own fallback path (see fmt/bundled/core.h) — format strings are then
    # checked at runtime instead of compile time. Remove when spdlog is updated to 1.15+.
    env.Append(CPPDEFINES=['FMT_CONSTEVAL='])
    # Same vendor header, clang-only deprecation warning about fmt's `_a` literal operator.
    env.Append(CXXFLAGS=['-Wno-deprecated-literal-operator'])

    env.Replace(LIBPATH=[
        'vendor/raylib/android/arm64-v8a',
        'vendor/box2d/android/arm64-v8a',
    ])
    env.Replace(LIBS=['raylib', 'box2d', 'log', 'android', 'EGL', 'GLESv2', 'OpenSLES'])

    # NativeActivity looks up ANativeActivity_onCreate in the .so. It lives in
    # android_native_app_glue.c.o inside libraylib.a, and nothing in our own code
    # references it — so without -u the linker never pulls that archive member in and
    # the app dies at startup with "Unable to find ANativeActivity_onCreate".
    env.Append(LINKFLAGS=['-u', 'ANativeActivity_onCreate'])

    # libgame.so links against libc++_shared.so, which is NOT on the device — it has to
    # ship inside the APK. Gradle packages everything under android/jni/<abi>/.
    # (installed alongside the .so at the bottom of this file)
    LIBCXX = (TOOLCHAIN.replace('/bin', '')
              + '/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so')
    if not os.path.exists(LIBCXX):
        print('  WARNING: libc++_shared.so not found at ' + LIBCXX)
        print('           The APK will build but crash on launch.')
        LIBCXX = None

# Include directories
env.Append(CPPPATH=[
    'engine',
    'game/src',
    '.',
    'vendor/nlohmann_json/single_include',
    'vendor/entt/src',
    'vendor/spdlog/include',
    'vendor/raylib/src',
    'vendor/box2d/include'
])

if platform == 'linux':
    # Library directories (Linux only — Android uses Replace above)
    env.Append(LIBPATH=[
        'build',
        'vendor/raylib/src',
        'vendor/box2d/build/bin'
    ])

    # Libraries to link
    env.Append(LIBS=['raylib', 'box2d'])

    # Linux system libraries
    if env['PLATFORM'] == 'posix' or env['PLATFORM'] == 'darwin':
        env.Append(LIBS=['GL', 'm', 'pthread', 'dl', 'rt', 'X11'])

# ── Build Setup ──────────────────────────────────
# Redirect all compiled objects to build/ directory
env.VariantDir('build/engine', 'engine', duplicate=0)
env.VariantDir('build/game/src', 'game/src', duplicate=0)

engine_src = (
    Glob('build/engine/core/*.cpp') +
    Glob('build/engine/platform/*.cpp') +
    Glob('build/engine/utils/*.cpp') +
    Glob('build/engine/async/*.cpp') +
    Glob('build/engine/resources/*.cpp') +
    Glob('build/engine/assets/*.cpp') +
    Glob('build/engine/renderer/*.cpp') +
    Glob('build/engine/input/*.cpp') +
    Glob('build/engine/physics/*.cpp') +
    Glob('build/engine/scene/*.cpp') +
    Glob('build/engine/scene/transitions/*.cpp') +
    Glob('build/engine/audio/*.cpp') +
    Glob('build/engine/ui/*.cpp') +
    Glob('build/engine/ui/core/*.cpp') +
    Glob('build/engine/ui/style/*.cpp') +
    Glob('build/engine/ui/layout/*.cpp') +
    Glob('build/engine/ui/animation/*.cpp') +
    Glob('build/engine/ui/widgets/*.cpp')
)
game_src   = Glob('build/game/src/*.cpp') + Glob('build/game/src/*/*.cpp')

if platform == 'android':
    # Android: all sources compiled directly into one .so (NativeActivity loads it).
    # No intermediate static lib — avoids double-compilation and linking complexity.
    game = env.SharedLibrary('android/jni/arm64-v8a/libgame', engine_src + game_src)
    if LIBCXX:
        game = game + env.Install('android/jni/arm64-v8a', LIBCXX)
else:
    # Linux: build engine as a static lib, then link into the game executable.
    engine_lib = env.StaticLibrary('build/zhenzhu-engine', engine_src)
    env.Prepend(LIBS=['zhenzhu-engine'])
    game = env.Program('build/MyGame', game_src)

Default(game)
