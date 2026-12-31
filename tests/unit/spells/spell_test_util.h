// Shared helpers of the tests that run spells in a world (spells, bots, replay): a world with the game's items and every
// game system, driven by one command per player, and the range map (the numbers of content/maps/spike_d.map).
#pragma once

#include <cmath>

#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_spell.h"
#include "game/server/sv_sunder.h"
#include "game/shared/effect_events.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"
#include "test_support.h"
#include "unit/game/game_test_util.h"

namespace stest {

using namespace gtest;

// Registers the game systems, as sv_init does, for the lifetime of the test.
struct SystemsOn {
    SystemsOn() {
        game::sv_spells_init();
        game::sv_sunder_init();
        game::sv_archetypes_init();
        game::sv_minions_init();
    }
    ~SystemsOn() {
        game::sv_minions_shutdown();
        game::sv_archetypes_shutdown();
        game::sv_sunder_shutdown();
        game::sv_spells_shutdown();
    }
    SystemsOn(const SystemsOn&) = delete;
    SystemsOn& operator=(const SystemsOn&) = delete;
};

// A world with the shipped items and archetypes. Every human player gets its command of `cmds` each tick.
struct Sim {
    SystemsOn systems;
    std::string item_text = grim_test::read_source_text("content/defs/items.gdf");
    std::string archetype_text = grim_test::read_source_text("content/defs/archetypes.gdf");
    game::ItemTable items;
    std::unique_ptr<game::GameWorld> w;
    game::SpellWorld* sw = nullptr;
    game::UserCmd cmds[game::kMaxPlayers] = {};
    u32 view_lag[game::kMaxPlayers] = {};  // ticks between the world and what the player's client shows
    u32 command = 0;
    u32 seen[game::kSpellEvCount] = {};  // spell events of every tick run

    explicit Sim(const std::vector<u8>& map, game::GameWorldConfig cfg = game::GameWorldConfig(),
                 const char* name = "testmap") {
        REQUIRE(items.load_gdf(item_text, "items.gdf").ok());
        game::sv_spells_set_definitions_override(item_text);
        game::sv_archetypes_set_definitions_override(archetype_text);
        cfg.items = &items;
        w = make_world(map, cfg, name);
        sw = game::sv_spell_world(*w);
        REQUIRE(sw);
    }
    ~Sim() {
        w.reset();
        game::sv_spells_set_definitions_override({});
        game::sv_archetypes_set_definitions_override({});
    }
    Sim(const Sim&) = delete;
    Sim& operator=(const Sim&) = delete;

    // ---- Players ----
    u32 add(const char* name, Vec3 at, u8 team = game::kTeamNone) {
        const i32 slot = w->add_player(name, team, false);
        REQUIRE(slot >= 0);
        place(*w, static_cast<u32>(slot), at);
        w->player(static_cast<u32>(slot))->ward = 0.0f;
        return static_cast<u32>(slot);
    }
    game::PlayerComponent& p(u32 slot) {
        game::PlayerComponent* pc = w->player(slot);
        REQUIRE(pc);
        return *pc;
    }
    game::EntityHandle handle(u32 slot) const { return w->player_handle(slot); }
    f32 health(u32 slot) { return p(slot).health; }
    bool has(u32 slot, u32 status) { return game::status_active(p(slot).status_end_tick, status, w->tick()); }
    Vec3 eye(u32 slot) { return game::spell_eye(p(slot).pm); }
    Vec3 feet(u32 slot) { return Vec3(p(slot).pm.origin.x, p(slot).pm.origin.y, game::pmove_feet_z(p(slot).pm)); }
    u32 mode_bits(u32 slot) const { return w->entities().at(game::GameWorld::player_entity_index(slot)).mode_bits; }

    // ---- Items ----
    u16 id(const char* item) const {
        const i32 i = items.find_id(item);
        REQUIRE_MESSAGE(i >= 0, item);
        return static_cast<u16>(i);
    }
    const game::ItemSpellDef& def(const char* item) const {
        const game::ItemSpellDef* d = sw->spells.item(id(item));
        REQUIRE_MESSAGE(d, item);
        return *d;
    }
    bool owns(u32 slot, const char* item) const { return w->find_inventory_item(slot, id(item)) >= 0; }
    // Takes `item` of the inventory in hand and waits for the deploy.
    void hold(u32 slot, const char* item) {
        const i32 index = w->find_inventory_item(slot, id(item));
        REQUIRE(index >= 0);
        cmds[slot].item_select = static_cast<u8>(index + 1);
        run(48);
        REQUIRE(p(slot).held_index == static_cast<u8>(index));
    }
    void give(u32 slot, const char* item) {
        REQUIRE(w->add_inventory_item(slot, id(item)) >= 0);
        hold(slot, item);
    }
    u16 charges(u32 slot) { return p(slot).spell.charges[p(slot).held_index]; }

