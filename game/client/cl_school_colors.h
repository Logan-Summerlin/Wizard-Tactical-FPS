// School colours: the one place in the client that says which colour each spell school shows on the HUD (the signature
// slot). The effects of content/defs/fx.gdf and the held items use the same palette in their own data.
#pragma once

#include "engine/render/draw2d.h"
#include "game/shared/spell_defs.h"

namespace game {

// The school's colour as 8-bit sRGB (HUD text and bars).
grim::Rgba8 school_ui_color(SpellSchool school);

}  // namespace game
