// The Sunder rules module in a running world (game/server/sv_sunder*.cpp): match start, kits and the seed carrier,
// buying and selling, kill rewards, plant, Seal with its checkpoint, damage interrupts, the eruption, eliminations,
// seed drops, pick-ups and returns, halftime and overtime, the timed portcullis, radar spotting through fog.
#include <doctest.h>

#include "game/server/sv_sunder_internal.h"
#include "spell_test_util.h"

using namespace game;
using stest::cmd;
using stest::MapBuilder;
using stest::place;
using stest::Vec3;

namespace {

const Vec3 kNexusCentre(0, 0, 40);
const Vec3 kLavaCentre(0, 800, 40);

// A 4096 x 2048 room: Covenant spawns and buy zone at -x, Wardens at +x, Nexus A in the middle, a lava pool at +y, a
// timed portcullis at -y (160 tall: it rises 152 units, 0.475 s at 320 u/s).
std::vector<u8> sunder_map() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 512));
    b.world_box(Vec3(-128, 700, 0), Vec3(128, 900, 48), grim::gbsp::kContentsLava);
    b.entity("func_breakable", b.model_box(Vec3(600, 600, 0), Vec3(616, 700, 96)), "health 50; material 0");
    b.entity("func_portcullis", b.model_box(Vec3(-64, -900, 0), Vec3(64, -884, 160)), "open_delay 2; speed 320; lip 8");
    const u32 cov_zone = b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), grim::gbsp::kContentsBuyZone);
    b.entity("func_buyzone", cov_zone, "team 1");
    b.entity("func_buyzone", war_zone, "team 2");
    const u32 nexus = b.model_box(Vec3(-256, -256, 0), Vec3(256, 256, 128), grim::gbsp::kContentsNexus);
    b.entity("func_nexus", nexus, "site A");
    for (const f32 y : {-400.0f, -200.0f, 0.0f, 200.0f, 400.0f}) {
        b.spawn(Vec3(-1800, y, 40), 0.0f, "info_player_covenant");
        b.spawn(Vec3(1800, y, 40), 180.0f, "info_player_warden");
    }
    return b.build();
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

GameWorldConfig sunder_config(const SunderRules& rules) {
    GameWorldConfig cfg;
    cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
    cfg.rules.respawn_time = -1.0f;
    cfg.rules.sunder = rules;
    return cfg;
}

// A Sunder match: slots 0 .. covenant - 1 are the Covenant, the next ones the Wardens.
struct Match : stest::Sim {
    u32 mode_counts[static_cast<u32>(ModeEventKind::Count)] = {};

    explicit Match(const SunderRules& rules = short_rules(), u32 covenant = 2, u32 wardens = 2)
        : Sim(sunder_map(), sunder_config(rules)) {
        for (u32 i = 0; i < covenant + wardens; ++i) {
            REQUIRE(w->add_player("player", i < covenant ? kTeamCovenant : kTeamWardens, false) >= 0);
        }
    }
    SunderState& s() { return w->sunder(); }

    void step(u32 n = 1) {
        for (u32 t = 0; t < n; ++t) {
            run();
            for (const GameEvent& e : w->events()) {
                if (e.type == GameEventType::Mode && e.flags < static_cast<u32>(ModeEventKind::Count)) {
                    ++mode_counts[e.flags];
                }
            }
        }
    }
    u32 count(ModeEventKind k) const { return mode_counts[static_cast<u32>(k)]; }
    // The last Mode event of `k` among the open events (those of player_action too).
    const GameEvent* mode_event(ModeEventKind k) const {
        const GameEvent* last = nullptr;
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Mode && e.flags == static_cast<u8>(k)) last = &e;
        }
        return last;
    }
    // Runs until `phase` (fails after `max` ticks).
    void until(MatchPhase phase, u32 max = 20000) {
        for (u32 i = 0; i < max && s().phase != phase; ++i) step();
        REQUIRE(s().phase == phase);
    }
    void until_live() {
        until(MatchPhase::FreezeTime);
        until(MatchPhase::Live);
    }

    // Buys `item`; None when bought, else why not.
    BuyRefusal buy(u32 slot, const char* item) {
        w->player_action(slot, PlayerAction::Buy, static_cast<u16>(id(item) + 1));
        return refusal();
    }
    BuyRefusal sell(u32 slot, const char* item) {
        w->player_action(slot, PlayerAction::Sell, static_cast<u16>(id(item) + 1));
        return refusal();
    }
    // The outcome of the last buy or sell: the last Mode event tells.
    BuyRefusal refusal() const {
        const GameEvent* last = nullptr;
        for (const GameEvent& e : w->events()) last = e.type == GameEventType::Mode ? &e : last;
        if (!last || last->flags != static_cast<u8>(ModeEventKind::BuyRefused)) return BuyRefusal::None;
        return static_cast<BuyRefusal>(last->iparam);
    }
    u32 carrier() {
        const i32 c = sunder_seed_carrier(*w);
        REQUIRE(c >= 0);
        return static_cast<u32>(c);
    }
    void kill(u32 slot) { REQUIRE(w->kill_player(slot)); }
    // Hits `victim` for `amount` with `item` as if `attacker` cast it.
    void hit(u32 attacker, u32 victim, f32 amount, const char* item) {
        DamageInfo info;
        info.amount = amount;
        info.attacker = handle(attacker);
        info.item = static_cast<u16>(id(item) + 1);
        info.type = DamageType::Arcane;
        w->apply_damage(handle(victim), info);
    }
    // Takes the seed in hand at the Nexus and holds +use.
    void start_plant(u32 slot) {
        place(*w, slot, kNexusCentre);
        hold(slot, "rift_seed");
        cmds[slot].buttons = kButtonUse;
    }
    // Plants with the current carrier; returns the planter.
    u32 plant() {
        const u32 c = carrier();
        start_plant(c);
        until(MatchPhase::RiftPlanted, 400);
        cmds[c].buttons = 0;
        return c;
    }
    // Puts `slot` at the Rift, using it.
    void start_seal(u32 slot) {
        const EntityCore* rift = w->entity(s().seed);
        REQUIRE(rift);
        place(*w, slot, rift->origin + Vec3(40, 0, 40));
        cmds[slot] = cmd(180.0f, 30.0f, 0, 0, kButtonUse);
        step(2);
        REQUIRE(s().sealer == slot + 1);
    }
};

