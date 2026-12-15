# Only rgbcx.cpp / rgbcx.h (and its tables) of bc7enc_rdo, built with the small
# CMakeLists.txt next to this file. CMake: find_package(unofficial-rgbcx CONFIG)
# -> unofficial::rgbcx::rgbcx.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO richgel999/bc7enc_rdo
    REF b9438627eef73a1157e84201b6fa6eb2ffd6d9f0
    SHA512 ddb91ebcc2899fc81efdb53883c117653ffb4055049e4e7c41ee2c41635f70c5aa95e5c36e2dede7d8a541f5d9cbb06dc83fa116a5f04b0cf14b3beebfcb3f70
    HEAD_REF master
)

file(COPY "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" DESTINATION "${SOURCE_PATH}/vcpkg-rgbcx")

vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}/vcpkg-rgbcx")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME unofficial-rgbcx)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
