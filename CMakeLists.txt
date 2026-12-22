cmake_minimum_required(VERSION 3.16)
project(ZhenzhuEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Compiler Flags ───────────────────────────────
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4>)
else()
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
                        $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>)
endif()

add_definitions(-DENGINE_DEBUG)

# ── Dependencies (Vendor) ────────────────────────
# Assuming libraries are already built in vendor subfolders
set(RAYLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/raylib/src")
set(RAYLIB_LIB_DIR     "${CMAKE_CURRENT_SOURCE_DIR}/vendor/raylib/src")

set(JSON_INCLUDE_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/vendor/nlohmann_json/single_include")
set(ENTT_INCLUDE_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/vendor/entt/src")
set(SPDLOG_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/spdlog/include")

# ── Box2D v3 (C), compiled from source — mirrors the b2env block in SConstruct ──
# C17, always -O2 (even in Debug), no -mavx2 (SSE2/NEON automatic; Box2D 3.2 picks its
# AVX2 path at runtime only on CPUs that have it).
file(GLOB BOX2D_SOURCES CONFIGURE_DEPENDS "vendor/box2d/src/*.c")
add_library(box2d STATIC ${BOX2D_SOURCES})
set_target_properties(box2d PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_include_directories(box2d
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/vendor/box2d/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/vendor/box2d/src")
if(NOT MSVC)
    target_compile_options(box2d PRIVATE -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-value)
endif()

# ── Engine Library ───────────────────────────────
# CONFIGURE_DEPENDS: CMake re-runs the glob on every build, so a newly added
# .cpp is picked up without manually re-configuring the project.
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS
    "engine/core/*.cpp"
    "engine/platform/*.cpp"
    "engine/utils/*.cpp"
    "engine/async/*.cpp"
    "engine/resources/*.cpp"
    "engine/assets/*.cpp"
    "engine/renderer/*.cpp"
    "engine/input/*.cpp"
    "engine/audio/*.cpp"
    "engine/scene/*.cpp"
    "engine/scene/transitions/*.cpp"
    "engine/world/*.cpp"
    "engine/physics/*.cpp"
    "engine/anim/*.cpp"
    "engine/tween/*.cpp"
    "engine/ui/*.cpp"
    "engine/ui/core/*.cpp"
    "engine/ui/style/*.cpp"
    "engine/ui/screens/*.cpp"
    "engine/text/*.cpp"
    "engine/ui/layout/*.cpp"
    "engine/ui/animation/*.cpp"
    "engine/ui/widgets/*.cpp"
)

add_library(zhenzhu-engine STATIC ${ENGINE_SOURCES})

target_include_directories(zhenzhu-engine PUBLIC
    "engine"
    "game/src"
    "${JSON_INCLUDE_DIR}"
    "${ENTT_INCLUDE_DIR}"
    "${SPDLOG_INCLUDE_DIR}"
    "${RAYLIB_INCLUDE_DIR}"
)
target_link_libraries(zhenzhu-engine PUBLIC box2d)

# ── Game Executable ──────────────────────────────
# GLOB mirrors SConstruct's Glob() — both auto-discover all game .cpp files.
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "game/src/*.cpp")

add_executable(MyGame ${GAME_SOURCES})

target_link_libraries(MyGame 
    PRIVATE zhenzhu-engine
    PRIVATE raylib
    PRIVATE GL m pthread dl rt X11
)

target_link_directories(MyGame PRIVATE
    "${RAYLIB_LIB_DIR}"
)

set_target_properties(MyGame PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# ── Lab apps (apps/uilab, apps/animlab) ─────────
# Mirror `scons app=uilab` / `scons app=animlab`. Run from the repo root: ./build/UILab [--selftest],
# ./build/AnimLab [--selftest]. Both compile the shared harness apps/labkit; neither includes the other.
file(GLOB LABKIT_SOURCES CONFIGURE_DEPENDS "apps/labkit/src/*.cpp")

function(add_lab_app target dir)
    file(GLOB_RECURSE LAB_SOURCES CONFIGURE_DEPENDS "${dir}/src/*.cpp")
    add_executable(${target} ${LAB_SOURCES} ${LABKIT_SOURCES})
    target_include_directories(${target} PRIVATE "${dir}/src" "apps/labkit/src")
    target_link_libraries(${target}
        PRIVATE zhenzhu-engine
        PRIVATE raylib
        PRIVATE GL m pthread dl rt X11
    )
    target_link_directories(${target} PRIVATE "${RAYLIB_LIB_DIR}")
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endfunction()

add_lab_app(UILab   "apps/uilab")    # UI / touch framework
add_lab_app(AnimLab "apps/animlab")  # animation framework

# ── Anim Proto (apps/animproto): playable test case for engine/anim; no lab harness ──
file(GLOB_RECURSE ANIMPROTO_SOURCES CONFIGURE_DEPENDS "apps/animproto/src/*.cpp")
add_executable(AnimProto ${ANIMPROTO_SOURCES})
target_include_directories(AnimProto PRIVATE "apps/animproto/src")
target_link_libraries(AnimProto PRIVATE zhenzhu-engine PRIVATE raylib PRIVATE GL m pthread dl rt X11)
target_link_directories(AnimProto PRIVATE "${RAYLIB_LIB_DIR}")
set_target_properties(AnimProto PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# ── Engine tests (headless, tests/) ──────────────
# Mirrors `scons app=tests`. Never opens a window. Run: ./build/EngineTests [name-filter]
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "tests/*.cpp")

add_executable(EngineTests ${TEST_SOURCES})
target_include_directories(EngineTests PRIVATE "tests" "." "game/src")   # the demo's entities, headless
target_link_libraries(EngineTests
    PRIVATE zhenzhu-engine
    PRIVATE raylib
    PRIVATE GL m pthread dl rt X11
)
target_link_directories(EngineTests PRIVATE
    "${RAYLIB_LIB_DIR}"
)
set_target_properties(EngineTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
