// World-space debug lines (engine/render/debug_draw.cpp): position + colour,
// transformed by the frame's view-projection. Used for collision hulls,
// hitboxes, nav meshes, light radii and the bootstrap's reference grid.
@include _common.glsl

@vs debug_vs
layout(binding=0) uniform debug_vs_params {
    mat4 view_proj;
};

in vec3 position;
in vec4 color0;

out vec4 color;

void main() {
    gl_Position = view_proj * vec4(position, 1.0);
    color = color0;
}
@end

@fs debug_fs
@include_block gamma

layout(binding=1) uniform debug_fs_params {
    vec4 params;        // x = 1 / r_gamma
};

in vec4 color;
out vec4 frag_color;

void main() {
    frag_color = vec4(grim_apply_gamma(color.rgb, params.x), color.a);
}
@end

@program debug debug_vs debug_fs