constexpr u32 kCov0 = 0, kCov1 = 1, kWar0 = 2, kWar1 = 3;

}  // namespace

TEST_CASE("sunder world: the match starts after the countdown with kits, gold and one seed carrier") {
    Match m;
    CHECK(m.s().phase == MatchPhase::Warmup);
    m.until(MatchPhase::FreezeTime);
    CHECK(m.s().round_number == 1);
    CHECK(m.s().match_started == 1);
    CHECK(m.count(ModeEventKind::MatchStart) == 1);
    char prefix[64];
    game_log_prefix(*m.w, prefix, sizeof(prefix));
    CHECK(std::string(prefix).ends_with(" r1]"));  // game log lines name the round
    const u32 c = m.carrier();
    CHECK(m.p(c).team == kTeamCovenant);
    for (u32 slot = 0; slot < 4; ++slot) {
        CAPTURE(slot);
        CHECK(m.p(slot).alive);
        CHECK(m.p(slot).gold == 800);
        CHECK(m.owns(slot, "dagger"));
        CHECK(m.owns(slot, slot < kWar0 ? "hex_wand" : "warden_wand"));
        CHECK(m.owns(slot, "rift_seed") == (slot == c));
    }
    m.step();
    CHECK((m.mode_bits(c) & kMbSeedCarrier) != 0);

    // The freeze time holds everyone in place.
    const Vec3 before = m.p(kCov0).pm.origin;
    m.cmds[kCov0] = cmd(0.0f, 0.0f, 127, 0, kButtonCast);
    m.step(20);
    CHECK(grim::length(m.p(kCov0).pm.origin - before) < 0.5f);
    CHECK((m.p(kCov0).mode_flags & kModeFrozen) != 0);
    CHECK((m.p(kCov0).mode_flags & kModeCanBuy) != 0);
    CHECK(m.seen[kSpellEvCast] == 0);
    m.until(MatchPhase::Live);
    m.step(20);
    CHECK(grim::length(m.p(kCov0).pm.origin - before) > 10.0f);
    CHECK((m.p(kCov0).mode_flags & kModeFrozen) == 0);

    // The HUD and the scoreboard read the state from config strings.
    SunderHud hud;
    REQUIRE(sunder_hud_decode(m.w->config_strings().get(kCsModeState), &hud));
    CHECK(hud.phase == MatchPhase::Live);
    CHECK(hud.round_number == 1);
    CHECK(hud.live_end_tick == m.s().live_end_tick);
    CHECK(m.w->config_strings().get(kCsPlayers + kCov0).find("\\0\\0\\0\\0\\1") != std::string_view::npos);
    CHECK(sunder_gold_of(m.w->config_strings().get(team_gold_string(kTeamCovenant)), kCov0) == 800);
    CHECK(sunder_gold_of(m.w->config_strings().get(team_gold_string(kTeamWardens)), kCov0) == -1);
}

