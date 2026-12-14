# Content tools (PROJECT_PLAN §16). Tools may use the STL and exceptions.
macro(grim_tool name)
    file(GLOB _tool_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${name}/*.cpp")
    if(_tool_srcs)
        grim_add_executable(${name} KIND TOOL DIR "${CMAKE_CURRENT_SOURCE_DIR}/${name}" DEPS ${ARGN})
    endif()
endmacro()

grim_tool(pakc   grim_core grim_fs tp_lz4 tp_xxhash)
grim_tool(texc   grim_core grim_fs tp_stb tp_rgbcx)
grim_tool(modelc grim_core grim_fs grim_anim tp_cgltf tp_meshoptimizer tp_stb)
grim_tool(grimc  grim_core grim_fs grim_bsp grim_collision tp_stb tp_xxhash)
