// World visibility and draw-list building (see world_vis.h).
#include "engine/render/world_vis.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/core/log.h"
#include "engine/formats/gbsp.h"

namespace grim {
namespace {

constexpr f32 kBackfaceEpsilon = 0.01f;      // faces this close behind their plane are left to the GPU
constexpr u32 kDroppedOffset = 0xFFFFFFFFu;  // an index range that did not fit in the frame's index array

inline Vec3 v3(const float* p) { return Vec3(p[0], p[1], p[2]); }

inline f32 dist2_point_bounds(Vec3 p, const Bounds& b) {
    f32 d2 = 0.0f;
    const f32 pc[3] = {p.x, p.y, p.z};
    const f32 mn[3] = {b.mins.x, b.mins.y, b.mins.z};
    const f32 mx[3] = {b.maxs.x, b.maxs.y, b.maxs.z};
    for (int i = 0; i < 3; ++i) {
        if (pc[i] < mn[i]) {
            d2 += (mn[i] - pc[i]) * (mn[i] - pc[i]);
        } else if (pc[i] > mx[i]) {
            d2 += (pc[i] - mx[i]) * (pc[i] - mx[i]);
        }
    }
    return d2;
}

inline f32 luminance(Vec3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

// Strength of a light at the closest point of `b` (0 when out of reach).
inline f32 light_strength(const DynamicLight& l, const Bounds& b) {
    const f32 d2 = dist2_point_bounds(l.origin, b);
    const f32 r2 = l.radius * l.radius;
    if (d2 >= r2) return 0.0f;
    const f32 t = 1.0f - std::sqrt(d2) / l.radius;
    const f32 s = luminance(l.color) * t * t;
    return s > 1e-6f ? s : 1e-6f;  // touching lights always count
}

inline u32 kind_rank(WorldFaceKind k) {
    switch (k) {
        case WorldFaceKind::Opaque: return 0;
        case WorldFaceKind::AlphaTest: return 1;
        case WorldFaceKind::Liquid: return 2;
        case WorldFaceKind::Sky: return 3;
        default: return 4;
    }
}

template <typename T>
void alloc_array(Array<T>& a, MemTag tag, usize n, const T& value) {
    a = Array<T>(tag);
    a.resize(n, value);
}

}  // namespace

// Per-face classification: the model and the kind of every face (from the
// face and material flags) and max_indices_. Stores the number of liquid
// faces in `liquid_faces`.
Status WorldVis::classify_faces(const BspMap& map, Span<const u32> material_flags, MemTag tag, u32* liquid_faces) {
    const auto faces = map.faces();
    const auto models = map.models();
    const u32 nf = static_cast<u32>(faces.size());
    const u32 nm = static_cast<u32>(models.size());
    alloc_array(face_kind_, tag, nf, WorldFaceKind::Skip);
    alloc_array(face_slot_, tag, nf, kWorldNoSlot);
    alloc_array(face_model_, tag, nf, 0u);
    alloc_array(two_sided_, tag, nf, static_cast<u8>(0));
    for (u32 m = 0; m < nm; ++m) {
        const gbsp::Model& md = models[m];
        for (u32 f = md.first_face; f < md.first_face + md.num_faces && f < nf; ++f) face_model_[f] = m;
    }
    const auto mats = map.materials();
    u64 total_indices = 0;
    u32 liquid_total = 0;
    for (u32 i = 0; i < nf; ++i) {
        const gbsp::Face& f = faces[i];
        const u32 mflags = f.material < material_flags.size() ? material_flags[f.material]
                           : f.material < mats.size()         ? mats[f.material].flags
                                                              : 0u;
        WorldFaceKind kind = WorldFaceKind::Opaque;
        if (f.num_indices == 0 || (f.flags & gbsp::kFaceNoDraw) || (mflags & gbsp::kMatNoDraw)) {
            kind = WorldFaceKind::Skip;
        } else if ((f.flags & gbsp::kFaceSky) || (mflags & gbsp::kMatSky)) {
            kind = WorldFaceKind::Sky;
        } else if ((f.flags & gbsp::kFaceLiquid) || (mflags & gbsp::kMatLiquid)) {
            kind = WorldFaceKind::Liquid;
        } else if ((f.flags & gbsp::kFaceAlphaTest) || (mflags & gbsp::kMatAlphaTest)) {
            kind = WorldFaceKind::AlphaTest;
        }
        // Sky faces of brush entities are not drawn (the sky belongs to the world).
        if (kind == WorldFaceKind::Sky && face_model_[i] != 0) kind = WorldFaceKind::Skip;
        face_kind_[i] = kind;
        if (kind != WorldFaceKind::Skip) total_indices += f.num_indices;
        if (kind == WorldFaceKind::Liquid) ++liquid_total;
    }
    if (total_indices > 0xFFFFFFF0ull) return make_error(ErrorCode::LimitExceeded, "world vis: too many indices");
    max_indices_ = static_cast<u32>(total_indices);
    *liquid_faces = liquid_total;
    return {};
}

// Liquids are drawn from both sides unless the map has the opposite face too.
void WorldVis::mark_two_sided_liquids(const BspMap& map) {
    const auto faces = map.faces();
    const auto planes = map.planes();
    const u32 nf = static_cast<u32>(faces.size());
    for (u32 i = 0; i < nf; ++i) {
        if (face_kind_[i] != WorldFaceKind::Liquid) continue;
        const gbsp::Plane& pi = planes[faces[i].plane];
        const Bounds bi(v3(faces[i].mins), v3(faces[i].maxs));
        bool twin = false;
        for (u32 j = 0; j < nf && !twin; ++j) {
            if (j == i || face_kind_[j] != WorldFaceKind::Liquid) continue;
            const gbsp::Plane& pj = planes[faces[j].plane];
            const f32 nd = pi.normal[0] * pj.normal[0] + pi.normal[1] * pj.normal[1] + pi.normal[2] * pj.normal[2];
            if (nd > -0.999f || std::fabs(pi.dist + pj.dist) > 0.5f) continue;
            const Bounds bj(v3(faces[j].mins), v3(faces[j].maxs));
            twin = bi.expanded(0.5f).intersects(bj);
        }
        two_sided_[i] = twin ? 0 : 1;
    }
}

// (kind, material, page) slots: one per combination used by an opaque or
// alpha-tested face, sorted by that key. Sets every such face's slot and
// allocates the per-slot arrays.
void WorldVis::build_slots(const BspMap& map, MemTag tag) {
    const auto faces = map.faces();
    const u32 nf = static_cast<u32>(faces.size());
    Array<u64> keys(MemTag::Temp);
    keys.reserve(nf);
    auto key_of = [&](u32 i) -> u64 {
        const gbsp::Face& f = faces[i];
        return (static_cast<u64>(kind_rank(face_kind_[i])) << 60) | (static_cast<u64>(f.material) << 24) |
               static_cast<u64>(static_cast<u32>(f.lm_page + 1) & 0xFFFFFFu);
    };
    for (u32 i = 0; i < nf; ++i) {
        if (face_kind_[i] == WorldFaceKind::Opaque || face_kind_[i] == WorldFaceKind::AlphaTest) {
            keys.push_back(key_of(i));
        }
    }
    std::sort(keys.begin(), keys.end());
    u64* const end = std::unique(keys.begin(), keys.end());
    const u32 ns = static_cast<u32>(end - keys.begin());
    slot_material_ = Array<u32>(tag);
    slot_page_ = Array<i32>(tag);
    slot_kind_ = Array<WorldFaceKind>(tag);
    slot_material_.reserve(ns);
    slot_page_.reserve(ns);
    slot_kind_.reserve(ns);
    for (u32 s = 0; s < ns; ++s) {
        const u64 k = keys[s];
        slot_material_.push_back(static_cast<u32>((k >> 24) & 0xFFFFFFFFFull));
        slot_page_.push_back(static_cast<i32>(k & 0xFFFFFFu) - 1);
        slot_kind_.push_back((k >> 60) == 0 ? WorldFaceKind::Opaque : WorldFaceKind::AlphaTest);
    }
    for (u32 i = 0; i < nf; ++i) {
        if (face_kind_[i] != WorldFaceKind::Opaque && face_kind_[i] != WorldFaceKind::AlphaTest) continue;
        const u64 k = key_of(i);
        const u64* it = std::lower_bound(keys.begin(), end, k);
        face_slot_[i] = static_cast<u32>(it - keys.begin());
    }
    const u32 nslots = ns;
    alloc_array(slot_stamp_, tag, nslots, 0u);
    alloc_array(slot_indices_, tag, nslots, 0u);
    alloc_array(slot_faces_, tag, nslots, 0u);
    alloc_array(slot_cursor_, tag, nslots, 0u);
    alloc_array(slot_light_mask_, tag, nslots, 0u);
    alloc_array(slot_light_strength_, tag, static_cast<usize>(nslots) * kMaxDynamicLights, 0.0f);
    alloc_array(touched_slots_, tag, nslots, 0u);
    // A batch per slot for the unlit faces, and at most one per lit face.
    batches_ = Array<WorldBatch>(tag);
    batches_.resize(nslots + kWorldMaxLitFaces);
    lit_faces_ = Array<LitFace>(tag);
    lit_faces_.resize(kWorldMaxLitFaces);
}

// Per-frame arrays: what update() fills for faces, leafs and liquids.
void WorldVis::alloc_frame_arrays(const BspMap& map, MemTag tag, u32 liquid_total) {
    const u32 nf = static_cast<u32>(map.faces().size());
    const u32 nl = static_cast<u32>(map.leafs().size());
    alloc_array(face_stamp_, tag, nf, 0u);
    alloc_array(face_candidates_, tag, nf, 0u);
    alloc_array(face_lights_, tag, nf, 0u);
    alloc_array(visible_faces_, tag, nf, 0u);
    alloc_array(pvs_leafs_, tag, nl, 0u);
    alloc_array(leaf_light_stamp_, tag, nl, 0u);
    alloc_array(leaf_light_mask_, tag, nl, 0u);
    liquids_ = Array<WorldLiquidDraw>(tag);
    liquids_.resize(liquid_total);
}

// Brush entities: the drawable faces of every model >= 1, sorted by (kind,
// slot) so that update() makes one batch per run of a slot, and the
// per-model arrays.
void WorldVis::build_model_faces(const BspMap& map, MemTag tag) {
    const auto models = map.models();
    const u32 nf = static_cast<u32>(map.faces().size());
    const u32 nm = static_cast<u32>(models.size());
    model_state_ = Array<ModelState>(tag);
    model_state_.resize(nm);
    alloc_array(model_first_, tag, nm, 0u);
    alloc_array(model_count_, tag, nm, 0u);
    model_faces_ = Array<u32>(tag);
    for (u32 m = 1; m < nm; ++m) {
        const gbsp::Model& md = models[m];
        model_first_[m] = static_cast<u32>(model_faces_.size());
        for (u32 f = md.first_face; f < md.first_face + md.num_faces && f < nf; ++f) {
            if (face_kind_[f] == WorldFaceKind::Skip || face_model_[f] != m) continue;
            model_faces_.push_back(f);
        }
        model_count_[m] = static_cast<u32>(model_faces_.size()) - model_first_[m];
        u32* first = model_faces_.data() + model_first_[m];
        std::sort(first, first + model_count_[m], [&](u32 a, u32 b) {
            const u32 ka = kind_rank(face_kind_[a]), kb = kind_rank(face_kind_[b]);
            if (ka != kb) return ka < kb;
            if (face_slot_[a] != face_slot_[b]) return face_slot_[a] < face_slot_[b];
            return a < b;
        });
    }
    model_draws_ = Array<WorldModelDraw>(tag);
    model_draws_.resize(nm);
    model_batches_ = Array<WorldBatch>(tag);
    model_batches_.resize(model_faces_.size());
    alloc_array(model_visible_faces_, tag, model_faces_.size(), 0u);
}

Status WorldVis::init(const BspMap& map, Span<const u32> material_flags, MemTag tag) {
    shutdown();
    if (!map.loaded()) return make_error(ErrorCode::InvalidArgument, "world vis: map not loaded");
    u32 liquid_total = 0;
    GRIM_TRY(classify_faces(map, material_flags, tag, &liquid_total));
    mark_two_sided_liquids(map);
    build_slots(map, tag);
    alloc_frame_arrays(map, tag, liquid_total);
    build_model_faces(map, tag);

    map_ = &map;
    frame_ = 0;
    pvs_valid_ = false;
    lock_valid_ = false;
    stats_ = WorldVisStats{};
    return {};
}

void WorldVis::shutdown() {
    map_ = nullptr;
    max_indices_ = 0;
    face_kind_.reset();
    face_slot_.reset();
    face_model_.reset();
    two_sided_.reset();
    face_stamp_.reset();
    face_candidates_.reset();
    face_lights_.reset();
    slot_material_.reset();
    slot_page_.reset();
    slot_kind_.reset();
    slot_stamp_.reset();
    slot_indices_.reset();
    slot_faces_.reset();
    slot_cursor_.reset();
    slot_light_mask_.reset();
    slot_light_strength_.reset();
    touched_slots_.reset();
    pvs_leafs_.reset();
    leaf_light_stamp_.reset();
    leaf_light_mask_.reset();
    visible_faces_.reset();
    batches_.reset();
    lit_faces_.reset();
    liquids_.reset();
    model_state_.reset();
    model_faces_.reset();
    model_first_.reset();
    model_count_.reset();
    model_draws_.reset();
    model_batches_.reset();
    model_visible_faces_.reset();
    pvs_leaf_count_ = visible_count_ = opaque_count_ = alpha_count_ = 0;
    sky_first_ = sky_count_ = liquid_count_ = model_draw_count_ = model_batch_count_ = model_visible_count_ = 0;
    touched_count_ = 0;
    pvs_valid_ = false;
    lock_valid_ = false;
    stats_ = WorldVisStats{};
}

// ---------------------------------------------------------------------------
// Brush entities
// ---------------------------------------------------------------------------

void WorldVis::set_model_transform(u32 model, Vec3 offset, f32 yaw_deg) {
    if (!map_ || model == 0 || model >= model_state_.size()) return;
    if (!is_finite(offset.x) || !is_finite(offset.y) || !is_finite(offset.z) || !is_finite(yaw_deg)) return;
    ModelState& st = model_state_[model];
    st.offset = offset;
    st.yaw = yaw_deg;
    if (yaw_deg != 0.0f) {
        det_sincos(yaw_deg * kDegToRad, &st.sin_yaw, &st.cos_yaw);
    } else {
        st.sin_yaw = 0.0f;
        st.cos_yaw = 1.0f;
    }
    // world = R (p - o) + o + offset, R = CCW rotation about +Z.
    const Vec3 o = map_->model_origin(model);
    const f32 c = st.cos_yaw, s = st.sin_yaw;
    Mat4 m = Mat4::identity();
    m.m[0] = c;
    m.m[1] = s;
    m.m[4] = -s;
    m.m[5] = c;
    m.m[12] = o.x + offset.x - (c * o.x - s * o.y);
    m.m[13] = o.y + offset.y - (s * o.x + c * o.y);
    m.m[14] = offset.z;
    st.matrix = m;
}

void WorldVis::set_model_visible(u32 model, bool visible) {
    if (model == 0 || model >= model_state_.size()) return;
    model_state_[model].visible = visible;
}

const Mat4& WorldVis::model_matrix(u32 model) const {
    static const Mat4 kIdentity = Mat4::identity();
    return model < model_state_.size() ? model_state_[model].matrix : kIdentity;
}

Bounds WorldVis::model_world_bounds(u32 model) const {
    if (!map_ || model >= model_state_.size()) return Bounds();
    const Bounds b = map_->model_bounds(model);
    if (b.empty()) return b;
    if (model == 0) return b;
    return transform_bounds(model_state_[model].matrix, b);
}

// ---------------------------------------------------------------------------
// Per frame
// ---------------------------------------------------------------------------

void WorldVis::collect_pvs_leafs(i32 cluster, bool draw_all) {
    if (pvs_valid_ && pvs_all_ == draw_all && (draw_all || pvs_cluster_ == cluster)) return;
    const auto leafs = map_->leafs();
    pvs_leaf_count_ = 0;
    if (draw_all) {
        for (u32 l = 0; l < leafs.size(); ++l) {
            if (leafs[l].num_leaf_faces > 0) pvs_leafs_[pvs_leaf_count_++] = l;
        }
    } else {
        const u8* row = map_->pvs_row(cluster);
        const u32 nc = map_->num_clusters();
        for (u32 l = 0; l < leafs.size(); ++l) {
            const i32 c = leafs[l].cluster;
            if (c < 0 || leafs[l].num_leaf_faces == 0) continue;
            if (map_->has_vis() && static_cast<u32>(c) < nc && !(row[c >> 3] & (1u << (c & 7)))) continue;
            pvs_leafs_[pvs_leaf_count_++] = l;
        }
    }
    pvs_cluster_ = cluster;
    pvs_all_ = draw_all;
    pvs_valid_ = true;
}

void WorldVis::assign_lights(const WorldVisInput& in) {
    frame_lights_ = 0;
    sight_lights_ = 0;
    if (!in.lights || in.max_lights_per_batch == 0) return;
    const u32 count = in.light_count < kMaxDynamicLights ? in.light_count : kMaxDynamicLights;
    const auto leafs = map_->leafs();
    for (u32 i = 0; i < count; ++i) {
        const DynamicLight& l = in.lights[i];
        if ((l.flags & kDLightNoWorld) || !(l.radius > 0.0f) || !is_finite(l.radius)) continue;
        frame_lights_ |= 1u << i;
        // A light inside something solid (an impact at a wall) reaches nothing by a line:
        // it lights by its sphere alone.
        if (in.light_reaches && in.light_reaches(l.origin, l.origin)) sight_lights_ |= 1u << i;
        const i32 light_cluster = map_->cluster_for_point(l.origin);
        const Bounds sphere = Bounds::from_center_extents(l.origin, Vec3(l.radius, l.radius, l.radius));
        const u32 bit = 1u << i;
        map_->for_each_leaf_in_bounds(sphere, [&](i32 leaf) {
            if (leaf < 0 || static_cast<usize>(leaf) >= leafs.size()) return;
            const i32 c = leafs[static_cast<usize>(leaf)].cluster;
            // A light only reaches leafs its own cluster can see (no leaks
            // through walls into closed-off rooms).
            if (light_cluster >= 0 && c >= 0 && !map_->cluster_visible(light_cluster, c)) return;
            const usize li = static_cast<usize>(leaf);
            if (leaf_light_stamp_[li] != frame_) {
                leaf_light_stamp_[li] = frame_;
                leaf_light_mask_[li] = 0;
            }
            leaf_light_mask_[li] |= bit;
        });
    }
}

void WorldVis::collect_faces(const WorldVisInput& in) {
    const auto leafs = map_->leafs();
    const auto leaf_faces = map_->leaf_faces();
    const auto faces = map_->faces();
    const auto planes = map_->planes();
    visible_count_ = 0;
    for (u32 i = 0; i < pvs_leaf_count_; ++i) {
        const u32 l = pvs_leafs_[i];
        const gbsp::Leaf& leaf = leafs[l];
        if (!in.frustum.test_bounds(Bounds(v3(leaf.mins), v3(leaf.maxs)))) continue;
        ++stats_.visible_leafs;
        const u32 lmask = leaf_light_stamp_[l] == frame_ ? leaf_light_mask_[l] : 0u;
        for (u32 k = 0; k < leaf.num_leaf_faces; ++k) {
            const u32 fi = leaf_faces[leaf.first_leaf_face + k];
            if (fi >= faces.size() || face_model_[fi] != 0) continue;
            const WorldFaceKind kind = face_kind_[fi];
            if (kind == WorldFaceKind::Skip) continue;
            if (face_stamp_[fi] == frame_) {
                face_candidates_[fi] |= lmask;  // reached again through another leaf
                continue;
            }
            face_stamp_[fi] = frame_;
            face_candidates_[fi] = lmask;
            face_lights_[fi] = 0;
            const gbsp::Face& f = faces[fi];
            if (!two_sided_[fi]) {
                const gbsp::Plane& p = planes[f.plane];
                const f32 d = p.normal[0] * in.eye.x + p.normal[1] * in.eye.y + p.normal[2] * in.eye.z - p.dist;
                if (d < -kBackfaceEpsilon) continue;
            }
            if (!in.frustum.test_bounds(Bounds(v3(f.mins), v3(f.maxs)).expanded(1.0f))) continue;
            visible_faces_[visible_count_++] = fi;
        }
    }
}

namespace {

constexpr f32 kLightSightLift = 1.0f;   // the line to a face ends this far off its surface
constexpr f32 kLightSightInset = 2.0f;  // and this far inside the face's bounds: clear of what the face touches

// Whether light `l` reaches the face with bounds `fb` on the plane (n, dist): a clear line to
// one of six points of the part of the bounds inside the light's radius -- the nearest to the
// light, the centre and the four corners across the plane's two wide axes -- each moved onto
// the plane and kLightSightLift off it on the light's side. Six, because the map compiler cuts
// a floor along the sides of what stands on it: the nearest point of such a face is often at
// the foot of the thing that hides the rest of the face.
bool light_reaches_face(const WorldVisInput& in, const DynamicLight& l, const Bounds& fb, Vec3 n, f32 dist) {
    const f32 lift = dot(n, l.origin) - dist >= 0.0f ? kLightSightLift : -kLightSightLift;
    const auto reaches = [&](Vec3 p) { return in.light_reaches(l.origin, p - n * (dot(n, p) - dist - lift)); };
    const Vec3 reach(l.radius, l.radius, l.radius);
    const Vec3 inset(kLightSightInset, kLightSightInset, kLightSightInset);
    const Vec3 mid = (max(fb.mins, l.origin - reach) + min(fb.maxs, l.origin + reach)) * 0.5f;
    const Vec3 lo = min(max(fb.mins, l.origin - reach) + inset, mid);
    const Vec3 hi = max(min(fb.maxs, l.origin + reach) - inset, mid);
    if (reaches(clamp(l.origin, lo, hi)) || reaches(mid)) return true;
    const Vec3 an(std::fabs(n.x), std::fabs(n.y), std::fabs(n.z));
    const usize flat = an.x >= an.y && an.x >= an.z ? 0 : (an.y >= an.z ? 1 : 2);  // the plane's thin axis
    const usize u = (flat + 1) % 3;
    const usize v = (flat + 2) % 3;
    for (u32 corner = 0; corner < 4; ++corner) {
        Vec3 p = mid;
        p[u] = (corner & 1u) ? hi[u] : lo[u];
        p[v] = (corner & 2u) ? hi[v] : lo[v];
        if (reaches(p)) return true;
    }
    return false;
}

}  // namespace

void WorldVis::test_face_lights(u32 face, u32 candidates, const WorldVisInput& in) {
    const gbsp::Face& f = map_->faces()[face];
    const gbsp::Plane& p = map_->planes()[f.plane];
    const Vec3 n(p.normal[0], p.normal[1], p.normal[2]);
    const Bounds fb(v3(f.mins), v3(f.maxs));
    const u32 slot = face_slot_[face];
    while (candidates) {
        const u32 i = static_cast<u32>(std::countr_zero(candidates));
        candidates &= candidates - 1;
        const DynamicLight& l = in.lights[i];
        const f32 pd = dot(n, l.origin) - p.dist;
        if (pd < 0.0f && !two_sided_[face]) continue;  // light behind the surface: N.L <= 0 everywhere
        if (std::fabs(pd) >= l.radius) continue;
        const f32 s = light_strength(l, fb);
        if (s <= 0.0f) continue;
        if ((sight_lights_ & (1u << i)) && !light_reaches_face(in, l, fb, n, p.dist)) continue;
        face_lights_[face] |= 1u << i;
        if (slot == kWorldNoSlot) continue;
        f32& dst = slot_light_strength_[static_cast<usize>(slot) * kMaxDynamicLights + i];
        if (!(slot_light_mask_[slot] & (1u << i))) {
            slot_light_mask_[slot] |= 1u << i;
            dst = s;
        } else if (s > dst) {
            dst = s;
        }
    }
}

u32 WorldVis::pick_lights(u32 mask, const f32* strength, u32 max_lights) const {
    if (max_lights > kWorldMaxLightsPerBatch) max_lights = kWorldMaxLightsPerBatch;
    if (static_cast<u32>(std::popcount(mask)) <= max_lights) return mask;
    u32 picked = 0;
    for (u32 n = 0; n < max_lights; ++n) {
        f32 best = -1.0f;
        u32 best_i = 32;
        for (u32 m = mask & ~picked; m; m &= m - 1) {
            const u32 i = static_cast<u32>(std::countr_zero(m));
            if (strength[i] > best) {
                best = strength[i];
                best_i = i;
            }
        }
        if (best_i >= 32) break;
        picked |= 1u << best_i;
    }
    return picked;
}

void WorldVis::collect_models(const WorldVisInput& in, bool draw_all, i32 camera_cluster) {
    model_draw_count_ = 0;
    model_batch_count_ = 0;
    model_visible_count_ = 0;
    const auto faces = map_->faces();
    const auto planes = map_->planes();
    const u32 nm = static_cast<u32>(model_state_.size());
    const u32 light_count = in.light_count < kMaxDynamicLights ? in.light_count : kMaxDynamicLights;
    for (u32 m = 1; m < nm; ++m) {
        const ModelState& st = model_state_[m];
        if (!st.visible || model_count_[m] == 0) continue;
        const Bounds wb = model_world_bounds(m);
        if (wb.empty() || !in.frustum.test_bounds(wb)) continue;
        if (!draw_all && camera_cluster >= 0 && !map_->bounds_visible_from(camera_cluster, wb)) continue;
        // Eye in model space (inverse of the model transform).
        const Vec3 o = map_->model_origin(m);
        const Vec3 d = in.eye - o - st.offset;
        const Vec3 eye_m(st.cos_yaw * d.x + st.sin_yaw * d.y, -st.sin_yaw * d.x + st.cos_yaw * d.y, d.z);
        const Vec3 eye_model = eye_m + o;

        // Lights touching the model's bounds.
        u32 lmask = 0;
        f32 strength[kMaxDynamicLights] = {};
        for (u32 bits = frame_lights_; bits; bits &= bits - 1) {
            const u32 i = static_cast<u32>(std::countr_zero(bits));
            if (i >= light_count) break;
            const f32 s = light_strength(in.lights[i], wb);
            if (s > 0.0f) {
                lmask |= 1u << i;
                strength[i] = s;
            }
        }
        lmask = pick_lights(lmask, strength, in.max_lights_per_batch);

        WorldModelDraw draw;
        draw.model = m;
        draw.first_batch = model_batch_count_;
        draw.light_mask = lmask;
        u32 drawn_faces = 0;
        for (u32 k = 0; k < model_count_[m]; ++k) {
            const u32 fi = model_faces_[model_first_[m] + k];
            const gbsp::Face& f = faces[fi];
            if (!two_sided_[fi]) {
                const gbsp::Plane& p = planes[f.plane];
                const f32 dd =
                    p.normal[0] * eye_model.x + p.normal[1] * eye_model.y + p.normal[2] * eye_model.z - p.dist;
                if (dd < -kBackfaceEpsilon) continue;
            }
            ++drawn_faces;
            stats_.model_triangles += f.num_indices / 3;
            if (face_kind_[fi] == WorldFaceKind::Liquid) {
                if (liquid_count_ < liquids_.size()) {
                    WorldLiquidDraw& ld = liquids_[liquid_count_++];
                    ld.face = fi;
                    ld.model = m;
                    ld.index_count = f.num_indices;
                    const Vec3 c = transform_point(st.matrix, (v3(f.mins) + v3(f.maxs)) * 0.5f);
                    ld.dist2 = distance_sq(c, in.eye);
                }
                continue;
            }
            const u32 slot = face_slot_[fi];
            if (model_batch_count_ > draw.first_batch && model_batches_[model_batch_count_ - 1].slot == slot) {
                WorldBatch& b = model_batches_[model_batch_count_ - 1];
                b.index_count += f.num_indices;
                ++b.face_count;
            } else if (model_batch_count_ < model_batches_.size()) {
                WorldBatch& b = model_batches_[model_batch_count_++];
                b = WorldBatch{};
                b.slot = slot;
                b.material = slot_material_[slot];
                b.page = slot_page_[slot];
                b.index_count = f.num_indices;
                b.face_count = 1;
                b.light_mask = lmask;
            }
            model_visible_faces_[model_visible_count_++] = fi;
        }
        draw.batch_count = model_batch_count_ - draw.first_batch;
        if (drawn_faces == 0) continue;
        stats_.model_faces += drawn_faces;
        frame_used_lights_ |= lmask;
        model_draws_[model_draw_count_++] = draw;
    }
    stats_.models_drawn = model_draw_count_;
    stats_.model_batches = model_batch_count_;
}

u32 WorldVis::emit_face(u32 face, u32* indices, u32 capacity, u32* cursor) {
    const gbsp::Face& f = map_->faces()[face];
    const u32 n = f.num_indices;
    if (*cursor > capacity || n > capacity - *cursor) {
        ++stats_.overflow;
        return 0;
    }
    std::memcpy(indices + *cursor, map_->indices().data() + f.first_index, static_cast<usize>(n) * sizeof(u32));
    *cursor += n;
    return n;
}

// Step 1: finds the camera's leaf and records it in the stats. Stores the
// camera's cluster (-1 = none) and returns whether the PVS is skipped (camera
// outside the world or in solid, or novis), so every leaf is a candidate.
bool WorldVis::locate_camera(const WorldVisInput& in, i32* camera_cluster) {
    const auto leafs = map_->leafs();
    const i32 leaf = map_->leaf_for_point(in.eye);
    const i32 cluster =
        (leaf >= 0 && static_cast<usize>(leaf) < leafs.size()) ? leafs[static_cast<usize>(leaf)].cluster : -1;
    const u32 contents = (leaf >= 0 && static_cast<usize>(leaf) < leafs.size())
                             ? leafs[static_cast<usize>(leaf)].contents
                             : static_cast<u32>(gbsp::kContentsSolid);
    const bool draw_all = in.novis || leaf <= 0 || cluster < 0 || (contents & gbsp::kContentsSolid) != 0;
    stats_.camera_leaf = leaf;
    stats_.camera_cluster = cluster;
    stats_.camera_contents = contents;
    stats_.draw_all = draw_all;
    *camera_cluster = cluster;
    return draw_all;
}

// Step 3 under r_lockpvs: the visible faces of the previous frame are kept;
// every light of this frame is a candidate for each of them.
void WorldVis::restamp_locked_faces() {
    for (u32 i = 0; i < visible_count_; ++i) {
        const u32 fi = visible_faces_[i];
        face_stamp_[fi] = frame_;
        face_candidates_[fi] = frame_lights_;
        face_lights_[fi] = 0;
    }
}

// Step 4, counting: adds every visible opaque and alpha-tested face to its
// slot's totals (touched_slots_ lists the slots in use) and finds the lights
// touching it; counts the sky faces; starts the liquid list.
void WorldVis::count_visible_faces(const WorldVisInput& in) {
    const auto faces = map_->faces();
    touched_count_ = 0;
    for (u32 i = 0; i < visible_count_; ++i) {
        const u32 fi = visible_faces_[i];
        const gbsp::Face& f = faces[fi];
        stats_.world_triangles += f.num_indices / 3;
        switch (face_kind_[fi]) {
            case WorldFaceKind::Opaque:
            case WorldFaceKind::AlphaTest: {
                const u32 slot = face_slot_[fi];
                if (slot_stamp_[slot] != frame_) {
                    slot_stamp_[slot] = frame_;
                    slot_indices_[slot] = 0;
                    slot_faces_[slot] = 0;
                    slot_light_mask_[slot] = 0;
                    touched_slots_[touched_count_++] = slot;
                }
                if (face_candidates_[fi] & frame_lights_)
                    test_face_lights(fi, face_candidates_[fi] & frame_lights_, in);
                if (lit_count_ == lit_faces_.size()) face_lights_[fi] = 0;  // past the frame's limit: unlit
                frame_used_lights_ |= face_lights_[fi];
                if (face_lights_[fi] != 0) {
                    lit_faces_[lit_count_++] = LitFace{(u64{slot} << 32) | face_lights_[fi], fi, 0};
                } else {
                    slot_indices_[slot] += f.num_indices;
                    ++slot_faces_[slot];
                }
                break;
            }
            case WorldFaceKind::Sky: ++stats_.sky_faces; break;
            case WorldFaceKind::Liquid:
                if (liquid_count_ < liquids_.size()) {
                    WorldLiquidDraw& ld = liquids_[liquid_count_++];
                    ld.face = fi;
                    ld.model = 0;
                    ld.index_count = f.num_indices;
                    ld.dist2 = distance_sq((v3(f.mins) + v3(f.maxs)) * 0.5f, in.eye);
                }
                break;
            default: break;
        }
    }
    stats_.visible_faces = visible_count_;
    stats_.lit_faces = lit_count_;
}

void WorldVis::add_batch(u32 slot, u32 first_index, u32 index_count, u32 face_count, u32 light_mask) {
    WorldBatch& b = batches_[opaque_count_ + alpha_count_];
    b.slot = slot;
    b.material = slot_material_[slot];
    b.page = slot_page_[slot];
    b.first_index = first_index;
    b.index_count = index_count;
    b.face_count = face_count;
    b.light_mask = light_mask;
    if (slot_kind_[slot] == WorldFaceKind::Opaque) {
        ++opaque_count_;
    } else {
        ++alpha_count_;
    }
}

// One batch for the lit faces from lit_faces_[first] on that share its key (slot and lights),
// with the strongest of those lights. Returns the entry after them. Faces that do not fit in
// `capacity` are dropped.
u32 WorldVis::add_lit_batch(const WorldVisInput& in, u32 first, u32 capacity, u32* cursor) {
    const auto faces = map_->faces();
    const u64 key = lit_faces_[first].key;
    u32 end = first;
    u32 n = 0;
    for (; end < lit_count_ && lit_faces_[end].key == key; ++end) {
        lit_faces_[end].offset = *cursor + n;
        n += faces[lit_faces_[end].face].num_indices;
    }
    if (*cursor > capacity || n > capacity - *cursor) {
        stats_.overflow += end - first;
        for (u32 i = first; i < end; ++i) lit_faces_[i].offset = kDroppedOffset;
        return end;
    }
    const u32 slot = static_cast<u32>(key >> 32);
    const u32 lights =
        pick_lights(static_cast<u32>(key), &slot_light_strength_[static_cast<usize>(slot) * kMaxDynamicLights],
                    in.max_lights_per_batch);
    add_batch(slot, *cursor, n, end - first, lights);
    *cursor += n;
    return end;
}

// Step 4b: the batches, in slot order (opaque slots sort before alpha-tested ones): per used
// slot one of its unlit faces, then one per set of lights of its lit faces. Each gets its range
// of the index array. Faces that do not fit in `capacity` are dropped. Returns the end of the
// batches' index range.
u32 WorldVis::build_batches(const WorldVisInput& in, u32 capacity) {
    std::sort(touched_slots_.data(), touched_slots_.data() + touched_count_);
    std::sort(lit_faces_.data(), lit_faces_.data() + lit_count_,
              [](const LitFace& a, const LitFace& b) { return a.key != b.key ? a.key < b.key : a.face < b.face; });
    u32 cursor = 0;
    u32 lit = 0;
    for (u32 t = 0; t < touched_count_; ++t) {
        const u32 slot = touched_slots_[t];
        const u32 n = slot_indices_[slot];
        slot_cursor_[slot] = kDroppedOffset;
        if (cursor > capacity || n > capacity - cursor) {
            stats_.overflow += slot_faces_[slot];
        } else if (slot_faces_[slot] > 0) {
            add_batch(slot, cursor, n, slot_faces_[slot], 0);
            slot_cursor_[slot] = cursor;
            cursor += n;
        }
        while (lit < lit_count_ && (lit_faces_[lit].key >> 32) == slot) lit = add_lit_batch(in, lit, capacity, &cursor);
    }
    return cursor;
}

// Copies the indices of every batched face into its batch's range: an unlit face into its
// slot's, a lit face to its own offset.
void WorldVis::emit_batch_faces(u32* indices, u32 batch_end) {
    for (u32 i = 0; i < visible_count_; ++i) {
        const u32 fi = visible_faces_[i];
        const WorldFaceKind kind = face_kind_[fi];
        if (kind != WorldFaceKind::Opaque && kind != WorldFaceKind::AlphaTest) continue;
        const u32 slot = face_slot_[fi];
        if (face_lights_[fi] != 0 || slot_cursor_[slot] == kDroppedOffset) continue;
        emit_face(fi, indices, batch_end, &slot_cursor_[slot]);
    }
    for (u32 i = 0; i < lit_count_; ++i) {
        u32 offset = lit_faces_[i].offset;
        if (offset != kDroppedOffset) emit_face(lit_faces_[i].face, indices, batch_end, &offset);
    }
}

// The three emit_* functions below each append one more part of the frame's
// index array at `*cursor` and advance it.

// Sky faces, in collection order.
void WorldVis::emit_sky(u32* indices, u32 capacity, u32* cursor) {
    sky_first_ = *cursor;
    for (u32 i = 0; i < visible_count_; ++i) {
        const u32 fi = visible_faces_[i];
        if (face_kind_[fi] == WorldFaceKind::Sky) sky_count_ += emit_face(fi, indices, capacity, cursor);
    }
}

// Liquids, back to front.
void WorldVis::emit_liquids(u32* indices, u32 capacity, u32* cursor) {
    std::sort(liquids_.data(), liquids_.data() + liquid_count_,
              [](const WorldLiquidDraw& a, const WorldLiquidDraw& b) { return a.dist2 > b.dist2; });
    for (u32 i = 0; i < liquid_count_; ++i) {
        WorldLiquidDraw& ld = liquids_[i];
        ld.first_index = *cursor;
        ld.index_count = emit_face(ld.face, indices, capacity, cursor);
    }
    stats_.liquid_faces = liquid_count_;
}

// Brush entity batches (faces are stored in batch order).
void WorldVis::emit_model_batches(u32* indices, u32 capacity, u32* cursor) {
    u32 mf = 0;
    for (u32 b = 0; b < model_batch_count_; ++b) {
        WorldBatch& batch = model_batches_[b];
        batch.first_index = *cursor;
        u32 written = 0;
        for (u32 k = 0; k < batch.face_count && mf < model_visible_count_; ++k) {
            written += emit_face(model_visible_faces_[mf++], indices, capacity, cursor);
        }
        batch.index_count = written;
    }
}

u32 WorldVis::update(const WorldVisInput& in, u32* indices, u32 capacity) {
    stats_ = WorldVisStats{};
    opaque_count_ = alpha_count_ = 0;
    sky_first_ = sky_count_ = 0;
    liquid_count_ = 0;
    lit_count_ = 0;
    model_draw_count_ = model_batch_count_ = model_visible_count_ = 0;
    frame_used_lights_ = 0;
    if (!map_) return 0;
    if (!indices) capacity = 0;
    if (++frame_ == 0) {
        // Stamp wrap-around (after 2^32 frames): clear every stamp once.
        for (u32& s : face_stamp_) s = 0;
        for (u32& s : slot_stamp_) s = 0;
        for (u32& s : leaf_light_stamp_) s = 0;
        frame_ = 1;
    }

    // 1. Camera leaf and PVS.
    i32 cluster = -1;
    const bool draw_all = locate_camera(in, &cluster);
    const bool locked = in.lock && lock_valid_;
    if (!locked) collect_pvs_leafs(cluster, draw_all);
    stats_.pvs_leafs = pvs_leaf_count_;

    // 2. Dynamic lights -> leafs.
    assign_lights(in);

    // 3. Faces of the visible leafs.
    if (!locked) {
        collect_faces(in);
        lock_valid_ = true;
    } else {
        restamp_locked_faces();
    }

    // 4. Count per slot; sky and liquid lists; lights per face.
    count_visible_faces(in);

    // 6. Brush entities (adds their liquid faces to the liquid list).
    collect_models(in, draw_all, cluster);

    // 4b. Batches in slot order (opaque slots sort before alpha-tested ones).
    u32 cursor = build_batches(in, capacity);
    const u32 batch_end = cursor;
    emit_batch_faces(indices, batch_end);
    stats_.opaque_batches = opaque_count_;
    stats_.alpha_batches = alpha_count_;

    // The rest of the index array: sky, liquids, brush entities.
    emit_sky(indices, capacity, &cursor);
    emit_liquids(indices, capacity, &cursor);
    emit_model_batches(indices, capacity, &cursor);

    stats_.lights_world = static_cast<u32>(std::popcount(frame_used_lights_));
    return cursor;
}

}  // namespace grim
