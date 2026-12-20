# vcpkg triplet for Grimoire / SPELLSTRIKE (ADR-0015). GRIM_SANITIZE=address,undefined (linux-asan, GCC): third-party code instrumented like first-party code, with GCC so that one sanitizer runtime is linked.
# Chosen by cmake/GrimVcpkg.cmake from the build options; self-contained on
# purpose: vcpkg's binary-cache key hashes this file, not files it includes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

set(VCPKG_C_FLAGS "-march=x86-64-v2 -fsanitize=address,undefined -fno-omit-frame-pointer")
set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
if(PORT STREQUAL "protobuf")
    # Suppression (reason): GameNetworkingSockets compiles its generated protobuf
    # messages with -fno-rtti (its own src/CMakeLists.txt), so their vtables carry
    # no type information. protobuf's vptr checks (arenastring.cc, message_lite.cc)
    # then report every GNS message as "does not point to an object of type
    # 'MessageLite'" and abort under halt_on_error, although the objects are valid.
    # Only the vptr check is off, only for protobuf; the fuzz triplet turns it off
    # for every port for the same reason (code without RTTI).
    string(APPEND VCPKG_CXX_FLAGS " -fno-sanitize=vptr")
endif()
if(PORT STREQUAL "gamenetworkingsockets")
    # Suppression (reason): GameNetworkingSockets 1.6.1 reads and writes its wire
    # format through unaligned uint16 / uint32 / uint64 pointers
    # (steamnetworkingsockets_snp.cpp, steamnetworkingsockets_connections.cpp):
    # "load / store of misaligned address", which aborts under halt_on_error. x86-64
    # allows unaligned access, and upstream code is not patched (VERSIONS.md). Only
    # the alignment check is off, only for this port; ASan still checks every access.
    string(APPEND VCPKG_CXX_FLAGS " -fno-sanitize=alignment")
endif()
set(VCPKG_LINKER_FLAGS "-fsanitize=address,undefined")
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++)
