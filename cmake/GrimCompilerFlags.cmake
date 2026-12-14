# Compiler policy for Grimoire / SPELLSTRIKE (see docs/adr/ADR-0001 and ADR-0012).
#
#   grim_apply_flags(<target> RUNTIME|TOOL|TEST)
#
#   RUNTIME: engine/ and game/ code and the shipping executables.
#            C++20, no exceptions, no RTTI, warnings as errors, no fast-math,
#            no FP contraction (prediction consistency, ADR-0006).
#   TOOL:    content tools. Same warnings, exceptions and STL allowed.
#   TEST:    tests. Same warnings, exceptions allowed (doctest).

function(grim_apply_flags target kind)
    target_compile_features(${target} PUBLIC cxx_std_20)

    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /fp:precise /MP
            # Parity with the GCC/Clang warning set (-Wall -Wextra without -Wconversion):
            /wd4100   # unreferenced formal parameter
            /wd4201   # nameless struct/union
            /wd4324   # structure padded due to alignment specifier
            /wd4127   # conditional expression is constant
            /wd4244   # narrowing conversion (no -Wconversion on GCC/Clang either)
            /wd4267   # size_t narrowing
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
            -Wno-unused-parameter
            -Wno-missing-field-initializers
            -ffp-contract=off
            -fno-math-errno
        )
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wno-unused-private-field -Wno-c99-designator)
        endif()
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target} PRIVATE -Wno-stringop-overflow -Wno-class-memaccess)
        endif()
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
                target_link_options(${target} PRIVATE -fno-sanitize=vptr)
            endif()
        endif()
    endif()

    if(GRIM_TRACY)
        target_compile_definitions(${target} PRIVATE GRIM_TRACY=1)
    endif()
endfunction()

# Third-party code: compile quietly, never with -Werror.
function(grim_third_party_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W0 /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(${target} PRIVATE -w)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
            target_compile_options(${target} PRIVATE -march=x86-64-v2)
        endif()
        if(GRIM_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE} -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=${GRIM_SANITIZE})
        endif()
    endif()
endfunction()
