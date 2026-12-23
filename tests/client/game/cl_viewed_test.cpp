// Whose hands the first-person view shows (game/client/cl_viewed.h).
#include "doctest.h"

#include "game/client/cl_local.h"
#include "game/client/cl_viewed.h"
#include "game/shared/effect_events.h"

namespace {

using namespace game;

constexpr u32 kOwn = 1;
constexpr u32 kMate = 2;

// A frame of the own player holding `own_item` beside a teammate holding `mate_item`.
struct Scene {
    ItemTable items;
    EntityState mate;
    ClientFrame frame;

    Scene() {
        items.load_builtin();
        mate.number = kMate;
        mate.type = static_cast<u8>(EntityType::Player);
        mate.held_item = item("stormcaller_staff");
        mate.velocity = grim::Vec3(120.0f, 0.0f, 0.0f);
        mate.effect_bits = kEfOnGround;
        frame.items = &items;
        frame.has_player = true;
        frame.own_entity = kOwn;
        frame.player.alive = 1;
        frame.player.inventory[0] = item("fireball_staff");
        frame.player.inventory_count = 1;
        frame.player.spell.charges[0] = 5;
        frame.entities = grim::Span<const EntityState>(&mate, 1);
    }
    u16 item(const char* name) const { return static_cast<u16>(items.find_id(name) + 1); }
    void die_and_spectate() {
        frame.player.alive = 0;
        frame.spectated = kMate;
    }
};

}  // namespace

TEST_CASE("viewed character: the own player's held item and recharge") {
    Scene s;
    ViewedCharacter v = viewed_character(s.frame);
    CHECK(v.entity == kOwn);
    CHECK(v.item == s.item("fireball_staff"));
    CHECK(v.recharge_seconds == 0.0f);
    CHECK_FALSE(v.recharge_due);

    s.frame.server_tick = 1000;
    s.frame.player.spell.recharge_end_tick = 1000 + grim::kTickRate * 2;
    v = viewed_character(s.frame);
    CHECK(v.recharge_seconds == doctest::Approx(2.0f));

    s.frame.player.spell.recharge_end_tick = 0;
    s.frame.player.spell.charges[0] = 0;
    s.frame.player.spell.reserve[0] = 5;
    CHECK(viewed_character(s.frame).recharge_due);
}

// Regression (2026-12-23, playtest): the first-person view drew the own player's item only, so a
// dead player saw a spectated teammate's view without any hands or weapon.
TEST_CASE("viewed character: a dead player sees the spectated teammate's item") {
    Scene s;
    s.die_and_spectate();
    const ViewedCharacter v = viewed_character(s.frame);
    CHECK(v.entity == kMate);
    CHECK(v.item == s.item("stormcaller_staff"));
    CHECK(v.velocity.x == 120.0f);
    CHECK(v.on_ground);
}

TEST_CASE("viewed character: nobody's hands when dead, in the free camera or without a target") {
    Scene s;
    s.frame.player.alive = 0;
    CHECK(viewed_character(s.frame).entity == 0);

    s.die_and_spectate();
    s.mate.effect_bits |= kEfDead;
    CHECK(viewed_character(s.frame).entity == 0);

    s.mate.effect_bits = kEfOnGround;
    s.frame.first_person = false;
    CHECK(viewed_character(s.frame).entity == 0);

    s.frame.first_person = true;
    s.frame.entities = {};
    CHECK(viewed_character(s.frame).entity == 0);
}
