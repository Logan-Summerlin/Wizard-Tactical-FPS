# Executables (PROJECT_PLAN §5.3).

# Windows: the client of a release package has no console window (MVP_PLAN §7.3).
option(SPELLSTRIKE_GUI_SUBSYSTEM "Windows: link the client for the GUI subsystem (no console window; windows-release)" OFF)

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
                            DEPS grim_render grim_platform grim_bsp grim_collision grim_anim grim_fs grim_core)
    endif()

    file(GLOB _cl_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike/*.cpp")
    if(_cl_srcs)
        grim_add_executable(spellstrike DIR "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike"
                            DEPS game_client)
        if(WIN32)
            # Icon and version information (Explorer's Properties > Details).
            string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" _ss_version "${PROJECT_VERSION}")
            string(REPLACE "." "," SPELLSTRIKE_VERSION_COMMAS "${_ss_version},0")
            set(SPELLSTRIKE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike/spellstrike.ico")
            configure_file("${CMAKE_CURRENT_SOURCE_DIR}/spellstrike/spellstrike.rc.in"
                           "${CMAKE_CURRENT_BINARY_DIR}/spellstrike.rc" @ONLY)
            target_sources(spellstrike PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/spellstrike.rc")
            # GUI subsystem: no console window; main() stays the entry point (the CRT
            # parses the command line), the in-game console (`) is unchanged.
            set_target_properties(spellstrike PROPERTIES WIN32_EXECUTABLE ${SPELLSTRIKE_GUI_SUBSYSTEM})
            if(SPELLSTRIKE_GUI_SUBSYSTEM)
                target_link_options(spellstrike PRIVATE /ENTRY:mainCRTStartup)
            endif()
        endif()
    endif()
endif()
