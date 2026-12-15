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
#   GRIM_STRICT_WARNINGS_EXEMPT  targets that keep the base set only. Default:
#                                game code and its tests (being written while
#                                QA-1 ran, including tests/unit/pmove and
#                                tests/unit/replay; QA-2 fixes it and empties
#                                the list).
# Targets that include game/ headers but are not exempt (spellstrike, movelab)
# see strict warnings in those headers too.

option(GRIM_STRICT_WARNINGS "Strict warning set (-Wshadow -Wconversion -Wsign-conversion ...) on first-party targets" ON)
set(_grim_strict_exempt_default
    "game_shared;game_server;game_client_net;game_client;spellstrike_ds;spike_netsim;grim_tests_game;grim_tests_spells;grim_tests_netproto;grim_tests_netsim;grim_tests_replay;grim_tests_pmove;grim_tests")
set(GRIM_STRICT_WARNINGS_EXEMPT "${_grim_strict_exempt_default}"
    CACHE STRING "Targets without the strict warning set (';'-separated)")
# Build directories configured during QA-1 cached an earlier default without
# grim_tests_pmove; bring exactly that value up to date (QA-2: delete this).
if(GRIM_STRICT_WARNINGS_EXEMPT STREQUAL
   "game_shared;game_server;game_client_net;game_client;spellstrike_ds;spike_netsim;grim_tests_game;grim_tests_spells;grim_tests_netproto;grim_tests_netsim;grim_tests_replay;grim_tests")
    set(GRIM_STRICT_WARNINGS_EXEMPT "${_grim_strict_exempt_default}" CACHE STRING
        "Targets without the strict warning set (';'-separated)" FORCE)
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
            # Parity with the GCC/Clang base set (-Wall -Wextra). The strict GCC/Clang set
            # (-Wconversion, -Wsign-conversion, -Wunused-parameter) has no MSVC counterpart yet:
            # C4244/C4267/C4100 also fire where GCC/Clang prove a value fits (u16 + u16 -> u16),
            # so enabling them needs a Windows build first (QA-2; mapping in the b1-static report).
            /wd4100   # unreferenced formal parameter (= -Wunused-parameter)
            /wd4201   # nameless struct/union
            /wd4324   # structure padded due to alignment specifier
            /wd4127   # conditional expression is constant
            /wd4244   # narrowing conversion (= -Wconversion / -Wfloat-conversion), see above
            /wd4267   # size_t narrowing (= -Wshorten-64-to-32, part of Clang's -Wconversion), see above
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
            # Base set only: both are re-enabled by GRIM_STRICT_FLAGS_COMMON for every target that is
            # not in GRIM_STRICT_WARNINGS_EXEMPT (game code, being written during QA-1; QA-2 drops these).
            -Wno-unused-parameter            # reason: game code has 1 finding (GCC 13 and Clang 18)
            -Wno-missing-field-initializers  # reason: transitional for exempt game targets (0 findings today)
            -ffp-contract=off
            -fno-math-errno
        )
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            # reason: re-enabled by GRIM_STRICT_FLAGS_CLANG; off only for the exempt game targets until QA-2.
            # (-Wno-c99-designator was removed: 0 findings in all 376 TUs with Clang 18, and C99-only
            # designators are errors on MSVC, so the warning protects the Windows build.)
            target_compile_options(${target} PRIVATE -Wno-unused-private-field)
        endif()
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            # reason: -Wstringop-overflow gives optimiser-dependent false positives on fixed-size buffer
            # copies (0 findings at -O3 today, b1-static); -Wclass-memaccess is re-enabled by
            # GRIM_STRICT_FLAGS_GNU and stays off for the exempt game targets until QA-2.
            target_compile_options(${target} PRIVATE -Wno-stringop-overflow -Wno-class-memaccess)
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

# Third-party code: compile quietly, never with -Werror.
function(grim_third_party_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W0 /utf-8)  # vendored code: not ours to fix (ADR-0012)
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
