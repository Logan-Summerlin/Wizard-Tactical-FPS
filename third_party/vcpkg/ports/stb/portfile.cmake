# Header-only (plus stb_vorbis.c, which is included like a header). The
# implementations are compiled by third_party/stb/grim_stb_impl.c and
# third_party/miniaudio/grim_miniaudio_impl.c.
set(VCPKG_BUILD_TYPE release)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO nothings/stb
    REF 21866938dc8288aec83f31bb02e655a0d3847cd7
    SHA512 d195ba8ddb6cc4ee9b56339c56490c2d3a3975d2e09f325f838b333224030d1cf8a2b98285ecc97b14b5c4a3360c0627244e364463efd13286ef49b652cbf06e
    HEAD_REF master
)

file(GLOB STB_HEADERS "${SOURCE_PATH}/*.h" "${SOURCE_PATH}/stb_vorbis.c")
file(INSTALL ${STB_HEADERS} DESTINATION "${CURRENT_PACKAGES_DIR}/include")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
