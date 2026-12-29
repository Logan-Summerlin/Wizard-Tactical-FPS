// Models (engine/render/model.cpp): characters, minions, props and the viewmodel.
@include _common.glsl

@block model_decode
vec3 model_decode_oct(vec2 e) {
    vec3 n = vec3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) {
        vec2 s = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
        n.xy = (vec2(1.0) - abs(n.yx)) * s;
    }
    return normalize(n);
}
@end

// Needs uniform members dl_pos[8] (xyz position, w radius), dl_color[8]
// (rgb) and dl_info (x = count) in the stage that includes it.
@block model_light_fn
float model_wrap(float ndl) {
    return max((ndl + 0.5) * (1.0 / 1.5), 0.0);
}
vec3 model_dlight_sum(vec3 p, vec3 n) {
    vec3 sum = vec3(0.0);
    int count = int(dl_info.x + 0.5);
    for (int i = 0; i < 8; i++) {
        if (i >= count) {
            break;
        }
        vec3 l = dl_pos[i].xyz - p;
        float d = length(l);
        float t = max(1.0 - d / max(dl_pos[i].w, 0.001), 0.0);
        sum += dl_color[i].rgb * (t * t) * max(dot(n, l / max(d, 0.001)), 0.0);
    }
    return sum;
}
float model_rim(vec3 p, vec3 n) {
    return pow(1.0 - clamp(dot(n, normalize(eye_pos.xyz - p)), 0.0, 1.0), eye_pos.w);
}
@end

@block model_skin_uniforms
layout(binding=0) uniform model_vs_params {
    mat4 view_proj;
    vec4 world[3];      // object -> world, rows of a 3x4 matrix
    vec4 pos_scale;     // xyz
    vec4 pos_offset;    // xyz
    vec4 uv_xform;      // xy scale, zw offset
    vec4 ambient;       // rgb light-grid ambient
    vec4 directed;      // rgb light-grid directed colour
    vec4 light_dir;     // xyz unit vector toward the dominant light (world)
};
layout(binding=1) uniform model_vs_bones {
    vec4 bones[144];    // 48 bones x 3 rows
};
@end

@block model_skin_body
    vec3 p = position.xyz * pos_scale.xyz + pos_offset.xyz;
    vec3 n = model_decode_oct(normal);
    int b0 = int(skin.x * 255.0 + 0.5) * 3;
    int b1 = int(skin.y * 255.0 + 0.5) * 3;
    vec4 r0 = bones[b0] * skin.z + bones[b1] * skin.w;
    vec4 r1 = bones[b0 + 1] * skin.z + bones[b1 + 1] * skin.w;
    vec4 r2 = bones[b0 + 2] * skin.z + bones[b1 + 2] * skin.w;
    vec4 hp = vec4(p, 1.0);
    vec4 sp = vec4(dot(r0, hp), dot(r1, hp), dot(r2, hp), 1.0);
    vec3 sn = vec3(dot(r0.xyz, n), dot(r1.xyz, n), dot(r2.xyz, n));
    vec3 wp = vec3(dot(world[0], sp), dot(world[1], sp), dot(world[2], sp));
    vec3 wn = normalize(vec3(dot(world[0].xyz, sn), dot(world[1].xyz, sn), dot(world[2].xyz, sn)));
    gl_Position = view_proj * vec4(wp, 1.0);
    uv = texcoord0 * uv_xform.xy + uv_xform.zw;
@end

@block model_inst_body
    vec3 p = position.xyz * pos_scale.xyz + pos_offset.xyz;
    vec3 n = model_decode_oct(normal);
    vec4 hp = vec4(p, 1.0);
    vec3 wp = vec3(dot(inst_world0, hp), dot(inst_world1, hp), dot(inst_world2, hp));
    vec3 wn = normalize(vec3(dot(inst_world0.xyz, n), dot(inst_world1.xyz, n), dot(inst_world2.xyz, n)));
    gl_Position = view_proj * vec4(wp, 1.0);
    uv = texcoord0 * uv_xform.xy + uv_xform.zw;
@end

@block model_inst_uniforms
layout(binding=0) uniform model_inst_vs_params {
    mat4 view_proj;
    vec4 pos_scale;
    vec4 pos_offset;
    vec4 uv_xform;
};
@end

@block model_dlight_members
    vec4 dl_pos[8];     // xyz position, w radius
    vec4 dl_color[8];   // rgb colour
    vec4 dl_info;       // x = number of lights
    vec4 eye_pos;       // xyz camera position (specular, rim), w rim exponent
@end

// ---- Skinned / rigid, per-vertex lighting ----
@vs model_skin_vl_vs
@include_block model_decode
@include_block model_skin_uniforms
layout(binding=2) uniform model_vs_dlights {
@include_block model_dlight_members
};
@include_block model_light_fn

in vec4 position;
in vec2 normal;
in vec2 texcoord0;
in vec4 skin;

out vec2 uv;
out vec3 light;
out float rim;

