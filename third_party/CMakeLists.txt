# Third-party dependencies: the tp_* / grim_sdl3 targets the engine, tools and
# tests link. The libraries themselves come from vcpkg (ADR-0015): versions in
# ../vcpkg.json and VERSIONS.md, overlay ports and triplets in vcpkg/,
# licences in LICENSES.md. Every library is permissively licensed (no GPL/LGPL
# in runtime binaries).
#
# Compiled libraries (ENet, LZ4, xxHash, meshoptimizer, rgbcx, SDL3, Tracy) are
# built by vcpkg with the triplet's flags, which carry the build's
# instrumentation (cmake/GrimVcpkg.cmake). Header-only libraries (stb, cgltf,
# miniaudio, sokol) are compiled here, from the grim_*_impl.c units in this
# directory, with grim_third_party_flags() like before.

if(GRIM_VCPKG AND NOT GRIM_VCPKG_TRIPLET)
    # The sanitizer triplets pin a compiler so that one sanitizer runtime is linked.
    if(VCPKG_TARGET_TRIPLET MATCHES "-(tsan|fuzz)$" AND NOT (CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
            AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 18 AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19))
        message(FATAL_ERROR "vcpkg triplet ${VCPKG_TARGET_TRIPLET} builds third-party code with Clang 18; the compiler "
                            "is ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}. Use the linux-tsan / linux-fuzz presets.")
    endif()
    if(VCPKG_TARGET_TRIPLET MATCHES "-asan$" AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "vcpkg triplet ${VCPKG_TARGET_TRIPLET} builds third-party code with GCC; the compiler is "
                            "${CMAKE_CXX_COMPILER_ID}. Use the linux-asan preset, or a triplet of your own (GRIM_VCPKG_TRIPLET).")
    endif()
endif()

# Directory that holds a header of a header-only library (the vcpkg include
# directory, or wherever CMAKE_PREFIX_PATH provides it with GRIM_VCPKG=OFF).
function(_grim_find_header var header)
    find_path(${var} NAMES "${header}" ${ARGN})
    if(NOT ${var})
        message(FATAL_ERROR "${header} not found (third-party dependency, see vcpkg.json and BUILDING.md)")
    endif()
endfunction()

# --- xxHash (BSD-2) --------------------------------------------------------
find_package(xxHash CONFIG REQUIRED)
add_library(tp_xxhash INTERFACE)
target_link_libraries(tp_xxhash INTERFACE xxHash::xxhash)

# --- LZ4 (BSD-2) -----------------------------------------------------------
find_package(lz4 CONFIG REQUIRED)
add_library(tp_lz4 INTERFACE)
target_link_libraries(tp_lz4 INTERFACE lz4::lz4)

# --- stb (public domain / MIT) ---------------------------------------------
_grim_find_header(GRIM_STB_INCLUDE_DIR stb_image.h)
add_library(tp_stb STATIC "${CMAKE_CURRENT_SOURCE_DIR}/stb/grim_stb_impl.c")
target_include_directories(tp_stb SYSTEM PUBLIC "${GRIM_STB_INCLUDE_DIR}")
grim_third_party_flags(tp_stb)
if(NOT MSVC)
    target_link_libraries(tp_stb PUBLIC m)
endif()

# --- doctest (MIT) ---------------------------------------------------------
# Tests include <doctest.h>; vcpkg installs it as doctest/doctest.h.
_grim_find_header(GRIM_DOCTEST_INCLUDE_DIR doctest.h PATH_SUFFIXES doctest)
add_library(tp_doctest INTERFACE)
target_include_directories(tp_doctest SYSTEM INTERFACE "${GRIM_DOCTEST_INCLUDE_DIR}")
# Include the real <ostream>/<string> instead of doctest's forward declarations:
# MSVC's <string_view> operator<< needs a complete std::basic_ostream.
target_compile_definitions(tp_doctest INTERFACE DOCTEST_CONFIG_USE_STD_HEADERS)

# --- ENet (MIT): prototype transport for Phases 0-2 (ADR-0008) -------------
# GRIM_FUZZ: the UBSan checks ENet's protocol.c trips are disabled for the ENet
# port in third_party/vcpkg/triplets/x64-linux-grim-fuzz.cmake (reason there).
find_package(GameNetworkingSockets CONFIG REQUIRED)
add_library(tp_gns INTERFACE)
if(TARGET GameNetworkingSockets::static)
    target_link_libraries(tp_gns INTERFACE GameNetworkingSockets::static)
else()
    target_link_libraries(tp_gns INTERFACE GameNetworkingSockets::shared)
endif()
find_package(unofficial-enet CONFIG REQUIRED)
add_library(tp_enet INTERFACE)
target_link_libraries(tp_enet INTERFACE unofficial::enet::enet)
if(WIN32)
    target_link_libraries(tp_enet INTERFACE ws2_32 winmm)
endif()

# --- Recast & Detour (zlib): navigation meshes (MVP M5, docs/design/nav.md) --
# Detour (queries, tile building) is runtime code in engine/nav; Recast (the
# voxel bake) runs only in grimc. Both come from one vcpkg port.
find_package(recastnavigation CONFIG REQUIRED)
add_library(tp_detour INTERFACE)
target_link_libraries(tp_detour INTERFACE RecastNavigation::Detour)
add_library(tp_recast INTERFACE)
target_link_libraries(tp_recast INTERFACE RecastNavigation::Recast)

