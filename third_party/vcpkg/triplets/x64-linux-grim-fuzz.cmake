# vcpkg triplet for Grimoire / SPELLSTRIKE (ADR-0015). GRIM_FUZZ (linux-fuzz): libFuzzer coverage + ASan + UBSan on third-party code too (GRIM_FUZZ_COMPILE_FLAGS in cmake/GrimCompilerFlags.cmake), Clang 18.
# Chosen by cmake/GrimVcpkg.cmake from the build options; self-contained on
# purpose: vcpkg's binary-cache key hashes this file, not files it includes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

# Same set as GRIM_FUZZ_COMPILE_FLAGS. reason for -fno-sanitize=vptr: first-party runtime code has no
# RTTI, and the vptr check of an instrumented library would need it at link time (GrimCompilerFlags.cmake).
set(VCPKG_C_FLAGS "-march=x86-64-v2 -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -fno-sanitize=vptr -fno-omit-frame-pointer")
if(PORT STREQUAL "enet")
    # Suppression (reason): ENet 1.3.18 has two UB idioms that UBSan reports and
    # that abort under -fno-sanitize-recover, where tools/ci/ubsan.supp cannot
    # apply: a hand-rolled offsetof, &((ENetProtocolHeader *) 0)->sentTime in
    # protocol.c ("member access within null pointer" from the null check, and at
    # -O1+ also from object-size), and 1 << 31 on int in the window bitmasks
    # (shift-base; see ubsan.supp). Both are constant-folded / well defined in
    # practice on every target compiler, and upstream code is not patched
    # (VERSIONS.md). Only these checks are off, only for ENet; ASan still traps
    # null dereferences and out-of-bounds accesses there.
    string(APPEND VCPKG_C_FLAGS " -fno-sanitize=null,object-size,shift-base")
endif()
set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
set(VCPKG_LINKER_FLAGS "-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=vptr")  # = GRIM_FUZZ_LINK_FLAGS (vptr: no RTTI)
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18)
