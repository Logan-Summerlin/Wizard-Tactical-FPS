// The game client (see cl_main.h): listen server, NetClient, map binding,
// frame assembly and the client console commands.
#include "game/client/cl_main.h"
#include "game/client/cl_ambient.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/net/enet_transport.h"
#include "engine/net/gns_transport.h"
#include "engine/net/loopback_transport.h"
#include "engine/render/fx.h"
#include "engine/render/lights.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/world.h"
#include "game/client/cl_clock.h"
#include "game/client/cl_debug.h"
#include "game/client/cl_demo.h"
#include "game/client/cl_freecam.h"
#include "game/client/cl_hud.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/client/cl_map_fx.h"
#include "game/client/cl_menu.h"
#include "game/client/cl_reload.h"
#include "game/client_net/cl_net.h"
#include "game/server/sv_cvars.h"
#include "game/server/sv_main.h"
#include "game/server/sv_net.h"

namespace game {
namespace {

// Listen server ticks run per client frame at most (0.125 s of world time).
constexpr u32 kMaxServerTicksPerFrame = 8;

grim::Cvar password("password", "", grim::CVAR_SECRET, "Server password");
grim::Cvar last_server("ui_last_server", "", grim::CVAR_ARCHIVE, "Last remote server");
grim::Cvar cl_name("name", "player", grim::CVAR_ARCHIVE | grim::CVAR_USERINFO, "Player name");

constexpr u32 kSyncPumpRounds = 64;  // loopback handshake rounds of a synchronous `map`

// Forwards everything to the NetServer and, after a map load, pumps the local
// loopback connection so `map` returns with the client's map loaded.
class ListenHook final : public ServerNetHook {
public:
    NetServer* server = nullptr;
    void (*after_map_loaded)() = nullptr;
    void (*map_released)() = nullptr;

