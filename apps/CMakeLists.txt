# Executables (PROJECT_PLAN §5.3).
file(GLOB _ds_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike_ds/*.cpp")
if(_ds_srcs)
    grim_add_executable(spellstrike_ds DIR "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike_ds"
                        DEPS game_server)
endif()

# Spike C: dedicated server + N headless clients under fake network conditions.
file(GLOB _netsim_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/spike_netsim/*.cpp")
if(_netsim_srcs)
    grim_add_executable(spike_netsim DIR "${CMAKE_CURRENT_SOURCE_DIR}/spike_netsim"
                        DEPS game_server game_client_net)
endif()

if(GRIM_BUILD_CLIENT)
    # Model / effects viewer for the renderer (development tool, not shipped).
    file(GLOB _mv_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/modelview/*.cpp")
    if(_mv_srcs)
        grim_add_executable(modelview DIR "${CMAKE_CURRENT_SOURCE_DIR}/modelview"
                            DEPS grim_render grim_audio grim_platform grim_bsp grim_collision grim_anim grim_fs grim_core)
    endif()

    file(GLOB _cl_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike/*.cpp")
    if(_cl_srcs)
        grim_add_executable(spellstrike DIR "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike"
                            DEPS game_client)
        if(WIN32)
            set_target_properties(spellstrike PROPERTIES WIN32_EXECUTABLE FALSE)
        endif()
    endif()
endif()
