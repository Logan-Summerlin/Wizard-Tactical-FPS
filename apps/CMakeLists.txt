# Executables (PROJECT_PLAN §5.3).

# Build id of a playtest package (docs/design/packaging.md, MVP_PLAN §7.1):
# <milestone>-<date>-<short commit>, e.g. m1-20261215-ab12cd3, or "dev". The
# release workflow passes it (python3 tools/package.py --print-version); the
# client shows it in the log, the `version` command and the window title, the
# dedicated server in its log.
set(SPELLSTRIKE_BUILD_ID "dev" CACHE STRING "Build id shown by the game (MVP_PLAN 7.1): <milestone>-<date>-<short commit> or dev")
if(NOT SPELLSTRIKE_BUILD_ID MATCHES "^[0-9A-Za-z][0-9A-Za-z.+-]*$")
    message(FATAL_ERROR "SPELLSTRIKE_BUILD_ID='${SPELLSTRIKE_BUILD_ID}': use letters, digits, '.', '+' and '-' only "
                        "(e.g. m1-20261215-ab12cd3)")
endif()
# Windows: the client of a release package has no console window (MVP_PLAN §7.3).
option(SPELLSTRIKE_GUI_SUBSYSTEM "Windows: link the client for the GUI subsystem (no console window; windows-release)" OFF)

file(GLOB _ds_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike_ds/*.cpp")
if(_ds_srcs)
    grim_add_executable(spellstrike_ds DIR "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike_ds"
                        DEPS game_server)
    target_compile_definitions(spellstrike_ds PRIVATE GAME_BUILD_ID="${SPELLSTRIKE_BUILD_ID}")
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
        target_compile_definitions(spellstrike PRIVATE GAME_BUILD_ID="${SPELLSTRIKE_BUILD_ID}")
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
