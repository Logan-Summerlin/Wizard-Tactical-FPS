// School colours (PROJECT_PLAN 9.14; docs/design/spell-list-v1.md "Schools and colours"): the
// one place in the client that says which colour each spell school shows, for the HUD (the
// signature slot) and the crystals of the held foci. Fire orange-red, Frost cyan-white, Storm
// electric blue-white, Arcane violet, Death sickly green, Wind pale green; Martial (steel,
// arrows) and no school are a neutral parchment white. The effects of content/defs/fx.gdf use
// the same palette in their own data.
#pragma once

#include "engine/core/math.h"
#include "engine/render/draw2d.h"
#include "game/shared/spell_defs.h"

namespace game {

// The school's colour as 8-bit sRGB (HUD text and bars).
grim::Rgba8 school_ui_color(SpellSchool school);
// The same colour as 0..1 floats (model tints, the team-colour input of a held focus).
grim::Vec3 school_color(SpellSchool school);

}  // namespace game