# --- Tracy (BSD-3): profiler client, dev builds only -----------------------
# engine/core/profile.h includes <tracy/Tracy.hpp> only when TRACY_ENABLE is
# defined, which Tracy::TracyClient does (PUBLIC).
add_library(tp_tracy INTERFACE)
if(GRIM_TRACY)
    find_package(Tracy CONFIG REQUIRED)
    target_link_libraries(tp_tracy INTERFACE Tracy::TracyClient)
    if(WIN32)
        target_link_libraries(tp_tracy INTERFACE ws2_32 dbghelp)
    endif()
endif()

# --- Tools-only libraries --------------------------------------------------
if(GRIM_BUILD_TOOLS OR GRIM_BUILD_TESTS)
    # cgltf (MIT)
    _grim_find_header(GRIM_CGLTF_INCLUDE_DIR cgltf.h)
    add_library(tp_cgltf STATIC "${CMAKE_CURRENT_SOURCE_DIR}/cgltf/grim_cgltf_impl.c")
    target_include_directories(tp_cgltf SYSTEM PUBLIC "${GRIM_CGLTF_INCLUDE_DIR}")
    grim_third_party_flags(tp_cgltf)

    # meshoptimizer (MIT)
    find_package(meshoptimizer CONFIG REQUIRED)
    add_library(tp_meshoptimizer INTERFACE)
    target_link_libraries(tp_meshoptimizer INTERFACE meshoptimizer::meshoptimizer)

    # rgbcx from bc7enc_rdo (MIT / public domain): BC1/BC3/BC4 encoding
    # (overlay port third_party/vcpkg/ports/rgbcx)
    find_package(unofficial-rgbcx CONFIG REQUIRED)
    add_library(tp_rgbcx INTERFACE)
    target_link_libraries(tp_rgbcx INTERFACE unofficial::rgbcx::rgbcx)
endif()

# --- Client-only libraries -------------------------------------------------
if(GRIM_BUILD_CLIENT)
    # miniaudio (public domain / MIT-0) with stb_vorbis for Ogg music
    _grim_find_header(GRIM_MINIAUDIO_INCLUDE_DIR miniaudio.h)
    _grim_find_header(GRIM_STB_VORBIS_INCLUDE_DIR stb_vorbis.c)
    add_library(tp_miniaudio STATIC "${CMAKE_CURRENT_SOURCE_DIR}/miniaudio/grim_miniaudio_impl.c")
    target_include_directories(tp_miniaudio SYSTEM PUBLIC "${GRIM_MINIAUDIO_INCLUDE_DIR}" "${GRIM_STB_VORBIS_INCLUDE_DIR}")
    grim_third_party_flags(tp_miniaudio)
    find_package(Threads REQUIRED)
    target_link_libraries(tp_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
    if(NOT MSVC)
        target_link_libraries(tp_miniaudio PUBLIC m)
    endif()

    # sokol_gfx (zlib): thin RHI over D3D11 / GL 4.1 core (ADR-0004)
    _grim_find_header(GRIM_SOKOL_INCLUDE_DIR sokol_gfx.h)
    add_library(tp_sokol STATIC "${CMAKE_CURRENT_SOURCE_DIR}/sokol/grim_sokol_impl.c")
    target_include_directories(tp_sokol SYSTEM PUBLIC "${GRIM_SOKOL_INCLUDE_DIR}")
    grim_third_party_flags(tp_sokol)
    # Graphics API validation (engine/render/render.cpp counts what sokol logs):
    #   SOKOL_DEBUG               the validation layer, also in optimised builds
    #                             (sokol enables it by itself when NDEBUG is not set);
    #   SOKOL_VALIDATE_NON_FATAL  a failed check logs its error item and skips the
    #                             call instead of a VALIDATION_FAILED panic, so the
    #                             error is counted and -gfxstrict turns it into the
    #                             exit code (other panics still abort).
    if(GRIM_GFX_VALIDATION)
        target_compile_definitions(tp_sokol PRIVATE SOKOL_DEBUG)
    endif()
    target_compile_definitions(tp_sokol PRIVATE SOKOL_VALIDATE_NON_FATAL)
    if(GRIM_GFX_BACKEND STREQUAL "D3D11")
        target_compile_definitions(tp_sokol PUBLIC SOKOL_D3D11=1)
        target_link_libraries(tp_sokol PUBLIC d3d11 dxgi dxguid)
    else()
        target_compile_definitions(tp_sokol PUBLIC SOKOL_GLCORE=1)
        if(WIN32)
            target_link_libraries(tp_sokol PUBLIC opengl32)
        else()
            set(OpenGL_GL_PREFERENCE GLVND)
            find_package(OpenGL REQUIRED)
            target_link_libraries(tp_sokol PUBLIC OpenGL::GL)
        endif()
    endif()

    # SDL3 (zlib): window, raw input, gamepads (ADR-0003). The overlay port
    # (third_party/vcpkg/ports/sdl3) builds it without the GPU, render, camera,
    # audio and dialog subsystems.
    find_package(SDL3 CONFIG REQUIRED)
    add_library(grim_sdl3 INTERFACE)
    if(TARGET SDL3::SDL3-static)
        target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3-static)
    else()
        target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3)
    endif()
endif()
