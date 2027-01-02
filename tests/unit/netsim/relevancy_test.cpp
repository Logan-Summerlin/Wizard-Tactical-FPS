// What one client is told of the world (game/server/sv_relevancy.h), asked directly: the state of the others, and every
// kind of event that could give an enemy away.
#include <doctest.h>

#include <memory>
#include <vector>

#include "game/server/sv_relevancy.h"
#include "game/shared/damage.h"
#include "game/shared/effect_events.h"
#include "game/shared/sunder.h"
#include "netsim_test_util.h"
#include "unit/game/game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

constexpr u32 kReader = 0, kMate = 1, kHidden = 2, kOpen = 3;

// Everything is in the PVS of everything: only the wall at x = 0 hides.
std::vector<u8> one_cluster() {
    MapBuilder b;
    b.room(Vec3(-2048, -512, 0), Vec3(2048, 512, 256));
    b.world_box(Vec3(-16, -512, 0), Vec3(16, 512, 256));
    for (int i = 0; i < 4; ++i) b.spawn(Vec3(-600.0f + 100.0f * static_cast<f32>(i), 0, 40));
    return b.build();
}

PlacedEvent placed(const GameWorld& w, const GameEvent& e) { return {e, w.bsp().cluster_for_point(e.position)}; }

// The reader and a teammate west of a wall; one enemy right behind it, another west of it in the open.
struct Room {
    std::unique_ptr<GameWorld> w;
    std::unique_ptr<Relevancy> relevancy = std::make_unique<Relevancy>();

    explicit Room(u8 reader_team = kTeamWardens, const std::vector<u8>& map = one_cluster()) {
        w = gtest::make_world(map);
        const u8 other = reader_team == kTeamWardens ? u8{kTeamCovenant} : u8{kTeamWardens};
        REQUIRE(w->add_player("reader", reader_team, false, 0) == 0);
        REQUIRE(w->add_player("mate", reader_team, false, 1) == 1);
        REQUIRE(w->add_player("hidden", other, false, 2) == 2);
        REQUIRE(w->add_player("open", other, false, 3) == 3);
        gtest::run(*w, -1, UserCmd{}, 2);
        gtest::place(*w, kReader, Vec3(-400, 0, 40));
        gtest::place(*w, kMate, Vec3(-500, 100, 40));
        gtest::place(*w, kHidden, Vec3(200, 0, 40));
        gtest::place(*w, kOpen, Vec3(-200, 200, 40));
        relevancy->reset(*w);
        look();
    }
    // Asks for the reader's client; the teleport bits of the spawns are gone after a tick.
    void look() {
        gtest::run(*w, -1, UserCmd{}, 1);
        PlayerState ps;
        REQUIRE(w->fill_player_state(kReader, ps));
        relevancy->begin_tick(*w, true, true);
        relevancy->view_as(*w, &ps);
    }
    const EntityState* told(u32 slot) const {
        for (const SnapshotEntity& e : relevancy->entities()) {
            if (e.number == GameWorld::player_entity_index(slot)) return &e.state;
        }
        return nullptr;
    }
    EntityHandle handle(u32 slot) const { return w->player_handle(slot); }
    Vec3 place_of(u32 slot) const { return w->player(slot)->pm.origin; }
    bool tell(const GameEvent& e, GameEvent* out) const { return relevancy->tell_event(*w, placed(*w, e), out); }
};

GameEvent event_of(GameEventType type, EntityHandle entity, Vec3 at = Vec3()) {
    GameEvent e{};
    e.type = type;
    e.entity = entity;
    e.position = at;
    return e;
}

}  // namespace

TEST_CASE("relevancy: only the enemies a player could see are told, and spotted ones as a dot on the radar") {
    const Room r;
    CHECK(r.told(kReader) == nullptr);  // the own player comes as the PlayerState
    GameEvent own;
    CHECK(r.tell(event_of(GameEventType::Footstep, r.handle(kReader)), &own));
    CHECK(r.told(kMate) != nullptr);
    CHECK(r.told(kOpen) != nullptr);
    CHECK(r.told(kHidden) == nullptr);

    Room spotted;
    EntityState truth;
    REQUIRE(spotted.w->fill_entity_state(GameWorld::player_entity_index(kHidden), truth));
    spotted.w->entity(spotted.handle(kHidden))->mode_bits |= mode_bit_spotted_by(kTeamWardens);
    spotted.w->entity(spotted.handle(kHidden))->velocity = Vec3(250, 0, 0);
    spotted.look();
    const EntityState* dot = spotted.told(kHidden);
    REQUIRE(dot != nullptr);
    CHECK(dot->origin != truth.origin);
    CHECK(length(dot->origin - truth.origin) < 32.0f);
    CHECK(dot->velocity == Vec3());
    CHECK(dot->angles[1] == 0.0f);
}

