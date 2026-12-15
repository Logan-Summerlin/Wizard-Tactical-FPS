// Shared shader snippets (include-only: tools/gen_shaders.py skips files whose
// name starts with '_'). Pull a block into a shader with
//
//   @include _common.glsl
//   ...
//   @include_block gamma
//
// Grimoire renders in gamma space (PROJECT_PLAN 6.1: no HDR, no tone mapping).
// r_gamma is applied as a power curve in the final shaders of every pass that
// writes to the swapchain, so the 2D/UI path and the 3D path agree.

@block gamma
// `inv_gamma` = 1 / r_gamma. 1.0 leaves the colour untouched.
vec3 grim_apply_gamma(vec3 c, float inv_gamma) {
    return pow(max(c, vec3(0.0)), vec3(inv_gamma));
}
@end
