// Team colours (decision D-40, PREALPHA_PLAN §5): the one place that says
// which colour marks the Covenant and which the Wardens, for the model's team
// mask, the character's rim light and every team-coloured piece of the HUD
// and the menus (scoreboard, kill feed, radar, round and match banners, the
// plant and Seal progress).
//
// The Covenant is dark (black, dark red, dark blue) and the Wardens light
// (white, gold, light blue), so the two teams differ in brightness first and
// in hue second: crimson against sky blue. The UI variants are tuned for text
// and dots on the HUD's dark panels (rgb 12, 12, 16): crimson itself would
// only reach a 2.3:1 contrast there, its lighter UI variant reaches 5.6:1 and
// sky blue 10.8:1 (WCAG 2 contrast ratio; 4.5:1 is the bar for small text).
// White text on sky blue would only reach 1.8:1: a team-coloured fill under
// white text must use a darker sky (no such fill exists today).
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

// The rim light of `team`'s characters (PREALPHA_PLAN §5 "Outline and rim":
// the colour of the outline shell's contrast): a blue-white edge round the
// light Wardens, a bright crimson edge round the dark Covenant. Black (no rim)
// for kTeamNone.
grim::Vec3 team_rim_color(grim::u8 team);

// HUD and menu colour of `team` (text, radar dots) on the dark panels; light
// grey for kTeamNone.
grim::Rgba8 team_ui_color(grim::u8 team);

}  // namespace game
