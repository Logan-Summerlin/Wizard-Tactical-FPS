// The school colour table (see cl_school_colors.h).
#include "game/client/cl_school_colors.h"

namespace game {

grim::Rgba8 school_ui_color(SpellSchool school) {
    switch (school) {
        case SpellSchool::Fire: return grim::rgba8(255, 120, 50);
        case SpellSchool::Frost: return grim::rgba8(160, 235, 255);
        case SpellSchool::Storm: return grim::rgba8(140, 185, 255);
        case SpellSchool::Arcane: return grim::rgba8(190, 130, 255);
        case SpellSchool::Death: return grim::rgba8(150, 230, 100);
        case SpellSchool::Wind: return grim::rgba8(175, 240, 205);
        case SpellSchool::Martial:
        case SpellSchool::None: break;
    }
    return grim::rgba8(230, 220, 190);
}

grim::Vec3 school_color(SpellSchool school) {
    const grim::Rgba8 c = school_ui_color(school);
    return grim::Vec3(static_cast<f32>(c.r) / 255.0f, static_cast<f32>(c.g) / 255.0f, static_cast<f32>(c.b) / 255.0f);
}

}  // namespace game
