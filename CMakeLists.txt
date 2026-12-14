cmake_minimum_required(VERSION 3.24)

project(Spellstrike
    VERSION 0.1.0
    DESCRIPTION "SPELLSTRIKE: a magic-first tactical FPS on the Grimoire engine"
    LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(GRIM_BUILD_CLIENT      "Build the client executable and graphics/audio modules (needs SDL3)" ON)
option(GRIM_BUILD_TOOLS       "Build content tools (grimc, texc, modelc, pakc)" ON)
option(GRIM_BUILD_TESTS       "Build unit, golden and simulation tests" ON)
option(GRIM_USE_SYSTEM_SDL3   "Use an installed SDL3 (find_package) instead of third_party/SDL3" OFF)
option(GRIM_TRACY             "Enable the Tracy profiler client" OFF)
option(GRIM_WERROR            "Treat warnings as errors" ON)
set(GRIM_SANITIZE "" CACHE STRING "Sanitizers for GCC/Clang builds, e.g. 'address,undefined'")
set(GRIM_GFX_BACKEND "" CACHE STRING "Graphics backend: D3D11 or GL (default: D3D11 on Windows, GL elsewhere)")

if(GRIM_GFX_BACKEND STREQUAL "")
    if(WIN32)
        set(GRIM_GFX_BACKEND "D3D11" CACHE STRING "" FORCE)
    else()
        set(GRIM_GFX_BACKEND "GL" CACHE STRING "" FORCE)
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
add_subdirectory(game)
add_subdirectory(apps)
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

message(STATUS "Grimoire: backend=${GRIM_GFX_BACKEND} client=${GRIM_BUILD_CLIENT} tools=${GRIM_BUILD_TOOLS} tests=${GRIM_BUILD_TESTS} tracy=${GRIM_TRACY} sanitize='${GRIM_SANITIZE}'")
