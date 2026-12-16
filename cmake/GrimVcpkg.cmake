# Third-party dependencies through vcpkg in manifest mode (ADR-0015).
#
# Included by the root CMakeLists.txt BEFORE project(), because vcpkg is a
# toolchain file and reads the triplet and the manifest features there.
#
#   vcpkg.json                     dependencies, the registry baseline and the
#                                  exact version of every registry port
#   vcpkg-configuration.json       overlay ports and triplets in third_party/vcpkg/
#   third_party/CMakeLists.txt     find_package() and the tp_* targets
#
# The vcpkg tool comes from 'python3 tools/fetch_tools.py --only vcpkg'
# (tools/bin/vcpkg, checked out at the builtin-baseline of vcpkg.json), or from
# $VCPKG_ROOT, or from an explicit -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake.
# Packages are installed into <build>/vcpkg_installed/<triplet>; vcpkg's binary
# cache (VCPKG_DEFAULT_BINARY_CACHE, default ~/.cache/vcpkg/archives) makes a
# fresh build directory cheap.
#
# GRIM_VCPKG=OFF skips vcpkg entirely: every dependency is then found with
# find_package() / find_path() on CMAKE_PREFIX_PATH (system packages, a vcpkg
# classic-mode tree, ...), with no version guarantees.
#
# Triplet (third_party/vcpkg/triplets, or the built-in x64-windows-static-md):
# third-party code is compiled with the instrumentation of the build, as the
# in-tree build did before (cmake/GrimCompilerFlags.cmake, grim_third_party_flags):
#   GRIM_FUZZ                   x64-linux-grim-fuzz     (Clang 18)
#   GRIM_SANITIZE=thread        x64-linux-grim-tsan     (Clang 18)
#   GRIM_SANITIZE=address,undefined
#                               x64-linux-grim-asan     (GCC)
#   GRIM_FRAME_POINTERS         x64-linux-grim-profile
#   otherwise                   x64-linux-grim; x64-windows-static-md on Windows
#                               (x64-windows-static with GRIM_STATIC_RUNTIME: /MT, ADR-0020)
# GRIM_VCPKG_TRIPLET overrides the choice (e.g. a triplet of your own).
#
# GRIM_VCPKG_GIT_ASSETS (default: the environment variable of the same name)
# makes vcpkg get GitHub archive downloads through tools/vcpkg_git_assets.py,
# which rebuilds them with `git archive` from a clone (vcpkg still checks their
# SHA512): for networks that refuse GitHub's archive URLs but allow git clones
# (tools/setup_env.py --git-assets). An X_VCPKG_ASSET_SOURCES of your own wins.

option(GRIM_VCPKG "Get third-party dependencies through vcpkg (manifest mode, ADR-0015)" ON)
set(GRIM_VCPKG_TRIPLET "" CACHE STRING "vcpkg target triplet; empty: chosen from the instrumentation options (cmake/GrimVcpkg.cmake)")

if(NOT GRIM_VCPKG)
    return()
endif()

# --- vcpkg toolchain ---------------------------------------------------------
set(_grim_vcpkg_pinned "${CMAKE_CURRENT_LIST_DIR}/../tools/bin/vcpkg")
if(NOT CMAKE_TOOLCHAIN_FILE)
    if(EXISTS "${_grim_vcpkg_pinned}/scripts/buildsystems/vcpkg.cmake")
        get_filename_component(_grim_vcpkg_root "${_grim_vcpkg_pinned}" ABSOLUTE)
    elseif(DEFINED ENV{VCPKG_ROOT} AND EXISTS "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
        file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}" _grim_vcpkg_root)
    else()
        message(FATAL_ERROR
            "vcpkg not found. Third-party dependencies come from vcpkg (ADR-0015); fetch the pinned "
            "vcpkg once with\n    python3 tools/fetch_tools.py --only vcpkg\n"
            "or set VCPKG_ROOT to a full clone of https://github.com/microsoft/vcpkg that contains the "
            "builtin-baseline commit of vcpkg.json. -DGRIM_VCPKG=OFF finds the dependencies on "
            "CMAKE_PREFIX_PATH instead.")
    endif()
    set(CMAKE_TOOLCHAIN_FILE "${_grim_vcpkg_root}/scripts/buildsystems/vcpkg.cmake"
        CACHE FILEPATH "vcpkg toolchain (cmake/GrimVcpkg.cmake)")
