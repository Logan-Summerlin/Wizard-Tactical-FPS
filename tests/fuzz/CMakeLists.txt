# Fuzz targets (QA principles section 5; usage in tests/fuzz/README.md).
#
#   tests/fuzz/<name>_fuzz.cpp      -> executable grim_fuzz_<name>
#   tests/fuzz/corpus/<name>/       seed + minimised corpus (committed)
#   tests/fuzz/regressions/<name>/  every crasher ever found, minimised (committed)
#   tests/fuzz/dict/<name>.dict     libFuzzer dictionary (optional)
#
# Every build configuration builds the targets and registers a ctest
# "fuzz_replay_<name>" that runs the corpus and the regressions once:
#   * GRIM_FUZZ=OFF (GCC, MSVC, plain Clang, ASan/UBSan, TSan, coverage):
#     linked with fuzz_main.cpp, a portable replay driver;
#   * GRIM_FUZZ=ON (linux-fuzz preset): linked with libFuzzer via
#     grim_fuzz_link(); ctest passes -runs=0 so libFuzzer only replays.
# Fuzzing itself: tools/ci/fuzz.py --build <linux-fuzz build>.
#
# Targets on client modules (render, audio) exist only with GRIM_BUILD_CLIENT,
# tool targets only with GRIM_BUILD_TOOLS. A target lists exactly the modules
# it needs (DEPS), like the per-module unit tests.

set(GRIM_FUZZ_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

function(grim_add_fuzz_target name)
    cmake_parse_arguments(F "" "" "DEPS" ${ARGN})
    set(_exe grim_fuzz_${name})
    set(_srcs "${GRIM_FUZZ_DIR}/${name}_fuzz.cpp")
    if(NOT GRIM_FUZZ)
        list(APPEND _srcs "${GRIM_FUZZ_DIR}/fuzz_main.cpp")
    endif()
    add_executable(${_exe} ${_srcs})
    target_include_directories(${_exe} PRIVATE "${GRIM_ROOT_DIR}")
    target_link_libraries(${_exe} PRIVATE ${F_DEPS})
    grim_apply_flags(${_exe} TEST)
    if(GRIM_FUZZ)
        grim_fuzz_link(${_exe})
        # A failing replay writes its input to ./crash-* by default; the test runs
        # in tests/fuzz, so send artifacts to the build tree instead.
        set(_replay_args -runs=0 "-artifact_prefix=${CMAKE_CURRENT_BINARY_DIR}/replay_${name}_")
    else()
        set(_replay_args "")
    endif()
    add_test(NAME fuzz_replay_${name}
             COMMAND ${_exe} ${_replay_args} "corpus/${name}" "regressions/${name}")
    # UBSan reports must fail the replay in every sanitizer build: GCC's linux-asan
    # compiles in recover mode (report and continue), so halt explicitly.
    set_tests_properties(fuzz_replay_${name} PROPERTIES WORKING_DIRECTORY "${GRIM_FUZZ_DIR}" LABELS fuzz
        ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:suppressions=${GRIM_ROOT_DIR}/tools/ci/ubsan.supp")
endfunction()

# engine/core
grim_add_fuzz_target(gdf         DEPS grim_core)
grim_add_fuzz_target(cmd         DEPS grim_core)
grim_add_fuzz_target(console     DEPS grim_core)
grim_add_fuzz_target(cmdline     DEPS grim_core)
grim_add_fuzz_target(cvar        DEPS grim_core)
grim_add_fuzz_target(bitstream   DEPS grim_core)
grim_add_fuzz_target(string_util DEPS grim_core)
grim_add_fuzz_target(project     DEPS grim_core)
# engine/fs, bsp, collision, anim, net
grim_add_fuzz_target(gpk         DEPS grim_fs grim_core)
grim_add_fuzz_target(gbsp        DEPS grim_collision grim_bsp grim_core)
grim_add_fuzz_target(entities    DEPS grim_bsp grim_core)
grim_add_fuzz_target(entity_schema DEPS grim_bsp grim_core)
grim_add_fuzz_target(gmdl        DEPS grim_anim grim_fs grim_core)
grim_add_fuzz_target(net         DEPS grim_net grim_core)
grim_add_fuzz_target(navmesh     DEPS grim_nav grim_core)
# game/shared (game protocol, snapshots, user commands, demos; in server-only builds too)
grim_add_fuzz_target(netproto    DEPS game_shared grim_core)
grim_add_fuzz_target(snapshot    DEPS game_shared grim_core)
grim_add_fuzz_target(usercmd     DEPS game_shared grim_core)
grim_add_fuzz_target(demo        DEPS game_shared grim_core)
grim_add_fuzz_target(itemdefs    DEPS game_shared grim_core)
grim_add_fuzz_target(archetypedefs DEPS game_shared grim_core)
grim_add_fuzz_target(sunder_hud  DEPS game_shared grim_core)

if(GRIM_BUILD_CLIENT)
    grim_add_fuzz_target(gtex    DEPS grim_render)
    grim_add_fuzz_target(image   DEPS grim_render)
    grim_add_fuzz_target(sound   DEPS grim_audio)
endif()

if(GRIM_BUILD_TOOLS)
    grim_add_fuzz_target(grimc_map  DEPS grimc_lib)
    grim_add_fuzz_target(grimc_bsp2 DEPS grimc_lib)
    grim_add_fuzz_target(modelc_gqc DEPS modelc_lib)
    grim_add_fuzz_target(texc_info  DEPS texc_lib grim_core)
endif()