TEST_CASE("sunder world: buying and selling are validated by the server") {
    Match m;
    m.until(MatchPhase::FreezeTime);
    m.step();
    CHECK(m.buy(kCov0, "frostshard_staff") == BuyRefusal::NoGold);
    CHECK(m.buy(kCov0, "gale_staff") == BuyRefusal::WrongSide);
    CHECK(m.buy(kWar0, "hellfire_censer") == BuyRefusal::WrongSide);
    CHECK(m.buy(kCov0, "sealing_sigil") == BuyRefusal::WrongSide);
    CHECK(m.buy(kCov0, "rift_seed") == BuyRefusal::NotForSale);
    CHECK(m.p(kCov0).gold == 800);
    // A utility and a ward: one of each, sold back in the freeze time for the full price.
    CHECK(m.buy(kCov0, "fog_scroll") == BuyRefusal::None);
    CHECK(m.p(kCov0).gold == 500);
    CHECK(m.owns(kCov0, "fog_scroll"));
    CHECK(m.buy(kCov0, "fog_scroll") == BuyRefusal::Full);
    CHECK(m.sell(kCov0, "fog_scroll") == BuyRefusal::None);
    CHECK(m.p(kCov0).gold == 800);
    CHECK_FALSE(m.owns(kCov0, "fog_scroll"));
    CHECK(m.buy(kCov0, "ward") == BuyRefusal::None);
    CHECK(m.p(kCov0).gold == 150);
    CHECK(m.p(kCov0).ward == 100.0f);
    CHECK(m.buy(kCov0, "ward") == BuyRefusal::AlreadyOwned);
    CHECK(m.sell(kCov0, "ward") == BuyRefusal::None);
    CHECK(m.p(kCov0).gold == 800);
    CHECK(m.p(kCov0).ward == 0.0f);
    // A secondary replaces the free wand, which drops at the buyer's feet.
    CHECK(m.buy(kWar0, "thunder_rod") == BuyRefusal::None);
    CHECK(m.p(kWar0).gold == 100);
    CHECK_FALSE(m.owns(kWar0, "warden_wand"));
    CHECK(m.w->dropped_items().size() == 1);
    CHECK(m.buy(kWar0, "thunder_rod") == BuyRefusal::AlreadyOwned);
    // The Sigil; a hood over a full ward costs the upgrade.
    m.p(kWar1).gold = 2000;
    CHECK(m.buy(kWar1, "sealing_sigil") == BuyRefusal::None);
    CHECK((m.p(kWar1).mode_flags & kModeHasSigil) != 0);
    CHECK(m.buy(kWar1, "sealing_sigil") != BuyRefusal::None);
    CHECK(m.buy(kWar1, "ward") == BuyRefusal::None);
    const u32 gold = m.p(kWar1).gold;
    CHECK(m.buy(kWar1, "ward_hood") == BuyRefusal::None);
    CHECK(m.p(kWar1).gold == gold - 350);
    CHECK(m.p(kWar1).has_hood);
    // Outside the buy zone.
    place(*m.w, kCov1, Vec3(0, -600, 40));
    m.step();
    CHECK(m.buy(kCov1, "ward") == BuyRefusal::NotInZone);
    CHECK((m.p(kCov1).mode_flags & kModeCanBuy) == 0);
    // Live: buying continues for the buy time, selling stops.
    m.until(MatchPhase::Live);
    m.step();
    CHECK(m.buy(kCov0, "ward") == BuyRefusal::None);
    CHECK(m.sell(kCov0, "ward") == BuyRefusal::NotBuyTime);
    m.step(sunder_ticks(20.0f) + 1);
    CHECK(m.buy(kCov0, "hex_wand") == BuyRefusal::NotBuyTime);
}

TEST_CASE("sunder world: leaving and coming back earns no gold and loses none") {
    SunderRules rules = short_rules();
    rules.freeze_time = 5.0f;
    Match m(rules);
    m.until(MatchPhase::FreezeTime);
    m.step();
    const auto rejoin = [&](u32 slot, u8 team) {
        REQUIRE(m.w->remove_player(slot));
        m.step();
        REQUIRE(m.w->add_player("again", team, false, static_cast<i32>(slot)) == static_cast<i32>(slot));
        m.step();
    };
    // Bought for a teammate and handed over: the gold is spent, also for whoever takes the place.
    m.p(kCov0).gold = 300;
    REQUIRE(m.buy(kCov0, "fog_scroll") == BuyRefusal::None);
    m.w->clear_inventory(kCov0);
    for (int i = 0; i < 3; ++i) {
        rejoin(kCov0, kTeamCovenant);
        CHECK(m.p(kCov0).gold == 0);
    }
    // A connection lost before the round: the savings are still there, and so is the price of what was not used yet.
    m.p(kWar0).gold = 5000;
    REQUIRE(m.buy(kWar0, "ward") == BuyRefusal::None);
    REQUIRE(m.buy(kWar0, "fog_scroll") == BuyRefusal::None);
    CHECK(m.p(kWar0).gold < 5000);
    rejoin(kWar0, kTeamWardens);
    CHECK(m.p(kWar0).gold == 5000);
    CHECK(m.p(kWar0).ward == 0.0f);
    // Nobody left the Wardens: one more of them brings the start money.
    REQUIRE(m.w->add_player("new", kTeamWardens, false, 4) == 4);
    CHECK(m.p(4).gold == rules.start_money);
    // During the round too, where the player waits for the next one.
    m.until(MatchPhase::Live);
    m.p(kWar0).gold = 1234;
    rejoin(kWar0, kTeamWardens);
    CHECK_FALSE(m.p(kWar0).alive);
    CHECK(m.p(kWar0).gold == 1234);
    // Changing the side before the first round leaves the gold with the side.
    m.w->player_action(kWar0, PlayerAction::JoinTeam, kTeamCovenant);
    CHECK(m.p(kWar0).team == kTeamCovenant);
    CHECK(m.p(kWar0).gold == rules.start_money);
    m.w->player_action(kWar0, PlayerAction::JoinTeam, kTeamWardens);
    CHECK(m.p(kWar0).gold == 1234);
}

