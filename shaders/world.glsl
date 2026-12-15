// World surfaces (engine/render/world.cpp, PROJECT_PLAN 6.4): the BSP world
// and brush entities, lightmapped, with detail textures, per-batch dynamic
// lights and fog. Two programs share the vertex shader:
//
//   world        opaque surfaces (stage kRenderStageWorldOpaque and brush entities)
//   world_alpha  '{' alpha-tested surfaces: discard below alpha 0.5 (the
//                pipeline enables alpha-to-coverage when the swapchain has MSAA)
//
// Lighting units: 1.0 == a nominal luxel (gbsp::kLuxelOne == byte 128), which
// leaves the albedo unchanged. Lightmap pages are RGBA8 RGBM with range 4:
//   light = lm.rgb * lm.a * 4.0
// (see engine/render/lightmap_build.h and docs/design/render-world.md).
// Dynamic lights use the lights.h contract exactly:
//   light += color * max(0, 1 - d / radius)^2 * max(N.L, 0)
// Fog (linear distance fog, analytic fog planes and box fog volumes) is the
// same code as liquid.glsl's copy (keep the two in sync).
@include _common.glsl

@vs world_vs
layout(binding=0) uniform world_vs_params {
    mat4 view_proj;
    mat4 model;          // brush entity transform; identity for the world
    vec4 uv_offset;      // xy: texture UV scroll offset (materials with `scroll`)
};

in vec3 position;
in vec2 texcoord0;      // texture UV
in vec2 texcoord1;      // lightmap page UV
in vec3 normal;

out vec2 uv;
out vec2 lm_uv;
out vec3 world_pos;
out vec3 world_normal;

void main() {
    vec4 wp = model * vec4(position, 1.0);
    gl_Position = view_proj * wp;
    uv = texcoord0 + uv_offset.xy;
    lm_uv = texcoord1;
    world_pos = wp.xyz;
    world_normal = mat3(model) * normal;  // rotation only (no scale)
}
@end

@block world_fs_common
@include_block gamma

// Per-frame values (applied once per pipeline in a stage).
layout(binding=1) uniform world_fs_frame {
    vec4 shade;            // x inv_gamma, y lightmap weight, z constant light, w albedo->white (r_lightmap 1)
    vec4 eye;              // xyz camera position, w 1 = linear distance fog on
    vec4 fog_color;        // rgb linear fog colour, a maximum opacity
    vec4 fog_range;        // x start, y 1 / (end - start), z fog plane count, w fog volume count
    vec4 fog_plane[4];     // xy centre, z top height, w bottom height
    vec4 fog_plane_p[4];   // x density per unit, y radius (0 = whole map), z maximum opacity
    vec4 fog_plane_c[4];   // rgb colour
    vec4 fog_vol_min[4];   // xyz mins, w density per unit
    vec4 fog_vol_max[4];   // xyz maxs, w maximum opacity
    vec4 fog_vol_c[4];     // rgb colour
};

// Per-batch values (material, dynamic lights); re-applied only when changed.
layout(binding=2) uniform world_fs_batch {
    vec4 mat;              // x detail weight (0/1), y detail scale, z fullbright (0/1), w dynamic light count
    vec4 dl_pos[8];        // xyz position, w radius
    vec4 dl_color[8];      // rgb colour (1.0 adds the light of a nominal luxel)
};

layout(binding=0) uniform texture2D world_albedo;
layout(binding=1) uniform texture2D world_lightmap;
layout(binding=2) uniform texture2D world_detail;
layout(binding=0) uniform sampler world_smp;     // r_texture_filter / r_anisotropy, repeat
layout(binding=1) uniform sampler world_lm_smp;  // r_lightmap_filter, clamp

in vec2 uv;
in vec2 lm_uv;
in vec3 world_pos;
in vec3 world_normal;

// Length of the segment eye -> p inside the horizontal slab [bottom, top].
float slab_length(vec3 e, vec3 p, float bottom, float top) {
    float total = length(p - e);
    float dz = p.z - e.z;
    if (abs(dz) < 1e-4) {
        return (e.z >= bottom && e.z <= top) ? total : 0.0;
    }
    float t0 = (bottom - e.z) / dz;
    float t1 = (top - e.z) / dz;
    float tmin = clamp(min(t0, t1), 0.0, 1.0);
    float tmax = clamp(max(t0, t1), 0.0, 1.0);
    return max(tmax - tmin, 0.0) * total;
}

