// Decals: mark fragments clipped to BSP faces (see decal.h).
#include "engine/render/decal.h"

#include <cmath>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/render/lights.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

constexpr f32 kDecalLift = 0.25f;  // units along the face normal
constexpr u32 kMaxDecalLeafs = 128;
constexpr u32 kMaxDecalFaces = 256;

struct DecalVertex {
    Vec3 pos;
    Vec2 uv;
    Vec3 light;
};

struct Decal {
    DecalVertex verts[kMaxDecalVertices];
    u32 vertex_count = 0;
    SpriteId sprite = kSpriteNone;
    Vec4 color;
    Bounds bounds;
    f64 spawn_time = 0.0;
    f32 lifetime = 0.0f;
    f32 fade_time = 0.0f;
    bool live = false;
};

struct DecalState {
    Decal* decals = nullptr;  // kMaxDecals ring: `next` is always the oldest slot
    u32 next = 0;
    u32 live = 0;
    f64 clock = 0.0;  // advanced by the ground stage (frame time)
};

DecalState& dst() {
    static DecalState s;
    return s;
}

// Light of the face's lightmap at `p` (all style layers, current values),
// or a negative value when the face has no lightmap.
bool sample_face_light(const BspMap& map, u32 face_index, Vec3 p, Vec3* out) {
    const gbsp::Face& f = map.faces()[face_index];
    if (f.lm_page < 0 || f.lm_offset == gbsp::kNone || f.lm_w == 0 || f.lm_h == 0) return false;
    if (static_cast<u32>(f.lm_page) >= map.lightmap_pages().size()) return false;
    const gbsp::LightmapPage& page = map.lightmap_pages()[static_cast<u32>(f.lm_page)];
    const f32 u = p.x * f.lm_vecs[0][0] + p.y * f.lm_vecs[0][1] + p.z * f.lm_vecs[0][2] + f.lm_vecs[0][3];
    const f32 v = p.x * f.lm_vecs[1][0] + p.y * f.lm_vecs[1][1] + p.z * f.lm_vecs[1][2] + f.lm_vecs[1][3];
    // Luxel centres sit at lm_x + i + 0.5 page texels (grimc convention).
    f32 fs = u * static_cast<f32>(page.width) - static_cast<f32>(f.lm_x) - 0.5f;
    f32 ft = v * static_cast<f32>(page.height) - static_cast<f32>(f.lm_y) - 0.5f;
    if (!is_finite(fs) || !is_finite(ft)) return false;
    fs = clamp(fs, 0.0f, static_cast<f32>(f.lm_w - 1));
    ft = clamp(ft, 0.0f, static_cast<f32>(f.lm_h - 1));
    const u32 s0 = static_cast<u32>(fs);
    const u32 t0 = static_cast<u32>(ft);
    const u32 s1 = s0 + 1 < f.lm_w ? s0 + 1 : s0;
    const u32 t1 = t0 + 1 < f.lm_h ? t0 + 1 : t0;
    const f32 a = fs - static_cast<f32>(s0);
    const f32 b = ft - static_cast<f32>(t0);
    Vec3 sum;
    const u32 layers = BspMap::face_layer_count(f);
    for (u32 l = 0; l < layers; ++l) {
        const Span<const u8> data = map.face_lightmap_layer(face_index, l);
        if (data.size() < static_cast<usize>(f.lm_w) * f.lm_h * 3) continue;
        auto texel = [&](u32 s, u32 t) {
            const u8* px = data.data() + (static_cast<usize>(t) * f.lm_w + s) * 3;
            return Vec3(px[0], px[1], px[2]);
        };
        const Vec3 c = lerp(lerp(texel(s0, t0), texel(s1, t0), a), lerp(texel(s0, t1), texel(s1, t1), a), b);
        sum += c * (render_lightstyle_value(f.styles[l]) / gbsp::kLuxelOne);
    }
    *out = sum;
    return true;
}