    // ---- Commands ----
    void look_at(u32 slot, Vec3 target, u16 buttons = 0) {
        const grim::Angles a = grim::vec_to_angles(target - eye(slot));
        cmds[slot] = cmd(a.yaw, a.pitch, 0, 0, buttons);
    }
    void run(u32 ticks = 1) {
        for (u32 t = 0; t < ticks; ++t) {
            for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
                if (!w->player(slot) || w->player(slot)->bot) continue;
                cmds[slot].command_number = ++command;
                cmds[slot].tick = w->tick() - view_lag[slot];
                w->set_player_cmd(slot, cmds[slot]);
                cmds[slot].item_select = 0;  // a selection is one command
            }
            w->run_tick();
            for (const game::GameEvent& e : w->events()) {
                const u32 kind = e.flags & game::kSpellEvKindMask;
                if (e.type == game::GameEventType::Spell && kind < game::kSpellEvCount) ++seen[kind];
            }
        }
    }
    // One tick of `buttons` while looking at `target`, then one tick without them.
    void press(u32 slot, Vec3 target, u16 buttons = game::kButtonCast) {
        look_at(slot, target, buttons);
        run();
        cmds[slot].buttons = 0;
        run();
    }
    // One tick of `buttons` (the view stays), then lets go of them for the next tick.
    void tap(u32 slot, u16 buttons) {
        cmds[slot].buttons = buttons;
        run();
        cmds[slot].buttons = 0;
    }

    // ---- What happened in the last tick ----
    // The n-th spell event of `kind`.
    const game::GameEvent* event(u8 kind, u32 n = 0) const {
        for (const game::GameEvent& e : w->events()) {
            if (e.type == game::GameEventType::Spell && (e.flags & game::kSpellEvKindMask) == kind && n-- == 0)
                return &e;
        }
        return nullptr;
    }
    u32 events(u8 kind) const {
        u32 n = 0;
        while (event(kind, n)) ++n;
        return n;
    }

    // ---- Effects without a cast ----
    void damage(game::EntityHandle victim, f32 amount, game::EntityHandle attacker = {},
                game::DamageType type = game::DamageType::Generic, u32 flags = 0) {
        game::DamageInfo info;
        info.amount = amount;
        info.attacker = attacker;
        info.type = type;
        info.flags = flags;
        w->apply_damage(victim, info);
    }
    // The utility `item` goes off at `at`.
    void go_off(const char* item, Vec3 at, Vec3 normal = Vec3(0, 0, 1)) {
        game::combat_go_off(*sw, game::kNullEntity, game::kNullEntity, def(item), at, normal);
    }
    // The field of `item` starts at `at`.
    void field(u32 owner, const char* item, Vec3 at) {
        game::combat_spawn_field(*sw, handle(owner), def(item), def(item).cast[0], at);
    }
};

// ---- The range: a shooter at (-1536, 0) and 15 dummies, 5 distances x (no ward, ward, ward + hood) ----
inline std::vector<u8> build_range_map() {
    constexpr f32 kShooterX = -1536.0f;
    MapBuilder b("spell test map");
    b.room(Vec3(-1700, -2200, 0), Vec3(1600, 2200, 640));
    b.spawn(Vec3(kShooterX, 0, 40));
    int k = 0;
    for (const f32 distance : {250.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f}) {
        for (int ward = 0; ward < 3; ++ward, ++k) {
            const f32 deg = -42.0f + 6.0f * static_cast<f32>(k);
            const double rad = static_cast<double>(deg) * 3.14159265358979323846 / 180.0;
            const Vec3 at(kShooterX + distance * static_cast<f32>(std::cos(rad)),
                          distance * static_cast<f32>(std::sin(rad)), 40.0f);
            b.entity_at("info_target_dummy", at, deg + 180.0f, "ward " + std::to_string(ward) + "; respawn 0.5");
        }
    }
    return b.build("spike_d_test", 0x5D00);
}

}  // namespace stest