TEST_CASE("sunder world: kills pay the item's reward, the round pays income, elimination ends it") {
    Match m;
    m.until_live();
    m.hit(kCov0, kWar0, 500.0f, "hex_wand");
    CHECK_FALSE(m.p(kWar0).alive);
    CHECK(m.p(kCov0).gold == 800 + 300);
    CHECK(m.p(kCov0).kills == 1);
    m.step();
    CHECK(m.s().phase == MatchPhase::Live);  // one Warden is still alive
    // The dagger pays 1,500; 40 damage are an assist.
    m.hit(kCov1, kWar1, 50.0f, "hex_wand");
    m.hit(kCov0, kWar1, 500.0f, "dagger");
    CHECK(m.p(kCov0).gold == 800 + 300 + 1500);
    CHECK(m.p(kCov1).assists == 1);
    m.step();
    CHECK(m.s().phase == MatchPhase::RoundEnd);
    CHECK(m.s().result == RoundEndReason::Elimination);
    CHECK(m.s().winner == kTeamCovenant);
    CHECK(m.s().score[kTeamCovenant] == 1);
    CHECK(m.p(kCov0).gold == 800 + 300 + 1500 + 3250);
    CHECK(m.p(kWar0).gold == 800 + 1400);
    CHECK(m.s().loss_level[kTeamWardens] == 1);
    CHECK(m.s().loss_level[kTeamCovenant] == 0);
    CHECK(m.p(kCov0).mvps == 1);
    // The dead get the base kit for the next round.
    m.until(MatchPhase::FreezeTime);
    CHECK(m.s().round_number == 2);
    CHECK(m.p(kWar0).alive);
    CHECK(m.p(kWar0).inventory_count == 2);
}

TEST_CASE("sunder world: team kills cost gold; a world death credits the last enemy within 5 s") {
    Match m;
    m.until_live();
    m.hit(kCov0, kCov1, 500.0f, "hex_wand");
    CHECK(m.p(kCov0).gold == 800 - 300);
    CHECK(m.p(kCov0).kills == 0);
    m.step();
    m.hit(kCov0, kWar0, 20.0f, "hex_wand");
    m.step(64);
    m.kill(kWar0);
    CHECK(m.p(kCov0).kills == 1);
    CHECK(m.p(kCov0).gold == 800 - 300 + 300);
    // The last two die on one tick without a plant: the Wardens win.
    m.kill(kCov0);
    m.kill(kWar1);
    m.step();
    CHECK(m.s().result == RoundEndReason::Elimination);
    CHECK(m.s().winner == kTeamWardens);
}

TEST_CASE("sunder world: the plant needs the seed in hand, the Nexus and 3.2 s of channel") {
    Match m;
    m.until_live();
    const u32 c = m.carrier();
    m.hold(c, "rift_seed");
    m.cmds[c].buttons = kButtonUse;
    m.step(10);
    CHECK(m.s().planter == 0);  // not at the Nexus
    place(*m.w, c, kNexusCentre);
    m.step(10);
    CHECK(m.s().planter == c + 1);
    CHECK((m.p(c).mode_flags & kModePlanting) != 0);
    m.cmds[c].buttons = 0;  // letting go cancels it ...
    m.step();
    CHECK(m.s().planter == 0);
    CHECK(m.count(ModeEventKind::PlantCancel) == 1);
    m.cmds[c].buttons = kButtonUse;
    m.step(5);
    REQUIRE(m.s().planter == c + 1);
    m.hit(kWar0, c, 5.0f, "warden_wand");  // ... and so does enemy damage
    CHECK(m.s().planter == 0);
    m.step();
    REQUIRE(m.s().planter == c + 1);
    const u32 start = m.s().plant_start_tick;
    const u32 gold = m.p(c).gold;
    m.until(MatchPhase::RiftPlanted, 300);
    CHECK(m.w->tick() - start == 205);
    CHECK(m.s().rift_site == 'A');
    CHECK(m.p(c).gold == gold + 300);
    CHECK(m.count(ModeEventKind::Planted) == 1);
    CHECK_FALSE(m.owns(c, "rift_seed"));
    const EntityCore* rift = m.w->entity(m.s().seed);
    REQUIRE(rift);
    CHECK(rift->type == EntityType::RiftSeed);
    CHECK((rift->mode_bits & kMbRiftPlanted) != 0);
    // After the plant the Covenant dying does not end the round.
    m.kill(kCov0);
    m.kill(kCov1);
    m.step();
    CHECK(m.s().phase == MatchPhase::RiftPlanted);
}

