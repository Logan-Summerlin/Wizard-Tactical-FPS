// The Sunder rules module in a running world (game/server/sv_sunder*.cpp,
// docs/design/sunder.md): match start, kits and the seed carrier, buying and
// selling, kill rewards, plant, Seal with its checkpoint, damage interrupts,
// the eruption, eliminations (same-tick deaths), seed drops, pick-ups and
// returns, halftime and overtime, radar spotting through fog. The pure rules tables are in
// tests/unit/game/sunder_rules_test.cpp.
#include <doctest.h>

#include <cstdio>
#include <string>

#include "game/server/sv_combat.h"
#include "game/server/sv_sunder.h"
#include "game/server/sv_sunder_internal.h"
#include "spell_test_util.h"
#include "test_support.h"

using namespace game;
using stest::cmd;
using stest::MapBuilder;
using stest::place;

namespace {

constexpr f32 kNexusHalf = 256.0f;
const Vec3 kNexusCentre(0, 0, 40);
const Vec3 kLavaCentre(0, 800, 40);
// A timed portcullis at -y (160 tall: it rises 152 units, 0.475 s at 320 u/s).
const Vec3 kGateMins(-64, -900, 0);
const Vec3 kGateMaxs(64, -884, 160);

// A 4096 x 2048 room: Covenant spawns and buy zone at -x, Wardens at +x,
// Nexus A in the middle, a lava pool at +y, a timed portcullis at -y.
std::vector<u8> build_sunder_map() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 512));
    const u32 cov_zone = b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 nexus =
        b.model_box(Vec3(-kNexusHalf, -kNexusHalf, 0), Vec3(kNexusHalf, kNexusHalf, 128), grim::gbsp::kContentsNexus);
    b.world_box(Vec3(-128, 700, 0), Vec3(128, 900, 48), grim::gbsp::kContentsLava);
    const u32 gate = b.model_box(kGateMins, kGateMaxs);
    b.entity(MapBuilder::kv("classname", "func_portcullis") + MapBuilder::kv("model", "*" + std::to_string(gate)) +
             MapBuilder::kv("open_delay", "2") + MapBuilder::kv("speed", "320") + MapBuilder::kv("lip", "8"));
    b.entity(MapBuilder::kv("classname", "func_buyzone") + MapBuilder::kv("model", "*" + std::to_string(cov_zone)) +
             MapBuilder::kv("team", "1"));
    b.entity(MapBuilder::kv("classname", "func_buyzone") + MapBuilder::kv("model", "*" + std::to_string(war_zone)) +
             MapBuilder::kv("team", "2"));
    b.entity(MapBuilder::kv("classname", "func_nexus") + MapBuilder::kv("model", "*" + std::to_string(nexus)) +
             MapBuilder::kv("site", "A"));
    for (int i = 0; i < 5; ++i) {
        const f32 y = -400.0f + 200.0f * static_cast<f32>(i);
        b.entity(MapBuilder::kv("classname", "info_player_covenant") +
                 MapBuilder::kv("origin", MapBuilder::vec(Vec3(-1800, y, 40))) + MapBuilder::kv("angle", "0"));
        b.entity(MapBuilder::kv("classname", "info_player_warden") +
                 MapBuilder::kv("origin", MapBuilder::vec(Vec3(1800, y, 40))) + MapBuilder::kv("angle", "180"));
    }
    return b.build("sunder_test", 0x5A5A);
}

SunderRules short_rules() {
    SunderRules r;
    r.countdown_time = 0.5f;
    r.freeze_time = 1.0f;
    r.buy_time = 20.0f;
    r.round_time = 60.0f;
    r.round_end_delay = 0.5f;
    r.halftime_duration = 0.5f;
    r.overtime_intro = 0.5f;
    r.match_end_duration = 1.0f;
    r.rift_timer = 5.0f;
    return r;
}

// Registers the spells and Sunder systems, loads items.gdf and a Sunder world.
struct Sim {
    stest::SpellsOn spells;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    u32 mode_counts[static_cast<u32>(ModeEventKind::Count)] = {};
    u32 command = 0;
    UserCmd cmds[kMaxPlayers] = {};
    bool has_cmd[kMaxPlayers] = {};

    explicit Sim(const SunderRules& sr = short_rules(), u32 covenant = 2, u32 wardens = 2) {
        sv_sunder_init();
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
        cfg.rules.respawn_time = -1.0f;
        cfg.rules.sunder = sr;
        w = stest::make_world(build_sunder_map(), cfg, "sunder_test");
        for (u32 i = 0; i < covenant; ++i) REQUIRE(w->add_player("cov" + std::to_string(i), kTeamCovenant, false) >= 0);
        for (u32 i = 0; i < wardens; ++i) REQUIRE(w->add_player("war" + std::to_string(i), kTeamWardens, false) >= 0);
    }
    ~Sim() {
        w.reset();
        sv_spells_set_definitions_override({});
        sv_sunder_shutdown();
    }
    Sim(const Sim&) = delete;
    Sim& operator=(const Sim&) = delete;

