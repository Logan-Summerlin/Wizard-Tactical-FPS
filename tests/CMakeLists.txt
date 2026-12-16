# Unit, golden and simulation tests (doctest).
#
#   tests/unit/<dir>/*.cpp    -> executable grim_tests_<dir> (+ tests/unit/main.cpp)
#   tests/client/<dir>/*.cpp  -> executable grim_client_tests_<dir> (+ tests/client/main.cpp)
#   grim_tests / grim_client_tests: every unit (client) test in one executable.
#
# Per-directory executables link only the modules they test, so a module can
# be built and tested while other modules are still being written. Add a test
# by dropping a file into tests/unit/<module>/; new directories are picked up
# automatically (link set below, default = all non-client modules).

set(GRIM_ALL_SERVER_LIBS game_server game_client_net game_shared grim_net grim_nav grim_collision grim_bsp grim_anim grim_fs grim_core)

set(_links_core      grim_core)
set(_links_fs        grim_fs grim_core)
set(_links_bsp       grim_bsp grim_core)
set(_links_collision grim_collision grim_bsp grim_core)
set(_links_anim      grim_anim grim_fs grim_core)
set(_links_net       grim_net grim_core)
if(TARGET grimc_lib)
    # map_property_test traces grimc's collision lumps with the engine's CollisionWorld.
    set(_links_grimc grimc_lib grim_collision grim_nav)
endif()
set(_links_sandbox   sandbox_game)        # examples/sandbox (ADR-0016): engine only, no game/
if(TARGET grimc_lib)
    # The bot tests and the bot replay scenarios bake their maps' navmeshes with grimc, as content builds do.
    set(_links_bots ${GRIM_ALL_SERVER_LIBS} grimc_lib)
    set(_links_replay ${GRIM_ALL_SERVER_LIBS} grimc_lib)
endif()

function(grim_add_test_exe name main_src)
    add_executable(${name} ${ARGN} ${main_src})
    target_include_directories(${name} PRIVATE "${GRIM_ROOT_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${name} PRIVATE
        GRIM_SOURCE_DIR="${GRIM_ROOT_DIR}"
        GRIM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    target_link_libraries(${name} PRIVATE tp_doctest)
    grim_apply_flags(${name} TEST)
endfunction()

# --- non-graphical unit tests ------------------------------------------------
set(_unit_main "${CMAKE_CURRENT_SOURCE_DIR}/unit/main.cpp")
file(GLOB _unit_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/unit/*")
set(_all_unit_srcs "")
foreach(_dir IN LISTS _unit_dirs)
    if(NOT IS_DIRECTORY "${_dir}")
        continue()
    endif()
    get_filename_component(_mod "${_dir}" NAME)
    if(_mod STREQUAL "sandbox" AND NOT TARGET sandbox_game)
        continue()  # GRIM_BUILD_EXAMPLES=OFF
    endif()
    if((_mod STREQUAL "bots" OR _mod STREQUAL "replay") AND NOT TARGET grimc_lib)
        continue()  # GRIM_BUILD_TOOLS=OFF: no navmesh bake
    endif()
    file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${_dir}/*.cpp")
    if(NOT _srcs)
        continue()
    endif()
    list(APPEND _all_unit_srcs ${_srcs})
    if(DEFINED _links_${_mod})
        set(_links ${_links_${_mod}})
    elseif(TARGET ${_mod}_lib)
        set(_links ${_mod}_lib)            # tools: tests/unit/<tool>/ links <tool>_lib
    else()
        set(_links ${GRIM_ALL_SERVER_LIBS})
    endif()
    grim_add_test_exe(grim_tests_${_mod} "${_unit_main}" ${_srcs})
    target_link_libraries(grim_tests_${_mod} PRIVATE ${_links})
    add_test(NAME unit_${_mod} COMMAND grim_tests_${_mod} --no-intro)
    set_tests_properties(unit_${_mod} PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}")
endforeach()

file(GLOB _loose_unit_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/unit/*_test.cpp")
list(APPEND _all_unit_srcs ${_loose_unit_srcs})
if(_all_unit_srcs)
    grim_add_test_exe(grim_tests "${_unit_main}" ${_all_unit_srcs})
    target_link_libraries(grim_tests PRIVATE ${GRIM_ALL_SERVER_LIBS})
    foreach(_tool pakc texc modelc grimc defc)
        if(TARGET ${_tool}_lib)
            target_link_libraries(grim_tests PRIVATE ${_tool}_lib)
        endif()
    endforeach()
    if(TARGET sandbox_game)
        target_link_libraries(grim_tests PRIVATE sandbox_game)
    endif()
    # grim_tests duplicates the per-module executables; it is built for
    # convenience (one binary) but not registered with ctest.
endif()

# --- client-module tests (no window) ----------------------------------------
if(GRIM_BUILD_CLIENT)
    set(_links_client_render grim_render tp_stb)   # texture_codec_test includes stb_dxt.h (reference encoder)
    set(_links_client_audio  grim_audio)
    set(_links_client_platform grim_platform)
    set(_client_main "${CMAKE_CURRENT_SOURCE_DIR}/client/main.cpp")
    file(GLOB _client_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/client/*")
    foreach(_dir IN LISTS _client_dirs)
        if(NOT IS_DIRECTORY "${_dir}")
            continue()
        endif()
        get_filename_component(_mod "${_dir}" NAME)
        file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${_dir}/*.cpp")
        if(NOT _srcs)
            continue()
        endif()
        if(DEFINED _links_client_${_mod})
            set(_links ${_links_client_${_mod}})
        else()
            set(_links game_client)
        endif()
        grim_add_test_exe(grim_client_tests_${_mod} "${_client_main}" ${_srcs})
        target_link_libraries(grim_client_tests_${_mod} PRIVATE ${_links})
        add_test(NAME client_${_mod} COMMAND grim_client_tests_${_mod} --no-intro)
        set_tests_properties(client_${_mod} PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}")
    endforeach()
endif()

# --- fuzz targets: corpus/regression replay in every build (tests/fuzz/README.md)
add_subdirectory(fuzz)

# --- micro-benchmarks: bench_smoke ctests; timings via tools/ci/bench.py (tests/bench/README.md)
add_subdirectory(bench)
