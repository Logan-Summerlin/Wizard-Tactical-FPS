# Header-only. The implementation is compiled by third_party/sokol/grim_sokol_impl.c
# with the backend and validation defines of the build (ADR-0004).
set(VCPKG_BUILD_TYPE release)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO floooh/sokol
    REF 6658226af31cb10cc5857b188a10925a30409350
    SHA512 f16464034a27bfe961380f824e25f3566324f2c0ffd5004a33a810ea6c9661ab4b5c61ef6c3b5457efc9113e880feccaa07a025c03f6074ef54d6c402ff40306
    HEAD_REF master
)

file(GLOB SOKOL_HEADERS "${SOURCE_PATH}/*.h")
file(INSTALL ${SOKOL_HEADERS} DESTINATION "${CURRENT_PACKAGES_DIR}/include")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
