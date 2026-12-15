cmake_minimum_required(VERSION 3.24)
project(rgbcx LANGUAGES CXX)

set(src "${CMAKE_CURRENT_SOURCE_DIR}/..")
add_library(rgbcx STATIC "${src}/rgbcx.cpp")
target_include_directories(rgbcx PUBLIC "$<BUILD_INTERFACE:${src}>" "$<INSTALL_INTERFACE:include>")

install(TARGETS rgbcx EXPORT unofficial-rgbcx-targets ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(FILES "${src}/rgbcx.h" "${src}/rgbcx_table4.h" "${src}/rgbcx_table4_small.h" DESTINATION include)
install(EXPORT unofficial-rgbcx-targets NAMESPACE unofficial::rgbcx:: DESTINATION share/unofficial-rgbcx)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/unofficial-rgbcx-config.cmake"
     "include(\"\${CMAKE_CURRENT_LIST_DIR}/unofficial-rgbcx-targets.cmake\")\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/unofficial-rgbcx-config.cmake" DESTINATION share/unofficial-rgbcx)
