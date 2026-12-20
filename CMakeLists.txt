cmake_minimum_required(VERSION 3.24)

# ---------------------------------------------------------------------------
# Options (before project(): cmake/GrimVcpkg.cmake picks the vcpkg triplet and
# manifest features from them)
# ---------------------------------------------------------------------------
option(GRIM_BUILD_CLIENT      "Build the client executable and graphics/audio modules (needs SDL3)" ON)
option(GRIM_BUILD_TOOLS       "Build content tools (grimc, texc, modelc, pakc)" ON)
option(GRIM_BUILD_TESTS       "Build unit, golden and simulation tests" ON)
option(GRIM_BUILD_EXAMPLES    "Build the example projects (examples/: engine-only games, ADR-0016)" ON)
option(GRIM_TRACY             "Enable the Tracy profiler client" OFF)
option(GRIM_WERROR            "Treat warnings as errors" ON)
set(GRIM_SANITIZE "" CACHE STRING "Sanitizers for GCC/Clang builds, e.g. 'address,undefined' or 'thread'")
set(GRIM_GFX_BACKEND "" CACHE STRING "Graphics backend: D3D11 or GL (default: D3D11 on Windows, GL elsewhere)")
# Instrumented build modes (cmake/GrimCompilerFlags.cmake; presets linux-coverage,
# linux-fuzz, linux-profile). GRIM_COVERAGE and GRIM_FUZZ need Clang.
option(GRIM_COVERAGE          "Clang source-based coverage (-fprofile-instr-generate -fcoverage-mapping) of first-party code" OFF)
option(GRIM_FUZZ              "libFuzzer build: all code with -fsanitize=fuzzer-no-link,address,undefined; grim_fuzz_link() for fuzz targets" OFF)
option(GRIM_FRAME_POINTERS    "Keep frame pointers (-fno-omit-frame-pointer) for Tracy call stacks and perf sampling" OFF)
# Release packages (docs/design/packaging.md, ADR-0020): the C and C++ runtimes are linked into the
# executables, so a clean machine needs no redistributable. MSVC: /MT and the x64-windows-static
# triplet; GCC / Clang: -static-libstdc++ -static-libgcc (glibc stays shared).
option(GRIM_STATIC_RUNTIME    "Link the C/C++ runtime statically into the executables (release packages)" OFF)

# Third-party dependencies: vcpkg toolchain, triplet and manifest features (ADR-0015).
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GrimVcpkg.cmake")

project(Spellstrike
    VERSION 0.1.0
    DESCRIPTION "SPELLSTRIKE: a magic-first tactical FPS on the Grimoire engine"
    LANGUAGES C CXX)

# Graphics API validation (sokol validation layer, GL debug context with a
# KHR_debug callback, D3D11 debug layer). Sets the default of the -gfxdebug /
# -nogfxdebug command-line switch. Default: ON for Debug builds. With
# multi-config generators (Visual Studio) the Debug configuration always has it.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(_grim_gfx_validation_default ON)
else()
    set(_grim_gfx_validation_default OFF)
endif()
option(GRIM_GFX_VALIDATION    "Graphics API validation on by default (-gfxdebug); default ON for Debug builds" ${_grim_gfx_validation_default})

if(GRIM_GFX_BACKEND STREQUAL "")
    if(WIN32)
        set(GRIM_GFX_BACKEND "D3D11" CACHE STRING "" FORCE)
    else()
        set(GRIM_GFX_BACKEND "GL" CACHE STRING "" FORCE)
    endif()
endif()

if(GRIM_STATIC_RUNTIME)
    # Before any target exists: the runtime choice applies to every executable and library.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT MSVC)
        add_link_options(-static-libstdc++ -static-libgcc)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

# All executables land in <build>/bin so tests and tools can find each other.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(GrimCompilerFlags)
include(GrimModule)

set(GRIM_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# ---------------------------------------------------------------------------
# Subprojects
# ---------------------------------------------------------------------------
add_subdirectory(third_party)
add_subdirectory(engine)
# Build id of a playtest package (docs/design/packaging.md, MVP_PLAN §7.1):
# <milestone>-<date>-<short commit>, e.g. m1-20261215-ab12cd3, or "dev". The
# release workflow passes it (python3 tools/package.py --print-version); the
# client shows it in the log, the `version` command and the window title, the
# dedicated server in its log.
set(SPELLSTRIKE_BUILD_ID "dev" CACHE STRING "Build id shown by the game (MVP_PLAN 7.1): <milestone>-<date>-<short commit> or dev")
if(NOT SPELLSTRIKE_BUILD_ID MATCHES "^[0-9A-Za-z][0-9A-Za-z.+-]*$")
    message(FATAL_ERROR "SPELLSTRIKE_BUILD_ID='${SPELLSTRIKE_BUILD_ID}': use letters, digits, '.', '+' and '-' only "
                        "(e.g. m1-20261215-ab12cd3)")
endif()
string(LENGTH "${SPELLSTRIKE_BUILD_ID}" build_length)
if(build_length GREATER 31)
    message(FATAL_ERROR "Build identifier exceeds 31 bytes")
endif()
add_compile_definitions(GAME_BUILD_ID="${SPELLSTRIKE_BUILD_ID}")
add_subdirectory(game)
add_subdirectory(apps)
if(GRIM_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(GRIM_BUILD_TOOLS)
    add_subdirectory(tools)

    # Runtime content: content/ -> <build>/base (textures, sprites, models,
    # maps via the ericw-tools bridge, data files). Incremental; see
    # tools/build_content.py. 'cmake --build <dir> --target content'.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        set(GRIM_CONTENT_ARGS "" CACHE STRING "Extra arguments for tools/build_content.py (e.g. --fast)")
        separate_arguments(_grim_content_args NATIVE_COMMAND "${GRIM_CONTENT_ARGS}")
        add_custom_target(content
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_content.py"
                    --bin "$<TARGET_FILE_DIR:texc>" --out "${CMAKE_BINARY_DIR}/base" ${_grim_content_args}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            DEPENDS texc modelc grimc pakc
            USES_TERMINAL
            COMMENT "Building runtime content into ${CMAKE_BINARY_DIR}/base")
    endif()
endif()
if(GRIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "Grimoire: vcpkg=${GRIM_VCPKG} triplet=${VCPKG_TARGET_TRIPLET} backend=${GRIM_GFX_BACKEND} client=${GRIM_BUILD_CLIENT} tools=${GRIM_BUILD_TOOLS} tests=${GRIM_BUILD_TESTS} tracy=${GRIM_TRACY} sanitize='${GRIM_SANITIZE}' coverage=${GRIM_COVERAGE} fuzz=${GRIM_FUZZ} gfx_validation=${GRIM_GFX_VALIDATION} static_runtime=${GRIM_STATIC_RUNTIME}")