TEST_CASE("relevancy: which command cast a spell is told to the caster only") {
    const Room r;
    GameEvent out;
    GameEvent cast = event_of(GameEventType::Spell, r.handle(kReader), r.place_of(kReader));
    cast.flags = kSpellEvCast;
    cast.command = 4711;
    REQUIRE(r.tell(cast, &out));
    CHECK(out.command == 4711);
    cast.entity = r.handle(kOpen);
    cast.position = r.place_of(kOpen);
    REQUIRE(r.tell(cast, &out));
    CHECK(out.command == 0);
}

TEST_CASE("relevancy: a client without a player is told of what never moves by itself, and of nobody") {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.spawn(Vec3(0, 0, 40));
    b.entity("func_door", b.model_box(Vec3(200, 200, 0), Vec3(216, 300, 128)), "angle -1");
    const auto w = gtest::make_world(b.build());
    REQUIRE(w->add_player("somebody", kTeamWardens, false, 0) == 0);
    gtest::run(*w, -1, UserCmd{}, 2);
    const auto relevancy = std::make_unique<Relevancy>();
    relevancy->reset(*w);
    relevancy->begin_tick(*w, true, true);
    relevancy->view_as(*w, nullptr);
    REQUIRE(relevancy->entities().size() == 1);
    CHECK(relevancy->entities()[0].state.brush_model > 0);
    GameEvent out;
    GameEvent step = event_of(GameEventType::Footstep, w->player_handle(0), Vec3(0, 0, 40));
    step.iparam = 1;
    CHECK_FALSE(relevancy->tell_event(*w, placed(*w, step), &out));
}

TEST_CASE("relevancy: a client is not told that the other side has spotted its player") {
    Room r;
    PlayerState ps;
    REQUIRE(r.w->fill_player_state(kReader, ps));
    r.w->entity(r.handle(kMate))->mode_bits = kMbSpottedByCovenant | kMbMarkedByCovenant;
    r.w->entity(r.handle(kOpen))->mode_bits = kMbSpottedByCovenant | kMbSpottedByWardens;
    r.relevancy->begin_tick(*r.w, true, true);
    r.relevancy->view_as(*r.w, &ps);
    CHECK(r.told(kReader) == nullptr);
    REQUIRE(r.told(kMate));
    CHECK(r.told(kMate)->mode_bits == 0);
    REQUIRE(r.told(kOpen));
    CHECK(r.told(kOpen)->mode_bits == kMbSpottedByWardens);
}

TEST_CASE("relevancy: money, plants and seals are told to the side they belong to") {
    for (const u8 team : {u8{kTeamWardens}, u8{kTeamCovenant}}) {
        CAPTURE(team);
        const Room r(team);
        const auto tells = [&](ModeEventKind kind, u32 slot) {
            GameEvent e = event_of(GameEventType::Mode, r.handle(slot), r.place_of(slot)), out;
            e.flags = static_cast<u8>(kind);
            return r.tell(e, &out);
        };
        for (const ModeEventKind own :
             {ModeEventKind::Reward, ModeEventKind::Bought, ModeEventKind::Sold, ModeEventKind::BuyRefused}) {
            CHECK(tells(own, kReader));
            CHECK_FALSE(tells(own, kMate));
            CHECK_FALSE(tells(own, kOpen));
        }
        for (const ModeEventKind side :
             {ModeEventKind::PlantStart, ModeEventKind::PlantCancel, ModeEventKind::SealCancel}) {
            CHECK(tells(side, kMate));
            CHECK_FALSE(tells(side, kOpen));
            CHECK_FALSE(tells(side, kHidden));
        }
        CHECK(tells(ModeEventKind::SeedTaken, kMate) == (team == kTeamCovenant));
        CHECK(tells(ModeEventKind::SealStart, kHidden) == (team == kTeamCovenant));  // the warning
    }
}

TEST_CASE("relevancy: where the Seed was planted is told to the Wardens near it only") {
    const Room r(kTeamWardens, netsim_test::build_two_room_map());
    GameEvent out, e = event_of(GameEventType::Mode, r.handle(kHidden), Vec3(3900, 0, 40));
    e.flags = static_cast<u8>(ModeEventKind::Planted);
    e.iparam = 1;
    REQUIRE(r.tell(e, &out));
    CHECK(out.iparam == 1);  // at which Nexus
    CHECK(out.position == Vec3());
    CHECK_FALSE(out.entity.valid());
    e.position = Vec3(-300, 0, 40);
    REQUIRE(r.tell(e, &out));
    CHECK(out.position == e.position);
}

