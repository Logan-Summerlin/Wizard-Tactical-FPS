# Unit, golden and simulation tests (doctest).
#
#   tests/unit/<dir>/*.cpp    -> grim_tests_<dir>, ctest unit_<dir>
#   tests/client/<dir>/*.cpp  -> grim_client_tests_<dir>, ctest client_<dir> (no window)
#
# Each program links only the modules it tests; new files and directories are picked up automatically.

function(grim_add_test_exe name test_name main_src)
    add_executable(${name} ${main_src} ${ARGN})
    target_include_directories(${name} PRIVATE "${GRIM_ROOT_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${name} PRIVATE
        GRIM_SOURCE_DIR="${GRIM_ROOT_DIR}"
        GRIM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    target_link_libraries(${name} PRIVATE tp_doctest)
    grim_apply_flags(${name} TEST)
    add_test(NAME ${test_name} COMMAND ${name} --no-intro)
    set_tests_properties(${test_name} PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}")
endfunction()

# --- non-graphical unit tests ------------------------------------------------
# Libraries of a directory: _links_<dir>, else <dir>_lib (tools), else every non-client module.
set(GRIM_ALL_SERVER_LIBS game_server game_client_net game_shared grim_net grim_nav grim_collision grim_bsp grim_anim grim_fs grim_core)
set(_links_core      grim_core)
set(_links_fs        grim_fs grim_core)
set(_links_bsp       grim_bsp grim_core)
set(_links_collision grim_collision grim_bsp grim_core)
set(_links_anim      grim_anim grim_fs grim_core)
set(_links_net       grim_net grim_core)
set(_links_sandbox   sandbox_game)
set(_links_grimc     grimc_lib grim_collision grim_nav)
set(_links_modelc    modelc_lib game_shared)
set(_links_bots      ${GRIM_ALL_SERVER_LIBS} grimc_lib)  # bots and replay bake their maps' navmeshes
set(_links_replay    ${GRIM_ALL_SERVER_LIBS} grimc_lib)

file(GLOB _dirs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/unit/*")
foreach(_dir IN LISTS _dirs)
    get_filename_component(_mod "${_dir}" NAME)
    file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${_dir}/*.cpp")
    if(WIN32)
        list(FILTER _srcs EXCLUDE REGEX "_posix_test\\.cpp$")
    endif()
    if(NOT IS_DIRECTORY "${_dir}" OR NOT _srcs)
        continue()
    endif()
    if((_mod STREQUAL "sandbox" AND NOT TARGET sandbox_game) OR
       (_mod MATCHES "^(bots|replay|grimc|modelc)$" AND NOT TARGET grimc_lib))
        continue()  # GRIM_BUILD_EXAMPLES=OFF, GRIM_BUILD_TOOLS=OFF
    endif()
    if(DEFINED _links_${_mod})
        set(_links ${_links_${_mod}})
    elseif(TARGET ${_mod}_lib)
        set(_links ${_mod}_lib)
    else()
        set(_links ${GRIM_ALL_SERVER_LIBS})
    endif()
    grim_add_test_exe(grim_tests_${_mod} unit_${_mod} "${CMAKE_CURRENT_SOURCE_DIR}/unit/main.cpp" ${_srcs})
    target_link_libraries(grim_tests_${_mod} PRIVATE ${_links})
endforeach()

# --- client-module tests -----------------------------------------------------
if(GRIM_BUILD_CLIENT)
    set(_links_client_render   grim_render tp_stb)  # stb_dxt.h is the reference encoder of texture_codec_test
    set(_links_client_audio    grim_audio)
    set(_links_client_platform grim_platform)
    set(_links_client_game     game_client)
    foreach(_mod render audio platform game)
        file(GLOB _srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/client/${_mod}/*.cpp")
        grim_add_test_exe(grim_client_tests_${_mod} client_${_mod} "${CMAKE_CURRENT_SOURCE_DIR}/client/main.cpp" ${_srcs})
        target_link_libraries(grim_client_tests_${_mod} PRIVATE ${_links_client_${_mod}})
    endforeach()
endif()

# --- fuzz targets: corpus/regression replay in every build
add_subdirectory(fuzz)