endif()

# --- asset source for networks without GitHub archive downloads ---------------
set(_grim_git_assets_default OFF)
if("$ENV{GRIM_VCPKG_GIT_ASSETS}" MATCHES "^(1|ON|on|TRUE|true|YES|yes)$")
    set(_grim_git_assets_default ON)
endif()
option(GRIM_VCPKG_GIT_ASSETS "vcpkg: rebuild GitHub archive downloads with git (tools/vcpkg_git_assets.py)"
       ${_grim_git_assets_default})
if(GRIM_VCPKG_GIT_ASSETS AND NOT DEFINED ENV{X_VCPKG_ASSET_SOURCES})
    find_program(GRIM_PYTHON3 NAMES python3 python REQUIRED)
    get_filename_component(_grim_git_assets "${CMAKE_CURRENT_LIST_DIR}/../tools/vcpkg_git_assets.py" ABSOLUTE)
    # vcpkg substitutes {url}, {sha512} and {dst}; it runs the install from this process's environment.
    set(ENV{X_VCPKG_ASSET_SOURCES} "x-script,${GRIM_PYTHON3} ${_grim_git_assets} {url} {sha512} {dst}")
endif()

# --- triplet -----------------------------------------------------------------
if(GRIM_VCPKG_TRIPLET)
    set(_grim_triplet "${GRIM_VCPKG_TRIPLET}")
elseif(CMAKE_HOST_WIN32 AND GRIM_STATIC_RUNTIME)
    set(_grim_triplet "x64-windows-static")      # static libraries, static CRT (/MT): release packages (ADR-0020)
elseif(CMAKE_HOST_WIN32)
    set(_grim_triplet "x64-windows-static-md")   # static libraries, dynamic CRT (/MD), like first-party code
elseif(GRIM_FUZZ)
    set(_grim_triplet "x64-linux-grim-fuzz")
elseif(GRIM_SANITIZE STREQUAL "thread")
    set(_grim_triplet "x64-linux-grim-tsan")
elseif(GRIM_SANITIZE STREQUAL "address,undefined")
    set(_grim_triplet "x64-linux-grim-asan")
elseif(GRIM_SANITIZE)
    message(FATAL_ERROR
        "GRIM_SANITIZE='${GRIM_SANITIZE}' has no vcpkg triplet (third-party code must be instrumented the "
        "same way). Use 'address,undefined' or 'thread', or add a triplet to third_party/vcpkg/triplets "
        "and pass -DGRIM_VCPKG_TRIPLET=<name>.")
elseif(GRIM_FRAME_POINTERS)
    set(_grim_triplet "x64-linux-grim-profile")
else()
    set(_grim_triplet "x64-linux-grim")
endif()
# A plain variable before project(): vcpkg.cmake caches it (FORCE), so the
# triplet always follows the options, also in an existing build directory.
set(VCPKG_TARGET_TRIPLET "${_grim_triplet}")

# --- manifest features (vcpkg.json) ------------------------------------------
set(VCPKG_MANIFEST_FEATURES "")
if(GRIM_BUILD_CLIENT)
    list(APPEND VCPKG_MANIFEST_FEATURES client)
endif()
if(GRIM_BUILD_TOOLS OR GRIM_BUILD_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tools)
endif()
if(GRIM_BUILD_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()
if(GRIM_TRACY)
    list(APPEND VCPKG_MANIFEST_FEATURES tracy)
endif()
