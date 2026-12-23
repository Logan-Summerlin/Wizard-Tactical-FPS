// Shared shader snippets (include-only: tools/gen_shaders.py skips files whose name starts with '_'). Pull a block into
// a shader with

@block gamma
// `inv_gamma` = 1 / r_gamma. 1.0 leaves the colour untouched.
vec3 grim_apply_gamma(vec3 c, float inv_gamma) {
    return pow(max(c, vec3(0.0)), vec3(inv_gamma));
}
@end
