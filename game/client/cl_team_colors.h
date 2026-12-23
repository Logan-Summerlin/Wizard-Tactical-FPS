// Team colours: the one place that says which colour marks the Covenant and which the Wardens, for the model's team
// mask, the character's rim light and every team-coloured piece of the HUD and the menus (scoreboard, kill feed, radar,
// round and match banners, the plant and Seal progress).
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/draw2d.h"

namespace game {

// Team mask colours of the models (multipurpose map B channel, model.glsl):
// display values, multiplied into the albedo.
inline constexpr grim::Vec3 kCrimson = grim::Vec3(0.60f, 0.08f, 0.10f);
inline constexpr grim::Vec3 kSkyBlue = grim::Vec3(0.55f, 0.78f, 0.98f);

// The mask colour of `team`'s models; a neutral grey for kTeamNone.
grim::Vec3 team_mask_color(grim::u8 team);

// The rim light of `team`'s characters: a blue-white edge round the light Wardens, a bright crimson edge round the dark
// Covenant. Black (no rim) for kTeamNone.
grim::Vec3 team_rim_color(grim::u8 team);

// HUD and menu colour of `team` (text, radar dots) on the dark panels; light
// grey for kTeamNone.
grim::Rgba8 team_ui_color(grim::u8 team);

}  // namespace game