TEST_CASE("sunder world: the Seal keeps its 50% checkpoint and pays the sealer") {
    SunderRules r = short_rules();
    r.rift_timer = 40.0f;  // a 10 s Seal fits twice
    Match m(r);
    m.until_live();
    m.plant();
    m.kill(kCov0);
    m.start_seal(kWar0);
    m.step(398);
    CHECK(m.s().seal_progress >= 390);
    m.cmds[kWar0].buttons = 0;
    m.step();
    CHECK(m.s().sealer == 0);
    CHECK(m.s().seal_progress == 320);
    // Restarted: 320 more units.
    const u32 gold = m.p(kWar0).gold;
    m.start_seal(kWar0);
    const u32 start = m.s().seal_start_tick;
    m.until(MatchPhase::RoundEnd, 400);
    CHECK(m.w->tick() - start == 320);
    CHECK(m.s().result == RoundEndReason::Seal);
    CHECK(m.s().winner == kTeamWardens);
    CHECK(m.count(ModeEventKind::Sealed) == 1);
    CHECK(m.p(kWar0).gold == gold + 300 + 3500);
    CHECK(m.p(kCov1).gold >= 800 + 1400 + 800);  // lost after planting: 800 on top of the ladder
    CHECK(m.p(kWar0).mvps == 1);
}

TEST_CASE("sunder world: a Sigil doubles the Seal rate; enemy damage cancels the Seal") {
    Match m;
    m.until(MatchPhase::FreezeTime);
    m.step();
    m.p(kWar0).gold = 1000;
    REQUIRE(m.buy(kWar0, "sealing_sigil") == BuyRefusal::None);
    m.until(MatchPhase::Live);
    m.plant();
    m.start_seal(kWar0);
    CHECK(m.s().seal_rate == 2);
    m.step(50);
    CHECK(m.s().seal_progress >= 100);
    m.hit(kCov1, kWar0, 5.0f, "hex_wand");
    CHECK(m.s().sealer == 0);
    CHECK(m.s().seal_progress == 0);  // below the checkpoint
    CHECK(m.mode_event(ModeEventKind::SealCancel));
}

TEST_CASE("sunder world: the eruption ends the round for the Covenant and blasts the area") {
    Match m;
    m.until_live();
    const u32 planter = m.plant();
    const u32 erupts = m.s().rift_end_tick;
    CHECK(erupts - m.w->tick() <= sunder_ticks(5.0f));
    m.until(MatchPhase::RoundEnd, 400);
    CHECK(m.w->tick() == erupts + 1);  // decided at the end of tick `erupts`
    CHECK(m.s().result == RoundEndReason::Eruption);
    CHECK(m.s().winner == kTeamCovenant);
    CHECK(m.count(ModeEventKind::Erupted) == 1);
    CHECK_FALSE(m.p(planter).alive);
    CHECK(m.p(kWar0).alive);  // 1,800 u away
    CHECK(m.p(planter).gold >= 800 + 300 + 3500);
}

TEST_CASE("sunder world: the seed drops on death, only the Covenant picks it up, lava returns it") {
    Match m;
    m.until_live();
    const u32 c = m.carrier();
    const u32 other = c == kCov0 ? kCov1 : kCov0;
    // Carried on solid ground: a safe position is recorded.
    place(*m.w, c, Vec3(-600, 0, 40));
    m.step(40);
    CHECK(m.s().seed_safe_valid == 1);
    m.kill(c);
    m.step();
    CHECK(m.count(ModeEventKind::SeedDropped) == 1);
    EntityCore* seed = m.w->entity(m.s().seed);
    REQUIRE(seed);
    CHECK(seed->type == EntityType::DroppedItem);
    seed->origin = kLavaCentre;
    seed->velocity = Vec3();
    m.step(2);
    CHECK(m.count(ModeEventKind::SeedReturned) == 1);
    seed = m.w->entity(m.s().seed);
    REQUIRE(seed);
    CHECK(grim::length2d(seed->origin - Vec3(-600, 0, 0)) < 2.0f);
    m.step(64);
    // A Warden walking over it leaves it; a Covenant player takes it.
    place(*m.w, kWar0, seed->origin + Vec3(0, 0, 40));
    m.step(10);
    CHECK_FALSE(m.owns(kWar0, "rift_seed"));
    place(*m.w, kWar0, Vec3(1800, 0, 40));
    place(*m.w, other, seed->origin + Vec3(0, 0, 40));
    m.step(10);
    CHECK(m.carrier() == other);
    CHECK(m.count(ModeEventKind::SeedTaken) >= 2);  // the round's assignment and this pick-up
    CHECK_FALSE(m.s().seed.valid());
}

