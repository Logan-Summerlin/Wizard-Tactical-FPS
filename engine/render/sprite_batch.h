// Effects quad batcher (internal to the effects modules: sprites, particles,
// beams, trails, glows, blob shadows and decals reach the GPU through it).
//
// Producers record compact per-frame items during the frame (sprite_add,
// particle simulation, beam_add, ...). Camera-facing geometry is expanded
// only when the frame's view is known: the batcher's stages call the
// builders below with the frame camera, the builders append quads (4
// vertices, corners in order around the quad; a triangle is a quad whose
// last two corners coincide), the batcher sorts them and uploads everything
// with one StreamBuffer flush per stage.
//
// Layers and stages (PROJECT_PLAN 6.3 pass 9):
//
//   Ground     stage "fx_ground" at kStageGround (650: after alpha-tested
//              world, before translucent): decals and blob shadows; alpha
//              blended, depth tested, polygon offset toward the camera.
//   Beams      stage "effects" at kRenderStageEffects (800), additive ribbons
//   Alpha      sorted back to front by each quad's `sort_depth` (producers
//              pass the distance of the emitter: coarse sorting)
//   Additive   unsorted (grouped by texture)
//   Glow       additive, no depth test, after every other effect
//   Viewmodel  stage "fx_viewmodel" at kStageViewmodelFx (910): first-person
//              effects drawn after the viewmodel with its projection
//
// Within a layer quads are grouped by (blend, texture); each group is one
// draw call.
//
// Main-thread only.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/texture.h"

namespace grim::fx_batch {

inline constexpr u32 kMaxQuads = 16384;        // per stage flush (65536 vertices: u16 indices)
inline constexpr u32 kMaxTexturesPerFrame = 255;
inline constexpr i32 kStageGround = 650;
inline constexpr i32 kStageViewmodelFx = 910;

enum class Layer : u8 { Ground, Beams, Alpha, Additive, Glow, Viewmodel, Count };
enum class Blend : u8 {
    Alpha,       // premultiplied in the shader: ONE, ONE_MINUS_SRC_ALPHA
    Additive,    // ONE, ONE (colour scaled by alpha in the shader)
    AlphaTest,   // no blending, depth written, a < 0.5 discarded
    Count
};

struct Vertex {
    f32 x, y, z;
    f32 u, v;
    u8 r, g, b, a;
};
static_assert(sizeof(Vertex) == 24, "fx_batch::Vertex layout");

// Frame camera handed to the builders.
struct Camera {
    Vec3 origin;
    Vec3 forward;
    Vec3 right;          // the viewer's right (engine space)
    Vec3 up;
    f32 tan_half_fovy = 1.0f;     // main projection
    f32 tan_half_fovy_vm = 1.0f;  // viewmodel projection (viewmodel_fov)
    i32 viewport_height = 720;
    f64 time = 0.0;      // RenderFrame::time
    f32 dt = 0.0f;       // RenderFrame::dt
    u64 frame = 0;
    Frustum frustum;     // world-space planes of the main view

    // Signed view depth of p (distance along the view direction).
    f32 depth(Vec3 p) const { return dot(p - origin, forward); }
    // World units covered by one pixel of a 720-line image at view depth z
    // (sizes in "pixels at 720p" scale with the real resolution).
    f32 px720(f32 z) const { return 2.0f * (z > 1.0f ? z : 1.0f) * tan_half_fovy / 720.0f; }
    f32 px720_vm(f32 z) const { return 2.0f * (z > 1.0f ? z : 1.0f) * tan_half_fovy_vm / 720.0f; }
};

// Reserves one quad of the stage being built. Returns its 4 vertices, or
// nullptr when the stage is full or the texture table overflows (dropped).
// `sort_depth` orders the Alpha layer (larger = farther = drawn first).
Vertex* add_quad(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth = 0.0f);
// Same with a repeating (wrapping) sampler, for textures tiled along beams
// and trails. Samplers follow r_texture_filter (SamplerKind::World /
// WorldClamp), so the Classic preset's nearest filtering applies to effects.
Vertex* add_quad_repeat(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth = 0.0f);

inline u8 unorm8(f32 x) {
    x = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
    return static_cast<u8>(x * 255.0f + 0.5f);
}
inline void set_vertex(Vertex& v, Vec3 p, f32 u, f32 t, Vec4 c) {
    v.x = p.x;
    v.y = p.y;
    v.z = p.z;
    v.u = u;
    v.v = t;
    v.r = unorm8(c.x);
    v.g = unorm8(c.y);
    v.b = unorm8(c.z);
    v.a = unorm8(c.w);
}

// Camera-facing (view-plane aligned) quad centred at `center` with half
// sizes (in world units) along the view's right/up, rotated by `rotation`
// radians, uv rectangle uv0 (top-left) .. uv1 (bottom-right).
void add_billboard(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, Vec3 center,
                   f32 half_w, f32 half_h, f32 rotation, Vec2 uv0, Vec2 uv1, Vec4 color);
// Axial quad: its +u axis lies along `axis` (unit), it turns about the axis
// toward the camera.
void add_axial(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, Vec3 center,
               Vec3 axis, f32 half_len, f32 half_width, Vec2 uv0, Vec2 uv1, Vec4 color);

// Camera-facing ribbon through `count` points (beams, trails): the strip
// turns about each point's tangent toward the eye. Per-point half widths are
// widened to at least min_pixels/2 (pixels at 720p, or the viewmodel
// projection's pixels in the Viewmodel layer). Texture u runs along the
// ribbon: u_i = u0 + (arc length to i) * u_per_unit; v spans 0..1 across.
// `colors` may be nullptr (then `color` is used for every point).
void add_ribbon(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, const Vec3* points,
                const f32* half_widths, const Vec4* colors, Vec4 color, u32 count, f32 u0, f32 u_per_unit,
                f32 min_pixels);

// Statistics of the last flushes (this frame).
u32 quads_this_frame();
u32 batches_this_frame();

// ---------------------------------------------------------------------------
// Builders (implemented by the producer modules, called by the stages)
// ---------------------------------------------------------------------------
void build_decals(const Camera& cam);     // decal.cpp     (Ground)
void build_blob_shadows(const Camera& cam);  // shadow.cpp (Ground)
void build_beams(const Camera& cam);      // beam.cpp      (Beams)
void build_trails(const Camera& cam);     // trail.cpp     (Alpha / Additive)
void build_particles(const Camera& cam);  // particle.cpp  (Alpha / Additive)
void build_sprites(const Camera& cam);    // sprite.cpp    (all but Ground)
void build_glows(const Camera& cam);      // glow.cpp      (Glow / Viewmodel)

namespace detail {
bool init();
void shutdown();
}  // namespace detail

}  // namespace grim::fx_batch
