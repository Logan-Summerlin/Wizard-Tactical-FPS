// Team colours (see cl_team_colors.h).
#include "game/client/cl_team_colors.h"

#include "game/shared/game_types.h"

namespace game {
namespace {

constexpr grim::Vec3 kNeutralMask = grim::Vec3(0.6f, 0.6f, 0.6f);
constexpr grim::Vec3 kCovenantRim = grim::Vec3(1.00f, 0.22f, 0.24f);
constexpr grim::Vec3 kWardensRim = grim::Vec3(0.45f, 0.62f, 1.00f);

// Sky blue is light enough for text as it is; crimson is lifted toward a
// light red so it reads on the dark panels (contrast in the header).
grim::Rgba8 ui_from(grim::Vec3 c) {
    return grim::rgba8(static_cast<grim::u8>(c.x * 255.0f + 0.5f), static_cast<grim::u8>(c.y * 255.0f + 0.5f),
                       static_cast<grim::u8>(c.z * 255.0f + 0.5f));
}
constexpr grim::Rgba8 kCrimsonUi = grim::rgba8(240, 80, 88);
constexpr grim::Rgba8 kNeutralUi = grim::rgba8(240, 240, 240);

}  // namespace

grim::Vec3 team_mask_color(grim::u8 team) {
    if (team == kTeamCovenant) return kCrimson;
    if (team == kTeamWardens) return kSkyBlue;
    return kNeutralMask;
}

grim::Vec3 team_rim_color(grim::u8 team) {
    if (team == kTeamCovenant) return kCovenantRim;
    if (team == kTeamWardens) return kWardensRim;
    return grim::Vec3();
}

grim::Rgba8 team_ui_color(grim::u8 team) {
    if (team == kTeamCovenant) return kCrimsonUi;
    if (team == kTeamWardens) return ui_from(kSkyBlue);
    return kNeutralUi;
}

}  // namespace game