    void on_map_loaded(GameWorld& world) override {
        server->on_map_loaded(world);
        if (after_map_loaded) after_map_loaded();
    }
    void on_map_unloading(GameWorld& world) override { server->on_map_unloading(world); }
    void on_map_released() override {
        if (map_released) map_released();
    }
    void before_tick(GameWorld& world) override { server->before_tick(world); }
    void after_tick(GameWorld& world) override { server->after_tick(world); }
    void print_status() override { server->print_status(); }
};

struct ClientState {
    ClientConfig config;
    bool initialized = false;
    // Networking.
    NetClient* net = nullptr;
    ClientInput input;
    grim::LoopbackHub* hub = nullptr;
    grim::LoopbackTransport* sv_loop = nullptr;
    grim::LoopbackTransport* cl_loop = nullptr;
    NetServer* server = nullptr;
    ListenHook hook;
    bool listen = false;                // the listen server is running (sv_* hosts the world)
    grim::Transport* remote = nullptr;  // remote connection
    grim::FixedString<16> join_side;
    grim::FixedTimestep server_step;
    // Spectating (dead in Sunder): the followed teammate's entity and the attack button last frame.
    u32 spectated = 0;
    bool spectate_attack_held = false;
    // The map bound to the world renderer.
    grim::SharedBspMap bound_map;
    u64 bound_generation = 0;
    u64 demo_generation = 0;
    u64 shown_gamestate = 0;  // NetClientStats::gamestates of the world shown
    u32 bound_cs_serial = 0xFFFFFFFFu;
    grim::FixedString<grim::kMaxLightStyleLength + 1> default_styles[kCsMaxLightStyles];
    // Clocks.
    bool paused = false;     // the local world stood still last frame
    f64 clock_offset = 0.0;  // now_seconds() - time_seconds(): what `pause` and `timescale` took away or added
    f64 client_time = 0.0;
    f32 frame_dt = 0.0f;
    bool quit = false;
};

ClientState& cs() {
    static ClientState s;
    return s;
}

// The local network connection runs on world time, so that a slow or held world does not look like a slow network.
f64 now_seconds() { return grim::time_seconds() + cs().clock_offset; }

// Shares the map of the listen server with the client: nothing changes in it after loading.
class LocalMapProvider final : public VfsMapProvider {
public:
    grim::SharedBspMap in_use(std::string_view name, u64 map_hash) override {
        const GameWorld* w = cs().listen ? sv_world() : nullptr;
        return w && w->map_name() == name && w->map_hash() == map_hash ? w->shared_bsp() : grim::SharedBspMap();
    }
};

NetClientConfig net_config() {
    static LocalMapProvider s_maps;
    NetClientConfig c;
    c.maps = &s_maps;
    c.name.assign(cl_name.view().substr(0, 31));
    c.use_cvars = true;
    return c;
}

// ---- Map binding ----

// Forgets everything the client keeps about the world it shows. Entity numbers and config string ids start again with
// every world, also when the same map starts again, so whatever is kept by one of them must be forgotten here.
void forget_world() {
    ClientState& s = cs();
    view_reset();
    hud_reset();
    radar_reset();
    buymenu_close();
    grim::fx_stop_all();
    s.spectated = 0;
    s.spectate_attack_held = false;
    s.bound_cs_serial = 0xFFFFFFFFu;
}

// 1 when a wall stands between the ear and the sound. A sound on or just inside a surface (a torch) is not behind it.
f32 sound_occlusion(grim::Vec3 listener, grim::Vec3 source, void* user) {
    constexpr f32 kAtSurface = 32.0f;
    const auto* collision = static_cast<const grim::CollisionWorld*>(user);
    const grim::TraceResult tr =
        collision->trace(listener, source, grim::Vec3(), grim::Vec3(), grim::gbsp::kContentsSolid);
    return tr.fraction < 1.0f && grim::length(tr.end_pos - source) > kAtSurface ? 1.0f : 0.0f;
}

void unbind_map() {
    ClientState& s = cs();
    if (!s.bound_map) return;
    forget_world();
    map_fx_clear();
    ambient_clear();
    grim::audio_set_occlusion_fn(nullptr, nullptr);
    freecam_map_unloaded();
    grim::render_scene_set_map(nullptr, nullptr);
    grim::world_unload();
    s.bound_map.reset();
    s.bound_generation = 0;
}

void bind_map(const grim::SharedBspMap& map, const grim::CollisionWorld* collision, u64 generation) {
    ClientState& s = cs();
    unbind_map();
    const u64 t0 = grim::time_nanoseconds();
    if (grim::Status st = grim::world_load(*map); !st) {
        grim::log_error("client: world renderer: %s", st.error().message);
        return;
    }
    grim::render_scene_set_map(&*map, collision);
    map_fx_load(map->entities_text());
    ambient_load(map->entities_text());
    // The audio only reads the collision; its callback type has no const.
    grim::audio_set_occlusion_fn(sound_occlusion, const_cast<grim::CollisionWorld*>(collision));
    s.bound_map = map;
    s.bound_generation = generation;
    // The light style patterns of defs/lightstyles.gdf (world_load loaded them):
    // a config string "" means "back to the default".
    for (u32 i = 0; i < kCsMaxLightStyles; ++i) s.default_styles[i].assign(grim::render_lightstyle_pattern(i));
    view_preload(sv_items(), map->entities_text());
    const f64 ms = static_cast<f64>(grim::time_nanoseconds() - t0) * 1e-6;
    const grim::FixedString<64> name(map->name());
    freecam_map_loaded(*map, name.c_str(), ms);
    cl_input_release_all();
    s.input.reset();
}

}  // namespace

void cl_forget_world() { forget_world(); }

void cl_rebind_map() { unbind_map(); }  // sync_map_binding binds it again in this frame's update

void cl_demo_world_released(const GameWorld& world) {
    if (&*cs().bound_map == &world.bsp()) unbind_map();
}

namespace {

// Config string light styles (switchable lights) into the renderer.
void apply_light_styles(const ConfigStrings& strings) {
    ClientState& s = cs();
    if (strings.serial() == s.bound_cs_serial) return;
    s.bound_cs_serial = strings.serial();
    for (u32 i = 0; i < kCsMaxLightStyles; ++i) {
        std::string_view want = strings.get(kCsLightStyles + i);
        if (want.empty()) want = s.default_styles[i].view();
        if (grim::render_lightstyle_pattern(i) != want) grim::render_set_lightstyle(i, want);
    }
}

// Binds whatever the client should show: the demo world, else the NetClient's map.
void sync_map_binding() {
    ClientState& s = cs();
    if (const GameWorld* w = demo_world()) {
        if (&*s.bound_map != &w->bsp() || s.bound_generation != s.demo_generation) {
            bind_map(w->shared_bsp(), &w->collision(), s.demo_generation);
        }
        return;
    }
    if (s.net && s.net->map_loaded() && s.net->state() != NetClientState::Disconnected) {
        const u64 gen = s.net->stats().map_loads + 1;  // a new map load gives a new generation
        const u64 gamestate = s.net->stats().gamestates;
        if (gamestate != s.shown_gamestate) forget_world();
        s.shown_gamestate = gamestate;
        if (&*s.bound_map != &*s.net->map() || s.bound_generation != gen)
            bind_map(s.net->map(), &s.net->collision(), gen);
        return;
    }
    unbind_map();
}

// ---- Connections ----

void stop_listen_server() {
    ClientState& s = cs();
    if (!s.listen) return;
    if (s.server) {
        s.server->stop("server shutting down");
        for (int i = 0; i < 4; ++i) s.server->poll_idle();
    }
    // With the hook still installed, so the NetServer forgets the world before it is destroyed.
    sv_shutdown();  // destroys the world; `map` starts a new one
    sv_set_net_hook(nullptr);
    s.listen = false;
}

void disconnect_all(const char* reason) {
    ClientState& s = cs();
    if (s.net && s.net->state() != NetClientState::Disconnected) s.net->disconnect(reason);
    if (s.server && s.listen) s.server->poll_idle();  // deliver the disconnect
    stop_listen_server();
    if (s.remote) {
        if (s.net) {
            s.net->release_transport();       // it would keep polling the deleted transport
            s.net->set_config(net_config());  // the local config again: it holds no server password
        }
        s.remote->flush();
        s.remote->shutdown();
        grim::mem_delete(s.remote);
        s.remote = nullptr;
        // Back to local play: the listen server's sv_cheats decides again.
        grim::cvar_set_replicated_locked(false);
        grim::cvar_set_cheats_allowed(sv_cheats.b());
    }
    unbind_map();
}

void update_net(CmdSource* input) {
    ClientState& s = cs();
    s.net->set_spells(&cl_spells(sv_items()));  // read again with the server's definitions: a new address
    s.net->update(now_seconds(), input);
}

// Pumps the loopback until the client has loaded the server's map (or gives up).
void pump_local() {
    ClientState& s = cs();
    if (!s.listen || !s.net || !s.server) return;
    for (u32 i = 0; i < kSyncPumpRounds; ++i) {
        update_net(nullptr);
        s.server->poll_idle();
        const NetClientState st = s.net->state();
        if ((st == NetClientState::Primed || st == NetClientState::Active) && s.net->map_loaded() &&
            s.net->gamestate().map_name.view() == (sv_world() ? sv_world()->map_name() : std::string_view())) {
            break;
        }
        if (st == NetClientState::Disconnected) break;
    }
    sync_map_binding();
}

// After game/server's `map` (or map_restart) loaded a world: start the listen
// server's network side on first use, connect the local client, pump.
void on_server_map_loaded() {
    ClientState& s = cs();
    if (!s.listen) return;
    if (s.net->state() == NetClientState::Disconnected) {
        if (grim::Status st = s.net->connect(*s.cl_loop, grim::NetAddress::loopback()); !st) {
            grim::log_error("client: loopback connect: %s", st.error().message);
            return;
        }
    }
    s.server_step = grim::FixedTimestep();
    pump_local();
}

void release_map() {
    unbind_map();
    if (cs().net) cs().net->release_map();
}

bool start_listen_server() {
    ClientState& s = cs();
    if (s.listen) return true;
    if (s.remote || (s.net && s.net->state() != NetClientState::Disconnected)) disconnect_all("starting a local game");
    if (!s.sv_loop->is_active()) {
        if (grim::Status st = s.sv_loop->listen(0, kMaxPlayers); !st) {
            grim::log_error("client: listen server: %s", st.error().message);
            return false;
        }
    }
    sv_init(ServerConfig{.dedicated = false});
    NetServerConfig nc;
    nc.server_info.assign("listen server");
    // Loopback only: the local player is the one network client (bots live in the world, not on the network). Keeps the
    // client inside its Network budget.
    nc.max_clients = 1;
    if (!s.server->running()) {
        if (grim::Status st = s.server->start(*s.sv_loop, nc); !st) {
            grim::log_error("client: listen server: %s", st.error().message);
            return false;
        }
    }
    s.hook.server = s.server;
    s.hook.after_map_loaded = &on_server_map_loaded;
    s.hook.map_released = &release_map;
    sv_set_net_hook(&s.hook);
    s.listen = true;
    return true;
}

// ---- Commands ----

void connect_remote(std::string_view host, std::string_view secret, const char* side) {
    ClientState& s = cs();
    grim::NetAddress address;
    auto fail = [](const char* reason) {
        grim::log_error("connect: %s", reason);
        menu_network(reason, false);
    };
    if (const char* error = cl_resolve_server(host, address)) {
        fail(error);
        return;
    }
    demo_stop();
    disconnect_all("connecting elsewhere");
    s.remote = grim::create_udp_transport();
    auto config = net_config();
    config.password.assign(secret);
    s.net->set_config(config);
    if (auto st = s.net->connect(*s.remote, address); !st) {
        fail(st.error().message);
        disconnect_all("failed");
        return;
    }
    grim::cvar_set_replicated_locked(true);
    grim::cvar_set_cheats_allowed(false);
    freecam_revoke_cheats();
    s.join_side.assign(side);
    grim::FixedString<128> saved(host);
    grim::log_info("connecting to %s ...", saved.c_str());
    if (menu_is_open()) menu_network("Connecting to", true);
}

void cmd_connect(const grim::CmdArgs& args) {
    if (args.argc() < 2 || args.argc() > 3) {
        grim::log_info("usage: connect <host[:port]> [password]");
        return;
    }
    // A password on the command sets the cvar (never archived, never printed), so `reconnect` and the
    // Join screen use it too.
    if (args.argc() == 3) password.set(args.argv(2));
    connect_remote(args.argv(1), password.view(), "");
}

void cmd_reconnect(const grim::CmdArgs&) {
    if (cs().listen && sv_world()) grim::cbuf_insert_text("map_restart\n");
    else if (!last_server.view().empty()) connect_remote(last_server.view(), password.view(), "");
    else grim::log_info("reconnect: no server to reconnect to");
}

void cmd_rcon(const grim::CmdArgs& args) {
    if (!cs().remote || !cs().net->send_rcon(grim::cvar_find("rcon_password")->view(), args.args_from(1)))
        grim::log_warn("rcon: use an encrypted connection, set rcon_password and supply a command");
}

void cmd_disconnect(const grim::CmdArgs&) {
    demo_stop();
    disconnect_all("disconnect");
}

// The listen server normally starts on its own (cl_init, after a demo or a disconnect); game/server's `map` then loads
// into it and ListenHook connects the local client.
void cmd_listen(const grim::CmdArgs&) { start_listen_server(); }

// ---- Frame ----

bool build_net_frame(ClientFrame* f) {
    ClientState& s = cs();
    NetClient& n = *s.net;
    if (!n.map_loaded() || n.state() == NetClientState::Disconnected || &*s.bound_map != &*n.map()) return false;
    f->map = &*n.map();
    f->cs = &n.config_strings();
    f->items = &sv_items();
    f->entities = n.entity_count() ? grim::Span<const EntityState>(&n.entity(0), n.entity_count())
                                   : grim::Span<const EntityState>();
    f->own_entity = n.own_entity();
    const LocalView& lv = n.local_view();
    f->has_player = lv.valid;
    if (lv.valid) {
        f->player = lv.state;
        f->player_tick = lv.tick;
        f->player_origin = lv.origin;
        f->view_height = lv.view_offset;
        f->player_velocity = lv.velocity;
    }
    f->view_angles = cl_view_angles();
    f->events = n.events();
    f->server_tick = n.latest_snapshot_tick();
    f->server_time = n.interpolation_tick() * grim::kTickSeconds;
    return true;
}

// A remote server runs the player commands (give, drop, buy, sell, ready) for the sender.
void forward_player_command(const char* line) {
    ClientState& s = cs();
    if (s.net && s.net->active() && !s.listen) {
        s.net->send_command(line);
    } else {
        grim::log_info("not connected to a server");
    }
}

bool alive_teammate(const EntityState& es, u8 team, u32 own) {
    return es.type == static_cast<u8>(EntityType::Player) && es.team == team && es.number != own &&
           !(es.effect_bits & (kEfDead | kEfHidden));
}

// Dead in Sunder: follow a living teammate in first person; a click moves to the next one.
void choose_spectated(ClientFrame& f) {
    ClientState& s = cs();
    const bool click = cl_button_down(kClAttack) && !s.spectate_attack_held;
    s.spectate_attack_held = cl_button_down(kClAttack);
    if (!f.has_player || f.player.alive || f.player.team == kTeamNone || !cl_frame_sunder(f)) {
        s.spectated = 0;
        return;
    }
    const EntityState* current = nullptr;
    const EntityState* first = nullptr;
    const EntityState* next = nullptr;
    for (const EntityState& es : f.entities) {
        if (!alive_teammate(es, f.player.team, f.own_entity)) continue;
        if (!first) first = &es;
        if (es.number == s.spectated) current = &es;
        if (!next && es.number > s.spectated) next = &es;
    }
    const EntityState* pick = current;
    if (!pick || click) pick = next ? next : first;
    if (!pick) {
        s.spectated = 0;
        return;
    }
    s.spectated = pick->number;
    f.spectated = pick->number;
    const f32 eye = pick->duck_frac > 127 ? kEyeOffsetDuck : kEyeOffsetStand;
    f.spectate_origin = pick->origin + grim::Vec3(0.0f, 0.0f, eye);
    f.spectate_angles = grim::Angles(pick->angles[0], pick->angles[1], 0.0f);
}

HudNet hud_net() {
    ClientState& s = cs();
    HudNet h;
    if (!s.net || !s.net->active()) return h;
    h.level = static_cast<u32>(net_graph.i());
    h.show = h.level > 0;
    const NetGraph& g = s.net->net_graph();
    h.ping_ms = g.ping_ms;
    h.jitter_ms = g.jitter_ms;
    h.loss_in = g.loss_in_pct;
    h.loss_out = g.loss_out_pct;
    h.choke = g.choke_pct;
    h.in_rate = g.in_bytes_per_sec;
    h.out_rate = g.out_bytes_per_sec;
    h.snapshot_bytes = g.snapshot_bytes;
    h.prediction_errors = g.prediction_errors;
    h.last_error = g.last_prediction_error;
    h.server_ms = g.server_frame_ms;
    h.lead_ticks = g.command_lead_ticks;
    h.interp_ms = g.interp_ms;
    h.extrapolating = g.extrapolating;
    return h;
}

}  // namespace

bool cl_init(const ClientConfig& config) {
    ClientState& s = cs();
    if (s.initialized) return true;
    s.config = config;
    cl_input_init();
    buymenu_init();
    sv_set_player_command_forwarder(forward_player_command);
    freecam_init(config.ui_font);
    hud_init(config.ui_font, config.hud_font);
    MenuConfig menu;
    menu.ui_font = config.ui_font;
    menu.big_font = config.hud_font.valid() ? config.hud_font : config.ui_font;
    menu.title = config.title;
    menu.version = config.version;
    menu_init(menu);
    view_init();
    demo_init();
    clock_init();
    reload_init();
    s.net = grim::mem_new<NetClient>(grim::MemTag::Network);
    if (grim::Status st = s.net->init(net_config()); !st) {
        grim::log_error("client: %s", st.error().message);
        // Undo what this function set up (cl_shutdown does nothing before initialized).
        demo_shutdown();
        view_shutdown();
        freecam_shutdown();
        grim::mem_delete(s.net);
        s.net = nullptr;
        return false;
    }
    s.hub = grim::mem_new<grim::LoopbackHub>(grim::MemTag::Network);
    s.sv_loop = grim::mem_new<grim::LoopbackTransport>(grim::MemTag::Network, *s.hub);
    s.cl_loop = grim::mem_new<grim::LoopbackTransport>(grim::MemTag::Network, *s.hub);
    s.server = grim::mem_new<NetServer>(grim::MemTag::Network);
    static grim::ConCommand rcon_cmd("rcon", cmd_rcon, "Remote server command");
    static grim::ConCommand connect_cmd("connect", cmd_connect, "Joins a server: connect <host[:port]> [password]");
    static grim::ConCommand disconnect_cmd("disconnect", cmd_disconnect, "Leaves the game (stops the local server)");
    static grim::ConCommand reconnect_cmd("reconnect", cmd_reconnect, "Reconnects to the last server");
    static grim::ConCommand listen_cmd("listen", cmd_listen, "Starts the listen server (map does this on its own)");
    // `map` (game/server) needs the listen server running: start it now so the
    // first `map` hooks the local client in. It is idle until a map loads.
    start_listen_server();
    s.initialized = true;
    return true;
}

void cl_shutdown() {
    ClientState& s = cs();
    if (!s.initialized) return;
    reload_shutdown();
    demo_shutdown();
    disconnect_all("quit");
    music_shutdown();
    view_shutdown();
    freecam_shutdown();
    cl_defs_shutdown();
    sv_set_player_command_forwarder(nullptr);
    if (s.server) grim::mem_delete(s.server);
    if (s.cl_loop) grim::mem_delete(s.cl_loop);
    if (s.sv_loop) grim::mem_delete(s.sv_loop);
    if (s.hub) grim::mem_delete(s.hub);
    if (s.net) grim::mem_delete(s.net);
    s.server = nullptr;
    s.cl_loop = s.sv_loop = nullptr;
    s.hub = nullptr;
    s.net = nullptr;
    s.initialized = false;
}

void cl_mouse_motion(f32 dx, f32 dy) {
    if (demo_active()) return;
    if (freecam_active()) {
        freecam_mouse_motion(dx, dy);
    } else {
        cl_input_mouse(dx, dy);
    }
}

bool cl_key_event(grim::Key key, bool down, f32 x, f32 y) {
    // An open buy menu closes on Esc before the pause menu would open.
    const bool game_keys = !menu_is_open() && !demo_active() && !freecam_active();
    if (game_keys && buymenu_key(key, down, x, y)) return true;
    return menu_key(key, down, x, y);
}

void cl_mouse_position(f32 x, f32 y) {
    menu_mouse(x, y);
    buymenu_mouse(x, y);
}

void cl_focus_changed(bool focused) {
    if (!focused) cl_input_release_all();
    grim::audio_set_focused(focused);
}

void cl_update_audio() {
    if (grim::audio_initialized()) grim::audio_update(cl_has_world() ? view_listener() : grim::AudioListener());
}

bool cl_wants_mouse() { return grim::world_loaded() && !demo_active() && !buymenu_is_open() && !menu_is_open(); }

void cl_update(f64 dt) {
    GRIM_PROFILE_SCOPE("client update");
    ClientState& s = cs();
    if (!s.initialized) return;
    const f64 real_dt = dt > 0.25 ? 0.25 : (dt > 0.0 ? dt : 0.0);
    dt = clock_advance(real_dt, demo_active() || (s.listen && sv_cheats.b()));
    s.clock_offset += dt - real_dt;
    s.frame_dt = static_cast<f32>(dt);
    // A frozen render clock (render tests) or an open menu in a local game stops the world.
    const bool paused = grim::render_time_frozen(nullptr) || (menu_is_open() && !s.remote);
    // The world resumes: the client's clock ran on meanwhile, so it re-syncs from the next snapshot.
    if (s.paused && !paused && s.listen) s.net->resync_clock();
    s.paused = paused;
    if (!paused) s.client_time += static_cast<f64>(s.frame_dt);

    // A demo replaces the game (Quake: playdemo disconnects).
    if (demo_active()) {
        if (s.listen || (s.net && s.net->state() != NetClientState::Disconnected) || s.remote) {
            disconnect_all("playing a demo");
            ++s.demo_generation;
        }
        demo_update(dt, paused);
        sync_map_binding();
        menu_frame(cl_has_world());
        return;
    }
    // The listen server comes back when a demo ends or after `disconnect` (idle until `map`).
    if (!s.listen && !s.remote) start_listen_server();

    // Cheats on a remote server follow the server's rules (a listen server's sv_cheats sets them itself).
    if (s.remote && s.net->active()) {
        const bool allowed = s.net->rules().cheats != 0;
        grim::cvar_set_cheats_allowed(allowed);
        if (!allowed) freecam_revoke_cheats();
    }

    cl_input_set_enabled(!freecam_active() && !menu_is_open());
    if (s.listen && sv_running()) {
        if (paused) {
            s.server->poll_idle();  // keep the connection alive; the world stands still
        } else {
            s.server_step.accumulate(dt);
            u32 ticks = 0;
            while (ticks < kMaxServerTicksPerFrame && s.server_step.step()) {
                sv_frame();
                ++ticks;
            }
            // Below ~8 FPS the world slows down instead of fast-forwarding a backlog later.
            if (ticks == kMaxServerTicksPerFrame) s.server_step.drop_whole_steps();
        }
    } else if (s.listen) {
        s.server->poll_idle();
    }
    update_net(paused ? nullptr : &s.input);
    if (s.remote) {
        if (s.net->state() == NetClientState::Disconnected) {
            grim::FixedString<160> reason(s.net->disconnect_text());
            disconnect_all("disconnected");
            menu_network(reason.view(), false);
        } else if (s.net->active()) {
            if (!s.join_side.empty()) {
                grim::FixedString<32> line("jointeam ");
                line.append(s.join_side.view());
                s.net->send_command(line.view());
                s.join_side.clear();
            }
        } else if (menu_screen() == MenuScreen::Online && s.net->state() != NetClientState::Connecting)
            menu_network("Loading map...", true);
    }
    if (s.net->has_server_player()) s.input.apply_forced_angles(s.net->server_player());
    sync_map_binding();
    menu_frame(cl_has_world() && (!s.remote || s.net->active()));
    if (!cl_has_world()) music_update(nullptr);
}

const char* cl_remote_name() { return cs().net ? cs().net->server_name() : ""; }
bool cl_remote() { return cs().remote != nullptr; }
const char* cl_resolve_server(std::string_view host, grim::NetAddress& address) {
    if (host.empty() || host.size() > 127 ||
        host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-_") !=
            std::string_view::npos) {
        return "Invalid server address";
    }
    if (!grim::NetAddress::parse(host, &address)) {
        grim::log_info("resolving %.*s...", static_cast<int>(host.size()), host.data());
        auto result = grim::EnetTransport::resolve(host);
        if (!result) {
            return "Cannot resolve server address";
        }
        address = result.value();
    }
    last_server.set(grim::FixedString<128>(host).view());
    return nullptr;
}

void cl_join(std::string_view address, const char* side) { connect_remote(address, password.view(), side); }
bool cl_has_world() { return grim::world_loaded() && cs().bound_map; }

void cl_draw(i32 width, i32 height, f64 smoothed_ms) {
    ClientState& s = cs();
    if (!cl_has_world() || width <= 0 || height <= 0) return;
    ClientFrame frame;
    const bool from_demo = demo_frame(&frame);
    if (!from_demo && !build_net_frame(&frame)) {
        // Loaded but no frame yet (between gamestates): the free camera at the spawn.
        frame = ClientFrame{};
        frame.map = &*s.bound_map;
    }
    freecam_update(s.frame_dt);
    if (!from_demo) {
        frame.collision = &s.net->collision();
        choose_spectated(frame);
        menu_observe(frame);
        archetype_frame(frame);
    }
    const bool free_camera = freecam_active() || !frame.has_player;
    frame.first_person = !free_camera;
    if (!freecam_active() && frame.has_player) {
        // Keep the free camera on the player's eye: `freecam 1` / viewpos start there.
        freecam_set_view(frame.player_origin + grim::Vec3(0.0f, 0.0f, frame.view_height), frame.view_angles);
    }
    if (frame.cs) apply_light_styles(*frame.cs);
    const grim::RenderView view = view_compute(frame, free_camera, width, height);
    grim::render_set_lightstyle_time(freecam_lightstyle_time(from_demo ? frame.server_time : s.client_time));
    grim::render_set_view(view);
    view_play_events(frame, view);
    view_draw_scene(frame, view, s.frame_dt);
    debug_draw_views(frame, view);
    music_update(&frame);

    grim::FixedString<160> status;
    if (from_demo) {
        status.assign(demo_status());
    } else if (sv_recording() && !sv_auto_recording()) {
        status.assign("^1REC^7");
    } else if (s.net->state() != NetClientState::Active) {
        status.format("%s ...", net_client_state_name(s.net->state()));
    }
    if (const char* speed = clock_status(); speed[0]) {
        if (!status.empty()) status.append("  ");
        status.append(speed);
    }
    if (freecam_active()) {
        freecam_draw_status(width, height, smoothed_ms);
    } else {
        hud_draw(frame, from_demo ? HudNet{} : hud_net(), width, height, smoothed_ms, s.frame_dt, status.view());
    }
    debug_draw_text();
}

void cl_draw_menu(i32 width, i32 height) { menu_draw(width, height); }

void cl_end_frame(f64 frame_ms) {
    freecam_end_frame(frame_ms);
    demo_end_frame(frame_ms);
}

bool cl_quit_requested() { return cs().quit || freecam_quit_requested() || demo_quit_requested(); }

int cl_exit_code() { return demo_exit_code(); }

void cl_queue_cmdline_benchmark(const char* map, f32 seconds) { freecam_queue_cmdline_benchmark(map, seconds); }

}  // namespace game