void main() {
@include_block model_skin_body
    light = ambient.rgb + directed.rgb * model_wrap(dot(wn, light_dir.xyz)) + model_dlight_sum(wp, wn);
    rim = model_rim(wp, wn);
}
@end

// ---- Skinned / rigid, per-pixel lighting ----
@vs model_skin_pl_vs
@include_block model_decode
@include_block model_skin_uniforms

in vec4 position;
in vec2 normal;
in vec2 texcoord0;
in vec4 skin;

out vec2 uv;
out vec3 world_pos;
out vec3 world_normal;
out vec3 grid_ambient;
out vec3 grid_directed;
out vec3 grid_dir;

void main() {
@include_block model_skin_body
    world_pos = wp;
    world_normal = wn;
    grid_ambient = ambient.rgb;
    grid_directed = directed.rgb;
    grid_dir = light_dir.xyz;
}
@end

// ---- Instanced props ----
@vs model_inst_vl_vs
@include_block model_decode
@include_block model_inst_uniforms
layout(binding=2) uniform model_vs_dlights {
@include_block model_dlight_members
};
@include_block model_light_fn

in vec4 position;
in vec2 normal;
in vec2 texcoord0;
in vec4 inst_world0;
in vec4 inst_world1;
in vec4 inst_world2;
in vec4 inst_ambient;
in vec4 inst_directed;
in vec4 inst_dir;

out vec2 uv;
out vec3 light;
out float rim;

void main() {
@include_block model_inst_body
    light = inst_ambient.rgb + inst_directed.rgb * model_wrap(dot(wn, inst_dir.xyz)) + model_dlight_sum(wp, wn);
    rim = 0.0;  // props have no rim
}
@end

@vs model_inst_pl_vs
@include_block model_decode
@include_block model_inst_uniforms

in vec4 position;
in vec2 normal;
in vec2 texcoord0;
in vec4 inst_world0;
in vec4 inst_world1;
in vec4 inst_world2;
in vec4 inst_ambient;
in vec4 inst_directed;
in vec4 inst_dir;

out vec2 uv;
out vec3 world_pos;
out vec3 world_normal;
out vec3 grid_ambient;
out vec3 grid_directed;
out vec3 grid_dir;

void main() {
@include_block model_inst_body
    world_pos = wp;
    world_normal = wn;
    grid_ambient = inst_ambient.rgb;
    grid_directed = inst_directed.rgb;
    grid_dir = inst_dir.xyz;
}
@end

// ---- Fragment shaders ----
@block model_fs_common
layout(binding=3) uniform model_fs_params {
    vec4 team;          // rgb team colour (pre-scaled), a = 1 when the instance has one
    vec4 params;        // x = 1 / r_gamma, y = alpha, z = 1 fullbright, w = self-illumination scale
    vec4 spec;          // x = specular strength (0 = off), y = exponent
    vec4 look;          // rgb rim colour x strength, a light floor (0 = none)
};
layout(binding=0) uniform texture2D model_albedo;
layout(binding=1) uniform texture2D model_mp;
layout(binding=0) uniform sampler model_smp;
@end

@fs model_vl_fs
@include_block gamma
@include_block model_fs_common

in vec2 uv;
in vec3 light;
in float rim;
out vec4 frag_color;

void main() {
    vec4 albedo = texture(sampler2D(model_albedo, model_smp), uv);
    vec4 mp = texture(sampler2D(model_mp, model_smp), uv);
    vec3 base = albedo.rgb * mix(vec3(1.0), team.rgb, mp.b * team.a);
    vec3 l = mix(max(light, vec3(look.a)), vec3(1.0), params.z);
    vec3 c = mix(base * l + look.rgb * rim, base * params.w, mp.g);
    frag_color = vec4(grim_apply_gamma(c, params.x), params.y);
}
@end

@fs model_pl_fs
@include_block gamma
@include_block model_fs_common
layout(binding=2) uniform model_fs_dlights {
@include_block model_dlight_members
};
@include_block model_light_fn

in vec2 uv;
in vec3 world_pos;
in vec3 world_normal;
in vec3 grid_ambient;
in vec3 grid_directed;
in vec3 grid_dir;
out vec4 frag_color;

void main() {
    vec4 albedo = texture(sampler2D(model_albedo, model_smp), uv);
    vec4 mp = texture(sampler2D(model_mp, model_smp), uv);
    vec3 n = normalize(world_normal);
    vec3 light = grid_ambient + grid_directed * model_wrap(dot(n, grid_dir)) + model_dlight_sum(world_pos, n);
    vec3 base = albedo.rgb * mix(vec3(1.0), team.rgb, mp.b * team.a);
    vec3 l = mix(max(light, vec3(look.a)), vec3(1.0), params.z);
    vec3 c = base * l + look.rgb * model_rim(world_pos, n);
    if (spec.x > 0.0) {
        vec3 v = normalize(eye_pos.xyz - world_pos);
        vec3 h = normalize(grid_dir + v);
        float s = pow(max(dot(n, h), 0.0), spec.y) * spec.x * mp.r;
        c += (grid_directed + grid_ambient * 0.5) * s;
    }
    c = mix(c, base * params.w, mp.g);
    frag_color = vec4(grim_apply_gamma(c, params.x), params.y);
}
@end