TEST_CASE("sunder world: halftime swaps the sides and resets the economy") {
    SunderRules r = short_rules();
    r.max_rounds = 4;
    r.round_time = 5.0f;
    Match m(r);
    for (u32 round = 1; round <= 2; ++round) {
        m.until(MatchPhase::Live);
        CHECK(m.s().round_number == round);
        m.until(MatchPhase::RoundEnd);
        CHECK(m.s().result == RoundEndReason::Time);
        CHECK(m.s().score[kTeamWardens] == round);
    }
    m.until(MatchPhase::Halftime);
    CHECK(m.count(ModeEventKind::Halftime) == 1);
    m.until(MatchPhase::FreezeTime);
    CHECK(m.s().round_number == 3);
    // The former Wardens are now the Covenant and keep their 2 points.
    CHECK(m.p(kWar0).team == kTeamCovenant);
    CHECK(m.p(kCov0).team == kTeamWardens);
    CHECK(m.s().score[kTeamCovenant] == 2);
    CHECK(m.s().score[kTeamWardens] == 0);
    for (u32 slot = 0; slot < 4; ++slot) {
        CAPTURE(slot);
        CHECK(m.p(slot).gold == 800);
        CHECK(m.p(slot).alive);
        CHECK(m.p(slot).inventory_count <= 3);
    }
    CHECK(m.s().loss_level[kTeamCovenant] == 0);
    CHECK(m.s().loss_level[kTeamWardens] == 0);
    CHECK(m.p(m.carrier()).team == kTeamCovenant);
}

TEST_CASE("sunder world: a draw after regulation goes to overtime with overtime money; MR3 decides it") {
    SunderRules r = short_rules();
    r.max_rounds = 2;
    r.round_time = 5.0f;
    Match m(r, 1, 1);
    // Both rounds by time to the Wardens, with a halftime between them: 1-1.
    for (int round = 0; round < 2; ++round) {
        m.until(MatchPhase::Live);
        m.until(MatchPhase::RoundEnd);
    }
    CHECK(m.s().score[kTeamCovenant] == 1);
    CHECK(m.s().score[kTeamWardens] == 1);
    m.until(MatchPhase::OvertimeIntro);
    CHECK(m.count(ModeEventKind::OvertimeStart) == 1);
    m.until(MatchPhase::FreezeTime);
    CHECK(m.s().overtime_index == 1);
    CHECK(m.s().round_number == 3);
    CHECK(m.p(0).gold == 10000);
    CHECK(m.p(1).gold == 10000);
    // Four eliminations by the same player end it, a side swap after three.
    for (u32 round = 0; round < 4; ++round) {
        m.until(MatchPhase::Live);
        m.hit(0, 1, 1000.0f, "dagger");
        m.step();
        REQUIRE(m.s().phase == MatchPhase::RoundEnd);
    }
    m.until(MatchPhase::MatchEnd);
    CHECK(m.count(ModeEventKind::MatchEnd) == 1);
    CHECK(m.s().round_number == 6);
    CHECK(m.s().winner == m.p(0).team);
    m.until(MatchPhase::FreezeTime);  // a new match
    CHECK(m.s().round_number == 1);
    CHECK(m.s().score[kTeamCovenant] == 0);
}

TEST_CASE("sunder world: the portcullis closes at every round start and opens open_delay s into the round") {
    SunderRules r = short_rules();
    r.round_time = 5.0f;
    Match m(r);
    const MoverComponent& gate = *m.w->movers().get(stest::find_entity(*m.w, "func_portcullis"));
    CHECK(gate.open_delay == 2.0f);
    for (u32 round = 1; round <= 2; ++round) {
        CAPTURE(round);
        m.until(MatchPhase::FreezeTime);
        m.step(64);
        CHECK(gate.state == MoverState::Closed);
        m.until(MatchPhase::Live);
        CHECK(gate.open_tick == m.w->tick() + seconds_to_ticks(2.0f) - 1u);
        m.step(seconds_to_ticks(2.0f) - 2u);
        CHECK(gate.state == MoverState::Closed);
        m.step(2);
        CHECK(gate.state == MoverState::Opening);
        m.step(64);
        CHECK(gate.state == MoverState::Open);
        m.until(MatchPhase::RoundEnd);
    }
}

