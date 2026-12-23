// Bot sight (game/server/bot_director.h bot_can_see, bots.md 3): a clear
// line to the head, chest or feet inside the field of view; walls hide,
// so does looking the other way and blindness; the director's per-bot
// sight follows.
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"
#include "game/server/sv_combat.h"

using namespace game;
using btest::BotSim;

namespace {

void face(GameWorld& w, u32 slot, f32 yaw) {
    PlayerComponent* p = w.player(slot);
    REQUIRE(p);
    usercmd_set_angles(p->last_cmd, grim::Angles(0.0f, yaw, 0.0f));
}

// Perception only: the director updates, the brains do not think (the views stay as set).
void perceive(BotSim& sim, u32 ticks) {
    for (u32 t = 0; t < ticks; ++t) {
        sim.director.update(*sim.w);
        sim.w->run_tick();
    }
}

}  // namespace

TEST_CASE("bot perception: field of view, walls and blindness") {
    BotSim sim;
    const u32 viewer = static_cast<u32>(sim.add("viewer", kTeamCovenant));
    const u32 target = static_cast<u32>(sim.add("target", kTeamWardens));
    GameWorld& w = *sim.w;
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 10));

    // In the open, 600 units ahead: seen.
    stest::place(w, viewer, Vec3(-600, 600, 40));
    stest::place(w, target, Vec3(0, 600, 40));
    face(w, viewer, 0.0f);
    CHECK(bot_can_see(w, *w.player(viewer), target));
    // Turned away (behind), or beyond the 120 degree field of view: not seen.
    face(w, viewer, 180.0f);
    CHECK_FALSE(bot_can_see(w, *w.player(viewer), target));
    face(w, viewer, 70.0f);
    CHECK_FALSE(bot_can_see(w, *w.player(viewer), target));
    face(w, viewer, 50.0f);
    CHECK(bot_can_see(w, *w.player(viewer), target));

    // The middle wall between them: not seen; past its end: seen again.
    stest::place(w, viewer, Vec3(-400, 0, 40));
    stest::place(w, target, Vec3(400, 0, 40));
    face(w, viewer, 0.0f);
    CHECK_FALSE(bot_can_see(w, *w.player(viewer), target));
    stest::place(w, target, Vec3(400, 800, 40));
    face(w, viewer, 45.0f);
    CHECK(bot_can_see(w, *w.player(viewer), target));

    // A blinded viewer sees nothing.
    PlayerComponent* v = w.player(viewer);
    v->status_end_tick[kStatusBlind] = w.tick() + 64;
    CHECK_FALSE(bot_can_see(w, *v, target));
    v->status_end_tick[kStatusBlind] = 0;

    // A dead target is not seen.
    w.player(target)->alive = false;
    CHECK_FALSE(bot_can_see(w, *w.player(viewer), target));
}

TEST_CASE("bot perception: the director's sight and team knowledge follow what bots see") {
    BotSim sim;
    const u32 viewer = static_cast<u32>(sim.add("viewer", kTeamCovenant));
    const u32 target = static_cast<u32>(sim.add("target", kTeamWardens));
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 10));
    GameWorld& w = *sim.w;
    stest::place(w, viewer, Vec3(-400, 0, 40));
    stest::place(w, target, Vec3(400, 0, 40));
    face(w, viewer, 0.0f);
    face(w, target, 180.0f);
    perceive(sim, 16);  // sight refreshes at ~10 Hz
    CHECK_FALSE(sim.director.sight(viewer).visible[target]);
    CHECK(sim.director.knowledge(kTeamCovenant).enemy[target].tick == 0);

    stest::place(w, target, Vec3(400, 600, 40));
    stest::place(w, viewer, Vec3(-400, 600, 40));
    face(w, viewer, 0.0f);
    face(w, target, 180.0f);
    perceive(sim, 16);
    CHECK(sim.director.sight(viewer).visible[target]);
    const EnemyInfo& known = sim.director.knowledge(kTeamCovenant).enemy[target];
    CHECK(known.seen);
    CHECK(known.tick > 0);
    CHECK(grim::length2d(known.pos - Vec3(400, 600, 0)) < 32.0f);
}