// Appends the clipped polygon as a triangle fan (triangle list vertices).
void append_polygon(Decal& d, const DecalProjector& proj, const Vec3* poly, u32 n, Vec3 face_normal, const BspMap& map,
                    u32 face_index, Vec3 fallback_light) {
    if (n < 3) return;
    DecalVertex fan[kMaxDecalPolygonVertices];
    for (u32 i = 0; i < n; ++i) {
        fan[i].pos = poly[i] + face_normal * kDecalLift;
        fan[i].uv = decal_uv(proj, poly[i]);
        Vec3 light;
        if (!sample_face_light(map, face_index, poly[i], &light)) light = fallback_light;
        fan[i].light = light;
    }
    for (u32 i = 1; i + 1 < n; ++i) {
        if (d.vertex_count + 3 > kMaxDecalVertices) return;
        d.verts[d.vertex_count++] = fan[0];
        d.verts[d.vertex_count++] = fan[i];
        d.verts[d.vertex_count++] = fan[i + 1];
        d.bounds.add_point(fan[0].pos);
        d.bounds.add_point(fan[i].pos);
        d.bounds.add_point(fan[i + 1].pos);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Pure helpers
// ---------------------------------------------------------------------------

DecalProjector decal_make_projector(Vec3 origin, Vec3 normal, f32 half_size, f32 half_depth, f32 rotation_deg) {
    DecalProjector p;
    p.origin = origin;
    p.normal = normalize_or(normal, Vec3(0.0f, 0.0f, 1.0f));
    p.half_size = half_size > 0.0f ? half_size : 1.0f;
    p.half_depth = half_depth > 0.0f ? half_depth : p.half_size;
    // Texture axes: "up" follows world +Z on walls, +X on floors/ceilings.
    const Vec3 ref = std::fabs(p.normal.z) < 0.7f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(1.0f, 0.0f, 0.0f);
    Vec3 right = normalize(cross(ref, p.normal));
    Vec3 up = cross(p.normal, right);
    if (rotation_deg != 0.0f && is_finite(rotation_deg)) {
        const f32 a = rotation_deg * kDegToRad;
        const f32 c = std::cos(a);
        const f32 s = std::sin(a);
        const Vec3 r2 = right * c + up * s;
        up = up * c - right * s;
        right = r2;
    }
    p.right = right;
    p.up = up;
    const f32 hs = p.half_size;
    const f32 hd = p.half_depth;
    p.planes[0] = Plane(right, dot(right, origin) - hs);
    p.planes[1] = Plane(-right, -dot(right, origin) - hs);
    p.planes[2] = Plane(up, dot(up, origin) - hs);
    p.planes[3] = Plane(-up, -dot(up, origin) - hs);
    p.planes[4] = Plane(p.normal, dot(p.normal, origin) - hd);
    p.planes[5] = Plane(-p.normal, -dot(p.normal, origin) - hd);
    p.bounds = Bounds();
    for (int i = 0; i < 8; ++i) {
        const Vec3 c =
            origin + right * ((i & 1) ? hs : -hs) + up * ((i & 2) ? hs : -hs) + p.normal * ((i & 4) ? hd : -hd);
        p.bounds.add_point(c);
    }
    return p;
}

u32 decal_clip_polygon(const DecalProjector& p, const Vec3* in, u32 count, Vec3* out, u32 max_out) {
    if (!in || !out || count < 3 || max_out < 3) return 0;
    Vec3 buf[2][kMaxDecalPolygonVertices + 8];
    const u32 cap = static_cast<u32>(GRIM_ARRAY_COUNT(buf[0]));
    if (count > cap) count = cap;
    std::memcpy(buf[0], in, sizeof(Vec3) * count);
    u32 n = count;
    u32 cur = 0;
    for (const Plane& pl : p.planes) {
        const Vec3* src = buf[cur];
        Vec3* dst = buf[cur ^ 1];
        u32 m = 0;
        for (u32 i = 0; i < n; ++i) {
            const Vec3 a = src[i];
            const Vec3 b = src[(i + 1) % n];
            const f32 da = pl.distance(a);
            const f32 db = pl.distance(b);
            if (da >= 0.0f && m < cap) dst[m++] = a;
            if ((da >= 0.0f) != (db >= 0.0f) && m < cap) {
                const f32 t = da / (da - db);
                Vec3 x = a + (b - a) * t;
                dst[m++] = x;
            }
        }
        n = m;
        cur ^= 1;
        if (n < 3) return 0;
    }
    if (n > max_out) n = max_out;
    std::memcpy(out, buf[cur], sizeof(Vec3) * n);
    return n;
}

Vec2 decal_uv(const DecalProjector& p, Vec3 point) {
    const Vec3 d = point - p.origin;
    return Vec2(0.5f + dot(d, p.right) / (2.0f * p.half_size), 0.5f - dot(d, p.up) / (2.0f * p.half_size));
}

// ---------------------------------------------------------------------------
// Placement
// ---------------------------------------------------------------------------

bool decal_add(const DecalDesc& desc) {
    DecalState& s = dst();
    const BspMap* map = render_scene_map();
    if (!s.decals || !map || !r_decals.b()) return false;
    const SpriteDef* def = sprite_def(desc.sprite);
    if (!def || !is_finite(desc.origin) || !is_finite(desc.normal) || !(desc.size > 0.0f) || desc.size > 4096.0f) {
        return false;
    }
    const DecalProjector proj = decal_make_projector(desc.origin, desc.normal, desc.size,
                                                     desc.depth > 0.0f ? desc.depth : desc.size, desc.rotation);
    // Faces of the leafs touching the box (world model only).
    i32 leafs[kMaxDecalLeafs];
    u32 leaf_count = map->leafs_in_bounds(proj.bounds, Span<i32>(leafs, kMaxDecalLeafs));
    if (leaf_count > kMaxDecalLeafs) leaf_count = kMaxDecalLeafs;
    u32 faces[kMaxDecalFaces];
    u32 face_count = 0;
    const Span<const gbsp::Leaf> all_leafs = map->leafs();
    const Span<const u32> leaf_faces = map->leaf_faces();
    const Span<const gbsp::Face> all_faces = map->faces();
    const Span<const gbsp::Plane> planes = map->planes();
    const u32 world_first = map->model_count() > 0 ? map->models()[0].first_face : 0;
    const u32 world_end = map->model_count() > 0 ? world_first + map->models()[0].num_faces : 0;
    for (u32 li = 0; li < leaf_count; ++li) {
        if (leafs[li] < 0 || static_cast<u32>(leafs[li]) >= all_leafs.size()) continue;
        const gbsp::Leaf& leaf = all_leafs[static_cast<u32>(leafs[li])];
        for (u32 k = 0; k < leaf.num_leaf_faces && face_count < kMaxDecalFaces; ++k) {
            const u32 fi = leaf_faces[leaf.first_leaf_face + k];
            if (fi < world_first || fi >= world_end) continue;
            bool seen = false;
            for (u32 j = 0; j < face_count && !seen; ++j) seen = faces[j] == fi;
            if (!seen) faces[face_count++] = fi;
        }
    }
    if (face_count == 0) return false;
    // Claim the oldest slot.
    Decal& d = s.decals[s.next];
    if (d.live && s.live > 0) --s.live;
    d.live = false;
    d.vertex_count = 0;
    d.bounds = Bounds();
    const LightSample grid = render_scene_light_at(desc.origin + proj.normal * 4.0f);
    const Vec3 fallback_light = grid.ambient + grid.directed * max(dot(proj.normal, grid.direction), 0.0f);
    const Span<const gbsp::Vertex> verts = map->vertices();
    const Span<const u32> indices = map->indices();
    for (u32 j = 0; j < face_count && d.vertex_count + 3 <= kMaxDecalVertices; ++j) {
        const u32 fi = faces[j];
        const gbsp::Face& f = all_faces[fi];
        if (f.flags & (gbsp::kFaceSky | gbsp::kFaceLiquid | gbsp::kFaceNoDraw | gbsp::kFaceAlphaTest)) continue;
        if (f.num_indices < 3 || f.plane >= planes.size()) continue;
        const Vec3 fn(planes[f.plane].normal[0], planes[f.plane].normal[1], planes[f.plane].normal[2]);
        if (dot(fn, proj.normal) <= 0.1f) continue;
        const Bounds fb(Vec3(f.mins[0], f.mins[1], f.mins[2]), Vec3(f.maxs[0], f.maxs[1], f.maxs[2]));
        if (!fb.expanded(0.5f).intersects(proj.bounds)) continue;
        for (u32 t = 0; t + 2 < f.num_indices && d.vertex_count + 3 <= kMaxDecalVertices; t += 3) {
            Vec3 tri[3];
            bool ok = true;
            for (u32 c = 0; c < 3; ++c) {
                const u32 vi = indices[f.first_index + t + c];
                if (vi >= verts.size()) {
                    ok = false;
                    break;
                }
                tri[c] = Vec3(verts[vi].pos[0], verts[vi].pos[1], verts[vi].pos[2]);
            }
            if (!ok) continue;
            Vec3 poly[kMaxDecalPolygonVertices];
            const u32 n = decal_clip_polygon(proj, tri, 3, poly, kMaxDecalPolygonVertices);
            append_polygon(d, proj, poly, n, fn, *map, fi, fallback_light);
        }
    }
    if (d.vertex_count == 0) return false;
    d.sprite = desc.sprite;
    d.color = desc.color;
    d.spawn_time = s.clock;
    d.lifetime = desc.lifetime >= 0.0f ? desc.lifetime : render_scene_decal_lifetime();
    d.fade_time = desc.fade_time > 0.0f ? desc.fade_time : 0.0f;
    d.live = true;
    ++s.live;
    s.next = (s.next + 1) % kMaxDecals;
    return true;
}

u32 decal_count() { return dst().live; }

void decals_clear_all() {
    DecalState& s = dst();
    if (!s.decals) return;
    for (u32 i = 0; i < kMaxDecals; ++i) s.decals[i].live = false;
    s.live = 0;
    s.next = 0;
}

namespace fx_batch {

void build_decals(const Camera& cam) {
    DecalState& s = dst();
    if (!s.decals) return;
    s.clock = cam.time;
    if (s.live == 0) return;
    const bool show = r_decals.b();
    u32 drawn = 0;
    for (u32 i = 0; i < kMaxDecals; ++i) {
        Decal& d = s.decals[i];
        if (!d.live) continue;
        const f32 age = static_cast<f32>(cam.time - d.spawn_time);
        if (age >= d.lifetime + d.fade_time) {
            d.live = false;
            --s.live;
            continue;
        }
        if (!show || !cam.frustum.test_bounds(d.bounds)) continue;
        const SpriteDef* def = sprite_def(d.sprite);
        if (!def) continue;
        f32 alpha = d.color.w;
        if (age > d.lifetime && d.fade_time > 0.0f) alpha *= 1.0f - (age - d.lifetime) / d.fade_time;
        for (u32 v = 0; v + 2 < d.vertex_count; v += 3) {
            Vertex* q = add_quad(Layer::Ground, Blend::Alpha, def->texture_handle, 0.0f);
            if (!q) return;
            for (u32 c = 0; c < 4; ++c) {
                const DecalVertex& dv = d.verts[v + (c < 3 ? c : 2)];
                const Vec3 l = min(dv.light, Vec3(1.0f));
                set_vertex(q[c], dv.pos, dv.uv.x, dv.uv.y,
                           Vec4(d.color.x * l.x, d.color.y * l.y, d.color.z * l.z, alpha));
            }
        }
        ++drawn;
    }
    scene_detail::stats().decals = s.live;
    GRIM_UNUSED(drawn);
}

}  // namespace fx_batch

namespace scene_detail {

bool decals_init() {
    DecalState& s = dst();
    if (s.decals) return true;
    s.decals = static_cast<Decal*>(mem_alloc(sizeof(Decal) * kMaxDecals, 16, MemTag::Effects));
    if (!s.decals) return false;
    for (u32 i = 0; i < kMaxDecals; ++i) new (&s.decals[i]) Decal();
    s.next = 0;
    s.live = 0;
    return true;
}

void decals_shutdown() {
    DecalState& s = dst();
    mem_free(s.decals);
    s.decals = nullptr;
    s.live = 0;
}

void decals_clear() { decals_clear_all(); }

}  // namespace scene_detail

}  // namespace grim