    SunderState& s() { return w->sunder(); }
    PlayerComponent& p(u32 slot) {
        PlayerComponent* pc = w->player(slot);
        REQUIRE(pc);
        return *pc;
    }
    u16 item(const char* name) const {
        const i32 id = items.find_id(name);
        REQUIRE(id >= 0);
        return static_cast<u16>(id + 1);
    }
    u32 count(ModeEventKind k) const { return mode_counts[static_cast<u32>(k)]; }

    void set_cmd(u32 slot, const UserCmd& c) {
        cmds[slot] = c;
        has_cmd[slot] = true;
    }
    void clear_cmd(u32 slot) { has_cmd[slot] = false; }

    void step(u32 n = 1) {
        for (u32 t = 0; t < n; ++t) {
            for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
                if (!has_cmd[slot] || !w->player(slot)) continue;
                UserCmd c = cmds[slot];
                c.command_number = ++command;
                c.tick = w->tick();
                w->set_player_cmd(slot, c);
                cmds[slot].item_select = 0;  // a selection is one command
            }
            w->run_tick();
            for (const GameEvent& e : w->events()) {
                if (e.type == GameEventType::Mode && e.flags < static_cast<u32>(ModeEventKind::Count))
                    ++mode_counts[e.flags];
            }
        }
    }
    // Runs until `phase` (or fails after `max` ticks).
    void until(MatchPhase phase, u32 max = 20000) {
        for (u32 i = 0; i < max && s().phase != phase; ++i) step();
        REQUIRE(s().phase == phase);
    }
    void until_live() {
        until(MatchPhase::FreezeTime);
        until(MatchPhase::Live);
    }
    bool buy(u32 slot, const char* name) {
        const u32 before = count_now(ModeEventKind::Bought);
        w->player_action(slot, PlayerAction::Buy, item(name));
        return count_now(ModeEventKind::Bought) > before;
    }
    // Mode events pushed outside a tick (player_action) are in the open event list.
    u32 count_now(ModeEventKind k) {
        u32 n = mode_counts[static_cast<u32>(k)];
        for (const GameEvent& e : w->events())
            n += (e.type == GameEventType::Mode && e.flags == static_cast<u8>(k)) ? 1u : 0u;
        return n;
    }
    BuyRefusal last_refusal() {
        BuyRefusal r = BuyRefusal::None;
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(ModeEventKind::BuyRefused)) {
                r = static_cast<BuyRefusal>(e.iparam);
            }
        }
        return r;
    }
    // Selects the inventory item `id_plus_one` (one command) and lets the switch finish.
    void hold(u32 slot, u16 id_plus_one) {
        const i32 index = w->find_inventory_item(slot, static_cast<u16>(id_plus_one - 1u));
        REQUIRE(index >= 0);
        UserCmd c = has_cmd[slot] ? cmds[slot] : cmd(0.0f);
        c.item_select = static_cast<u8>(index + 1);
        set_cmd(slot, c);
        step(48);
        REQUIRE(p(slot).held_index == static_cast<u8>(index));
    }
    u32 carrier() {
        const i32 c = sunder_seed_carrier(*w);
        REQUIRE(c >= 0);
        return static_cast<u32>(c);
    }
    void kill(u32 slot) { REQUIRE(w->kill_player(slot)); }
    // Hits `victim` for `amount` with `item` as if `attacker` cast it.
    void hit(u32 attacker, u32 victim, f32 amount, const char* with) {
        DamageInfo info;
        info.amount = amount;
        info.attacker = w->player_handle(attacker);
        info.item = item(with);
        info.type = DamageType::Arcane;
        w->apply_damage(w->player_handle(victim), info);
    }
    // Plants at the Nexus with the current carrier (returns the planter).
    u32 plant() {
        const u32 c = carrier();
        place(*w, c, kNexusCentre);
        hold(c, item("rift_seed"));
        set_cmd(c, cmd(0.0f, 0.0f, 0, 0, kButtonUse));
        for (u32 i = 0; i < 400 && s().phase != MatchPhase::RiftPlanted; ++i) step();
        REQUIRE(s().phase == MatchPhase::RiftPlanted);
        clear_cmd(c);
        return c;
    }
};

