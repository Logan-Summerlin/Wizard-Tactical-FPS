# Compiler policy for Grimoire / SPELLSTRIKE (see docs/adr/ADR-0001 and ADR-0012).
#
#   grim_apply_flags(<target> RUNTIME|TOOL|TEST)
#
#   RUNTIME: engine/ and game/ code and the shipping executables.
#            C++20, no exceptions, no RTTI, warnings as errors, no fast-math,
#            no FP contraction (prediction consistency, ADR-0006).
#   TOOL:    content tools. Same warnings, exceptions and STL allowed.
#   TEST:    tests. Same warnings, exceptions allowed (doctest).
#
#   grim_fuzz_link(<target>)   GRIM_FUZZ builds only: links an executable
#            (whose sources define LLVMFuzzerTestOneInput, not main) with
#            libFuzzer (-fsanitize=fuzzer).
#
# Instrumented build modes (options in the root CMakeLists.txt, presets in
# CMakePresets.json):
#   GRIM_SANITIZE=<list>  -fsanitize=<list> on first- and third-party code
#                         (linux-asan: address,undefined; linux-tsan: thread).
#                         Third-party libraries built by vcpkg get the same
#                         instrumentation from their triplet
#                         (cmake/GrimVcpkg.cmake, third_party/vcpkg/triplets);
#                         grim_third_party_flags() below covers the header-only
#                         libraries compiled in third_party/.
#   GRIM_COVERAGE         Clang only. -fprofile-instr-generate
#                         -fcoverage-mapping on first-party code (third-party
#                         is not instrumented). Raw profiles go to
#                         <build>/profraw/%m.profraw (one merged file per
#                         binary) unless LLVM_PROFILE_FILE is set.
#   GRIM_FUZZ             Clang only. First- and third-party code with
#                         -fsanitize=fuzzer-no-link,address,undefined and
#                         -fno-sanitize-recover=undefined; defines
#                         GRIM_FUZZING_BUILD=1 on first-party targets.
#   GRIM_FRAME_POINTERS   -fno-omit-frame-pointer everywhere (linux-profile:
#                         Tracy call stacks, perf --call-graph fp).
#   GRIM_GFX_VALIDATION   defines GRIM_GFX_VALIDATION=1 (default of the
#                         -gfxdebug switch) and SOKOL_DEBUG for tp_sokol.
#
# Strict warnings (GCC/Clang; QA principles section 4, measured per flag in
# the QA-1 report of agent b1-static):
#   GRIM_STRICT_WARNINGS         ON: first-party targets get GRIM_STRICT_FLAGS_*
#                                on top of -Wall -Wextra (errors with GRIM_WERROR).
#   GRIM_STRICT_WARNINGS_EXEMPT  targets that keep the base set only. Empty since
#                                QA-2 (game code and its tests were brought under
#                                the strict set); kept as an escape hatch for a
#                                newly vendored-in or generated target, which must
#                                carry a written reason (tools/ci/check_suppressions.py).

option(GRIM_STRICT_WARNINGS "Strict warning set (-Wshadow -Wconversion -Wsign-conversion ...) on first-party targets" ON)
set(GRIM_STRICT_WARNINGS_EXEMPT "" CACHE STRING "Targets without the strict warning set (';'-separated)")
# Build directories configured before QA-2 cached the old game-code exemption
# list in this variable; drop exactly those values so they pick up the strict set.
if(GRIM_STRICT_WARNINGS_EXEMPT MATCHES "^game_shared;game_server;game_client_net;game_client;spellstrike_ds;spike_netsim;grim_tests_game")
    set(GRIM_STRICT_WARNINGS_EXEMPT "" CACHE STRING "Targets without the strict warning set (';'-separated)" FORCE)
endif()

