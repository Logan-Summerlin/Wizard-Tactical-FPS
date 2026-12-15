# vcpkg triplet for Grimoire / SPELLSTRIKE (ADR-0015). GRIM_FRAME_POINTERS (linux-profile): frame pointers in third-party code too, for Tracy call stacks and perf --call-graph fp.
# Chosen by cmake/GrimVcpkg.cmake from the build options; self-contained on
# purpose: vcpkg's binary-cache key hashes this file, not files it includes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

set(VCPKG_C_FLAGS "-march=x86-64-v2 -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer")
set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
