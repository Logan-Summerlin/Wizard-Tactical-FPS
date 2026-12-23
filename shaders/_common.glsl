// Shared shader snippets, include-only: `@include _common.glsl`, then `@include_block gamma`. Rendering is in gamma
// space; the final shader of every pass that writes to the swapchain applies r_gamma, so 2D and 3D agree.

@block gamma
// `inv_gamma` = 1 / r_gamma. 1.0 leaves the colour untouched.
vec3 grim_apply_gamma(vec3 c, float inv_gamma) {
    return pow(max(c, vec3(0.0)), vec3(inv_gamma));
}
@end