// Slots: 0..covenant-1 Covenant, then Wardens.
constexpr u32 kCov0 = 0, kCov1 = 1, kWar0 = 2, kWar1 = 3;

}  // namespace

TEST_CASE("sunder world: the match starts after the countdown with kits, gold and one seed carrier") {
    Sim sim;
    CHECK(sim.s().phase == MatchPhase::Warmup);
    sim.until(MatchPhase::FreezeTime);
    CHECK(sim.s().round_number == 1);
    CHECK(sim.s().match_started == 1);
    char prefix[64];
    game_log_prefix(*sim.w, prefix, sizeof(prefix));
    CHECK(std::string(prefix).ends_with(" r1]"));  // game log lines name the round
    CHECK(sim.count(ModeEventKind::MatchStart) == 1);
    for (u32 slot = 0; slot < 4; ++slot) {
        INFO(slot);
        const PlayerComponent& p = sim.p(slot);
        CHECK(p.alive);
        CHECK(p.gold == 800);
        CHECK(sim.w->find_inventory_item(slot, static_cast<u16>(sim.item("dagger") - 1)) >= 0);
        const char* wand = p.team == kTeamCovenant ? "hex_wand" : "warden_wand";
        CHECK(sim.w->find_inventory_item(slot, static_cast<u16>(sim.item(wand) - 1)) >= 0);
    }
    const u32 c = sim.carrier();
    CHECK(sim.p(c).team == kTeamCovenant);
    u32 seeds = 0;
    for (u32 slot = 0; slot < 4; ++slot)
        seeds += sim.w->find_inventory_item(slot, static_cast<u16>(sim.item("rift_seed") - 1)) >= 0;
    CHECK(seeds == 1);
    sim.step();
    CHECK((sim.w->entities().at(GameWorld::player_entity_index(c)).mode_bits & kMbSeedCarrier) != 0);

    // The freeze time holds everyone in place and blocks casting.
    const Vec3 before = sim.p(kCov0).pm.origin;
    sim.set_cmd(kCov0, cmd(0.0f, 0.0f, 127, 0, kButtonCast));
    sim.step(20);
    CHECK(grim::length(sim.p(kCov0).pm.origin - before) < 0.5f);
    CHECK((sim.p(kCov0).mode_flags & kModeFrozen) != 0);
    CHECK((sim.p(kCov0).mode_flags & kModeCanBuy) != 0);
    sim.until(MatchPhase::Live);
    sim.step(20);
    CHECK(grim::length(sim.p(kCov0).pm.origin - before) > 10.0f);
    CHECK((sim.p(kCov0).mode_flags & kModeFrozen) == 0);
}

