// Liquid surfaces (engine/render/world.cpp, PROJECT_PLAN 6.8): Quake-style
// turbulent UV warp, fixed translucency, drawn back to front in the
// Translucent stage. grimc gives liquids no lightmap, so they are lit by a
// fixed ambient level (lightmap weight 0); a liquid face that does carry a
// lightmap is lit by it like the world (RGBM range 4, see world.glsl).
// The fog code is a copy of world.glsl's apply_fog (keep the two in sync).
@include _common.glsl

@vs liquid_vs
layout(binding=0) uniform liquid_vs_params {
    mat4 view_proj;
    mat4 model;          // brush entity transform; identity for the world
};

in vec3 position;
in vec2 texcoord0;
in vec2 texcoord1;

out vec2 uv;
out vec2 lm_uv;
out vec3 world_pos;

void main() {
    vec4 wp = model * vec4(position, 1.0);
    gl_Position = view_proj * wp;
    uv = texcoord0;
    lm_uv = texcoord1;
    world_pos = wp.xyz;
}
@end

@fs liquid_fs
@include_block gamma

layout(binding=1) uniform liquid_fs_params {
    vec4 shade;            // x inv_gamma, y lightmap weight, z ambient light, w alpha
    vec4 warp;             // x time (s), y amplitude (UV units), z enabled (0/1), w albedo->white
    vec4 eye;              // xyz camera position, w 1 = linear distance fog on
    vec4 fog_color;        // rgb, a maximum opacity
    vec4 fog_range;        // x start, y 1 / (end - start), z fog plane count, w fog volume count
    vec4 fog_plane[4];
    vec4 fog_plane_p[4];
    vec4 fog_plane_c[4];
    vec4 fog_vol_min[4];
    vec4 fog_vol_max[4];
    vec4 fog_vol_c[4];
};

layout(binding=0) uniform texture2D liquid_albedo;
layout(binding=1) uniform texture2D liquid_lightmap;
layout(binding=0) uniform sampler liquid_smp;
layout(binding=1) uniform sampler liquid_lm_smp;

in vec2 uv;
in vec2 lm_uv;
in vec3 world_pos;
out vec4 frag_color;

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

void main() {
    // Turbulence: each axis is displaced by a sine of the other axis and time
    // (one slow wave per texture repeat, about 0.5 Hz).
    vec2 w = uv;
    if (warp.z > 0.5) {
        float t = warp.x;
        w = uv + warp.y * vec2(sin(6.2831853 * (uv.y * 0.5 + t * 0.15)),
                               sin(6.2831853 * (uv.x * 0.5 + t * 0.15)));
    }
    vec3 albedo = mix(texture(sampler2D(liquid_albedo, liquid_smp), w).rgb, vec3(1.0), warp.w);
    vec4 lm = texture(sampler2D(liquid_lightmap, liquid_lm_smp), lm_uv);
    vec3 light = lm.rgb * (lm.a * 4.0) * shade.y + vec3(shade.z);
    vec3 c = apply_fog(albedo * light, world_pos);
    frag_color = vec4(grim_apply_gamma(c, shade.x), shade.w);
}
@end

@program liquid liquid_vs liquid_fs