TEST_CASE("relevancy: how much a hit hurt is told to its victim only") {
    const Room r;
    const auto hit = [&](u32 victim, u32 attacker) {
        GameEvent e = event_of(GameEventType::DamageTaken, r.handle(victim), r.place_of(victim));
        e.other = r.handle(attacker);
        e.fparam = 57.0f;
        e.fparam2 = 12.0f;
        e.iparam = 3 | (kDmgEvHeadshot << 8);
        e.normal = Vec3(1, 0, 0);
        return e;
    };
    GameEvent out;
    REQUIRE(r.tell(hit(kReader, kHidden), &out));
    CHECK(out.fparam == 57.0f);
    // The one who hit learns that, and where on the body (the hit marker); not what is left of the enemy.
    REQUIRE(r.tell(hit(kHidden, kReader), &out));
    CHECK(out.fparam == 0.0f);
    CHECK(out.fparam2 == 0.0f);
    CHECK((out.iparam >> 8) == kDmgEvHeadshot);
    // Who fights whom behind the wall is a cry from about there.
    REQUIRE(r.tell(hit(kHidden, kMate), &out));
    CHECK(out.fparam == 0.0f);
    CHECK((out.iparam >> 8) == kDmgEvHeadshot);
    CHECK(out.position != r.place_of(kHidden));
    CHECK(length(out.position - r.place_of(kHidden)) < 64.0f);
}

TEST_CASE("relevancy: sounds behind a wall have no name, and end where nobody can hear them") {
    const Room r;
    GameEvent out;
    for (const GameEventType type : {GameEventType::Footstep, GameEventType::Jump, GameEventType::Land,
                                     GameEventType::Water, GameEventType::ItemPickup, GameEventType::ItemDrop}) {
        CAPTURE(static_cast<int>(type));
        GameEvent e = event_of(type, r.handle(kHidden), r.place_of(kHidden));
        e.iparam = 1;
        REQUIRE(r.tell(e, &out));
        CHECK_FALSE(out.entity.valid());
        CHECK(out.position != e.position);
        e.position = Vec3(1900, 0, 40);
        CHECK_FALSE(r.tell(e, &out));
        // In the open it is the enemy's own sound, exactly there.
        e = event_of(type, r.handle(kOpen), r.place_of(kOpen));
        e.iparam = 1;
        REQUIRE(r.tell(e, &out));
        CHECK(out.entity == r.handle(kOpen));
        CHECK(out.position == e.position);
    }
    // A teleport, a new life and an empty focus make no sound through a wall.
    CHECK_FALSE(r.tell(event_of(GameEventType::Teleport, r.handle(kHidden), r.place_of(kHidden)), &out));
    CHECK_FALSE(r.tell(event_of(GameEventType::Spawn, r.handle(kHidden), r.place_of(kHidden)), &out));
    GameEvent dry = event_of(GameEventType::Spell, r.handle(kOpen), r.place_of(kOpen));
    dry.flags = kSpellEvDryFire;
    CHECK_FALSE(r.tell(dry, &out));
}

TEST_CASE("relevancy: a hit on a body behind a wall sparks only for the one who cast") {
    const Room r;
    GameEvent out, e = event_of(GameEventType::Impact, r.handle(kHidden), r.place_of(kHidden));
    e.other = r.handle(kMate);
    e.fparam = 40.0f;
    CHECK_FALSE(r.tell(e, &out));
    e.other = r.handle(kReader);
    REQUIRE(r.tell(e, &out));
    CHECK(out.fparam == 0.0f);
}

TEST_CASE("character sight: a wall hides, a pillar's edge does not, and an answer ends with a teleport") {
    Room r;
    CharacterSight& sight = r.relevancy->sight();
    const u32 hidden = GameWorld::player_entity_index(kHidden), open = GameWorld::player_entity_index(kOpen);
    CHECK(sight.may_see(*r.w, kReader, open));
    CHECK_FALSE(sight.may_see(*r.w, kReader, hidden));
    // The enemy changes places: the answers of the ticks before are void at once.
    gtest::place(*r.w, kHidden, Vec3(-300, -100, 40));
    gtest::place(*r.w, kOpen, Vec3(600, 0, 40));
    r.w->entity(r.handle(kHidden))->flags |= kEntTeleported;
    r.w->entity(r.handle(kOpen))->flags |= kEntTeleported;
    CHECK(sight.may_see(*r.w, kReader, hidden));
    CHECK_FALSE(sight.may_see(*r.w, kReader, open));
}
