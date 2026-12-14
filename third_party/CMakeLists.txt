# Vendored third-party dependencies. See LICENSES.md and VERSIONS.md.
# Every library here is permissively licensed (no GPL/LGPL in runtime binaries).

set(TP "${CMAKE_CURRENT_SOURCE_DIR}")

# --- xxHash (BSD-2) --------------------------------------------------------
add_library(tp_xxhash STATIC "${TP}/xxhash/xxhash.c")
target_include_directories(tp_xxhash SYSTEM PUBLIC "${TP}/xxhash")
grim_third_party_flags(tp_xxhash)

# --- LZ4 (BSD-2) -----------------------------------------------------------
add_library(tp_lz4 STATIC "${TP}/lz4/lz4.c" "${TP}/lz4/lz4hc.c")
target_include_directories(tp_lz4 SYSTEM PUBLIC "${TP}/lz4")
grim_third_party_flags(tp_lz4)

# --- stb (public domain / MIT) ---------------------------------------------
add_library(tp_stb STATIC "${TP}/stb/grim_stb_impl.c")
target_include_directories(tp_stb SYSTEM PUBLIC "${TP}/stb")
grim_third_party_flags(tp_stb)
if(NOT MSVC)
    target_link_libraries(tp_stb PUBLIC m)
endif()

# --- doctest (MIT) ---------------------------------------------------------
add_library(tp_doctest INTERFACE)
target_include_directories(tp_doctest SYSTEM INTERFACE "${TP}/doctest")
# Include the real <ostream>/<string> instead of doctest's forward declarations:
# MSVC's <string_view> operator<< needs a complete std::basic_ostream.
target_compile_definitions(tp_doctest INTERFACE DOCTEST_CONFIG_USE_STD_HEADERS)

# --- ENet (MIT): prototype transport for Phases 0-2 (ADR-0008) -------------
file(GLOB _enet_srcs "${TP}/enet/*.c")
add_library(tp_enet STATIC ${_enet_srcs})
target_include_directories(tp_enet SYSTEM PUBLIC "${TP}/enet/include")
grim_third_party_flags(tp_enet)
if(GRIM_FUZZ)
    # Suppression (reason): ENet 1.3.18 protocol.c has two UB idioms that
    # Clang's UBSan reports and that abort under -fno-sanitize-recover, where
    # tools/ci/ubsan.supp cannot apply: a hand-rolled offsetof,
    # &((ENetProtocolHeader *) 0)->sentTime (lines 1021, 1031, 1683; reported
    # as "member access within null pointer" by the null check, and at -O1+
    # also by object-size), and 1 << 31 on int in the window bitmasks
    # (shift-base; see ubsan.supp). Both are constant-folded / well-defined in
    # practice on every target compiler, and vendored code is not patched
    # (VERSIONS.md). Only these checks are off, only for this file; ASan still
    # traps null dereferences and out-of-bounds accesses there.
    set_source_files_properties("${TP}/enet/protocol.c" PROPERTIES
                                COMPILE_OPTIONS "-fno-sanitize=null,object-size,shift-base")
endif()
if(WIN32)
    target_link_libraries(tp_enet PUBLIC ws2_32 winmm)
else()
    target_compile_definitions(tp_enet PRIVATE
        HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1
        HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1 HAS_FCNTL=1 HAS_POLL=1)
endif()

# --- Tracy (BSD-3): profiler client, dev builds only -----------------------
if(GRIM_TRACY)
    add_library(tp_tracy STATIC "${TP}/tracy/public/TracyClient.cpp")
    target_include_directories(tp_tracy SYSTEM PUBLIC "${TP}/tracy/public")
    target_compile_definitions(tp_tracy PUBLIC TRACY_ENABLE=1)
    grim_third_party_flags(tp_tracy)
    find_package(Threads REQUIRED)
    target_link_libraries(tp_tracy PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
    if(WIN32)
        target_link_libraries(tp_tracy PUBLIC ws2_32 dbghelp)
    endif()
else()
    add_library(tp_tracy INTERFACE)
    target_include_directories(tp_tracy SYSTEM INTERFACE "${TP}/tracy/public")
endif()

# --- Tools-only libraries --------------------------------------------------
if(GRIM_BUILD_TOOLS OR GRIM_BUILD_TESTS)
    # cgltf (MIT)
    add_library(tp_cgltf STATIC "${TP}/cgltf/grim_cgltf_impl.c")
    target_include_directories(tp_cgltf SYSTEM PUBLIC "${TP}/cgltf")
    grim_third_party_flags(tp_cgltf)

    # meshoptimizer (MIT)
    file(GLOB _meshopt_srcs "${TP}/meshoptimizer/src/*.cpp")
    add_library(tp_meshoptimizer STATIC ${_meshopt_srcs})
    target_include_directories(tp_meshoptimizer SYSTEM PUBLIC "${TP}/meshoptimizer/src")
    grim_third_party_flags(tp_meshoptimizer)

    # rgbcx from bc7enc_rdo (MIT / public domain): BC1/BC3/BC4 encoding
    add_library(tp_rgbcx STATIC "${TP}/rgbcx/rgbcx.cpp")
    target_include_directories(tp_rgbcx SYSTEM PUBLIC "${TP}/rgbcx")
    grim_third_party_flags(tp_rgbcx)
endif()

# --- Client-only libraries -------------------------------------------------
if(GRIM_BUILD_CLIENT)
    # miniaudio (public domain / MIT-0) with stb_vorbis for Ogg music
    add_library(tp_miniaudio STATIC "${TP}/miniaudio/grim_miniaudio_impl.c")
    target_include_directories(tp_miniaudio SYSTEM PUBLIC "${TP}/miniaudio" "${TP}/stb")
    grim_third_party_flags(tp_miniaudio)
    find_package(Threads REQUIRED)
    target_link_libraries(tp_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
    if(NOT MSVC)
        target_link_libraries(tp_miniaudio PUBLIC m)
    endif()

    # sokol_gfx (zlib): thin RHI over D3D11 / GL 4.1 core (ADR-0004)
    add_library(tp_sokol STATIC "${TP}/sokol/grim_sokol_impl.c")
    target_include_directories(tp_sokol SYSTEM PUBLIC "${TP}/sokol")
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

    # SDL3 (zlib): window, raw input, gamepads (ADR-0003)
    add_library(grim_sdl3 INTERFACE)
    if(GRIM_USE_SYSTEM_SDL3)
        find_package(SDL3 REQUIRED CONFIG)
        if(TARGET SDL3::SDL3-static)
            target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3-static)
        else()
            target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3)
        endif()
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_TESTS OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
        set(SDL_GPU OFF CACHE BOOL "" FORCE)
        set(SDL_RENDER OFF CACHE BOOL "" FORCE)
        set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
        set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
        set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
        set(SDL_WERROR OFF CACHE BOOL "" FORCE)
        add_subdirectory("${TP}/SDL3" "${CMAKE_BINARY_DIR}/third_party/SDL3" EXCLUDE_FROM_ALL SYSTEM)
        target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3-static)
    endif()
endif()
