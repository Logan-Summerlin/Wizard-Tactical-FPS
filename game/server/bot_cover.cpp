// The nearest navmesh point out of the enemies' sight (see bot_cover.h, docs/design/bots.md 5).
#include "game/server/bot_cover.h"

namespace game {

namespace {

constexpr f32 kEyeLift = 60.0f;    // standing eye height above the floor point
constexpr f32 kWaistLift = 28.0f;  // ... and the waist: a low wall hiding only the legs is no cover
constexpr f32 kCoverMin = 64.0f;   // a point this close is where the bot already stands

// Whether an enemy's eye at `from` has a clear line to a character standing at `feet`.
bool exposed(const GameWorld& w, Vec3 from, Vec3 feet) {
    for (const f32 lift : {kEyeLift, kWaistLift}) {
        if (!w.collision().trace(from, feet + Vec3(0.0f, 0.0f, lift), Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool bot_find_cover(const GameWorld& w, Vec3 feet, const Vec3* threats, u32 count, Vec3 watch, Vec3* cover) {
    const Vec3 eye(0.0f, 0.0f, kEyeLift);
    const grim::NavMesh& nav = w.nav();
    f32 best = kCoverWalk;
    bool found = false;
    for (u32 i = 0; i < nav.poly_count(); ++i) {
        const Vec3 c = nav.poly_center(i);
        const f32 straight = grim::length2d(c - feet);
        // No walk to c is shorter than the straight line. A polygon whose centre lies in a solid
        // brush (the bake leaves some under and inside solids) is no place to stand.
        if (straight < kCoverMin || straight > kCoverRange || straight >= best) continue;
        if ((w.collision().point_contents(c + Vec3(0.0f, 0.0f, kWaistLift)) & grim::gbsp::kMaskPlayerSolid) != 0) {
            continue;
        }
        bool hidden = true;
        for (u32 t = 0; t < count && hidden; ++t) {
            // Away from the enemies, not toward them, and out of their sight.
            hidden = grim::length2d(c - threats[t]) >= grim::length2d(feet - threats[t]) && !exposed(w, threats[t], c);
        }
        if (!hidden || w.collision().trace(c + eye, watch + eye, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) continue;
        const f32 walk = nav.path_length(feet, c);
        if (walk < 0.0f || walk >= best) continue;
        best = walk;
        *cover = c;
        found = true;
    }
    return found;
}

}  // namespace game
