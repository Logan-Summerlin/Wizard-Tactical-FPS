# vcpkg triplet for Grimoire / SPELLSTRIKE (ADR-0015). Default Linux build: static libraries with the x86-64-v2 instruction-set baseline of first-party code (PROJECT_PLAN §3.1), host compiler (cc / c++).
# Chosen by cmake/GrimVcpkg.cmake from the build options; self-contained on
# purpose: vcpkg's binary-cache key hashes this file, not files it includes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

set(VCPKG_C_FLAGS "-march=x86-64-v2")
set(VCPKG_CXX_FLAGS "-march=x86-64-v2")
