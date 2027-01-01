// Players on connections of their own latency, against one real server (latency_test.cpp): each has a client that runs
// at its own frame rate and that the test drives command by command, by what the client shows.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "game/server/sv_spell.h"
#include "netsim_test_util.h"
#include "test_support.h"

namespace netsim_test {

using grim::i32;
using grim::u16;
using grim::usize;

// What the connection and the computer of a player do.
struct Link {
    f32 rtt_ms = 0.0f;
    f32 jitter_ms = 0.0f;  // +/-, each way
    f32 loss_pct = 0.0f;   // each way
    f64 fps = 144.0;
};

struct SpellsOn {
    SpellsOn() { game::sv_spells_init(); }
    ~SpellsOn() { game::sv_spells_shutdown(); }
    SpellsOn(const SpellsOn&) = delete;
    SpellsOn& operator=(const SpellsOn&) = delete;
};

// The game's items, for the server and for the clients' predictions.
struct GameItems {
    std::string text = grim_test::read_source_text("content/defs/items.gdf");
    game::ItemTable table;
    game::SpellTable spells;
    GameItems() {
        REQUIRE(table.load_gdf(text, "items.gdf").ok());
        REQUIRE(spells.load_gdf(text, "items.gdf", table).ok());
        game::sv_spells_set_definitions_override(text);
    }
    ~GameItems() { game::sv_spells_set_definitions_override({}); }
    GameItems(const GameItems&) = delete;
    GameItems& operator=(const GameItems&) = delete;
};

class LatencyLab {
public:
    using Drive = std::function<void(const game::NetClient&, game::UserCmd&)>;

    struct Seat final : game::CmdSource {
        Link link;
        std::unique_ptr<grim::LoopbackTransport> wire;
        std::unique_ptr<grim::FakeNetConditions> net;
        game::NetClient client;
        Drive drive;
        f64 next_frame = 0.0;
        u32 slot = 0;
        void build_cmd(const game::NetClient& c, game::UserCmd& cmd) override {
            if (drive) drive(c, cmd);
        }
    };

    LatencyLab(const std::vector<Link>& links, std::vector<u8> (*build_map)()) : sim_(options(items_, build_map)) {
        for (usize i = 0; i < links.size(); ++i) add_seat(links[i], static_cast<u32>(i));
        run(1.0);
        for (auto& s : seats_) {
            REQUIRE(s->client.active());
            s->slot = s->client.own_entity() - game::GameWorld::player_entity_index(0);
        }
    }

    ~LatencyLab() {
        for (auto& s : seats_) s->client.release_transport();
    }
    LatencyLab(const LatencyLab&) = delete;
    LatencyLab& operator=(const LatencyLab&) = delete;

    game::GameWorld& world() { return *sim_.world; }
    game::SpellWorld& spells() { return *game::sv_spell_world(world()); }
    game::NetServer& server() { return *sim_.server; }
    Seat& seat(u32 i) { return *seats_[i]; }
    f64 now() const { return sim_.clock.now(); }
    game::PlayerComponent& player(u32 i) { return *world().player(seats_[i]->slot); }
    u16 item(const char* name) const {
        const i32 id = items_.table.find_id(name);
        REQUIRE(id >= 0);
        return static_cast<u16>(id);
    }

    // Puts a player somewhere at rest, looking along `yaw`, unhurt.
    void place(u32 i, Vec3 at) {
        game::PlayerComponent& p = player(i);
        p.pm = game::pmove_spawn_state(at);
        game::pmove_drop_to_floor(p.pm, world().move_vars(), game::CollisionPmoveWorld(&world().collision()));
        world().entity(world().player_handle(seats_[i]->slot))->origin = p.pm.origin;
        p.health = 100.0f;
    }
    void give(u32 i, const char* name) {
        const i32 index = world().add_inventory_item(seats_[i]->slot, item(name));
        REQUIRE(index >= 0);
        REQUIRE(world().select_item(seats_[i]->slot, static_cast<u8>(index + 1)));
    }