// Length of the segment eye -> p inside the box [bmin, bmax] (slab method).
float box_length(vec3 e, vec3 p, vec3 bmin, vec3 bmax) {
    vec3 d = p - e;
    vec3 safe = vec3(abs(d.x) < 1e-5 ? 1e-5 : d.x, abs(d.y) < 1e-5 ? 1e-5 : d.y, abs(d.z) < 1e-5 ? 1e-5 : d.z);
    vec3 inv = 1.0 / safe;
    vec3 ta = (bmin - e) * inv;
    vec3 tb = (bmax - e) * inv;
    vec3 tlo = min(ta, tb);
    vec3 thi = max(ta, tb);
    float t0 = clamp(max(max(tlo.x, tlo.y), tlo.z), 0.0, 1.0);
    float t1 = clamp(min(min(thi.x, thi.y), thi.z), 0.0, 1.0);
    return max(t1 - t0, 0.0) * length(d);
}

// Applies every fog of the frame to `c` seen at world position `p`.
vec3 apply_fog(vec3 c, vec3 p) {
    vec3 e = eye.xyz;
    if (eye.w > 0.5) {
        float f = clamp((length(p - e) - fog_range.x) * fog_range.y, 0.0, fog_color.a);
        c = mix(c, fog_color.rgb, f);
    }
    // Uniform branches: maps without fog planes / volumes skip the loops.
    if (fog_range.z > 0.5) {
        int planes = int(fog_range.z);
        for (int i = 0; i < 4; ++i) {
            if (i >= planes) break;
            float len = slab_length(e, p, fog_plane[i].w, fog_plane[i].z);
            float f = 1.0 - exp(-fog_plane_p[i].x * len);
            if (fog_plane_p[i].y > 0.0) {
                // Soft radial edge around the fog plane's centre (10% of the radius).
                float r = length(p.xy - fog_plane[i].xy);
                f *= 1.0 - smoothstep(fog_plane_p[i].y * 0.9, fog_plane_p[i].y, r);
            }
            c = mix(c, fog_plane_c[i].rgb, min(f, fog_plane_p[i].z));
        }
    }
    if (fog_range.w > 0.5) {
        int vols = int(fog_range.w);
        for (int i = 0; i < 4; ++i) {
            if (i >= vols) break;
            float len = box_length(e, p, fog_vol_min[i].xyz, fog_vol_max[i].xyz);
            float f = 1.0 - exp(-fog_vol_min[i].w * len);
            c = mix(c, fog_vol_c[i].rgb, min(f, fog_vol_max[i].w));
        }
    }
    return c;
}

// Lit colour of a surface texel (before fog and gamma).
vec3 world_shade(vec3 albedo_rgb) {
    vec3 albedo = mix(albedo_rgb, vec3(1.0), shade.w);
    vec4 lm = texture(sampler2D(world_lightmap, world_lm_smp), lm_uv);
    vec3 light = lm.rgb * (lm.a * 4.0) * shade.y + vec3(shade.z);
    // Uniform branches: batches without lights / detail skip the work.
    if (mat.w > 0.5) {
        vec3 n = normalize(world_normal);
        int count = int(mat.w);
        for (int i = 0; i < 8; ++i) {
            if (i >= count) break;
            vec3 l = dl_pos[i].xyz - world_pos;
            float d = length(l);
            float att = max(1.0 - d / dl_pos[i].w, 0.0);
            float ndl = max(dot(n, l / max(d, 1e-4)), 0.0);
            light += dl_color[i].rgb * (att * att * ndl);
        }
    }
    light = mix(light, vec3(1.0), mat.z);
    vec3 detail = vec3(1.0);
    if (mat.x > 0.5) {
        detail = vec3(texture(sampler2D(world_detail, world_smp), uv * mat.y).r * 2.0);
    }
    return albedo * light * detail;
}
@end

@fs world_fs
@include_block world_fs_common
out vec4 frag_color;

void main() {
    vec4 albedo = texture(sampler2D(world_albedo, world_smp), uv);
    vec3 c = apply_fog(world_shade(albedo.rgb), world_pos);
    frag_color = vec4(grim_apply_gamma(c, shade.x), 1.0);
}
@end

@fs world_alpha_fs
@include_block world_fs_common
out vec4 frag_color;

void main() {
    vec4 albedo = texture(sampler2D(world_albedo, world_smp), uv);
    if (albedo.a < 0.5) {
        discard;
    }
    vec3 c = apply_fog(world_shade(albedo.rgb), world_pos);
    frag_color = vec4(grim_apply_gamma(c, shade.x), albedo.a);
}
@end

@program world world_vs world_fs
@program world_alpha world_vs world_alpha_fs