# Flags with zero or few (fixed) findings in non-game code, or bug-prone ones.
# Rejected flags and their numbers: see the b1-static report (-Wdouble-promotion,
# -Wcast-align=strict, -Wcomma, -Wuseless-cast, -Wfloat-equal, -Wold-style-cast, ...).
set(GRIM_STRICT_FLAGS_COMMON
    -Wshadow                      # GCC: also members and globals; Clang: see -Wshadow-all below
    -Wconversion                  # implicit narrowing, int <-> float (GCC: -Wfloat-conversion included)
    -Wsign-conversion             # implicit signedness changes (indices, sizes)
    -Wformat=2                    # -Wformat-nonliteral/-security: printf wrappers need GRIM_PRINTF_FMT
    -Wimplicit-fallthrough        # [[fallthrough]] required (GCC has it in -Wextra already)
    -Wnon-virtual-dtor
    -Woverloaded-virtual
    -Wcast-qual
    -Wundef
    -Wextra-semi
    -Wsuggest-override
    -Wunused-parameter            # re-enabled: unused parameters are unnamed or commented out
    -Wmissing-field-initializers)  # re-enabled: designated initialisers do not trigger it (GCC 13, Clang 18)
set(GRIM_STRICT_FLAGS_GNU
    -Wmissing-declarations        # non-static function without a prior declaration (ODR risk)
    -Wduplicated-cond
    -Wduplicated-branches
    -Wlogical-op
    -Wredundant-decls
    -Wclass-memaccess)            # re-enabled (memset/memcpy on non-trivial types)
set(GRIM_STRICT_FLAGS_CLANG
    -Wshadow-all                  # + shadowed fields, uncaptured locals
    -Wmissing-prototypes          # Clang's -Wmissing-declarations equivalent for C++
    -Wmissing-variable-declarations
    -Wcast-align
    -Wunreachable-code
    -Wrange-loop-analysis
    -Wnull-dereference            # Clang only: GCC 13's (-O2) reports libstdc++ internals (streambuf, basic_string) after inlining
    -Wunused-private-field)       # re-enabled

function(_grim_strict_warnings target)
    if(NOT GRIM_STRICT_WARNINGS OR MSVC OR target IN_LIST GRIM_STRICT_WARNINGS_EXEMPT)
        return()
    endif()
    target_compile_options(${target} PRIVATE ${GRIM_STRICT_FLAGS_COMMON})
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${target} PRIVATE ${GRIM_STRICT_FLAGS_GNU})
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target} PRIVATE ${GRIM_STRICT_FLAGS_CLANG})
    endif()
endfunction()

if(GRIM_COVERAGE OR GRIM_FUZZ)
    if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR
            "GRIM_COVERAGE / GRIM_FUZZ need Clang (source-based coverage, libFuzzer); the compilers are "
            "C='${CMAKE_C_COMPILER_ID}' CXX='${CMAKE_CXX_COMPILER_ID}'. Use the linux-coverage / linux-fuzz presets "
            "or -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18.")
    endif()
endif()
if(GRIM_FUZZ AND GRIM_SANITIZE)
    message(FATAL_ERROR "GRIM_FUZZ already enables address,undefined; leave GRIM_SANITIZE empty (it is '${GRIM_SANITIZE}').")
endif()

# Compile flags shared by first- and third-party code in GRIM_FUZZ builds.
# vptr: runtime code has no RTTI (see GRIM_SANITIZE below).
set(GRIM_FUZZ_COMPILE_FLAGS
    -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -fno-sanitize=vptr
    -fno-omit-frame-pointer)
# Same at link time: vptr needs RTTI, which runtime code does not have.
set(GRIM_FUZZ_LINK_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=vptr)
set(GRIM_COVERAGE_PROFILE_FILE "${CMAKE_BINARY_DIR}/profraw/%m.profraw")

# Instrumentation and frame-pointer flags common to first- and third-party targets.
function(_grim_instrument_common target)
    if(MSVC)
        return()
    endif()
    if(GRIM_FUZZ)
        target_compile_options(${target} PRIVATE ${GRIM_FUZZ_COMPILE_FLAGS})
        # PUBLIC: every executable linking an instrumented library needs the runtimes.
        target_link_options(${target} PUBLIC ${GRIM_FUZZ_LINK_FLAGS})
    endif()
    if(GRIM_FRAME_POINTERS)
        target_compile_options(${target} PRIVATE -fno-omit-frame-pointer)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
            target_compile_options(${target} PRIVATE -mno-omit-leaf-frame-pointer)
        endif()
    endif()
endfunction()

function(grim_fuzz_link target)
    if(NOT GRIM_FUZZ)
        message(FATAL_ERROR "grim_fuzz_link(${target}): only valid with GRIM_FUZZ=ON (linux-fuzz preset)")
    endif()
    target_link_options(${target} PRIVATE -fsanitize=fuzzer)
