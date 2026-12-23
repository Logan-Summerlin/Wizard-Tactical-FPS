// The team colours (game/client/cl_team_colors.h, decision D-40): the values, the light/dark
// split and the legibility of the HUD variants on the dark panels.
#include "doctest.h"

#include <cmath>

#include "game/client/cl_team_colors.h"
#include "game/shared/game_types.h"

namespace {

using namespace game;

double linear(double c) {
    c /= 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

// WCAG 2 relative luminance and contrast ratio.
double luminance(grim::Rgba8 c) { return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b); }
double contrast(grim::Rgba8 a, grim::Rgba8 b) {
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

}  // namespace

TEST_CASE("team colours: crimson for the Covenant, sky blue for the Wardens (D-40)") {
    const grim::Vec3 c = team_mask_color(kTeamCovenant);
    const grim::Vec3 w = team_mask_color(kTeamWardens);
    CHECK(c.x == doctest::Approx(0.60f));
    CHECK(c.y == doctest::Approx(0.08f));
    CHECK(c.z == doctest::Approx(0.10f));
    CHECK(w.x == doctest::Approx(0.55f));
    CHECK(w.y == doctest::Approx(0.78f));
    CHECK(w.z == doctest::Approx(0.98f));
    // Light against dark, not only a different hue (PREALPHA_PLAN §6).
    const auto luma = [](grim::Vec3 v) { return 0.299f * v.x + 0.587f * v.y + 0.114f * v.z; };
    CHECK(luma(w) > 2.5f * luma(c));
    // Minions have no team: no rim, a neutral mask.
    const grim::Vec3 none = team_rim_color(kTeamNone);
    CHECK(none.x == 0.0f);
    CHECK(none.y == 0.0f);
    CHECK(none.z == 0.0f);
    CHECK(team_rim_color(kTeamCovenant).x > 0.9f);  // bright crimson edge
    CHECK(team_rim_color(kTeamWardens).z > 0.9f);   // blue-white edge
}

TEST_CASE("team colours: the HUD variants are legible on the dark panels") {
    const grim::Rgba8 panel = grim::rgba8(12, 12, 16);
    for (grim::u8 team : {grim::u8{kTeamNone}, grim::u8{kTeamCovenant}, grim::u8{kTeamWardens}}) {
        CAPTURE(team);
        CHECK(contrast(team_ui_color(team), panel) >= 4.5);  // WCAG AA for small text
    }
    // The two teams' HUD colours are told apart by brightness too.
    CHECK(luminance(team_ui_color(kTeamWardens)) > 2.0 * luminance(team_ui_color(kTeamCovenant)));
}
