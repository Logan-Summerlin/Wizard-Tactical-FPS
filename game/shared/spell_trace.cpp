// Spell traces (docs/design/spells.md 5).
#include "game/shared/spell_trace.h"

#include <cmath>

namespace game {

SpellHit spell_trace_brushes(const SpellTraceWorld& world, Vec3 start, Vec3 end, f32 radius, u32 mask) {
    SpellHit out;
    out.end = end;
    const f32 r = radius > 0.0f ? radius : 0.0f;
    const Vec3 ext(r, r, r);
    const grim::TraceResult tr = world.trace_brushes(start, end, -ext, ext, mask);
    out.fraction = tr.fraction;
    if (tr.hit() || tr.start_solid) {
        out.hit = true;
        out.fraction = tr.fraction;
        out.end = tr.end_pos;
        out.normal = tr.normal;
        out.contents = tr.contents;
        out.model = tr.model;
        out.brush = tr.brush;
        out.start_solid = tr.start_solid;
        out.sky = (tr.contents & grim::gbsp::kContentsSky) != 0 && (tr.contents & grim::gbsp::kContentsSolid) == 0;
    }
    return out;
}

SpellHit spell_trace(const SpellTraceWorld& world, Vec3 start, Vec3 end, f32 radius, u32 mask, u32 ignore_entity) {
    SpellHit out = spell_trace_brushes(world, start, end, radius, mask);
    f32 best = out.fraction;
    const f32 r = radius > 0.0f ? radius : 0.0f;
    const Vec3 delta = end - start;
    const u32 n = world.character_count();
    for (u32 i = 0; i < n; ++i) {
        const u32 entity = world.character_entity(i);
        if (entity == ignore_entity) continue;
        HitboxHit h;
        if (!trace_hitbox_set(start, end, world.character_boxes(i), r, &h)) continue;
        if (!(h.fraction < best)) continue;  // brushes win ties; earlier characters win among equals
        best = h.fraction;
        out.hit = true;
        out.character = true;
        out.sky = false;
        out.start_solid = false;
        out.fraction = h.fraction;
        out.end = start + delta * h.fraction;
        out.normal = h.normal;
        out.entity = entity;
        out.hit_group = h.group;
        out.contents = grim::gbsp::kContentsSolid;
        out.model = -1;
        out.brush = -1;
    }
    return out;
}

namespace {

// Thickness of the solid in front of `entry` along `dir`, at most
// `max_thickness`: steps forward until the point is outside every shot
// brush, then traces back to find the exit face. Returns false when the
// solid is thicker than max_thickness (or the probe leaves the range).
// Distance along `dir` that a trace stopping kDistEpsilon off a face with normal `n` adds.
f32 epsilon_along(Vec3 dir, Vec3 n) {
    const f32 c = grim::abs(grim::dot(dir, n));
    return grim::kDistEpsilon / (c > 0.1f ? c : 0.1f);
}

bool find_exit(const SpellTraceWorld& world, Vec3 entry, Vec3 entry_normal, Vec3 dir, f32 max_thickness,
               Vec3* exit_point, f32* thickness) {
    constexpr f32 kStep = 1.0f;
    // Integer steps (1, 2, ... while d <= max_thickness + kStep): the same samples
    // as a float counter, without accumulating the step.
    const i32 steps = max_thickness >= 0.0f ? static_cast<i32>(std::floor((max_thickness + kStep) / kStep)) : 0;
    for (i32 k = 1; k <= steps; ++k) {
        const f32 d = static_cast<f32>(k) * kStep;
        const Vec3 p = entry + dir * d;
        if (world.point_contents(p) & grim::gbsp::kMaskShot) continue;
        // p is outside: the exit face lies between p and entry.
        const grim::TraceResult back = world.trace_brushes(p, entry, Vec3(), Vec3(), grim::gbsp::kMaskShot);
        const Vec3 e = back.hit() ? back.end_pos : p;
        // Both trace ends sit kDistEpsilon off their faces: remove that from the thickness.
        f32 t = grim::dot(e - entry, dir) - epsilon_along(dir, entry_normal);
        if (back.hit()) t -= epsilon_along(dir, back.normal);
        if (t > max_thickness) return false;
        *exit_point = e;
        *thickness = t > 0.0f ? t : 0.0f;
        return true;
    }
    return false;
}

}  // namespace

void hitscan_resolve(const SpellTraceWorld& world, const CastDef& cast, Vec3 origin, Vec3 dir, u32 ignore_entity,
                     const PenetrationTable& resistances, bool check_water, HitscanResult* out) {
    *out = HitscanResult{};
    const f32 range = cast.range > 0.0f ? cast.range : 8192.0f;
    Vec3 start = origin;
    const Vec3 end = origin + dir * range;
    out->end = end;
    f32 travelled = 0.0f;
    f32 power = static_cast<f32>(cast.penetration);
    f32 scale = 1.0f;
    for (u32 layer = 0; layer <= kMaxPenetrationLayers && out->count < kMaxHitscanImpacts; ++layer) {
        const SpellHit h = spell_trace(world, start, end, 0.0f, grim::gbsp::kMaskShot, ignore_entity);
        if (!h.hit) {
            out->end = end;
            break;
        }
        const f32 seg = grim::length(h.end - start);
        HitscanImpact& imp = out->impacts[out->count++];
        imp.point = h.end;
        imp.normal = h.normal;
        imp.distance = travelled + seg;
        imp.damage_scale = scale;
        imp.model = h.model;
        imp.brush = h.brush;
        out->end = h.end;
        if (h.character) {
            imp.character = true;
            imp.entity = h.entity;
            imp.hit_group = h.hit_group;
            out->hit_character = true;
            break;
        }
        imp.surface = world.brush_surface(h.brush);
        if (h.start_solid || !(power > 0.0f) || h.model == kTraceModelBarrier) break;
        // Penetration: the layer's cost must stay below the remaining power.
        const f32 resistance = grim::max(resistances.at(imp.surface), 0.01f);
        const f32 max_thickness = power * 8.0f / resistance;
        Vec3 exit;
        f32 thickness = 0.0f;
        if (!find_exit(world, h.end, h.normal, dir, max_thickness, &exit, &thickness)) break;
        const f32 cost = resistance * thickness / 8.0f;
        if (!(cost < power)) break;
        scale *= (power - cost) / power;
        power -= cost;
        imp.penetrated = true;
        imp.thickness = thickness;
        out->penetrated = true;
        travelled = imp.distance + thickness;
        start = exit + dir * 0.0625f;
        if (grim::dot(end - start, dir) <= 0.0f) {
            out->end = end;
            break;
        }
    }
    if (check_water) {
        const grim::TraceResult w = world.trace_brushes(origin, out->end, Vec3(), Vec3(), grim::gbsp::kMaskLiquid);
        if (w.hit() && !w.start_solid) {
            out->water = true;
            out->water_point = w.end_pos;
        }
    }
}

}  // namespace game