// ---- Cel shading: characters, their foci and the viewmodels, drawn like hand-inked animation ----
// A model with outline vertices (gmdl::Vertex::outline) takes this program at every quality level. Its shell of
// inverted faces is pushed out along the normals by a width that is constant on the screen: the ink line. The surface
// has two flat tones with a hard edge between them. In the multipurpose map A moves that edge (0.5 = where the light
// puts it, 0 = always in shadow, 1 = always lit), so folds, the fringe's shadow and a lit face are drawn, not computed.
@vs model_skin_cel_vs
@include_block model_decode
@include_block model_skin_uniforms
layout(binding=2) uniform model_vs_dlights {
@include_block model_dlight_members
};
@include_block model_light_fn
layout(binding=4) uniform model_vs_cel {
    vec4 ink;           // x = line thickness per unit of distance to the eye, y = its limit in units
};

in vec4 position;       // w: 0 = surface, else the share of the line's thickness
in vec2 normal;
in vec2 texcoord0;
in vec4 skin;

out vec2 uv;
out vec3 world_normal;
out vec4 view_line;     // xyz from the surface to the eye, w 1 = ink line
out vec3 grid_level;
out vec3 grid_dir;
out vec3 dynamic_light;

void main() {
@include_block model_skin_body
    vec3 to_eye = eye_pos.xyz - wp;
    if (position.w > 0.0) {
        wp += wn * min(ink.x * length(to_eye), ink.y) * position.w;
        gl_Position = view_proj * vec4(wp, 1.0);
    }
    world_normal = wn;
    view_line = vec4(to_eye, position.w > 0.0 ? 1.0 : 0.0);
    grid_level = ambient.rgb + directed.rgb * 0.8;
    // The key light is lifted, so that nobody is lit from below.
    grid_dir = normalize(light_dir.xyz + vec3(0.0, 0.0, 0.35));
    dynamic_light = model_dlight_sum(wp, wn);
}
@end

@fs model_cel_fs
@include_block gamma
@include_block model_fs_common
layout(binding=5) uniform model_fs_cel {
    vec4 cel;           // x = rim exponent
};

in vec2 uv;
in vec3 world_normal;
in vec4 view_line;
in vec3 grid_level;
in vec3 grid_dir;
in vec3 dynamic_light;
out vec4 frag_color;

// 0 below the edge, 1 above it, blended over about one pixel.
float cel_step(float edge, float x) {
    float w = max(fwidth(x), 0.004);
    return clamp((x - edge) / w + 0.5, 0.0, 1.0);
}

void main() {
    vec4 albedo = texture(sampler2D(model_albedo, model_smp), uv);
    vec4 mp = texture(sampler2D(model_mp, model_smp), uv);
    vec3 base = albedo.rgb * mix(vec3(1.0), team.rgb, mp.b * team.a);
    vec3 n = normalize(world_normal);
    vec3 v = normalize(view_line.xyz);
    float is_line = step(0.5, view_line.w);

    // The colour of the light tints the whole figure, a little washed out: flat colours have to stay themselves.
    float strength = dot(grid_level, vec3(0.299, 0.587, 0.114));
    // Full sun shows the painted colour, never more: pale cloth and metal would bleach out.
    vec3 level = max(mix(vec3(strength), grid_level, 0.6), vec3(look.a));
    level *= min(1.0, 1.06 / max(max(level.r, level.g), level.b));
    level = mix(level, vec3(1.0), params.z);

    float lit = cel_step(-0.06, dot(n, grid_dir) + (mp.a - 0.5) * 2.0);
    // The shadow tone: darker, more saturated and toward violet, as a colourist picks it.
    vec3 shade = base * mix(vec3(0.80, 0.74, 0.90), base, 0.28);
    vec3 c = mix(shade, base, max(lit, is_line)) * level;
    c += base * dynamic_light * (1.0 - is_line);

    float facing = clamp(dot(n, v), 0.0, 1.0);
    float rim = cel_step(0.42, pow(1.0 - facing, cel.x)) * (1.0 - is_line);
    c += look.rgb * rim * (0.35 + 0.65 * lit);

    // A hard glint on metal and glass, cut out of a highlight that moves with the eye.
    float glint = pow(max(dot(n, normalize(grid_dir + v)), 0.0), 26.0);
    c += level * mp.r * 0.55 * cel_step(1.02 - 0.55 * mp.r, glint) * step(0.2, mp.r) * (1.0 - is_line);

    c = mix(c, base * params.w, mp.g);
    frag_color = vec4(grim_apply_gamma(c, params.x), params.y);
}
@end

@program model_skin_vl model_skin_vl_vs model_vl_fs
@program model_skin_pl model_skin_pl_vs model_pl_fs
@program model_skin_cel model_skin_cel_vs model_cel_fs
@program model_inst_vl model_inst_vl_vs model_vl_fs
@program model_inst_pl model_inst_pl_vs model_pl_fs