TEST_CASE("sunder world: buying and selling are validated by the server") {
    Sim sim;
    sim.until(MatchPhase::FreezeTime);
    sim.step();
    // Too expensive, the other side's item, not for sale (melee, the seed).
    CHECK_FALSE(sim.buy(kCov0, "frostshard_staff"));
    CHECK(sim.last_refusal() == BuyRefusal::NoGold);
    CHECK_FALSE(sim.buy(kCov0, "gale_staff"));
    CHECK(sim.last_refusal() == BuyRefusal::WrongSide);
    CHECK_FALSE(sim.buy(kWar0, "hellfire_censer"));
    CHECK(sim.last_refusal() == BuyRefusal::WrongSide);
    CHECK_FALSE(sim.buy(kCov0, "rift_seed"));
    CHECK(sim.last_refusal() == BuyRefusal::NotForSale);
    CHECK_FALSE(sim.buy(kCov0, "sealing_sigil"));
    CHECK(sim.last_refusal() == BuyRefusal::WrongSide);
    CHECK(sim.p(kCov0).gold == 800);

    // A utility (M6): 300, max_carry 1, sold back for the full price.
    REQUIRE(sim.buy(kCov0, "fog_scroll"));
    CHECK(sim.p(kCov0).gold == 500);
    CHECK(sim.w->find_inventory_item(kCov0, static_cast<u16>(sim.item("fog_scroll") - 1)) >= 0);
    CHECK_FALSE(sim.buy(kCov0, "fog_scroll"));
    CHECK(sim.last_refusal() == BuyRefusal::Full);
    sim.w->player_action(kCov0, PlayerAction::Sell, sim.item("fog_scroll"));
    CHECK(sim.p(kCov0).gold == 800);
    CHECK(sim.w->find_inventory_item(kCov0, static_cast<u16>(sim.item("fog_scroll") - 1)) < 0);

    // A ward: 650, once.
    REQUIRE(sim.buy(kCov0, "ward"));
    CHECK(sim.p(kCov0).gold == 150);
    CHECK(sim.p(kCov0).ward == doctest::Approx(100.0f));
    CHECK_FALSE(sim.buy(kCov0, "ward"));
    CHECK(sim.last_refusal() == BuyRefusal::AlreadyOwned);
    // Sold back in the freeze time for the full price.
    sim.w->player_action(kCov0, PlayerAction::Sell, sim.item("ward"));
    CHECK(sim.p(kCov0).gold == 800);
    CHECK(sim.p(kCov0).ward == doctest::Approx(0.0f));

    // A secondary replaces the free wand, which drops at the buyer's feet.
    REQUIRE(sim.buy(kWar0, "thunder_rod"));
    CHECK(sim.p(kWar0).gold == 100);
    CHECK(sim.w->find_inventory_item(kWar0, static_cast<u16>(sim.item("warden_wand") - 1)) < 0);
    CHECK(sim.w->dropped_items().size() >= 1);
    CHECK_FALSE(sim.buy(kWar0, "thunder_rod"));
    CHECK(sim.last_refusal() == BuyRefusal::AlreadyOwned);
    // The Sigil (Wardens only).
    sim.p(kWar1).gold = 2000;
    REQUIRE(sim.buy(kWar1, "sealing_sigil"));
    CHECK((sim.p(kWar1).mode_flags & kModeHasSigil) != 0);
    CHECK_FALSE(sim.buy(kWar1, "sealing_sigil"));
    // Ward + hood over a full ward costs the upgrade.
    REQUIRE(sim.buy(kWar1, "ward"));
    const u32 gold = sim.p(kWar1).gold;
    REQUIRE(sim.buy(kWar1, "ward_hood"));
    CHECK(sim.p(kWar1).gold == gold - 350);
    CHECK(sim.p(kWar1).has_hood);

    // Outside the buy zone.
    place(*sim.w, kCov1, Vec3(0, -600, 40));
    sim.step();
    CHECK_FALSE(sim.buy(kCov1, "ward"));
    CHECK(sim.last_refusal() == BuyRefusal::NotInZone);
    CHECK((sim.p(kCov1).mode_flags & kModeCanBuy) == 0);

    // Live: buying continues for the buy time, selling stops.
    sim.until(MatchPhase::Live);
    sim.step();
    REQUIRE(sim.buy(kCov0, "ward"));
    sim.w->player_action(kCov0, PlayerAction::Sell, sim.item("ward"));
    CHECK(sim.last_refusal() == BuyRefusal::NotBuyTime);
    sim.step(sunder_ticks(20.0f) + 1);
    CHECK_FALSE(sim.buy(kCov0, "hex_wand"));
    CHECK(sim.last_refusal() == BuyRefusal::NotBuyTime);
}

TEST_CASE("sunder world: kills pay the item's reward, the round pays income, elimination ends it") {
    Sim sim;
    sim.until_live();
    sim.hit(kCov0, kWar0, 500.0f, "hex_wand");
    CHECK_FALSE(sim.p(kWar0).alive);
    CHECK(sim.p(kCov0).gold == 800 + 300);
    CHECK(sim.p(kCov0).kills == 1);
    sim.step();
    CHECK(sim.s().phase == MatchPhase::Live);  // one Warden is still alive
    // The dagger pays 1,500; the 40-damage assist is credited.
    sim.hit(kCov1, kWar1, 50.0f, "hex_wand");
    sim.hit(kCov0, kWar1, 500.0f, "dagger");
    CHECK(sim.p(kCov0).gold == 800 + 300 + 1500);
    CHECK(sim.p(kCov1).assists == 1);
    sim.step();
    CHECK(sim.s().phase == MatchPhase::RoundEnd);
    CHECK(sim.s().result == RoundEndReason::Elimination);
    CHECK(sim.s().winner == kTeamCovenant);
    CHECK(sim.s().score[kTeamCovenant] == 1);
    CHECK(sim.p(kCov0).gold == 800 + 300 + 1500 + 3250);
    CHECK(sim.p(kWar0).gold == 800 + 1400);
    CHECK(sim.s().loss_level[kTeamWardens] == 1);
    CHECK(sim.s().loss_level[kTeamCovenant] == 0);
    CHECK(sim.p(kCov0).mvps == 1);

    // The next round: survivors keep their kit, the dead get the base kit.
    sim.until(MatchPhase::FreezeTime);
    CHECK(sim.s().round_number == 2);
    CHECK(sim.p(kWar0).alive);
    CHECK(sim.p(kWar0).inventory_count == 2);
}