TEST_CASE("bot perception: fog hides a target until Thunder parts it") {
    BotSim sim;
    const u32 viewer = static_cast<u32>(sim.add("viewer", kTeamCovenant));
    const u32 target = static_cast<u32>(sim.add("target", kTeamWardens));
    REQUIRE(sim.until(MatchPhase::FreezeTime, 64 * 10));
    GameWorld& w = *sim.w;
    SpellWorld* sw = sv_spell_world(w);
    REQUIRE(sw);
    stest::place(w, viewer, Vec3(-600, 600, 40));
    stest::place(w, target, Vec3(0, 600, 40));
    face(w, viewer, 0.0f);
    REQUIRE(bot_can_see(w, *w.player(viewer), target));
    // A fog cloud between them (MVP M6): not seen.
    const ItemSpellDef* fog = sw->spells.item(static_cast<u32>(w.items().find_id("fog_scroll")));
    const ItemSpellDef* thunder = sw->spells.item(static_cast<u32>(w.items().find_id("thunder_rune")));
    REQUIRE(fog);
    REQUIRE(thunder);
    combat_go_off(*sw, kNullEntity, kNullEntity, *fog, Vec3(-300, 600, 0), Vec3(0, 0, 1));
    CHECK_FALSE(bot_can_see(w, *w.player(viewer), target));
    // Parted by a Thunder blast: seen through it.
    combat_go_off(*sw, kNullEntity, kNullEntity, *thunder, Vec3(-300, 900, 0), Vec3(0, 0, 1));
    CHECK(bot_can_see(w, *w.player(viewer), target));
}

// A room with three walls across the line of fire along +x, 800 apart in y: a low one (a parapet:
// only a head shows over it), a hanging one (only shins show under it) and a full one.
TEST_CASE("bot aim: a target behind low cover is shot where it shows") {
    const stest::SpellsOn spells;
    stest::MapBuilder b;
    b.room(Vec3(-1024, -1280, 0), Vec3(1024, 1280, 384));
    b.world_box(Vec3(-8, -900, 0), Vec3(8, -700, 58));   // parapet
    b.world_box(Vec3(-8, -100, 30), Vec3(8, 100, 384));  // hanging wall
    b.world_box(Vec3(-8, 700, 0), Vec3(8, 900, 384));    // full wall
    b.spawn(Vec3(-600, 0, 40), 0.0f);
    const std::unique_ptr<GameWorld> world = stest::make_world(b.build());
    GameWorld& w = *world;
    const u32 viewer = static_cast<u32>(w.add_player("viewer", kTeamCovenant, true));
    const u32 target = static_cast<u32>(w.add_player("target", kTeamWardens, true));
    const PlayerComponent& v = *w.player(viewer);
    const PlayerComponent& q = *w.player(target);
    const auto stand = [&](f32 y, f32 target_x) {
        stest::place(w, viewer, Vec3(-600, y, 40));
        stest::place(w, target, Vec3(target_x, y, 40));
    };
    const auto head = [&] { return bot_eye(q); };
    const auto chest = [&] { return q.pm.origin + Vec3(0, 0, 8); };
    const auto shins = [&] { return bot_feet(q) + Vec3(0, 0, 12); };

    // In the open: the point asked for.
    stand(400.0f, 40.0f);
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, true), head()));
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, false), chest()));
    // Behind the parapet the chest is hidden: the head, whichever was asked for (aiming at the chest,
    // bots shot the parapet of Mirewood Abbey's gallery until the round ran out).
    stand(-800.0f, 40.0f);
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, true), head()));
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, false), head()));
    // Under the hanging wall only the shins show.
    stand(0.0f, 40.0f);
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, true), shins()));
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, false), shins()));
    // Nothing shows behind the full wall: the point asked for (the aim stays where the target went).
    stand(800.0f, 40.0f);
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, true), head()));
    CHECK(grim::bit_equal(bot_aim_point(w, v, target, false), chest()));
}
