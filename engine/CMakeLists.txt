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
    grim_add_module(grim_platform DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform"
                    DEPS grim_core grim_sdl3)
    grim_add_module(grim_render   DIR "${CMAKE_CURRENT_SOURCE_DIR}/render"
                    DEPS grim_core grim_fs grim_bsp grim_collision grim_anim grim_platform tp_sokol
                    PRIVATE_DEPS tp_stb)
    grim_add_module(grim_audio    DIR "${CMAKE_CURRENT_SOURCE_DIR}/audio"
                    DEPS grim_core grim_fs PRIVATE_DEPS tp_miniaudio)
endif()