TEST_CASE("sunder world: team kills cost gold; world deaths credit the last enemy within 5 s") {
    Sim sim;
    sim.until_live();
    sim.hit(kCov0, kCov1, 500.0f, "hex_wand");
    CHECK(sim.p(kCov0).gold == 800 - 300);
    CHECK(sim.p(kCov0).kills == 0);
    sim.step();
    // A Warden hurt by kCov0 then killed by the world: kCov0 gets the kill.
    sim.hit(kCov0, kWar0, 20.0f, "hex_wand");
    sim.step(64);
    sim.kill(kWar0);
    CHECK(sim.p(kCov0).kills == 1);
    CHECK(sim.p(kCov0).gold == 800 - 300 + 300);
}

TEST_CASE("sunder world: both last players dying on the same tick without a plant: the Wardens win") {
    Sim sim(short_rules(), 1, 1);
    sim.until_live();
    sim.kill(0);
    sim.kill(1);
    sim.step();
    CHECK(sim.s().result == RoundEndReason::Elimination);
    CHECK(sim.s().winner == kTeamWardens);
}

TEST_CASE("sunder world: the plant needs the seed in hand, the Nexus and 3.2 s of channel") {
    Sim sim;
    sim.until_live();
    const u32 c = sim.carrier();
    // Outside the Nexus nothing happens.
    sim.hold(c, sim.item("rift_seed"));
    sim.set_cmd(c, cmd(0.0f, 0.0f, 0, 0, kButtonUse));
    sim.step(10);
    CHECK(sim.s().planter == 0);
    // At the Nexus: the channel starts, roots the planter; releasing cancels it.
    place(*sim.w, c, kNexusCentre);
    sim.step(10);
    CHECK(sim.s().planter == c + 1);
    CHECK((sim.p(c).mode_flags & kModePlanting) != 0);
    sim.set_cmd(c, cmd(0.0f));
    sim.step();
    CHECK(sim.s().planter == 0);
    CHECK(sim.count(ModeEventKind::PlantCancel) == 1);
    // Enemy damage interrupts it.
    sim.set_cmd(c, cmd(0.0f, 0.0f, 0, 0, kButtonUse));
    sim.step(5);
    REQUIRE(sim.s().planter == c + 1);
    sim.hit(kWar0, c, 5.0f, "warden_wand");
    CHECK(sim.s().planter == 0);
    // A full channel: 205 ticks.
    sim.step();
    REQUIRE(sim.s().planter == c + 1);
    const u32 start = sim.s().plant_start_tick;
    const u32 gold = sim.p(c).gold;
    sim.until(MatchPhase::RiftPlanted, 300);
    CHECK(sim.w->tick() - start == 205);
    CHECK(sim.s().rift_site == 'A');
    CHECK(sim.p(c).gold == gold + 300);
    CHECK(sim.count(ModeEventKind::Planted) == 1);
    CHECK(sim.w->find_inventory_item(c, static_cast<u16>(sim.item("rift_seed") - 1)) < 0);
    const EntityCore* rift = sim.w->entity(sim.s().seed);
    REQUIRE(rift);
    CHECK(rift->type == EntityType::RiftSeed);
    CHECK((rift->mode_bits & kMbRiftPlanted) != 0);
    // After the plant the Covenant dying does not end the round.
    sim.clear_cmd(c);
    sim.kill(kCov0);
    sim.kill(kCov1);
    sim.step();
    CHECK(sim.s().phase == MatchPhase::RiftPlanted);
}

TEST_CASE("sunder world: the Seal keeps its 50% checkpoint and pays the sealer") {
    SunderRules r = short_rules();
    r.rift_timer = 40.0f;  // a 10 s Seal (twice) fits
    Sim sim(r);
    sim.until_live();
    sim.plant();
    sim.kill(kCov0);  // keep the Covenant away (one stays alive: no elimination)
    const u32 planted = sim.s().rift_end_tick;
    REQUIRE(planted > 0);
    const EntityCore* rift = sim.w->entity(sim.s().seed);
    REQUIRE(rift);
    place(*sim.w, kWar0, rift->origin + Vec3(40, 0, 40));
    sim.set_cmd(kWar0, cmd(180.0f, 30.0f, 0, 0, kButtonUse));
    sim.step(2);
    REQUIRE(sim.s().sealer == kWar0 + 1);
    sim.step(398);
    CHECK(sim.s().seal_progress >= 390);
    sim.set_cmd(kWar0, cmd(180.0f, 30.0f));
    sim.step();
    CHECK(sim.s().sealer == 0);
    CHECK(sim.s().seal_progress == 320);  // the checkpoint
    // Restarted: 320 more units.
    const u32 gold = sim.p(kWar0).gold;
    sim.set_cmd(kWar0, cmd(180.0f, 30.0f, 0, 0, kButtonUse));
    sim.step(2);
    REQUIRE(sim.s().sealer == kWar0 + 1);
    const u32 start = sim.s().seal_start_tick;  // the start tick counts (as for the plant)
    sim.until(MatchPhase::RoundEnd, 400);
    CHECK(sim.w->tick() - start == 320);
    CHECK(sim.s().result == RoundEndReason::Seal);
    CHECK(sim.s().winner == kTeamWardens);
    CHECK(sim.count(ModeEventKind::Sealed) == 1);
    CHECK(sim.p(kWar0).gold == gold + 300 + 3500);
    // The Covenant lost after planting: the 800 bonus on top of the ladder.
    CHECK(sim.p(kCov1).gold >= 800 + 1400 + 800);
    CHECK(sim.p(kWar0).mvps == 1);
}

