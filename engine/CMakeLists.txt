# Grimoire engine modules. Dependency rules (PROJECT_PLAN §5.2):
#   engine/* never includes game/*.  Graphics/audio/platform modules are
#   client-only; the dedicated server and tools never link them.

find_package(Threads REQUIRED)

add_library(grim_formats INTERFACE)
target_include_directories(grim_formats INTERFACE "${GRIM_ROOT_DIR}")

grim_add_module(grim_core      DIR "${CMAKE_CURRENT_SOURCE_DIR}/core"
                DEPS grim_formats tp_tracy Threads::Threads
                PRIVATE_DEPS tp_xxhash)
grim_add_module(grim_fs        DIR "${CMAKE_CURRENT_SOURCE_DIR}/fs"
                DEPS grim_core PRIVATE_DEPS tp_lz4 tp_xxhash)
grim_add_module(grim_bsp       DIR "${CMAKE_CURRENT_SOURCE_DIR}/bsp"
                DEPS grim_core)
grim_add_module(grim_collision DIR "${CMAKE_CURRENT_SOURCE_DIR}/collision"
                DEPS grim_core)
grim_add_module(grim_anim      DIR "${CMAKE_CURRENT_SOURCE_DIR}/anim"
                DEPS grim_core grim_fs)
grim_add_module(grim_net       DIR "${CMAKE_CURRENT_SOURCE_DIR}/net"
                DEPS grim_core PRIVATE_DEPS tp_enet tp_gns)
grim_add_module(grim_nav       DIR "${CMAKE_CURRENT_SOURCE_DIR}/nav"
                DEPS grim_core PRIVATE_DEPS tp_detour)

if(GRIM_BUILD_CLIENT)
    # shaders/<name>.glsl -> <build>/gen/shaders/<name>.glsl.h, for GL 4.1 and D3D11 (ADR-0004).
    find_program(GRIM_SHDC sokol-shdc HINTS "${GRIM_ROOT_DIR}/tools/bin")
    if(NOT GRIM_SHDC)
        message(FATAL_ERROR "sokol-shdc not found; fetch it with: python3 tools/fetch_tools.py")
    endif()
    set(_gen "${CMAKE_BINARY_DIR}/gen")
    file(MAKE_DIRECTORY "${_gen}/shaders")
    file(GLOB _shaders CONFIGURE_DEPENDS "${GRIM_ROOT_DIR}/shaders/[a-z]*.glsl")
    set(_shader_headers "")
    foreach(_glsl IN LISTS _shaders)
        get_filename_component(_name "${_glsl}" NAME)
        set(_out "${_gen}/shaders/${_name}.h")
        add_custom_command(OUTPUT "${_out}"
            COMMAND "${GRIM_SHDC}" --input "${_glsl}" --output "${_out}" --slang glsl410:hlsl5 --format sokol
                    --ifdef --no-log-cmdline --errfmt $<IF:$<BOOL:${MSVC}>,msvc,gcc> --tmpdir "${_gen}/shaders/"
            DEPENDS "${_glsl}" "${GRIM_ROOT_DIR}/shaders/_common.glsl" "${GRIM_SHDC}"
            WORKING_DIRECTORY "${GRIM_ROOT_DIR}/shaders" VERBATIM)
        list(APPEND _shader_headers "${_out}")
    endforeach()

    grim_add_module(grim_platform DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform"
                    DEPS grim_core grim_sdl3)
    grim_add_module(grim_render   DIR "${CMAKE_CURRENT_SOURCE_DIR}/render"
                    DEPS grim_core grim_fs grim_bsp grim_collision grim_anim grim_platform tp_sokol
                    PRIVATE_DEPS tp_stb)
    target_sources(grim_render PRIVATE ${_shader_headers})
    target_include_directories(grim_render PRIVATE "${_gen}")
    grim_add_module(grim_audio    DIR "${CMAKE_CURRENT_SOURCE_DIR}/audio"
                    DEPS grim_core grim_fs PRIVATE_DEPS tp_miniaudio)
endif()