TEST_CASE("sunder world: fog hides players from the radar's spotting") {
    Match m;
    m.until_live();
    place(*m.w, kCov0, Vec3(-700, -600, 40));
    place(*m.w, kWar0, Vec3(0, -600, 40));
    m.cmds[kCov1] = cmd(180.0f);  // the others look away
    m.step(8);
    CHECK((m.mode_bits(kWar0) & kMbSpottedByCovenant) != 0);
    m.go_off("fog_scroll", Vec3(-350, -600, 0));
    m.step(8);
    CHECK((m.mode_bits(kWar0) & kMbSpottedByCovenant) == 0);
}

TEST_CASE("sunder world: crouching does not cancel a plant, walking away does") {
    Match m;
    m.until_live();
    const u32 c = m.carrier();
    m.start_plant(c);
    m.step(5);
    REQUIRE(m.s().planter == c + 1);
    m.cmds[c].buttons = kButtonUse | kButtonDuck;
    m.step(60);
    CHECK(pmove_ducked(m.p(c).pm));
    CHECK(m.s().planter == c + 1);
    m.p(c).pm.origin.x += 9.0f;
    m.step();
    CHECK(m.s().planter == 0);
}

TEST_CASE("sunder world: nothing of the warmup or the last match comes into a new one") {
    SunderRules r = short_rules();
    r.warmup_time = 5.0f;
    r.max_rounds = 2;
    r.round_time = 5.0f;
    Match m(r, 1, 1);
    m.step(4);
    REQUIRE(m.s().phase == MatchPhase::Warmup);
    REQUIRE(m.buy(0, "fireball_staff") == BuyRefusal::None);
    REQUIRE(m.buy(0, "ward_hood") == BuyRefusal::None);
    const auto fresh = [&] {
        m.until(MatchPhase::FreezeTime);
        CHECK(m.s().round_number == 1);
        CHECK(m.p(0).gold == 800);
        CHECK(m.p(0).ward == 0.0f);
        CHECK_FALSE(m.p(0).has_hood);
        CHECK_FALSE(m.owns(0, "fireball_staff"));
        CHECK(m.owns(0, "dagger"));
    };
    fresh();
    // The Covenant wins both rounds; the survivor's kit ends with the match.
    for (int round = 0; round < 2; ++round) {
        m.until(MatchPhase::Live);
        const u32 winner = m.p(0).alive ? 0 : 1;
        m.w->add_inventory_item(winner, m.id("fireball_staff"));
        m.p(winner).ward = 100.0f;
        m.hit(0, 1, 1000.0f, "dagger");
        m.until(MatchPhase::RoundEnd);
    }
    m.until(MatchPhase::MatchEnd);
    m.until(MatchPhase::Warmup);
    fresh();
}

TEST_CASE("sunder world: the Rift Seed drops even when the ground is full of items") {
    Match m;
    m.until_live();
    const u32 c = m.carrier();
    const u16 wand = m.id("hex_wand");
    for (u32 i = 0; i < kMaxDroppedItems + 20; ++i) {
        REQUIRE(m.w->spawn_dropped_item(wand, Vec3(-1000, 500, 40), Vec3(), 0, 0, true, kNullEntity));
        if (i == 5) m.step();
    }
    CHECK(m.w->dropped_items().size() == kMaxDroppedItems);
    m.kill(c);
    m.step();
    const EntityHandle seed = m.s().seed;
    const DroppedItemComponent* d = m.w->dropped_items().get(seed.index());
    REQUIRE(d);
    CHECK(d->item == m.id("rift_seed") + 1u);
    // Later drops push out wands, never the seed.
    for (u32 i = 0; i < kMaxDroppedItems + 20; ++i) {
        m.w->spawn_dropped_item(wand, Vec3(-1000, 500, 40), Vec3(), 0, 0, true, kNullEntity);
    }
    CHECK(m.w->entity(seed));
}

TEST_CASE("sunder world: a Warden killed by a projectile on the last tick of the Seal has not Sealed") {
    Match m;
    m.until_live();
    m.plant();
    m.start_seal(kWar0);
    SunderState& s = m.s();
    // A lethal bolt that arrives on the tick the Seal completes: both are decided in one tick.
    const EntityHandle h = m.w->spawn_entity(EntityType::Projectile, "test_bolt");
    ProjectileComponent* pc = m.w->projectiles().add(h.index());
    REQUIRE(pc);
    const ItemSpellDef& staff = m.def("fireball_staff");
    const Vec3 at = m.p(kWar0).pm.origin;
    pc->owner = m.handle(kCov1);
    pc->item = static_cast<u16>(staff.item_id + 1u);
    pc->spell = static_cast<u16>(staff.item_id * 2u);
    pc->direct_damage = 500.0f;
    pc->radius = 2.0f;
    pc->expire_tick = m.w->tick() + 64;
    pc->traj = projectile_trajectory(at + Vec3(30, 0, 0), Vec3(-1, 0, 0), 2000.0f, 0.0f, sub_ticks(m.w->tick()));
    m.w->entity(h)->origin = at + Vec3(30, 0, 0);
    s.seal_progress = sunder_seal_total(m.w->rules().sunder) - s.seal_rate;
    m.step();
    REQUIRE_FALSE(m.p(kWar0).alive);
    CHECK(m.count(ModeEventKind::Sealed) == 0);
    CHECK(s.phase == MatchPhase::RiftPlanted);
}

