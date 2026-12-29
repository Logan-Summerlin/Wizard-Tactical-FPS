# Game layer. game/shared is deterministic simulation code shared by server
# and client (no render/audio/net). game/server never links render or audio.

grim_add_module(game_shared DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared"
                DEPS grim_core grim_bsp grim_collision grim_anim)
# content/defs/<name>.gdf -> <build>/gen/game/builtin_defs.cpp (game/shared/builtin_defs.h).
set(_defs "${GRIM_ROOT_DIR}/content/defs")
set(_embed "${GRIM_ROOT_DIR}/cmake/EmbedDefs.cmake")
set(_builtin_defs "${CMAKE_BINARY_DIR}/gen/game/builtin_defs.cpp")
add_custom_command(OUTPUT "${_builtin_defs}"
    COMMAND "${CMAKE_COMMAND}" "-DDIR=${_defs}" "-DOUT=${_builtin_defs}" -P "${_embed}"
    DEPENDS "${_embed}" "${_defs}/items.gdf" "${_defs}/archetypes.gdf" "${_defs}/bots.gdf" "${_defs}/surfaces.gdf"
    VERBATIM)
target_sources(game_shared PRIVATE "${_builtin_defs}")
grim_add_module(game_server DIR "${CMAKE_CURRENT_SOURCE_DIR}/server"
                DEPS game_shared grim_net grim_nav)
# Client-side netcode without render/audio (connection, prediction, reconciliation, interpolation): linked by
# game_client and by headless clients (bots, tests).
grim_add_module(game_client_net DIR "${CMAKE_CURRENT_SOURCE_DIR}/client_net"
                DEPS game_shared grim_net)
if(GRIM_BUILD_CLIENT)
    grim_add_module(game_client DIR "${CMAKE_CURRENT_SOURCE_DIR}/client"
                    DEPS game_shared game_server game_client_net grim_net grim_render grim_audio)
endif()
