# Game layer. game/shared is deterministic simulation code shared by server
# and client (no render/audio/net). game/server never links render or audio.

grim_add_module(game_shared DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared"
                DEPS grim_core grim_fs grim_bsp grim_collision grim_anim)
grim_add_module(game_server DIR "${CMAKE_CURRENT_SOURCE_DIR}/server"
                DEPS game_shared grim_net)
# Client-side netcode without render/audio (connection, prediction,
# reconciliation, interpolation): linked by game_client and by headless
# clients (Spike C net simulation, bots, tests).
grim_add_module(game_client_net DIR "${CMAKE_CURRENT_SOURCE_DIR}/client_net"
                DEPS game_shared grim_net)
if(GRIM_BUILD_CLIENT)
    grim_add_module(game_client DIR "${CMAKE_CURRENT_SOURCE_DIR}/client"
                    DEPS game_shared game_server game_client_net grim_net grim_render grim_audio grim_platform)
endif()