TEST_CASE("sunder world: a new round mends what was broken") {
    SunderRules r = short_rules();
    r.round_time = 5.0f;
    Match m(r);
    m.until_live();
    const u32 index = stest::find_entity(*m.w, "func_breakable");
    const EntityHandle crate = m.w->entities().handle_of(index);
    const auto solid = [&] {
        return m.w->collision()
            .trace(Vec3(500, 650, 40), Vec3(700, 650, 40), Vec3(), Vec3(), grim::gbsp::kMaskShot)
            .hit();
    };
    CHECK(solid());
    m.damage(crate, 60.0f);
    CHECK(m.w->breakables().get(index)->broken);
    CHECK_FALSE(solid());
    m.until(MatchPhase::FreezeTime);
    CHECK_FALSE(m.w->breakables().get(index)->broken);
    CHECK(m.w->breakables().get(index)->health == 50.0f);
    CHECK(solid());
    EntityState state;
    REQUIRE(m.w->fill_entity_state(index, state));
    CHECK(state.solid == static_cast<u8>(SolidKind::BrushModel));
    CHECK((state.effect_bits & kEfHidden) == 0);
}

TEST_CASE("sunder world: a sold ward gives back what was worn before") {
    Match m;
    m.until(MatchPhase::FreezeTime);
    m.step();
    PlayerComponent& p = m.p(kWar0);
    p.gold = 5000;
    p.ward = 60.0f;
    p.has_hood = true;
    REQUIRE(m.buy(kWar0, "ward") == BuyRefusal::None);
    CHECK(p.ward == 100.0f);
    REQUIRE(m.sell(kWar0, "ward") == BuyRefusal::None);
    CHECK(p.ward == 60.0f);
    CHECK(p.has_hood);
    CHECK(p.gold == 5000);
    // Selling the lower tier takes the upgrade bought on top of it back too.
    p.ward = 0.0f;
    p.has_hood = false;
    REQUIRE(m.buy(kWar0, "ward") == BuyRefusal::None);
    REQUIRE(m.buy(kWar0, "ward_hood") == BuyRefusal::None);
    REQUIRE(m.sell(kWar0, "ward") == BuyRefusal::None);
    CHECK(p.ward == 0.0f);
    CHECK_FALSE(p.has_hood);
    CHECK(p.gold == 5000);
    CHECK(m.sell(kWar0, "ward_hood") == BuyRefusal::NotForSale);
}

TEST_CASE("sunder world: more players than spawn points stand beside their own side's, not at the enemy's") {
    Match m(short_rules(), 7, 5);
    m.until(MatchPhase::FreezeTime);
    m.step();
    for (u32 slot = 0; slot < 12; ++slot) {
        CAPTURE(slot);
        const Vec3 at = m.p(slot).pm.origin;
        CHECK(m.p(slot).alive);
        CHECK(((at.x < 0.0f) == (m.p(slot).team == kTeamCovenant)));
        for (u32 other = 0; other < slot; ++other) {
            const Vec3 d = m.p(other).pm.origin - at;
            CHECK(grim::max(grim::abs(d.x), grim::abs(d.y)) >= 32.0f);
        }
    }
}

TEST_CASE("sunder world: dropping a recharging focus leaves the wand ready") {
    Match m;
    m.until_live();
    place(*m.w, kWar0, Vec3(1000, 600, 40));
    m.give(kWar0, "frostshard_staff");
    PlayerComponent& p = m.p(kWar0);
    p.spell.charges[p.held_index] = 1;
    m.cmds[kWar0].buttons = kButtonRecharge;
    m.step(2);
    REQUIRE(p.spell.recharge_end_tick != 0);
    m.cmds[kWar0].buttons = 0;
    REQUIRE(m.w->player_action(kWar0, PlayerAction::Drop, 0));
    CHECK(p.spell.recharge_end_tick == 0);
    m.step(40);  // the deploy
    const u32 casts = p.spell.cast_seq;
    m.tap(kWar0, kButtonCast);
    CHECK(p.spell.cast_seq == casts + 1);
}
