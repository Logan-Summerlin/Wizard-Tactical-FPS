// Character hit boxes for Phase 1. Arms are offset to the character's sides by its yaw (their AABB is the rotated box's
// AABB). Pure functions (deterministic, no allocation), shared by the server's GameWorld::trace_shot and any
// client-side debug drawing.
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
    Vec3 mins;  // world space
    Vec3 maxs;
    u8 group = kHitGeneric;  // HitGroup
};

// Fills `out` (capacity kMaxCharacterHitboxes) for a character at `origin` (hull centre) with the given hull and
// ground-duck progress. Order: head, chest, left arm, right arm, stomach, legs. Returns the count.
u32 character_hitboxes(Vec3 origin, f32 yaw_degrees, Vec3 hull_mins, Vec3 hull_maxs, f32 duck_amount,
                       CharacterHitbox* out);

struct HitboxHit {
    f32 fraction = 1.0f;  // along start -> end
    Vec3 normal;          // box face normal (outward)
    u32 box = 0;          // index into the boxes
    u8 group = kHitGeneric;
};

// Nearest box hit by the segment start -> end (a ray, boundary inclusive). Ties go to the lowest box index (the head
// comes first). Returns false when nothing is hit.
bool trace_hitboxes(Vec3 start, Vec3 end, const CharacterHitbox* boxes, u32 count, HitboxHit* out);

// ---- Model hit boxes ----
// The spell system traces oriented boxes taken from the character model's hit box table
// (content/models/characters/blockout.gqc: 16 boxes on 15 bones) posed by a coarse movement state: Idle, Run or Crouch.

inline constexpr u32 kMaxModelHitboxes = 20;

enum class HitboxPose : u8 { Idle = 0, Run = 1, Crouch = 2, Count = 3 };
inline constexpr u32 kHitboxPoseCount = 3;
const char* hitbox_pose_name(HitboxPose pose);

// Pose of a player from its movement state: crouched hull (or a ground crouch at least half way down) -> Crouch; moving
// faster than kHitboxRunSpeed or airborne -> Run; otherwise Idle.
inline constexpr f32 kHitboxRunSpeed = 60.0f;
HitboxPose hitbox_pose_for_pmove(const PmoveState& pm);

// One model-space oriented box.
struct ModelHitbox {
    Vec3 center;
    Vec3 axes[3] = {Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)};
    Vec3 half_extents;
    u8 group = kHitGeneric;  // HitGroup
};

// World-space boxes of one character at one moment (what traces test).
struct CharacterHitboxSet {
    u32 count = 0;
    grim::Obb boxes[kMaxModelHitboxes];
    u8 groups[kMaxModelHitboxes] = {};
    Vec3 mins;  // bounds of every box (broad phase)
    Vec3 maxs;
};

class CharacterHitboxModel {
public:
    // The compiled-in blockout table (see above).
    void load_builtin();
    // Poses the model's hit boxes with its "idle", "run" and "crouch_idle" clips (bind pose when a clip is missing).
    // Fails when the model has no hit boxes or more than kMaxModelHitboxes.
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

// Nearest box of `set` hit by the segment start -> end; every box is grown by `inflate` units on each axis (projectile
// radius, melee hull). Ties go to the lowest box index.
bool trace_hitbox_set(Vec3 start, Vec3 end, const CharacterHitboxSet& set, f32 inflate, HitboxHit* out);

}  // namespace game
