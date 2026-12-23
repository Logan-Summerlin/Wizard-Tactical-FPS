// Whose hands the first-person view shows (game/client/cl_viewed.h).
#include "game/client/cl_viewed.h"

#include "doctest.h"

#include "game/client/cl_local.h"
#include "game/shared/effect_events.h"

namespace {

using namespace game;

constexpr u32 kOwn = 1;
constexpr u32 kMate = 2;

// The own player holds a fire staff beside a running teammate with a storm staff.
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
    ViewedCharacter viewed() const { return viewed_character(frame); }
};

}  // namespace

TEST_CASE("viewed character: the own player's held item and recharge") {
    Scene s;
    const ViewedCharacter v = s.viewed();
    CHECK((v.entity == kOwn && v.item == s.item("fireball_staff") && v.recharge_seconds == 0.0f && !v.recharge_due));
    s.frame.server_tick = 1000;
    s.frame.player.spell.recharge_end_tick = 1000 + grim::kTickRate * 2;
    CHECK(s.viewed().recharge_seconds == doctest::Approx(2.0f));
    s.frame.player.spell.recharge_end_tick = 0;
    s.frame.player.spell.charges[0] = 0;
    s.frame.player.spell.reserve[0] = 5;
    CHECK(s.viewed().recharge_due);
}

TEST_CASE("viewed character: a dead player sees the living teammate they spectate, or nobody's hands") {
    Scene s;
    s.frame.player.alive = 0;
    CHECK(s.viewed().entity == 0);
    s.frame.spectated = kMate;
    const ViewedCharacter v = s.viewed();
    CHECK((v.entity == kMate && v.item == s.item("stormcaller_staff") && v.velocity.x == 120.0f && v.on_ground));
    s.frame.first_person = false;
    CHECK(s.viewed().entity == 0);
    s.frame.first_person = true;
    s.mate.effect_bits |= kEfDead;
    CHECK(s.viewed().entity == 0);
    s.frame.entities = {};
    CHECK(s.viewed().entity == 0);
}
