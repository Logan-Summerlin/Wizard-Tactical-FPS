# vcpkg triplet for Grimoire / SPELLSTRIKE (ADR-0015). GRIM_SANITIZE=address,undefined (linux-asan, GCC): third-party code instrumented like first-party code, with GCC so that one sanitizer runtime is linked.
# Chosen by cmake/GrimVcpkg.cmake from the build options; self-contained on
# purpose: vcpkg's binary-cache key hashes this file, not files it includes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

set(VCPKG_C_FLAGS "-march=x86-64-v2 -fsanitize=address,undefined -fno-omit-frame-pointer")
set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
set(VCPKG_LINKER_FLAGS "-fsanitize=address,undefined")
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++)
