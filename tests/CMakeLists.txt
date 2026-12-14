# Unit, golden and simulation tests (doctest). Every *.cpp under tests/unit
# is compiled into grim_tests; register new tests by adding files there.
file(GLOB_RECURSE _test_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/unit/*.cpp")
if(_test_srcs)
    add_executable(grim_tests ${_test_srcs})
    target_include_directories(grim_tests PRIVATE "${GRIM_ROOT_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(grim_tests PRIVATE tp_doctest game_server game_shared grim_net grim_collision
                          grim_bsp grim_anim grim_fs grim_core tp_xxhash tp_lz4)
    target_compile_definitions(grim_tests PRIVATE
        GRIM_SOURCE_DIR="${GRIM_ROOT_DIR}"
        GRIM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    grim_apply_flags(grim_tests TEST)
    add_test(NAME unit COMMAND grim_tests --reporters=console --no-intro)
    set_tests_properties(unit PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}")
endif()

# Client-side tests that need no window (audio mixer, render CPU helpers).
file(GLOB_RECURSE _client_test_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/client/*.cpp")
if(_client_test_srcs AND GRIM_BUILD_CLIENT)
    add_executable(grim_client_tests ${_client_test_srcs})
    target_include_directories(grim_client_tests PRIVATE "${GRIM_ROOT_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(grim_client_tests PRIVATE tp_doctest game_client)
    target_compile_definitions(grim_client_tests PRIVATE
        GRIM_SOURCE_DIR="${GRIM_ROOT_DIR}"
        GRIM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    grim_apply_flags(grim_client_tests TEST)
    add_test(NAME client COMMAND grim_client_tests --reporters=console --no-intro)
    set_tests_properties(client PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}")
endif()
