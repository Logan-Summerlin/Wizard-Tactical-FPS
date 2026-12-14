// Character hit boxes for Phase 1 (PROJECT_PLAN 9.6 hit groups, 8.7;
// docs/design/game.md 7.3).
//
// Until animated hitboxes (engine/anim hitbox_obbs + the lag-compensation
// history) are wired in, players and training dummies use a fixed layout of
// axis-aligned boxes derived from the movement hull: head, chest, two arms,
// stomach and legs. The layout is defined for the standing hull
// (z -36..36 around the origin) and mapped linearly onto the current hull
// height (crouched hull, ground-duck transition), so crouching shrinks the
// target the same way on server and client. Arms are offset to the
// character's sides by its yaw (their AABB is the rotated box's AABB).
//
// Pure functions (deterministic, no allocation), shared by the server's
// GameWorld::trace_shot and any client-side debug drawing.
#pragma once

#include "engine/collision/collision.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "game/shared/game_types.h"
#include "game/shared/pmove.h"

namespace grim {
class Model;
}

namespace game {

using grim::Vec3;

inline constexpr u32 kMaxCharacterHitboxes = 6;

struct CharacterHitbox {
    Vec3 mins;     // world space
    Vec3 maxs;
    u8 group = kHitGeneric;  // HitGroup
};

// Fills `out` (capacity kMaxCharacterHitboxes) for a character at `origin`
// (hull centre) with the given hull and ground-duck progress. Order: head,
// chest, left arm, right arm, stomach, legs. Returns the count.
u32 character_hitboxes(Vec3 origin, f32 yaw_degrees, Vec3 hull_mins, Vec3 hull_maxs, f32 duck_amount,
                       CharacterHitbox* out);

struct HitboxHit {
    f32 fraction = 1.0f;   // along start -> end
    Vec3 normal;           // box face normal (outward)
    u32 box = 0;           // index into the boxes
    u8 group = kHitGeneric;
};

// Nearest box hit by the segment start -> end (a ray, boundary inclusive).
// Ties go to the lowest box index (the head comes first). Returns false
// when nothing is hit.
bool trace_hitboxes(Vec3 start, Vec3 end, const CharacterHitbox* boxes, u32 count, HitboxHit* out);

// ===============================================================================================
// Model hit boxes (Spike D, PROJECT_PLAN 8.7, 9.6; docs/design/spells.md 6)
// ===============================================================================================
//
// The spell system traces oriented boxes taken from the character model's
// hit box table (content/models/characters/blockout.gqc: 16 boxes on 15
// bones) posed by a coarse movement state: Idle, Run or Crouch. The model-
// space boxes of each pose are computed ONCE when the model is loaded
// (engine/anim samples the idle / run / crouch_idle clips at t = 0), so the
// per-tick work is a yaw rotation and a translation of 16 boxes:
// deterministic, allocation free and identical on client and server.
//
// Source of the boxes:
//   * load_from_model(): a compiled .gmdl (models/characters/blockout.gmdl
//     through the VFS on the server; engine/anim API).
//   * load_builtin(): the same numbers compiled in (derived from
//     blockout.gqc + the gmdl clips; a test checks them against the gmdl
//     when it is available), used when no .gmdl can be read (tests,
//     dedicated servers without models).
//
// Model space: origin on the floor between the feet, +X forward, +Y left,
// +Z up (engine axes). A character's boxes are placed at its feet (the
// pmove hull bottom: origin.z + hull_mins.z) and rotated by its yaw.

inline constexpr u32 kMaxModelHitboxes = 20;

enum class HitboxPose : u8 { Idle = 0, Run = 1, Crouch = 2, Count = 3 };
inline constexpr u32 kHitboxPoseCount = 3;
const char* hitbox_pose_name(HitboxPose pose);

// Pose of a player from its movement state: crouched hull (or a ground crouch
// at least half way down) -> Crouch; moving faster than kHitboxRunSpeed or
// airborne -> Run; otherwise Idle.
inline constexpr f32 kHitboxRunSpeed = 60.0f;
HitboxPose hitbox_pose_for_pmove(const PmoveState& pm);

// One model-space oriented box.
struct ModelHitbox {
    Vec3 center;
    Vec3 axes[3] = {Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)};
    Vec3 half_extents;
    u8 group = kHitGeneric;   // HitGroup
};

// World-space boxes of one character at one moment (what traces test).
struct CharacterHitboxSet {
    u32 count = 0;
    grim::Obb boxes[kMaxModelHitboxes];
    u8 groups[kMaxModelHitboxes] = {};
    Vec3 mins;                // bounds of every box (broad phase)
    Vec3 maxs;
};

class CharacterHitboxModel {
public:
    // The compiled-in blockout table (see above).
    void load_builtin();
    // Poses the model's hit boxes with its "idle", "run" and "crouch_idle"
    // clips (bind pose when a clip is missing). Fails when the model has no
    // hit boxes or more than kMaxModelHitboxes.
    grim::Status load_from_model(const grim::Model& model);

    bool loaded() const { return count_ > 0; }
    bool from_model() const { return from_model_; }
    u32 count() const { return count_; }
    const ModelHitbox& box(HitboxPose pose, u32 i) const {
        return boxes_[static_cast<u32>(pose) < kHitboxPoseCount ? static_cast<u32>(pose) : 0][i < count_ ? i : 0];
    }
    // xxHash64 of every box (server and client must use the same table).
    u64 hash() const;

    // World-space boxes of a character standing with its feet at `feet`, facing `yaw_degrees`.
    void place(HitboxPose pose, Vec3 feet, f32 yaw_degrees, CharacterHitboxSet& out) const;

private:
    ModelHitbox boxes_[kHitboxPoseCount][kMaxModelHitboxes];
    u32 count_ = 0;
    bool from_model_ = false;
};

// Nearest box of `set` hit by the segment start -> end; every box is grown
// by `inflate` units on each axis (projectile radius, melee hull). Ties go to
// the lowest box index. `out->box` indexes set.boxes, `out->normal` is the
// world-space face normal.
bool trace_hitbox_set(Vec3 start, Vec3 end, const CharacterHitboxSet& set, f32 inflate, HitboxHit* out);

}  // namespace game