endfunction()

function(grim_apply_flags target kind)
    target_compile_features(${target} PUBLIC cxx_std_20)

    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /fp:precise /MP
            # Parity with the GCC/Clang strict set (QA-2): C4100 (= -Wunused-parameter),
            # C4244 (= -Wconversion / -Wfloat-conversion) and C4267 (size_t narrowing, Clang's
            # -Wshorten-64-to-32) are on. The disabled ones below have no GCC/Clang counterpart
            # in the strict set or are about language extensions we use on purpose.
            /wd4201   # nameless struct/union
            /wd4324   # structure padded due to alignment specifier
            /wd4127   # conditional expression is constant
            /wd4505   # unreferenced local function removed
            /wd4996   # deprecated CRT functions
        )
        target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
        if(GRIM_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
        if(kind STREQUAL "RUNTIME")
            target_compile_options(${target} PRIVATE /GR- /EHs-c-)
            target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
        else()
            target_compile_options(${target} PRIVATE /EHsc)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra
            -ffp-contract=off
            -fno-math-errno
        )
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            # reason: -Wstringop-overflow gives optimiser-dependent false positives on fixed-size buffer
            # copies (0 findings at -O3 today, b1-static).
            target_compile_options(${target} PRIVATE -Wno-stringop-overflow)
        endif()
        _grim_strict_warnings(${target})  # after the -Wno-* above, so re-enabled flags win
        if(GRIM_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
        if(kind STREQUAL "RUNTIME")
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
        endif()
        # Instruction-set baseline: x86-64-v2 (SSE4.2, no AVX). See PROJECT_PLAN §3.1.
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
            target_compile_options(${target} PRIVATE -march=x86-64-v2)
        endif()
        if(GRIM_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE} -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE})
            if(GRIM_SANITIZE MATCHES "undefined")
                # Runtime code has no RTTI, so UBSan's vptr check would report false positives.
                target_compile_options(${target} PRIVATE -fno-sanitize=vptr)
                target_link_options(${target} PRIVATE -fno-sanitize=vptr)  # same reason, at link time
            endif()
        endif()
        if(GRIM_COVERAGE)
            target_compile_options(${target} PRIVATE
                -fprofile-instr-generate=${GRIM_COVERAGE_PROFILE_FILE} -fcoverage-mapping)
            # PUBLIC: executables linking an instrumented library get the profile runtime.
            target_link_options(${target} PUBLIC -fprofile-instr-generate)
        endif()
        if(GRIM_FUZZ)
            target_compile_definitions(${target} PRIVATE GRIM_FUZZING_BUILD=1)
        endif()
    endif()
    _grim_instrument_common(${target})

    if(GRIM_TRACY)
        target_compile_definitions(${target} PRIVATE GRIM_TRACY=1)
    endif()
    if(GRIM_GFX_VALIDATION)
        target_compile_definitions(${target} PRIVATE GRIM_GFX_VALIDATION=1)
    elseif(CMAKE_CONFIGURATION_TYPES)
        target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:GRIM_GFX_VALIDATION=1>)
    endif()
endfunction()

# MSVC: CMake puts /EHsc in CMAKE_CXX_FLAGS, which clashes with RUNTIME's /EHs-c-
# (D9025 "overriding '/EHs' with '/EHs-'" on every file, a warning /WX does not
# catch). Every target states its exception model instead: RUNTIME /EHs-c-,
# TOOL and TEST /EHsc (grim_apply_flags), third-party C++ /EHsc (below).
if(MSVC)
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

# Third-party code compiled in this build (the grim_*_impl.c units of the
# header-only libraries in third_party/): compile quietly, never with -Werror.
# Libraries built by vcpkg get their flags from the triplet instead.
function(grim_third_party_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W0 /utf-8)  # vendored code: not ours to fix (ADR-0012)
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(${target} PRIVATE -w)  # vendored code: not ours to fix (ADR-0012)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
            target_compile_options(${target} PRIVATE -march=x86-64-v2)
        endif()
        if(GRIM_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE} -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE})
        endif()
        # GRIM_COVERAGE deliberately leaves third-party code uninstrumented.
    endif()
    _grim_instrument_common(${target})
endfunction()
