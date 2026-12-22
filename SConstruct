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

# Application  —  scons app=uilab    builds the UI / touch test app instead of the game
#                 scons app=animlab  builds the animation test app
#                 scons app=tests    builds the headless engine tests (build/EngineTests, Linux only)
# The two labs share only the harness in apps/labkit ('kit'); neither includes the other.
APPS = {
    #  name        sources               Linux executable        Android jniLibs dir
    'game':    {'src': 'game/src',         'exe': 'build/MyGame',      'jni': 'android/jni/game'},
    'uilab':   {'src': 'apps/uilab/src',   'exe': 'build/UILab',       'jni': 'android/jni/uilab',   'kit': True},
    'animlab': {'src': 'apps/animlab/src', 'exe': 'build/AnimLab',     'jni': 'android/jni/animlab', 'kit': True},
    'animproto': {'src': 'apps/animproto/src', 'exe': 'build/AnimProto', 'jni': 'android/jni/animproto'},
    'tests':   {'src': 'tests',            'exe': 'build/EngineTests', 'jni': None},
}
LABKIT = 'apps/labkit/src'
app = ARGUMENTS.get('app', 'game')
if app not in APPS:
    print('  ERROR: unknown app=' + app + ' (choose: ' + ', '.join(sorted(APPS)) + ')')
    Exit(1)
APP = APPS[app]
if platform == 'android' and APP['jni'] is None:
    print('  ERROR: app=' + app + ' is Linux only')
    Exit(1)

# Sanitizers  —  scons app=tests sanitize=1  builds with AddressSanitizer + UBSan into build/asan/
# (own objects, engine library and executable, so the normal build is left untouched).
sanitize = ARGUMENTS.get('sanitize', '0') == '1'
if sanitize and platform != 'linux':
    print('  ERROR: sanitize=1 is Linux only')
    Exit(1)
if sanitize:
    env.Append(CXXFLAGS=['-fsanitize=address,undefined', '-fno-omit-frame-pointer'])
    env.Append(LINKFLAGS=['-fsanitize=address,undefined'])
    APP = dict(APP, exe=APP['exe'].replace('build/', 'build/asan/', 1))
LIB_DIR = 'build/asan' if sanitize else 'build'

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
    # android_native_app_glue.h — input hook (PointerTracker) and JNI bridge (AndroidBridge)
    env.Append(CPPPATH=[NDK + '/sources/android/native_app_glue'])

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
        'build/android',                  # libbox2d.a, compiled from source below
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

# Include directories (the app's own src dir comes second: "scenes/...", "assets/...")
env.Append(CPPPATH=[
    'engine',
    APP['src'],
] + ([LABKIT] if APP.get('kit') else []) + [
    '.',
    'vendor/nlohmann_json/single_include',
    'vendor/entt/src',
    'vendor/spdlog/include',
    'vendor/raylib/src',
    'vendor/box2d/include'
])
if app == 'tests':
    env.Append(CPPPATH=['game/src'])   # tests build the demo's entities headless (DemoTests.cpp)

if platform == 'linux':
    # Library directories (Linux only — Android uses Replace above)
    env.Append(LIBPATH=[
        LIB_DIR,
        'build/linux' + ('-asan' if sanitize else ''),   # libbox2d.a, compiled from source below
        'vendor/raylib/src',
    ])

    # Libraries to link
    env.Append(LIBS=['raylib', 'box2d'])

    # Linux system libraries
    if env['PLATFORM'] == 'posix' or env['PLATFORM'] == 'darwin':
        env.Append(LIBS=['GL', 'm', 'pthread', 'dl', 'rt', 'X11'])

# ── Build Setup ──────────────────────────────────
# Objects go to build/<platform>/ so switching platform=linux/android doesn't rebuild everything.
OBJ = 'build/' + platform + ('-asan' if sanitize else '')
env.VariantDir(OBJ + '/engine', 'engine', duplicate=0)
env.VariantDir(OBJ + '/' + app, APP['src'], duplicate=0)
if APP.get('kit'):
    env.VariantDir(OBJ + '/' + app + '-labkit', LABKIT, duplicate=0)

# ── Box2D v3 (C) — compiled from source into build/<platform>/libbox2d.a ──
# Own environment: C17, always -O2 (the solver is far too slow unoptimised, even in debug
# builds), none of the engine's C++ defines. No -mavx2: x86-64 gets SSE2 and arm64 gets NEON
# automatically; Box2D 3.2 additionally compiles an AVX2 solver path with per-function target
# attributes and only picks it at runtime when the CPU supports it, so the binary runs on any
# x86-64. -ffp-contract=off is upstream's determinism setting (no FMA contraction).
# -Wno-unused-value silences Box2D's B2_UNUSED macro, as upstream's own build does.
if not os.path.exists('vendor/box2d/src/physics_world.c'):
    print('  ERROR: vendor/box2d is not Box2D v3 (vendor/box2d/src/physics_world.c missing).')
    print('         Run ./setup_vendor.sh after removing the old vendor/box2d.')
    Exit(1)
b2env = env.Clone()
b2env.Replace(
    CPPDEFINES=[] if debug else ['NDEBUG'],   # asserts stay on in debug builds
    CPPPATH=['vendor/box2d/include', 'vendor/box2d/src'],
    CCFLAGS=[],
    CFLAGS=['-std=c17', '-O2', '-ffp-contract=off', '-Wall', '-Wextra', '-Wno-unused-value']
           + (['-fPIC'] if platform == 'android' else []),
)
b2env.VariantDir(OBJ + '/box2d', 'vendor/box2d/src', duplicate=0)
box2d_lib = b2env.StaticLibrary(OBJ + '/box2d', Glob(OBJ + '/box2d/*.c'))

ENGINE_DIRS = [
    'core', 'platform', 'utils', 'async', 'resources', 'assets', 'renderer', 'input',
    'scene', 'scene/transitions', 'world', 'physics', 'audio', 'anim', 'tween',
    'ui', 'ui/core', 'ui/style', 'ui/layout', 'ui/animation', 'ui/widgets', 'ui/screens', 'text',
]
engine_src = []
for d in ENGINE_DIRS:
    engine_src += Glob(OBJ + '/engine/' + d + '/*.cpp')
app_src = Glob(OBJ + '/' + app + '/*.cpp') + Glob(OBJ + '/' + app + '/*/*.cpp')
if APP.get('kit'):
    app_src += Glob(OBJ + '/' + app + '-labkit/*.cpp')

if platform == 'android':
    # Android: all sources compiled directly into one .so (NativeActivity loads it).
    # No intermediate static lib — avoids double-compilation and linking complexity.
    # Each app gets its own jniLibs dir; gradle picks it per product flavor.
    jni_dir = APP['jni'] + '/arm64-v8a'
    target = env.SharedLibrary(jni_dir + '/libgame', engine_src + app_src)
    if LIBCXX:
        target = target + env.Install(jni_dir, LIBCXX)
else:
    # Linux: build engine as a static lib, then link into the app executable.
    engine_lib = env.StaticLibrary(LIB_DIR + '/zhenzhu-engine', engine_src)
    env.Prepend(LIBS=['zhenzhu-engine'])
    target = env.Program(APP['exe'], app_src)

Depends(target, box2d_lib)
Default(target)