TEST_CASE("sunder world: a Sigil doubles the Seal rate; enemy damage cancels the Seal") {
    Sim sim;
    sim.until(MatchPhase::FreezeTime);
    sim.step();
    sim.p(kWar0).gold = 1000;
    REQUIRE(sim.buy(kWar0, "sealing_sigil"));
    sim.until(MatchPhase::Live);
    sim.plant();
    const EntityCore* rift = sim.w->entity(sim.s().seed);
    REQUIRE(rift);
    place(*sim.w, kWar0, rift->origin + Vec3(40, 0, 40));
    sim.set_cmd(kWar0, cmd(180.0f, 30.0f, 0, 0, kButtonUse));
    sim.step(2);
    REQUIRE(sim.s().sealer == kWar0 + 1);
    CHECK(sim.s().seal_rate == 2);
    sim.step(50);
    sim.hit(kCov1, kWar0, 5.0f, "hex_wand");
    CHECK(sim.s().sealer == 0);
    CHECK(sim.s().seal_progress == 0);  // below the checkpoint
    CHECK(sim.count_now(ModeEventKind::SealCancel) == 1);
}

TEST_CASE("sunder world: the eruption ends the round for the Covenant and blasts the area") {
    Sim sim;
    sim.until_live();
    const u32 planter = sim.plant();
    const u32 erupts = sim.s().rift_end_tick;
    CHECK(erupts - sim.w->tick() <= sunder_ticks(5.0f));
    sim.until(MatchPhase::RoundEnd, 400);
    CHECK(sim.w->tick() == erupts + 1);  // decided at the end of tick `erupts`
    CHECK(sim.s().result == RoundEndReason::Eruption);
    CHECK(sim.s().winner == kTeamCovenant);
    CHECK(sim.count(ModeEventKind::Erupted) == 1);
    CHECK_FALSE(sim.p(planter).alive);  // at the Rift
    CHECK(sim.p(kWar0).alive);          // 1,800 u away
    CHECK(sim.p(planter).gold >= 800 + 300 + 3500);
}

TEST_CASE("sunder world: the seed drops on death, only the Covenant picks it up, lava returns it") {
    Sim sim;
    sim.until_live();
    const u32 c = sim.carrier();
    const u32 other = c == kCov0 ? kCov1 : kCov0;
    // Carried on solid ground for a while: a safe position is recorded.
    place(*sim.w, c, Vec3(-600, 0, 40));
    sim.step(40);
    CHECK(sim.s().seed_safe_valid == 1);
    // Killed on the lava's edge: the seed drops and falls into the pool.
    place(*sim.w, c, kLavaCentre + Vec3(0, -160, 0));
    sim.step();
    sim.p(c).pm.velocity = Vec3();
    sim.kill(c);
    sim.step();
    CHECK(sim.count(ModeEventKind::SeedDropped) == 1);
    EntityCore* seed = sim.w->entity(sim.s().seed);
    REQUIRE(seed);
    CHECK(seed->type == EntityType::DroppedItem);
    // Push it into the lava: it returns to the last safe position.
    seed->origin = kLavaCentre;
    seed->velocity = Vec3();
    sim.step(2);
    CHECK(sim.count(ModeEventKind::SeedReturned) == 1);
    seed = sim.w->entity(sim.s().seed);
    REQUIRE(seed);
    CHECK(grim::length2d(seed->origin - Vec3(-600, 0, 0)) < 2.0f);
    sim.step(64);
    // A Warden walking over it leaves it; a Covenant player takes it.
    place(*sim.w, kWar0, seed->origin + Vec3(0, 0, 40));
    sim.step(10);
    CHECK(sim.w->find_inventory_item(kWar0, static_cast<u16>(sim.item("rift_seed") - 1)) < 0);
    place(*sim.w, kWar0, Vec3(1800, 0, 40));
    place(*sim.w, other, seed->origin + Vec3(0, 0, 40));
    sim.step(10);
    CHECK(sim.carrier() == other);
    CHECK(sim.count(ModeEventKind::SeedTaken) >= 2);  // the round's assignment and this pick-up
    CHECK_FALSE(sim.s().seed.valid());
}

