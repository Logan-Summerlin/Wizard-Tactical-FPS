// Effects quads (engine/render/sprite_batch.cpp): sprites, sprite and pixel
// particles, beams, trails, glows, decals and blob shadows. One program; the
// blend mode lives in the pipeline, the fragment shader only needs to know
// whether the colour is added (additive / glow) or blended (alpha) and
// whether alpha testing is on.
//
// Vertex layout (24 bytes, fx_batch::Vertex):
//   position   float3   world space
//   texcoord0  float2
//   color0     ubyte4n  rgb tint, a = fade (straight alpha)
//
// Output is premultiplied so the alpha pipeline blends with
// ONE, ONE_MINUS_SRC_ALPHA and the additive one with ONE, ONE:
//   additive   rgb = tex.rgb * tint * vertex alpha   (sheets are premultiplied-friendly:
//                                                    RGB <= A, so tex alpha is not applied again)
//   alpha      rgb = tex.rgb * tint * (tex.a * vertex alpha), a = tex.a * vertex alpha
//   alpha test texels with tex.a * vertex alpha < params.y are discarded, the rest is opaque
@include _common.glsl

@vs sprite_vs
layout(binding=0) uniform sprite_vs_params {
    mat4 view_proj;
};

in vec3 position;
in vec2 texcoord0;
in vec4 color0;

out vec2 uv;
out vec4 color;

void main() {
    gl_Position = view_proj * vec4(position, 1.0);
    uv = texcoord0;
    color = color0;
}
@end

@fs sprite_fs
@include_block gamma

layout(binding=1) uniform sprite_fs_params {
    vec4 params;        // x = 1 / r_gamma, y = alpha-test reference (0 = off), z = 1 additive / 0 alpha
};
layout(binding=0) uniform texture2D sprite_tex;
layout(binding=0) uniform sampler sprite_smp;

in vec2 uv;
in vec4 color;
out vec4 frag_color;

void main() {
    vec4 t = texture(sampler2D(sprite_tex, sprite_smp), uv);
    vec3 rgb = grim_apply_gamma(t.rgb * color.rgb, params.x);
    if (params.y > 0.0) {
        if (t.a * color.a < params.y) {
            discard;
        }
        frag_color = vec4(rgb, 1.0);
    } else if (params.z > 0.5) {
        frag_color = vec4(rgb * color.a, 0.0);
    } else {
        float a = t.a * color.a;
        frag_color = vec4(rgb * a, a);
    }
}
@end

@program sprite sprite_vs sprite_fs
