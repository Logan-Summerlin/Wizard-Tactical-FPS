// Sky surfaces (engine/render/sky.cpp, PROJECT_PLAN 6.8): the BSP's sky faces
// are drawn at the far plane (z = w) with a cube map looked up by view
// direction, so they fill only what the world left uncovered and never
// occlude geometry.
//
// Face convention (tools/content_gen/README.md, "Sky cubemap"): for a world
// direction d the README picks the face whose forward axis F has the
// largest dot(d, F) and
//     u = 0.5 + 0.5 * dot(d, R) / dot(d, F)
//     v = 0.5 - 0.5 * dot(d, T) / dot(d, F)
// engine/render/sky.cpp follows the README's GL / D3D11 recipe: API faces
// +X -X +Y -Y +Z -Z hold ft, bk, up rotated 90 degrees clockwise, dn rotated
// 90 degrees clockwise, lf, rt, and the lookup vector is g = (d.x, d.z, d.y).
// Then the hardware's face selection (OpenGL 4.6 table 8.19; D3D11 is the
// same for top-row-first uploads) reads exactly the README texel, and
// seamless cube filtering blends across face edges with the right
// neighbours. The mip level is computed explicitly (see main()). The CPU mirror is engine/render/sky_math.h (unit-tested).
@include _common.glsl

@vs sky_vs
layout(binding=0) uniform sky_vs_params {
    mat4 view_proj;
    vec4 eye;            // xyz camera position
    vec4 box;            // position = position * box.w + box.xyz (r_skytest cube around the eye; 0 0 0 1 otherwise)
};

in vec3 position;
out vec3 dir;

void main() {
    vec3 p = position * box.w + box.xyz;
    vec4 clip = view_proj * vec4(p, 1.0);
    // Far plane in both depth conventions (z / w = 1 - 1e-6).
    clip.z = clip.w * 0.999999;
    gl_Position = clip;
    dir = p - eye.xyz;
}
@end

@fs sky_fs
@include_block gamma

layout(binding=1) uniform sky_fs_params {
    vec4 params;         // x inv_gamma, y brightness, z face size in texels
};

layout(binding=0) uniform textureCube sky_cube;
layout(binding=0) uniform sampler sky_smp;

in vec3 dir;
out vec4 frag_color;

void main() {
    // Explicit LOD from the angular size of the pixel: implicit derivatives
    // of the lookup are taken per face, so a 2x2 quad straddling a face edge
    // would pick a far too coarse mip (a visible line along every edge on
    // some rasterisers). The normalised direction varies smoothly across
    // edges. A texel spans about 2 / size radians.
    vec3 nd = normalize(dir);
    float px = max(length(dFdx(nd)), length(dFdy(nd)));
    float lod = log2(max(px * params.z * 0.5, 1e-6));
    vec3 c = textureLod(samplerCube(sky_cube, sky_smp), vec3(dir.x, dir.z, dir.y), max(lod, 0.0)).rgb * params.y;
    frag_color = vec4(grim_apply_gamma(c, params.x), 1.0);
}
@end

@program sky sky_vs sky_fs