TEST_CASE("sunder world: halftime swaps the sides and resets the economy") {
    SunderRules r = short_rules();
    r.max_rounds = 4;
    r.round_time = 5.0f;
    Sim sim(r);
    sim.until_live();
    sim.until(MatchPhase::RoundEnd);
    CHECK(sim.s().result == RoundEndReason::Time);
    CHECK(sim.s().winner == kTeamWardens);
    sim.until(MatchPhase::Live);
    CHECK(sim.s().round_number == 2);
    sim.until(MatchPhase::RoundEnd);
    CHECK(sim.s().score[kTeamWardens] == 2);
    sim.until(MatchPhase::Halftime);
    CHECK(sim.count(ModeEventKind::Halftime) == 1);
    sim.until(MatchPhase::FreezeTime);
    CHECK(sim.s().round_number == 3);
    // The former Wardens (slots 2, 3) are now the Covenant and keep their 2 points.
    CHECK(sim.p(kWar0).team == kTeamCovenant);
    CHECK(sim.p(kCov0).team == kTeamWardens);
    CHECK(sim.s().score[kTeamCovenant] == 2);
    CHECK(sim.s().score[kTeamWardens] == 0);
    for (u32 slot = 0; slot < 4; ++slot) {
        INFO(slot);
        CHECK(sim.p(slot).gold == 800);
        CHECK(sim.p(slot).alive);
        CHECK(sim.p(slot).inventory_count <= 3);
    }
    CHECK(sim.s().loss_level[kTeamCovenant] == 0);
    CHECK(sim.s().loss_level[kTeamWardens] == 0);
    CHECK(sim.p(sim.carrier()).team == kTeamCovenant);
}

TEST_CASE("sunder world: the portcullis closes at every round start and opens open_delay s into the round") {
    SunderRules r = short_rules();
    r.round_time = 5.0f;
    Sim sim(r);
    MoverComponent* gate = nullptr;
    for (u32 i = 0; i < sim.w->entities().high_water() && !gate; ++i) {
        MoverComponent* m = sim.w->movers().get(i);
        if (m && m->kind == MoverKind::Portcullis) gate = m;
    }
    REQUIRE(gate);
    CHECK(gate->open_delay == doctest::Approx(2.0f));
    for (u32 round = 1; round <= 2; ++round) {
        INFO(round);
        sim.until(MatchPhase::FreezeTime);
        sim.step(64);  // the freeze time lasts 1 s: the gate went down and stays down
        CHECK(gate->state == MoverState::Closed);
        sim.until(MatchPhase::Live);
        CHECK(gate->open_tick == sim.w->tick() + seconds_to_ticks(2.0f) - 1u);
        sim.step(seconds_to_ticks(2.0f) - 2u);
        CHECK(gate->state == MoverState::Closed);
        sim.step(2);
        CHECK(gate->state == MoverState::Opening);
        sim.step(64);
        CHECK(gate->state == MoverState::Open);
        sim.until(MatchPhase::RoundEnd);
    }
}

TEST_CASE("sunder world: a draw after regulation goes to overtime with overtime money; MR3 decides it") {
    SunderRules r = short_rules();
    r.max_rounds = 2;
    r.round_time = 5.0f;
    Sim sim(r, 1, 1);
    // Round 1 by time to the Wardens (slot 1); halftime; round 2 by time to the Wardens (slot 0): 1-1.
    sim.until_live();
    sim.until(MatchPhase::RoundEnd);
    sim.until(MatchPhase::Halftime);
    sim.until_live();
    sim.until(MatchPhase::RoundEnd);
    CHECK(sim.s().score[kTeamCovenant] == 1);
    CHECK(sim.s().score[kTeamWardens] == 1);
    sim.until(MatchPhase::OvertimeIntro);
    CHECK(sim.count(ModeEventKind::OvertimeStart) == 1);
    sim.until(MatchPhase::FreezeTime);
    CHECK(sim.s().overtime_index == 1);
    CHECK(sim.s().round_number == 3);
    CHECK(sim.p(0).gold == 10000);
    CHECK(sim.p(1).gold == 10000);
    // Overtime MR3 (6 rounds, 4 to win): four eliminations by the same player end it.
    const u32 hero = 0;
    for (u32 round = 0; round < 8 && sim.s().phase != MatchPhase::MatchEnd; ++round) {
        sim.until(MatchPhase::Live);
        const u32 victim = 1 - hero;
        sim.hit(hero, victim, 1000.0f, "dagger");
        sim.step();
        REQUIRE(sim.s().phase == MatchPhase::RoundEnd);
        for (u32 i = 0; i < 200 && sim.s().phase == MatchPhase::RoundEnd; ++i) sim.step();
        if (sim.s().phase == MatchPhase::Halftime) sim.until(MatchPhase::FreezeTime);
    }
    CHECK(sim.s().phase == MatchPhase::MatchEnd);
    CHECK(sim.count(ModeEventKind::MatchEnd) == 1);
    CHECK(sim.s().round_number == 6);  // 2 + 4 overtime rounds
    CHECK(sim.s().winner == sim.p(hero).team);
    // The match ends into a new warmup/countdown.
    sim.until(MatchPhase::FreezeTime);
    CHECK(sim.s().round_number == 1);
    CHECK(sim.s().score[kTeamCovenant] == 0);
}

