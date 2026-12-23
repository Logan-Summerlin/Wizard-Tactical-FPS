// 2D / UI shader used by engine/render/draw2d.cpp. One program serves every 2D primitive so the batcher only breaks
// batches on texture, sampler, blend or scissor changes.
@include _common.glsl

@vs ui_vs
layout(binding=0) uniform ui_vs_params {
    mat4 mvp;           // pixels -> clip space
};

in vec2 position;
in vec2 texcoord0;
in vec4 color0;
in vec4 params0;

out vec2 uv;
out vec4 color;
out float mode;

void main() {
    gl_Position = mvp * vec4(position, 0.0, 1.0);
    uv = texcoord0;
    color = color0;
    mode = params0.x * 255.0;
}
@end

@fs ui_fs
@include_block gamma

layout(binding=1) uniform ui_fs_params {
    vec4 params;        // x = 1 / r_gamma, yzw reserved
};
layout(binding=0) uniform texture2D ui_tex;
layout(binding=0) uniform sampler ui_smp;

in vec2 uv;
in vec4 color;
in float mode;

out vec4 frag_color;

void main() {
    vec4 t = texture(sampler2D(ui_tex, ui_smp), uv);
    vec4 c;
    if (mode < 0.5) {
        c = t * color;
    } else if (mode < 1.5) {
        c = vec4(color.rgb, color.a * t.r);
    } else {
        c = color;
    }
    frag_color = vec4(grim_apply_gamma(c.rgb, params.x), c.a);
}
@end

@program ui ui_vs ui_fs
