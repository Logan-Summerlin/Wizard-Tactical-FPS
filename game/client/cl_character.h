// Third-person characters of the game client: the per-entity animation state (cl_character_anim.h) fed from the
// replicated state and the game events, the layered pose with the aim pitch, and the held item drawn at the `focus`
// attachment. cl_view.cpp chooses the model and the colours and calls these; nothing here allocates per frame (fixed
// tables by entity number, static scratch poses).
#pragma once

#include "engine/anim/anim.h"
#include "engine/render/model.h"
#include "game/client/cl_character_anim.h"
#include "game/client/cl_local.h"

namespace game {

// The look of one character this frame (cl_view.cpp chooses it).
struct CharacterLook {
    grim::ModelHandle model;
    grim::Vec4 team_color;  // the model's team mask colour (a = 1 applies it)
    grim::Vec3 rim_color;
    u32 flags = 0;  // extra model flags (a Marked enemy: depth hack, fullbright)
};

// The game events a character shows: casts and melee swings (upper-body clips), a recharge's length, damage taken
// (flinch), the killing hit's direction (which death), a jump, and the sound of drawing another item.
void character_event(const ClientFrame& frame, const GameEvent& e);
// Advances the character's animation and draws it with its held item.
void character_draw(const ClientFrame& frame, const EntityState& es, f32 dt, const CharacterLook& look);
// The entity's presentation was dropped (it left the frame or is a new entity).
void character_forget(u32 entity);
// Reads defs/held.gdf again.
void character_reload_items();
// Loads the world models of all items if they are not loaded yet.
void character_preload(const ItemTable& items);
// Forgets every character (map change, demo start/stop).
void character_reset();
// Releases the items' world models and the held.gdf table.
void character_shutdown();

// The world model of an item (ItemTable id + 1), as a character holds it and as it lies on the ground: its grip at the
// origin, its shaft level. Not valid for an item that is never seen in a hand.
grim::ModelHandle item_model(const ClientFrame& frame, u32 item_plus_one);

// The layered pose of `anim` (base, then the upper layer over `upper_mask` with its weight) in
// `out`. Exposed for the tests of the pose assembly.
void character_pose(const grim::Model& model, const CharacterClips& clips, const CharacterAnim& anim,
                    const grim::BoneMask& upper_mask, grim::Pose& out);
// The clips of `model` by role, fallbacks resolved.
CharacterClips character_clips_of(const grim::Model& model);

}  // namespace game
