# Micro-benchmarks (QA principles section 10; usage in tests/bench/README.md).
#
#   tests/bench/bench.{h,cpp}, bench_alloc.cpp  harness (both executables)
#   tests/bench/common/*.cpp  -> grim_bench         non-client modules
#   tests/bench/client/*.cpp  -> grim_client_bench  render CPU-side + audio (GRIM_BUILD_CLIENT)
#
# ctest bench_smoke / bench_client_smoke run every benchmark once
# (--samples 1 --min-time 0.001) so they keep compiling and running in every
# build. Timings come from tools/ci/bench.py on an optimized build; CI runs
# are informational only (tests/bench/README.md).

set(GRIM_BENCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Build context recorded in the JSON report (bench.py refuses Debug,
# sanitizer, coverage and fuzz builds unless --force).
find_package(Git QUIET)
set(_grim_bench_sha "")
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
                    WORKING_DIRECTORY "${GRIM_ROOT_DIR}" OUTPUT_VARIABLE _grim_bench_sha
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(CMAKE_CONFIGURATION_TYPES)
    set(_grim_bench_flags "${CMAKE_CXX_FLAGS}")
else()
    string(TOUPPER "${CMAKE_BUILD_TYPE}" _grim_bench_cfg)
    string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_grim_bench_cfg}}" _grim_bench_flags)
endif()
if(GRIM_COVERAGE)
    set(_grim_bench_cov 1)
else()
    set(_grim_bench_cov 0)
endif()
if(GRIM_FUZZ)
    set(_grim_bench_fuzz 1)
else()
    set(_grim_bench_fuzz 0)
endif()

function(grim_add_bench_exe name)
    cmake_parse_arguments(B "" "DIR;TEST" "DEPS" ${ARGN})
    file(GLOB _srcs CONFIGURE_DEPENDS "${GRIM_BENCH_DIR}/${B_DIR}/*.cpp")
    add_executable(${name} "${GRIM_BENCH_DIR}/bench.cpp" "${GRIM_BENCH_DIR}/bench_alloc.cpp" ${_srcs})
    target_include_directories(${name} PRIVATE "${GRIM_ROOT_DIR}" "${GRIM_BENCH_DIR}")
    target_compile_definitions(${name} PRIVATE
        GRIM_SOURCE_DIR="${GRIM_ROOT_DIR}"
        GRIM_BENCH_EXE_NAME="${name}"
        GRIM_BENCH_BUILD_TYPE="$<CONFIG>"
        GRIM_BENCH_CXX_FLAGS="${_grim_bench_flags}"
        GRIM_BENCH_SANITIZE="${GRIM_SANITIZE}"
        GRIM_BENCH_COVERAGE=${_grim_bench_cov}
        GRIM_BENCH_FUZZ=${_grim_bench_fuzz}
        GRIM_BENCH_GIT_SHA="${_grim_bench_sha}")
    target_link_libraries(${name} PRIVATE ${B_DEPS})
    grim_apply_flags(${name} TEST)
    add_test(NAME ${B_TEST} COMMAND ${name} --samples 1 --min-time 0.001 --quiet)
    set_tests_properties(${B_TEST} PROPERTIES WORKING_DIRECTORY "${GRIM_ROOT_DIR}" LABELS bench)
endfunction()

# grim_bench: core, fs, bsp, collision, anim, game/shared pmove and the
# server's minion budget (game_server: a GameWorld tick with the minions at
# their cap, MVP M8). The animation benchmarks compile
# content/models/characters/blockout.gqc in process, so they need the model
# compiler library (GRIM_BUILD_TOOLS); without it they report "skipped".
set(_grim_bench_deps grim_core grim_fs grim_bsp grim_collision grim_anim game_shared game_server)
grim_add_bench_exe(grim_bench DIR common TEST bench_smoke DEPS ${_grim_bench_deps})
if(TARGET modelc_lib)
    target_link_libraries(grim_bench PRIVATE modelc_lib)
    target_compile_definitions(grim_bench PRIVATE GRIM_BENCH_HAS_MODELC=1)
endif()

if(GRIM_BUILD_CLIENT)
    grim_add_bench_exe(grim_client_bench DIR client TEST bench_client_smoke DEPS grim_render grim_audio grim_core)
endif()