    // Runs the server at 64 Hz and every client at its own frame rate. `after_tick`: after each tick of the server;
    // `after_frame`: after each frame of a client.
    void run(f64 seconds, const std::function<void()>& after_tick = nullptr,
             const std::function<void(u32)>& after_frame = nullptr) {
        const f64 end = now() + seconds;
        while (true) {
            f64 next = next_tick_;
            for (const auto& s : seats_) next = std::min(next, s->next_frame);
            if (next > end) break;
            sim_.clock.set(next);
            if (next_tick_ <= next) {
                sim_.server->before_tick(world());
                world().run_tick();
                sim_.server->after_tick(world());
                next_tick_ += grim::kTickSeconds;
                if (after_tick) after_tick();
            }
            for (u32 i = 0; i < seats_.size(); ++i) {
                Seat& s = *seats_[i];
                if (s.next_frame > next) continue;
                s.client.update(now(), &s);
                s.next_frame += 1.0 / s.link.fps;
                if (after_frame) after_frame(i);
            }
        }
        sim_.clock.set(end);
    }

private:
    static SimOptions options(const GameItems& items, std::vector<u8> (*build_map)()) {
        SimOptions o = perfect_network(0);
        o.items = &items.table;
        o.build_map = build_map;
        o.respawn_time = 1.0f;
        return o;
    }

    void add_seat(const Link& link, u32 index) {
        auto s = std::make_unique<Seat>();
        s->link = link;
        s->wire = std::make_unique<grim::LoopbackTransport>(*sim_.hub);
        s->net = std::make_unique<grim::FakeNetConditions>(*s->wire, 77 + index, &sim_.clock);
        grim::FakeNetSettings fs;
        fs.lag_ms = link.rtt_ms * 0.5f;
        fs.jitter_ms = link.jitter_ms;
        fs.loss_pct = link.loss_pct;
        fs.incoming = true;  // both ways, so that each player has their own latency
        s->net->set_settings(fs);
        game::NetClientConfig c;
        c.name.format("player%u", index);
        c.clock = &sim_.clock;
        c.maps = &sim_.maps;
        c.use_cvars = false;
        REQUIRE(s->client.init(c).ok());
        s->client.set_spells(&items_.spells);
        REQUIRE(s->client.connect(*s->net, grim::NetAddress::loopback()).ok());
        s->next_frame = now() + 0.003 * static_cast<f64>(index);
        seats_.push_back(std::move(s));
    }

    SpellsOn spells_on_;
    GameItems items_;
    Sim sim_;
    f64 next_tick_ = 1.0;
    std::vector<std::unique_ptr<Seat>> seats_;
};

// The hit boxes of the character `es` where a client shows it.
inline game::CharacterHitboxSet shown_boxes(const game::EntityState& es) {
    game::HitboxPose pose = game::HitboxPose::Idle;
    if (es.duck_frac > 127) {
        pose = game::HitboxPose::Crouch;
    } else if (grim::length2d(es.velocity) > game::kHitboxRunSpeed) {
        pose = game::HitboxPose::Run;
    }
    game::CharacterHitboxSet set;
    game::sv_hitbox_model().place(pose, es.origin + Vec3(0.0f, 0.0f, static_cast<f32>(es.mins[2])), es.angles[1], set);
    return set;
}

inline const game::EntityState* shown_entity(const game::NetClient& c, u32 slot) {
    for (u32 i = 0; i < c.entity_count(); ++i) {
        if (c.entity(i).number == game::GameWorld::player_entity_index(slot)) return &c.entity(i);
    }
    return nullptr;
}

inline Vec3 box_center(const game::CharacterHitboxSet& set, u8 group) {
    for (u32 i = 0; i < set.count; ++i) {
        if (set.groups[i] == group) return set.boxes[i].center;
    }
    return (set.mins + set.maxs) * 0.5f;
}

inline void look_at(const game::NetClient& c, Vec3 target, game::UserCmd& cmd) {
    const game::LocalView& v = c.local_view();
    const Vec3 eye = v.state.pm.origin + Vec3(0.0f, 0.0f, v.state.pm.view_offset);
    game::usercmd_set_angles(cmd, grim::vec_to_angles(target - eye));
}

}  // namespace netsim_test