TEST_CASE("sunder world: the HUD and scoreboard config strings follow the state") {
    Sim sim;
    sim.until_live();
    sim.step();
    SunderHud h;
    REQUIRE(sunder_hud_decode(sim.w->config_strings().get(kCsModeState), &h));
    CHECK(h.phase == MatchPhase::Live);
    CHECK(h.round_number == 1);
    CHECK(h.live_end_tick == sim.s().live_end_tick);
    const std::string_view info = sim.w->config_strings().get(kCsPlayers + kCov0);
    CHECK(info.find("\\0\\0\\0\\800\\0\\1") != std::string_view::npos);
}

TEST_CASE("sunder world: identical inputs give identical states (the module is deterministic)") {
    u64 hashes[2] = {};
    for (u64& hash : hashes) {
        Sim sim;
        sim.until(MatchPhase::FreezeTime);
        sim.step();
        REQUIRE(sim.buy(kWar0, "ward"));
        sim.until(MatchPhase::Live);
        sim.plant();
        sim.step(100);
        hash = sim.w->state_hash();
    }
    CHECK(hashes[0] == hashes[1]);
}

TEST_CASE(
    "definition reload (reload_defs): new numbers apply to the running world; a syntax error keeps the built-ins") {
    Sim sim;
    const u32 fireball = static_cast<u32>(sim.item("fireball_staff") - 1u);
    const SpellWorld* sw = sv_spell_world(*sim.w);
    REQUIRE(sw);
    REQUIRE(sw->spells.item(fireball));
    CHECK(sw->spells.item(fireball)->cast[0].damage == doctest::Approx(32.5f));
    std::string tuned = sim.defs;
    const size_t at = tuned.find("direct_damage   32.5");
    REQUIRE(at != std::string::npos);
    tuned.replace(at, 20, "direct_damage   70");
    CHECK(sv_spells_reload(*sim.w, tuned, "items.gdf (tuned)"));
    CHECK(sv_spell_world(*sim.w)->spells.item(fireball)->cast[0].damage == doctest::Approx(70.0f));
    // The world keeps running with the new numbers.
    sim.step(10);
    CHECK_FALSE(sv_spells_reload(*sim.w, "item fireball_staff { primary_cast { ", "broken.gdf"));
    REQUIRE(sv_spell_world(*sim.w)->spells.item(fireball));
    CHECK(sv_spell_world(*sim.w)->spells.item(fireball)->cast[0].damage == doctest::Approx(32.5f));  // built-in
    sim.step(10);
}

TEST_CASE("sunder world: fog hides players from the radar's spotting") {
    Sim sim;
    sim.until_live();
    sim.kill(kCov1);
    sim.kill(kWar1);
    place(*sim.w, kCov0, Vec3(-700, -600, 40));
    place(*sim.w, kWar0, Vec3(0, -600, 40));
    sim.set_cmd(kCov0, cmd(0.0f));
    sim.set_cmd(kWar0, cmd(180.0f));
    auto spotted_by_covenant = [&]() {
        return (sim.w->entities().at(GameWorld::player_entity_index(kWar0)).mode_bits & kMbSpottedByCovenant) != 0;
    };
    sim.step(8);
    REQUIRE(spotted_by_covenant());
    // A fog cloud between them (MVP M6): the radar loses the Warden.
    SpellWorld* sw = sv_spell_world(*sim.w);
    REQUIRE(sw);
    const ItemSpellDef* fog = sw->spells.item(sim.item("fog_scroll") - 1u);
    REQUIRE(fog);
    combat_go_off(*sw, kNullEntity, kNullEntity, *fog, Vec3(-350, -600, 0), Vec3(0, 0, 1));
    sim.step(8);
    CHECK_FALSE(spotted_by_covenant());
}
