// Planar projected shadows (engine/render/shadow.cpp, PROJECT_PLAN 6.6,
// Medium and High presets): the skinned model is flattened onto the ground
// plane under it along the light direction and drawn as a flat translucent
// dark colour. The pipeline's stencil test (ref 0, EQUAL, INCR on pass)
// lets each pixel be darkened once, so overlapping triangles of the
// flattened mesh (and of several shadows) never double-blend.
//
// Vertex data: the raw .gmdl vertex (see model.glsl); only position and the
// skin attribute are read.
//
//   p_world  = world * skin * p
//   h        = dot(plane.xyz, p_world) - plane.w        (height above the plane)
//   p_shadow = p_world - L * h / dot(plane.xyz, L) + plane.xyz * lift
// with L the unit direction toward the light (dot(plane.xyz, L) > 0, the CPU
// clamps it). Vertices below the plane are pushed onto it.
@vs shadow_vs
layout(binding=0) uniform shadow_vs_params {
    mat4 view_proj;
    vec4 world[3];      // object -> world rows
    vec4 pos_scale;
    vec4 pos_offset;
    vec4 plane;         // xyz unit normal, w distance (ground plane)
    vec4 light_dir;     // xyz unit vector toward the light, w = lift along the normal
};
layout(binding=1) uniform shadow_vs_bones {
    vec4 bones[144];
};

in vec4 position;
in vec4 skin;

void main() {
    vec3 p = position.xyz * pos_scale.xyz + pos_offset.xyz;
    int b0 = int(skin.x * 255.0 + 0.5) * 3;
    int b1 = int(skin.y * 255.0 + 0.5) * 3;
    vec4 r0 = bones[b0] * skin.z + bones[b1] * skin.w;
    vec4 r1 = bones[b0 + 1] * skin.z + bones[b1 + 1] * skin.w;
    vec4 r2 = bones[b0 + 2] * skin.z + bones[b1 + 2] * skin.w;
    vec4 hp = vec4(p, 1.0);
    vec4 sp = vec4(dot(r0, hp), dot(r1, hp), dot(r2, hp), 1.0);
    vec3 wp = vec3(dot(world[0], sp), dot(world[1], sp), dot(world[2], sp));
    float h = max(dot(plane.xyz, wp) - plane.w, 0.0);
    vec3 fp = wp - light_dir.xyz * (h / max(dot(plane.xyz, light_dir.xyz), 0.1)) + plane.xyz * light_dir.w;
    gl_Position = view_proj * vec4(fp, 1.0);
}
@end

@fs shadow_fs
layout(binding=2) uniform shadow_fs_params {
    vec4 color;         // premultiplied shadow colour (0, 0, 0, alpha)
};
out vec4 frag_color;

void main() {
    frag_color = color;
}
@end

@program shadow shadow_vs shadow_fs
