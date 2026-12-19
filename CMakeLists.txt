cmake_minimum_required(VERSION 3.24)

project(RasterBeat VERSION 0.2.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# All executables (rasterbeat.exe + test binaries) land in the build root so
# SDL3.dll and the optional Mesa software-GL runtime can sit next to them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

enable_language(RC)

set(RB_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
# Application version string (shown by --version, the log header and the UI).
# Keep the numeric part in project(VERSION ...) above; the suffix is the
# pre-release label (v0.2.0dev1). Exposed to C++ as RB_VERSION
# (src/core/Version.hpp) and to the resource compiler via version.rc.in.
set(RB_VERSION "0.2.0dev1")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/resources/version.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/rb_version.rc @ONLY)

if(NOT DEFINED SDL3_DIR OR SDL3_DIR STREQUAL "")
    set(SDL3_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3/lib/cmake/SDL3"
        CACHE PATH "SDL3 CMake package directory (override with -DSDL3_DIR=...)")
endif()

find_package(SDL3 CONFIG REQUIRED)
message(STATUS "RasterBeat: SDL3 ${SDL3_VERSION} from ${SDL3_DIR}")

# ---------------------------------------------------------------------------
# Sources (module directories are globbed so new files are picked up)
# ---------------------------------------------------------------------------
file(GLOB_RECURSE RB_CHART_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/chart/*.cpp)
file(GLOB_RECURSE RB_GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.cpp)
file(GLOB_RECURSE RB_AUDIO_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/audio/*.cpp)
file(GLOB_RECURSE RB_RENDER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/render/*.cpp)
file(GLOB_RECURSE RB_UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp)
file(GLOB_RECURSE RB_PLATFORM_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/*.cpp)
file(GLOB_RECURSE RB_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp)
# Community resource-pack support (info.yml / hit_fx / hold atlas parsing).
file(GLOB_RECURSE RB_RESPKG_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/respack/*.cpp)
# Phigros-style song-select module (Catalog / Records / SongSelectScreen). The
# sources appear in T7; the App wiring lands in T9B (rasterbeat + smoke below).
file(GLOB_RECURSE RB_PHIGROS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/phigros/*.cpp)
file(GLOB_RECURSE RB_PLATFORM_HEADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/*.hpp)

set(RB_MINIZ_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz/miniz.c)
set(RB_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz
)

set(RB_WIN_LIBS
    SDL3::SDL3
    opengl32
    dwmapi
    shell32
    user32
    gdi32
    advapi32
    ole32
    oleaut32
    uuid
)

# ---------------------------------------------------------------------------
# rasterbeat.exe (GUI subsystem, custom WinMain in src/main.cpp)
# ---------------------------------------------------------------------------
set(RB_APP_TARGET_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    ${RB_APP_SOURCES}
    ${RB_CHART_SOURCES}
    ${RB_GAME_SOURCES}
    ${RB_AUDIO_SOURCES}
    ${RB_RENDER_SOURCES}
    ${RB_UI_SOURCES}
    ${RB_PLATFORM_SOURCES}
    ${RB_RESPKG_SOURCES}
    ${RB_PHIGROS_SOURCES}
    ${RB_MINIZ_SOURCE}
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/app.rc
)

add_executable(rasterbeat WIN32 ${RB_APP_TARGET_SOURCES})
target_include_directories(rasterbeat PRIVATE ${RB_INCLUDE_DIRS})
target_compile_definitions(rasterbeat PRIVATE
    RB_SOURCE_DIR="${RB_SOURCE_DIR}"
    RB_VERSION="${RB_VERSION}"
)
add_library(rb_community STATIC src/community/Room.cpp src/community/Search.cpp src/community/Profile.cpp)
target_include_directories(rb_community PUBLIC ${RB_INCLUDE_DIRS})
target_link_libraries(rb_community PUBLIC ws2_32 iphlpapi winhttp)
target_sources(rasterbeat PRIVATE third_party/qrcodegen/qrcodegen.cpp)
target_include_directories(rasterbeat PRIVATE third_party/qrcodegen)
target_link_libraries(rasterbeat PRIVATE ${RB_WIN_LIBS} rb_community)

# Keep resource paths relative to resources/app.rc and make windres find them.
# The custom manifest is opt-in: the MinGW-w64 binutils auto-generates a default
# RT_MANIFEST ID 1, which collides with a custom manifest at ID 1 at link time.
option(RASTERBEAT_EMBED_CUSTOM_MANIFEST
    "Embed resources/app.manifest as RT_MANIFEST ID 1 (only on toolchains that do not auto-generate a manifest)" OFF)
if(RASTERBEAT_EMBED_CUSTOM_MANIFEST)
    set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -DRB_EMBED_CUSTOM_MANIFEST")
endif()
set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -I${CMAKE_CURRENT_SOURCE_DIR}/resources -I${CMAKE_CURRENT_BINARY_DIR}/generated")

# Stage runtime files next to the executable: SDL3.dll, assets/ (demo charts,
# covers, brand icon) and resources/rasterbeat.ico (fallback window icon).
add_custom_command(TARGET rasterbeat POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:rasterbeat>/SDL3.dll
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:rasterbeat>/assets
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:rasterbeat>/resources
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/resources/rasterbeat.ico $<TARGET_FILE_DIR:rasterbeat>/resources/rasterbeat.ico
    COMMENT "Staging SDL3.dll, assets/ and resources/ next to rasterbeat.exe"
    VERBATIM
)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()

# Copies SDL3.dll next to a test executable and registers it with CTest.
function(rb_register_test target)
    cmake_parse_arguments(ARG "" "WORKING_DIRECTORY;TIMEOUT" "ARGS" ${ARGN})
    if(NOT ARG_WORKING_DIRECTORY)
        set(ARG_WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
    if(NOT ARG_TIMEOUT)
        set(ARG_TIMEOUT 180)
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:${target}>/SDL3.dll
        COMMENT "Staging SDL3.dll for ${target}"
        VERBATIM
    )
    add_test(NAME ${target}
        COMMAND $<TARGET_FILE:${target}> ${ARG_ARGS}
        WORKING_DIRECTORY ${ARG_WORKING_DIRECTORY}
    )
    set_tests_properties(${target} PROPERTIES TIMEOUT ${ARG_TIMEOUT} LABELS "rasterbeat")
endfunction()

foreach(module room profile search)
    add_executable(${module}_tests tests/${module}_tests.cpp)
    target_link_libraries(${module}_tests PRIVATE rb_community)
    rb_register_test(${module}_tests)
endforeach()

# Fail loudly if a test source disappears: silent skips (the old if(EXISTS)
# wrappers) could make a broken checkout report "all green" with fewer tests.
foreach(rb_test_source
    tests/chart_tests.cpp tests/game_tests.cpp tests/audio_smoke.cpp
    tests/render_smoke.cpp tests/respack_tests.cpp tests/integration_tests.cpp)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${rb_test_source})
        message(FATAL_ERROR "RasterBeat: missing test source ${rb_test_source}")
    endif()
endforeach()

# T1: chart parser + community library (no SDL / no GUI).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/chart_tests.cpp)
    add_executable(chart_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/chart_tests.cpp
        ${RB_CHART_SOURCES}
        ${RB_MINIZ_SOURCE}
    )
    target_include_directories(chart_tests PRIVATE ${RB_INCLUDE_DIRS})
    rb_register_test(chart_tests)
endif()

# T2: deterministic GameSession (no SDL / no GUI). Chart sources are linked in
# for parsing real chart assets in the tests.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/game_tests.cpp)
    add_executable(game_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/game_tests.cpp
        ${RB_GAME_SOURCES}
        ${RB_CHART_SOURCES}
        ${RB_MINIZ_SOURCE}
    )
    target_include_directories(game_tests PRIVATE ${RB_INCLUDE_DIRS})
    rb_register_test(game_tests)
endif()

# T2: AudioEngine + miniaudio/stb_vorbis decode smoke test (audio device is
# optional: the test skips device-clock checks when no playback device exists).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/audio_smoke.cpp)
    add_executable(audio_smoke
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/audio_smoke.cpp
        ${RB_AUDIO_SOURCES}
    )
    target_include_directories(audio_smoke PRIVATE ${RB_INCLUDE_DIRS})
    target_link_libraries(audio_smoke PRIVATE SDL3::SDL3)
    # Self-generated WAV tones + demo OGG assets live under build/test_media and
    # assets/charts; OGG/MP3/FLAC samples are optional when absent.
    rb_register_test(audio_smoke
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        TIMEOUT 150
        ARGS ${CMAKE_BINARY_DIR}/test_media
    )
endif()

# T3: Renderer + Fluent controls + platform chrome. Runs the screenshot script
# (deterministic, exits) so CTest never hangs on the interactive window.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/render_smoke.cpp)
    add_executable(render_smoke
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/render_smoke.cpp
        ${RB_RENDER_SOURCES}
        ${RB_UI_SOURCES}
        ${RB_PLATFORM_SOURCES}
    )
    target_include_directories(render_smoke PRIVATE ${RB_INCLUDE_DIRS})
    target_link_libraries(render_smoke PRIVATE ${RB_WIN_LIBS})
    # Uses doc/img/icon.png relative to the repository root and writes its
    # screenshots to build/render_smoke/.
    rb_register_test(render_smoke
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        TIMEOUT 120
        ARGS --screenshots --out ${CMAKE_BINARY_DIR}/render_smoke
    )
endif()

# T7: Phigros-style song-select module smoke test. The module owns its own
# preview AudioEngine, so audio sources are linked; screenshots go to
# build_tools/phigros-shots/ (ignored, not part of the backup).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/phigros_select_smoke.cpp)
    add_executable(phigros_select_smoke
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/phigros_select_smoke.cpp
        ${RB_PHIGROS_SOURCES}
        ${RB_RENDER_SOURCES}
        ${RB_UI_SOURCES}
        ${RB_PLATFORM_SOURCES}
        ${RB_CHART_SOURCES}
        ${RB_AUDIO_SOURCES}
        ${RB_MINIZ_SOURCE}
    )
    target_include_directories(phigros_select_smoke PRIVATE ${RB_INCLUDE_DIRS})
    target_link_libraries(phigros_select_smoke PRIVATE ${RB_WIN_LIBS})
    rb_register_test(phigros_select_smoke
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        TIMEOUT 180
        ARGS --out ${CMAKE_CURRENT_SOURCE_DIR}/build_tools/phigros-shots
    )
endif()

# T5: community resource pack parsing (info.yml, hit_fx / hold atlas UVs,
# presets scan). Synthetic self-test; pass a presets directory as argv[1] to
# also exercise real packs (not bundled with the repository).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/respack_tests.cpp)
    add_executable(respack_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/respack_tests.cpp
        ${RB_RESPKG_SOURCES}
    )
    target_include_directories(respack_tests PRIVATE ${RB_INCLUDE_DIRS})
    # Pass the local presets directory when present so CTest also exercises the
    # real community packs (they are gitignored, so a clean clone skips only
    # those and still runs the synthetic checks).
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/presets)
        rb_register_test(respack_tests ARGS ${CMAKE_CURRENT_SOURCE_DIR}/assets/presets)
    else()
        rb_register_test(respack_tests)
    endif()
endif()

# T4: integration tests (real demo charts, autoplay, DFJK/Space simulation,
# community import, corrupt package handling). No GUI / audio device required.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_tests.cpp)
    add_executable(integration_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_tests.cpp
        ${RB_GAME_SOURCES}
        ${RB_CHART_SOURCES}
        ${RB_MINIZ_SOURCE}
    )
    target_include_directories(integration_tests PRIVATE ${RB_INCLUDE_DIRS})
    rb_register_test(integration_tests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        TIMEOUT 180
        ARGS ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/test_work
    )
endif()

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
message(STATUS "RasterBeat: chart=${RB_CHART_SOURCES}")
message(STATUS "RasterBeat: game=${RB_GAME_SOURCES}")
message(STATUS "RasterBeat: audio=${RB_AUDIO_SOURCES}")
message(STATUS "RasterBeat: render=${RB_RENDER_SOURCES}")
message(STATUS "RasterBeat: ui=${RB_UI_SOURCES}")
message(STATUS "RasterBeat: platform=${RB_PLATFORM_SOURCES}")
message(STATUS "RasterBeat: app=${RB_APP_SOURCES}")
message(STATUS "RasterBeat: respack=${RB_RESPKG_SOURCES}")
message(STATUS "RasterBeat: phigros=${RB_PHIGROS_SOURCES}")
