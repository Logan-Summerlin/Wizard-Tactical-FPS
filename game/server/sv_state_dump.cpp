// Canonical simulation state dumps: writer, parser, schema check and tolerance comparison (sv_state_dump.h).
#include "game/server/sv_state_dump.h"

#include <charconv>
#include <cmath>
#include <cstring>
#include <iterator>

#include "engine/core/hash.h"
#include "game/server/sv_spell.h"

namespace game {

namespace {

// ---- Schema ----

// One-letter names keep the field tables below readable as two columns.
// NOLINTBEGIN(readability-identifier-naming): table shorthand, used only in this file's schema tables
constexpr DumpClass X = DumpClass::Exact;
constexpr DumpClass P = DumpClass::Position;
constexpr DumpClass V = DumpClass::Velocity;
constexpr DumpClass A = DumpClass::Angle;
constexpr DumpClass Q = DumpClass::Amount;
constexpr DumpClass F = DumpClass::Fraction;
constexpr DumpClass T = DumpClass::Time;
constexpr DumpClass I = DumpClass::Info;
// NOLINTEND(readability-identifier-naming)

struct FieldSpec {
    const char* name;
    DumpClass cls;
};

struct RecordSpec {
    const char* kind;
    bool keyed;
    const FieldSpec* fields;
    u32 count;
};

constexpr FieldSpec kWorldFields[] = {
    {"map", X},        {"map_sim", X}, {"seed", X},        {"sim", X},   {"live", X},
    {"high_water", X}, {"players", X}, {"projectiles", X}, {"names", X}, {"spawn_cursor", X},
};
// nondefault is relative to the build's defaults (a changed default would change it in
// a faithful replay): the hash covers the values exactly.
constexpr FieldSpec kMoveVarsFields[] = {{"hash", X}, {"nondefault", I}};
constexpr FieldSpec kRulesFields[] = {
    {"mode", X},        {"respawn_time", X}, {"friendly_fire", X},       {"ff_direct", X},  {"ff_area", X},
    {"fall_damage", X}, {"cheats", X},       {"dummy_respawn_scale", X}, {"archetypes", X}, {"archetype_limit", X},
};
constexpr FieldSpec kCsFields[] = {{"hash", X}, {"serial", X}};
constexpr FieldSpec kLightStyleFields[] = {{"pattern", X}};
// defs_hash identifies the spell table (an input, like the map): a changed table is reported (REPLAY-NOTE, replay_check
// spells_changed=1) and gated by its effect on the simulated state, so a balance change fails only the scenarios it
// changes.
constexpr FieldSpec kSpellsFields[] = {
    {"defs_hash", I},   {"casts", X},      {"shots", X},   {"character_hits", X}, {"world_hits", X},
    {"projectiles", X}, {"explosions", X}, {"rewinds", X}, {"penetrations", X},   {"history", X},
};
constexpr FieldSpec kEntFields[] = {
    {"gen", X},      {"type", X},   {"cls", X},  {"tn", X},   {"tgt", X},   {"team", X},  {"flags", X}, {"origin", P},
    {"velocity", V}, {"angles", A}, {"mins", P}, {"maxs", P}, {"owner", X}, {"model", X}, {"brush", X}, {"mapent", X},
    {"think", X},    {"fx", X},     {"loop", X}, {"anim", X}, {"event", X}, {"spawn", X},
};
constexpr FieldSpec kPlayerFields[] = {
    {"slot", X},    {"name", X},       {"team", X},       {"bot", X},        {"alive", X},        {"health", Q},
    {"ward", Q},    {"hood", X},       {"held", X},       {"last_held", X},  {"inv", X},          {"switch_tick", X},
    {"status", X},  {"cheats", X},     {"cmds", X},       {"cmd", X},        {"view", A},         {"move", X},
    {"buttons", X}, {"queue", X},      {"spawn_tick", X}, {"death_tick", X}, {"respawn_tick", X}, {"kills", X},
    {"deaths", X},  {"dealt", Q},      {"taken", Q},      {"attacker", X},   {"lava_tick", X},    {"punch", A},
    {"forced", A},  {"forced_seq", X},
};
constexpr FieldSpec kPmoveFields[] = {
    {"origin", P},       {"velocity", V},        {"ground_normal", F}, {"wj_velocity", V}, {"view_offset", P},
    {"duck", F},         {"fatigue", T},         {"press_age", T},     {"landing", T},     {"tag", T},
    {"wj_timer", T},     {"ladder_cd", T},       {"fall_speed", V},    {"step", P},        {"ground_model", X},
    {"ground_brush", X}, {"ground_contents", X}, {"flags", X},         {"water", X},       {"water_contents", X},
    {"air_ticks", X},
};
constexpr FieldSpec kSpellFields[] = {
    {"charges", X}, {"reserve", X}, {"next_cast", X},   {"recharge_end", X}, {"charge_start", X}, {"cast_seq", X},
    {"heat", Q},    {"drift", A},   {"drift_index", X}, {"burst", X},        {"flags", X},        {"zoom", X},
};
constexpr FieldSpec kMoverFields[] = {
    {"kind", X},   {"state", X},     {"offset", P}, {"from", P},    {"to", P},        {"pos1", P},
    {"pos2", P},   {"start", X},     {"ticks", X},  {"speed", V},   {"wait", T},      {"dmg", Q},
    {"return", X}, {"open_tick", X}, {"health", Q}, {"blocked", X}, {"activator", X}, {"link", X},
};
constexpr FieldSpec kTriggerFields[] = {{"kind", X}, {"enabled", X}, {"fired", X}, {"next_hurt", X}};
constexpr FieldSpec kDummyFields[] = {
    {"health", Q}, {"ward", Q},     {"dead", X},  {"ducked", X},    {"respawn", X},  {"hits", X}, {"total", Q},
    {"last", Q},   {"last_raw", Q}, {"group", X}, {"last_tick", X}, {"attacker", X}, {"yaw", A},  {"home", P},
};
constexpr FieldSpec kBreakableFields[] = {{"health", Q}, {"broken", X}};
constexpr FieldSpec kLightFields[] = {{"style", X}, {"on", X}, {"pattern", X}};
constexpr FieldSpec kProjectileFields[] = {
    {"traj", X},   {"gravity", V},       {"base", P},    {"delta", V}, {"owner", X},  {"item", X},
    {"spell", X},  {"expire", X},        {"predict", X}, {"flags", X}, {"radius", P}, {"direct", Q},
    {"splash", Q}, {"splash_radius", P}, {"pen", F},     {"user", X},
};
constexpr FieldSpec kBurnFields[] = {{"end", X}, {"next", X}, {"attacker", X}, {"item", X}, {"pen", F}};
// Sunder (written only in GameMode::Sunder): the match state, and per player the economy.
constexpr FieldSpec kSunderFields[] = {
    {"phase", X},         {"result", X},     {"winner", X},      {"ot", X},          {"round", X},
    {"score", X},         {"loss", X},       {"ot_base", X},     {"planter", X},     {"sealer", X},
    {"round_planter", X}, {"site", X},       {"started", X},     {"phase_end", X},   {"live_end", X},
    {"buy_end", X},       {"rift_end", X},   {"result_tick", X}, {"plant_start", X}, {"seal_start", X},
    {"seal", X},          {"seal_base", X},  {"seal_rate", X},   {"channel", P},     {"seed", X},
    {"safe", P},          {"safe_valid", X}, {"next_spot", X},
};
constexpr FieldSpec kEconomyFields[] = {
    {"gold", X},       {"mode_flags", X},      {"assists", X},         {"mvps", X},        {"round_kills", X},
    {"last_enemy", X}, {"last_enemy_tick", X}, {"last_enemy_item", X}, {"damage_from", Q},
};
// Written only with archetypes on.
constexpr FieldSpec kArchetypeFields[] = {
    {"archetype", X}, {"charges", X}, {"flags", X}, {"marked_by", X}, {"marked_mult", F}, {"marked_from", P},
};
constexpr FieldSpec kMinionFields[] = {
    {"kind", X},       {"state", X},      {"dead", X},   {"health", Q},   {"owner", X},      {"target", X},
    {"state_tick", X}, {"end", X},        {"think", X},  {"swing", X},    {"next_swing", X}, {"death", X},
    {"path_tick", X},  {"path_index", X}, {"path", P},   {"pressed", X},  {"yield", X},      {"yield_dir", F},
    {"dir", F},        {"goal", P},       {"origin", P}, {"velocity", V}, {"pm_flags", X},
};
constexpr FieldSpec kBarrierFields[] = {
    {"base", P},      {"half", P},   {"health", Q}, {"start", X},    {"rise", X}, {"end", X},       {"free", X},
    {"signature", X}, {"broken", X}, {"item", X},   {"dissolve", X}, {"weak", X}, {"weak_mult", F}, {"walkable", X},
};
// A field on the ground (sv_combat.h FieldState), keyed by its entity.
constexpr FieldSpec kFieldFields[] = {
    {"owner", X}, {"center", P}, {"radius", P}, {"dps", Q}, {"touch", T}, {"end", X},  {"parted", X}, {"next", X},
    {"item", X},  {"tag", X},    {"status", X}, {"fog", X}, {"slow", X},  {"heal", Q}, {"healed", X},
};
constexpr FieldSpec kDroppedFields[] = {
    {"item", X},    {"charges", X}, {"reserve", X}, {"resting", X}, {"fresh", X},
    {"dropper", X}, {"pickup", X},  {"lock", X},    {"spawn", X},   {"rest", X},
};

#define GRIM_DUMP_SPEC(kind, keyed, table) \
    RecordSpec { (kind), (keyed), (table), static_cast<u32>(std::size(table)) }

constexpr RecordSpec kRecordSpecs[] = {
    GRIM_DUMP_SPEC("world", false, kWorldFields),
    GRIM_DUMP_SPEC("movevars", false, kMoveVarsFields),
    GRIM_DUMP_SPEC("rules", false, kRulesFields),
    GRIM_DUMP_SPEC("cs", false, kCsFields),
    GRIM_DUMP_SPEC("lightstyle", true, kLightStyleFields),
    GRIM_DUMP_SPEC("spells", false, kSpellsFields),
    GRIM_DUMP_SPEC("ent", true, kEntFields),
    GRIM_DUMP_SPEC("player", true, kPlayerFields),
    GRIM_DUMP_SPEC("pmove", true, kPmoveFields),
    GRIM_DUMP_SPEC("spell", true, kSpellFields),
    GRIM_DUMP_SPEC("mover", true, kMoverFields),
    GRIM_DUMP_SPEC("trigger", true, kTriggerFields),
    GRIM_DUMP_SPEC("dummy", true, kDummyFields),
    GRIM_DUMP_SPEC("breakable", true, kBreakableFields),
    GRIM_DUMP_SPEC("light", true, kLightFields),
    GRIM_DUMP_SPEC("projectile", true, kProjectileFields),
    GRIM_DUMP_SPEC("burn", true, kBurnFields),
    GRIM_DUMP_SPEC("sunder", false, kSunderFields),
    GRIM_DUMP_SPEC("economy", true, kEconomyFields),
    GRIM_DUMP_SPEC("dropped", true, kDroppedFields),
    GRIM_DUMP_SPEC("archetype", true, kArchetypeFields),
    GRIM_DUMP_SPEC("minion", true, kMinionFields),
    GRIM_DUMP_SPEC("barrier", true, kBarrierFields),
    GRIM_DUMP_SPEC("field", true, kFieldFields),
};

#undef GRIM_DUMP_SPEC

const RecordSpec* find_spec(std::string_view kind) {
    for (const RecordSpec& s : kRecordSpecs) {
        if (kind == s.kind) return &s;
    }
    return nullptr;
}

// ---- Writing ----

void append_f32(grim::TextBuilder& out, f32 v) {
    char buf[48];
    const std::to_chars_result r = std::to_chars(buf, buf + sizeof(buf), v);
    out.append(std::string_view(buf, static_cast<usize>(r.ptr - buf)));
}

void append_escaped(grim::TextBuilder& out, std::string_view s) {
    for (char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 0x21 || c > 0x7E || c == '\\' || c == '=' || c == ',') {
            out.appendf("\\x%02x", c);
        } else {
            out.append_char(ch);
        }
    }
}

const char* mover_kind_name(MoverKind k) {
    switch (k) {
        case MoverKind::Door: return "door";
        case MoverKind::Plat: return "plat";
        case MoverKind::Portcullis: return "portcullis";
    }
    return "?";
}

const char* mover_state_name(MoverState s) {
    switch (s) {
        case MoverState::Closed: return "closed";
        case MoverState::Opening: return "opening";
        case MoverState::Open: return "open";
        case MoverState::Closing: return "closing";
    }
    return "?";
}

const char* trigger_kind_name(TriggerKind k) {
    switch (k) {
        case TriggerKind::Hurt: return "hurt";
        case TriggerKind::Push: return "push";
        case TriggerKind::Teleport: return "teleport";
        case TriggerKind::BuyZone: return "buyzone";
        case TriggerKind::Nexus: return "nexus";
        case TriggerKind::Water: return "water";
    }
    return "?";
}

const char* trajectory_type_name(TrajectoryType t) {
    switch (t) {
        case TrajectoryType::Stationary: return "stationary";
        case TrajectoryType::Linear: return "linear";
        case TrajectoryType::Gravity: return "gravity";
        case TrajectoryType::LinearStop: return "linearstop";
    }
    return "?";
}

// Writes one record; fields must be written in schema order (checked on the
// parsed output by state_dump_schema_violations, see the unit tests).
class RecordWriter {
public:
    RecordWriter(grim::TextBuilder& out, const char* kind) : out_(out) { out_.append(kind); }
    RecordWriter(grim::TextBuilder& out, const char* kind, u32 key) : out_(out) { out_.appendf("%s %u", kind, key); }
    ~RecordWriter() { out_.append_char('\n'); }
    RecordWriter(const RecordWriter&) = delete;
    RecordWriter& operator=(const RecordWriter&) = delete;

    void f(const char* name, f32 v) {
        begin(name);
        append_f32(out_, v);
    }
    void vec(const char* name, Vec3 v) {
        begin(name);
        append_f32(out_, v.x);
        out_.append_char(',');
        append_f32(out_, v.y);
        out_.append_char(',');
        append_f32(out_, v.z);
    }
    void angles(const char* name, const Angles& a) { vec(name, Vec3(a.pitch, a.yaw, a.roll)); }
    void floats(const char* name, const f32* v, u32 n) {
        begin(name);
        for (u32 i = 0; i < n; ++i) {
            if (i) out_.append_char(',');
            append_f32(out_, v[i]);
        }
    }
    void u(const char* name, u64 v) {
        begin(name);
        out_.appendf("%llu", static_cast<unsigned long long>(v));
    }
    void i(const char* name, i64 v) {
        begin(name);
        out_.appendf("%lld", static_cast<long long>(v));
    }
    void hex(const char* name, u64 v, int digits) {
        begin(name);
        out_.appendf("0x%0*llx", digits, static_cast<unsigned long long>(v));
    }
    void b(const char* name, bool v) { u(name, v ? 1u : 0u); }
    void str(const char* name, std::string_view s) {
        begin(name);
        append_escaped(out_, s);
    }
    void ref(const char* name, EntityHandle h) {
        begin(name);
        if (!h.valid()) {
            out_.append_char('-');
        } else {
            out_.appendf("%u:%u", h.index(), h.generation());
        }
    }
    template <typename Int>
    void list(const char* name, const Int* v, u32 n) {
        begin(name);
        for (u32 k = 0; k < n; ++k) {
            if (k) out_.append_char(',');
            out_.appendf("%llu", static_cast<unsigned long long>(v[k]));
        }
    }
    // Raw (already formatted, no spaces).
    void raw(const char* name, std::string_view text) {
        begin(name);
        out_.append(text);
    }
    grim::TextBuilder& text() { return out_; }

private:
    void begin(const char* name) {
        out_.append_char(' ');
        out_.append(name);
        out_.append_char('=');
    }
    grim::TextBuilder& out_;
};

// Every component of GAME_COMPONENTS has a write_component.
void write_component(grim::TextBuilder& out, const GameWorld& w, u32, const PlayerComponent& p) {
    const u32 slot = p.slot;
    {
        RecordWriter r(out, "player", slot);
        r.u("slot", p.slot);
        r.str("name", p.name.view());
        r.u("team", p.team);
        r.b("bot", p.bot);
        r.b("alive", p.alive);
        r.f("health", p.health);
        r.f("ward", p.ward);
        r.b("hood", p.has_hood);
        r.u("held", p.held_index);
        r.u("last_held", p.last_held_index);
        r.list("inv", p.inventory, p.inventory_count);
        r.u("switch_tick", p.item_switch_tick);
        r.list("status", p.status_end_tick, kStatusCount);
        r.hex("cheats", p.cheats, 4);
        r.u("cmds", p.commands_executed);
        r.u("cmd", p.last_cmd.command_number);
        r.vec("view", Vec3(usercmd_pitch(p.last_cmd), usercmd_yaw(p.last_cmd), 0.0f));
        {
            char move[48];
            grim::str_format(move, sizeof(move), "%d,%d,%d", p.last_cmd.forward, p.last_cmd.side, p.last_cmd.up);
            r.raw("move", move);
        }
        r.hex("buttons", p.last_cmd.buttons, 4);
        r.u("queue", p.queue_count);
        r.u("spawn_tick", p.spawn_tick);
        r.u("death_tick", p.death_tick);
        r.u("respawn_tick", p.respawn_tick);
        r.u("kills", p.kills);
        r.u("deaths", p.deaths);
        r.f("dealt", p.damage_dealt);
        r.f("taken", p.damage_taken);
        r.ref("attacker", p.last_attacker);
        r.u("lava_tick", p.next_lava_tick);
        r.vec("punch", p.punch_angles);
        r.angles("forced", p.forced_angles);
        r.u("forced_seq", p.forced_angles_seq);
    }
    if (game_rules_sunder(w.rules())) {
        RecordWriter r(out, "economy", slot);
        r.u("gold", p.gold);
        r.hex("mode_flags", p.mode_flags, 4);
        r.u("assists", p.assists);
        r.u("mvps", p.mvps);
        r.u("round_kills", p.round_kills);
        r.ref("last_enemy", p.last_enemy_attacker);
        r.u("last_enemy_tick", p.last_enemy_damage_tick);
        r.u("last_enemy_item", p.last_enemy_item);
        u32 n = kMaxPlayers;
        while (n > 1 && p.round_damage_from[n - 1] == 0.0f) --n;  // up to the last slot that hurt the player
        r.floats("damage_from", p.round_damage_from, n);
    }
    if (game_rules_archetypes(w.rules())) {
        RecordWriter r(out, "archetype", slot);
        r.u("archetype", p.archetype);
        r.u("charges", p.signature_charges);
        r.hex("flags", p.signature_flags, 2);
        r.ref("marked_by", p.marked_by);
        r.f("marked_mult", p.marked_damage_mult);
        r.vec("marked_from", p.marked_from);
    }
    {
        const PmoveState& pm = p.pm;
        RecordWriter r(out, "pmove", slot);
        r.vec("origin", pm.origin);
        r.vec("velocity", pm.velocity);
        r.vec("ground_normal", pm.ground_normal);
        r.vec("wj_velocity", pm.water_jump_velocity);
        r.f("view_offset", pm.view_offset);
        r.f("duck", pm.duck_amount);
        r.f("fatigue", pm.duck_fatigue_timer);
        r.floats("press_age", pm.duck_press_age, 2);
        r.f("landing", pm.landing_timer);
        r.f("tag", pm.tag_timer);
        r.f("wj_timer", pm.water_jump_timer);
        r.f("ladder_cd", pm.ladder_cooldown);
        r.f("fall_speed", pm.fall_speed);
        r.f("step", pm.step_distance);
        r.i("ground_model", pm.ground_model);
        r.i("ground_brush", pm.ground_brush);
        r.hex("ground_contents", pm.ground_contents, 8);
        r.hex("flags", pm.flags, 8);
        r.u("water", pm.water_level);
        r.hex("water_contents", pm.water_contents, 8);
        r.u("air_ticks", pm.air_ticks);
    }
    {
        const PlayerSpellState& s = p.spell;
        RecordWriter r(out, "spell", slot);
        r.list("charges", s.charges, kMaxInventory);
        r.list("reserve", s.reserve, kMaxInventory);
        r.u("next_cast", s.next_cast());
        r.u("recharge_end", s.recharge_end_tick);
        r.u("charge_start", s.charge_start_tick);
        r.u("cast_seq", s.cast_seq);
        r.f("heat", s.heat);
        {
            const f32 drift[2] = {s.drift_pitch, s.drift_yaw};
            r.floats("drift", drift, 2);
        }
        r.u("drift_index", s.drift_index);
        r.u("burst", s.burst_remaining);
        r.hex("flags", s.flags, 2);
        r.u("zoom", s.zoom);
    }
}

void write_sunder(grim::TextBuilder& out, const SunderState& s) {
    RecordWriter r(out, "sunder");
    r.str("phase", match_phase_name(s.phase));
    r.str("result", round_end_reason_name(s.result));
    r.u("winner", s.winner);
    r.u("ot", s.overtime_index);
    r.u("round", s.round_number);
    r.list("score", s.score, kTeamCount);
    r.list("loss", s.loss_level, kTeamCount);
    r.list("ot_base", s.overtime_base, kTeamCount);
    r.u("planter", s.planter);
    r.u("sealer", s.sealer);
    r.u("round_planter", s.round_planter);
    r.u("site", static_cast<u8>(s.rift_site));
    r.u("started", s.match_started);
    r.u("phase_end", s.phase_end_tick);
    r.u("live_end", s.live_end_tick);
    r.u("buy_end", s.buy_end_tick);
    r.u("rift_end", s.rift_end_tick);
    r.u("result_tick", s.result_tick);
    r.u("plant_start", s.plant_start_tick);
    r.u("seal_start", s.seal_start_tick);
    r.u("seal", s.seal_progress);
    r.u("seal_base", s.seal_progress_base);
    r.u("seal_rate", s.seal_rate);
    r.vec("channel", s.channel_origin);
    r.ref("seed", s.seed);
    r.vec("safe", s.seed_safe_origin);
    r.u("safe_valid", s.seed_safe_valid);
    r.u("next_spot", s.next_spot_tick);
}

// The core record of every entity.
void write_core(grim::TextBuilder& out, const GameWorld& w, u32 index) {
    const EntityCore& e = w.entities().at(index);
    RecordWriter r(out, "ent", index);
    r.u("gen", e.generation);
    r.str("type", entity_type_name(e.type));
    r.str("cls", e.classname ? e.classname : "");
    r.str("tn", w.name_text(e.targetname));
    r.str("tgt", w.name_text(e.target));
    r.u("team", e.team);
    r.hex("flags", e.flags, 4);
    r.vec("origin", e.origin);
    r.vec("velocity", e.velocity);
    r.angles("angles", e.angles);
    r.vec("mins", e.mins);
    r.vec("maxs", e.maxs);
    r.ref("owner", e.owner);
    r.u("model", e.model_id);
    r.i("brush", e.brush_model);
    r.i("mapent", e.map_entity);
    r.u("think", e.next_think);
    r.hex("fx", e.effect_bits, 4);
    r.u("loop", e.loop_sound);
    {
        char anim[32];
        grim::str_format(anim, sizeof(anim), "%u,%u", e.anim_seq, e.anim_cycle);
        r.raw("anim", anim);
    }
    {
        char ev[48];
        grim::str_format(ev, sizeof(ev), "%u,%u,%u", e.event_type, e.event_parm, e.event_seq);
        r.raw("event", ev);
    }
    {
        char spawn[48];
        grim::str_format(spawn, sizeof(spawn), "%u,%u", e.spawn_index, e.spawn_tick);
        r.raw("spawn", spawn);
    }
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const MoverComponent& m) {
    RecordWriter r(out, "mover", index);
    r.str("kind", mover_kind_name(m.kind));
    r.str("state", mover_state_name(m.state));
    r.vec("offset", m.offset);
    r.vec("from", m.move_from);
    r.vec("to", m.move_to);
    r.vec("pos1", m.pos1);
    r.vec("pos2", m.pos2);
    r.u("start", m.move_start_tick);
    r.u("ticks", m.move_ticks);
    r.f("speed", m.speed);
    r.f("wait", m.wait);
    r.f("dmg", m.dmg);
    r.u("return", m.return_tick);
    r.u("open_tick", m.open_tick);
    r.f("health", m.health);
    r.u("blocked", m.blocked_ticks);
    r.ref("activator", m.activator);
    r.ref("link", m.link_next);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const TriggerComponent& t) {
    RecordWriter r(out, "trigger", index);
    r.str("kind", trigger_kind_name(t.kind));
    r.b("enabled", t.enabled);
    r.u("fired", t.fired);
    // Pending hurt ticks per player slot (only the non-zero ones: "slot:tick...").
    grim::TextBuilder& o = r.text();
    o.append(" next_hurt=");
    bool any = false;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (!t.next_hurt_tick[s]) continue;
        o.appendf(any ? ",%u:%u" : "%u:%u", s, t.next_hurt_tick[s]);
        any = true;
    }
    if (!any) o.append_char('-');
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const DummyComponent& d) {
    RecordWriter r(out, "dummy", index);
    r.f("health", d.health);
    r.f("ward", d.ward);
    r.b("dead", d.dead);
    r.b("ducked", d.ducked);
    r.u("respawn", d.respawn_tick);
    r.u("hits", d.hits);
    r.f("total", d.total_damage);
    r.f("last", d.last_damage);
    r.f("last_raw", d.last_raw);
    r.u("group", d.last_group);
    r.u("last_tick", d.last_hit_tick);
    r.ref("attacker", d.last_attacker);
    r.f("yaw", d.yaw);
    r.vec("home", d.home);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const BreakableComponent& b) {
    RecordWriter r(out, "breakable", index);
    r.f("health", b.health);
    r.b("broken", b.broken);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const LightComponent& l) {
    RecordWriter r(out, "light", index);
    r.u("style", l.style);
    r.b("on", l.on);
    r.str("pattern", l.pattern.view());
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const DroppedItemComponent& d) {
    RecordWriter r(out, "dropped", index);
    r.u("item", d.item);
    r.u("charges", d.charges);
    r.u("reserve", d.reserve);
    r.b("resting", d.resting);
    r.b("fresh", d.fresh);
    r.ref("dropper", d.dropper);
    r.u("pickup", d.pickup_tick);
    r.u("lock", d.dropper_lock_until);
    r.u("spawn", d.spawn_tick);
    r.u("rest", d.rest_tick);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const ProjectileComponent& pr) {
    RecordWriter r(out, "projectile", index);
    {
        char traj[64];
        grim::str_format(traj, sizeof(traj), "%s,%u,%u", trajectory_type_name(pr.traj.type), pr.traj.start_tick,
                         pr.traj.duration);
        r.raw("traj", traj);
    }
    r.f("gravity", pr.traj.gravity);
    r.vec("base", pr.traj.base);
    r.vec("delta", pr.traj.delta);
    r.ref("owner", pr.owner);
    r.u("item", pr.item);
    r.u("spell", pr.spell);
    r.u("expire", pr.expire_tick);
    r.hex("predict", pr.predict_id, 8);
    r.hex("flags", pr.flags, 8);
    r.f("radius", pr.radius);
    r.f("direct", pr.direct_damage);
    r.f("splash", pr.splash_damage);
    r.f("splash_radius", pr.splash_radius);
    r.f("pen", pr.ward_penetration);
    r.list("user", pr.user, 8);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const MinionComponent& m) {
    RecordWriter r(out, "minion", index);
    r.u("kind", m.kind);
    r.u("state", static_cast<u32>(m.state));
    r.b("dead", m.dead);
    r.f("health", m.health);
    r.ref("owner", m.owner);
    r.ref("target", m.target);
    r.u("state_tick", m.state_tick);
    r.u("end", m.end_tick);
    r.u("think", m.next_think_tick);
    r.u("swing", m.swing_tick);
    r.u("next_swing", m.next_swing_tick);
    r.u("death", m.death_tick);
    r.u("path_tick", m.path_tick);
    r.u("path_index", m.path_index);
    f32 path[kMaxMinionPath * 3 + 1] = {static_cast<f32>(m.path_count)};  // the count, then the points
    const u32 points = m.path_count < kMaxMinionPath ? m.path_count : kMaxMinionPath;
    for (u32 i = 0; i < points; ++i) {
        for (u32 axis = 0; axis < 3; ++axis) path[1 + i * 3 + axis] = m.path[i][axis];
    }
    r.floats("path", path, 1 + points * 3);
    r.u("pressed", m.pressed);
    r.u("yield", m.yield_until);
    r.vec("yield_dir", m.yield_dir);
    r.vec("dir", m.dir);
    r.vec("goal", m.goal);
    r.vec("origin", m.pm.origin);
    r.vec("velocity", m.pm.velocity);
    r.hex("pm_flags", m.pm.flags, 8);
}

void write_component(grim::TextBuilder& out, const GameWorld&, u32 index, const BarrierComponent& b) {
    RecordWriter r(out, "barrier", index);
    r.vec("base", b.base);
    r.vec("half", b.half);
    r.f("health", b.health);
    r.u("start", b.start_tick);
    r.u("rise", b.rise_ticks);
    r.u("end", b.end_tick);
    r.u("free", b.free_tick);
    r.u("signature", b.signature);
    r.b("broken", b.broken);
    r.u("item", b.item);
    r.u("dissolve", b.dissolve_ticks);
    r.u("weak", b.weak_type);
    r.f("weak_mult", b.weak_mult);
    r.b("walkable", b.walkable);
}

void write_field(grim::TextBuilder& out, const FieldState& f) {
    RecordWriter r(out, "field", f.entity.index());
    r.ref("owner", f.owner);
    r.vec("center", f.center);
    r.f("radius", f.radius);
    r.f("dps", f.dps);
    r.f("touch", f.touch_seconds);
    r.u("end", f.end_tick);
    r.u("parted", f.parted_until);
    r.u("next", f.next_damage_tick);
    r.u("item", f.item);
    r.u("tag", f.tag);
    r.u("status", f.touch_status);
    r.b("fog", f.blocks_vision);
    r.b("slow", f.slow);
    r.f("heal", f.heal);
    r.hex("healed", f.healed, 8);
}

// Every record of entity `index`: the core, then one per component it has.
void write_entity(grim::TextBuilder& out, const GameWorld& w, const SpellWorld* sw, u32 index) {
    write_core(out, w, index);
#define GAME_POOL_DUMP(type, capacity, name) \
    if (const type* c = w.name().get(index)) write_component(out, w, index, *c);
    GAME_COMPONENTS(GAME_POOL_DUMP)
#undef GAME_POOL_DUMP
    if (sw && sw->burns[index].end_tick != 0) {
        const BurnState& bs = sw->burns[index];
        RecordWriter r(out, "burn", index);
        r.u("end", bs.end_tick);
        r.u("next", bs.next_tick);
        r.ref("attacker", bs.attacker);
        r.u("item", bs.item);
        r.f("pen", bs.ward_pen);
    }
}

// ---- Parsing helpers ----

std::string_view next_line(std::string_view& text) {
    const usize nl = text.find('\n');
    std::string_view line = nl == std::string_view::npos ? text : text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    return line;
}

std::string_view next_token(std::string_view& line) {
    usize i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    usize j = i;
    while (j < line.size() && line[j] != ' ' && line[j] != '\t') ++j;
    const std::string_view tok = line.substr(i, j - i);
    line = line.substr(j);
    return tok;
}

// Splits "a,b,c" one component at a time.
bool next_component(std::string_view& value, std::string_view* out) {
    if (value.data() == nullptr) return false;
    const usize comma = value.find(',');
    if (comma == std::string_view::npos) {
        *out = value;
        value = std::string_view();
        return true;
    }
    *out = value.substr(0, comma);
    value = value.substr(comma + 1);
    if (value.empty()) value = std::string_view("");  // keep a trailing empty component (non-null data)
    return true;
}

u32 count_components(std::string_view v) {
    u32 n = 1;
    for (char c : v) n += c == ',' ? 1u : 0u;
    return n;
}

void set_clipped(grim::FixedString<128>& dst, std::string_view s) { dst.assign(s.substr(0, 127)); }

// Classname/targetname or player name of the entity / slot a record is about.
void record_context(const StateDump& d, const DumpRecord& r, grim::FixedString<96>& out) {
    out.clear();
    if (r.key.empty()) return;
    std::string_view v;
    if (r.kind == "player" || r.kind == "pmove" || r.kind == "spell") {
        const DumpRecord* p = d.find("player", r.key);
        if (p && d.value(*p, "name", &v)) {
            char buf[96];
            grim::str_format(buf, sizeof(buf), "player '%.*s'", static_cast<int>(v.size() > 60 ? 60 : v.size()),
                             v.data());
            out.assign(buf);
        }
        return;
    }
    if (r.kind == "lightstyle") return;
    const DumpRecord* e = d.find("ent", r.key);
    if (!e) return;
    std::string_view cls, tn;
    d.value(*e, "cls", &cls);
    d.value(*e, "tn", &tn);
    char buf[96];
    if (!tn.empty()) {
        grim::str_format(buf, sizeof(buf), "%.*s '%.*s'", static_cast<int>(cls.size() > 40 ? 40 : cls.size()),
                         cls.data(), static_cast<int>(tn.size() > 40 ? 40 : tn.size()), tn.data());
    } else {
        grim::str_format(buf, sizeof(buf), "%.*s", static_cast<int>(cls.size() > 80 ? 80 : cls.size()), cls.data());
    }
    out.assign(buf);
}

void note_difference(DumpCompareResult* res, const DumpDifference& d) {
    if (res->differences == 0) res->first = d;
    ++res->differences;
}

}  // namespace

// ---- Public: classes ----

const char* dump_class_name(DumpClass cls) {
    switch (cls) {
        case DumpClass::Exact: return "exact";
        case DumpClass::Position: return "position";
        case DumpClass::Velocity: return "velocity";
        case DumpClass::Angle: return "angle";
        case DumpClass::Amount: return "amount";
        case DumpClass::Fraction: return "fraction";
        case DumpClass::Time: return "time";
        case DumpClass::Info: return "info";
        case DumpClass::Count: break;
    }
    return "?";
}

f64 dump_class_tolerance(DumpClass cls, const DumpTolerances& tol) {
    switch (cls) {
        case DumpClass::Position: return tol.position;
        case DumpClass::Velocity: return tol.velocity;
        case DumpClass::Angle: return tol.angle;
        case DumpClass::Amount: return tol.amount;
        case DumpClass::Fraction: return tol.fraction;
        case DumpClass::Time: return tol.time;
        case DumpClass::Exact:
        case DumpClass::Info:
        case DumpClass::Count: break;
    }
    return 0.0;
}

DumpClass state_dump_field_class(std::string_view kind, std::string_view field) {
    const RecordSpec* s = find_spec(kind);
    if (!s) return DumpClass::Exact;
    for (u32 i = 0; i < s->count; ++i) {
        if (field == s->fields[i].name) return s->fields[i].cls;
    }
    return DumpClass::Exact;
}

// ---- Public: writing ----

u64 map_simulation_hash(const grim::BspMap& bsp) {
    // Version 2: only what the simulation reads (collision lumps, entities, materials, and the face
    // plane/material/flags/bounds that compute_brush_surfaces matches against brushes).
    grim::Hasher64 h(0x4D41505349484832ull);  // "MAPSIHH2"
    auto add = [&h](const void* data, usize bytes) {
        const u64 n = bytes;
        h.update(&n, sizeof(n));
        if (bytes) h.update(data, bytes);
    };
    const std::string_view ents = bsp.entities_text();
    add(ents.data(), ents.size());
    add(bsp.planes().data(), bsp.planes().size_bytes());
    add(bsp.materials().data(), bsp.materials().size_bytes());
    add(bsp.models().data(), bsp.models().size_bytes());
    add(bsp.brushes().data(), bsp.brushes().size_bytes());
    add(bsp.brush_sides().data(), bsp.brush_sides().size_bytes());
    const u64 faces = bsp.faces().size();
    h.update(&faces, sizeof(faces));
    for (const grim::gbsp::Face& f : bsp.faces()) {
        h.update(&f.plane, sizeof(f.plane));
        h.update(&f.material, sizeof(f.material));
        h.update(&f.flags, sizeof(f.flags));
        h.update(f.mins, sizeof(f.mins));
        h.update(f.maxs, sizeof(f.maxs));
    }
    return h.digest();
}

void state_dump_write(const GameWorld& w, grim::TextBuilder& out) {
    out.appendf("statedump %u\n", kStateDumpVersion);
    out.appendf("tick %u\n", w.tick());
    {
        RecordWriter r(out, "world");
        r.str("map", w.map_name());
        // Not the .gbsp checksum: it changes with every (non-deterministic) relight.
        r.hex("map_sim", map_simulation_hash(w.bsp()), 16);
        r.hex("seed", w.rng_seed(), 16);
        r.u("sim", kGameSimVersion);
        r.u("live", w.entities().live_count());
        r.u("high_water", w.entities().high_water());
        r.u("players", w.player_count());
        r.u("projectiles", w.projectiles().size());
        // Interned names (map targetnames): a change shows a map entity change.
        u32 names = 0;
        for (u16 id = 1; id != 0 && !w.name_text(id).empty(); ++id) ++names;
        r.u("names", names);
        u32 cursors[kTeamCount];
        for (u8 t = 0; t < kTeamCount; ++t) cursors[t] = w.spawn_cursor(t);
        r.list("spawn_cursor", cursors, kTeamCount);
    }
    {
        // The hash covers every field; the fields that differ from the defaults are listed by
        // name ("friction:5.1,..."; "-" = all defaults).
        RecordWriter r(out, "movevars");
        r.hex("hash", move_vars_hash(w.move_vars()), 16);
        grim::TextBuilder& o = r.text();
        o.append(" nondefault=");
        const MoveVars defaults = move_vars_default();
        const MoveVarInfo* infos = move_var_infos();
        bool any = false;
        for (u32 i = 0; i < kMoveVarCount; ++i) {
            const f32 v = move_var_get(w.move_vars(), i);
            if (std::memcmp(reinterpret_cast<const u8*>(&w.move_vars()) + infos[i].offset,
                            reinterpret_cast<const u8*>(&defaults) + infos[i].offset, 4) == 0) {
                continue;
            }
            if (any) o.append_char(',');
            o.append(infos[i].field);
            o.append_char(':');
            append_f32(o, v);
            any = true;
        }
        if (!any) o.append_char('-');
    }
    {
        const GameRules& g = w.rules();
        RecordWriter r(out, "rules");
        r.u("mode", g.mode);
        r.f("respawn_time", g.respawn_time);
        r.u("friendly_fire", g.friendly_fire);
        r.f("ff_direct", g.friendly_fire_direct);
        r.f("ff_area", g.friendly_fire_area);
        r.u("fall_damage", g.fall_damage);
        r.u("cheats", g.cheats);
        r.f("dummy_respawn_scale", g.dummy_respawn_scale);
        r.u("archetypes", g.archetypes);
        r.u("archetype_limit", g.archetype_limit);
    }
    {
        // Hash of every config string except the map checksum (relit maps, see above).
        grim::Hasher64 h(0x4353484153480001ull);
        for (u32 i = 0; i < kCsCount; ++i) {
            if (i == kCsMapChecksum) continue;
            const std::string_view text = w.config_strings().get(i);
            if (i >= kCsArchetypes && text.empty()) continue;  // strings added since M8 only when used
            const u32 len = static_cast<u32>(text.size());
            h.update(&i, sizeof(i));
            h.update(&len, sizeof(len));
            h.update(text);
        }
        RecordWriter r(out, "cs");
        r.hex("hash", h.digest(), 16);
        r.u("serial", w.config_strings().serial());
    }
    for (u32 s = 0; s < kCsMaxLightStyles; ++s) {
        const std::string_view pattern = w.config_strings().get(kCsLightStyles + s);
        if (pattern.empty()) continue;
        RecordWriter r(out, "lightstyle", s);
        r.str("pattern", pattern);
    }
    const SpellWorld* sw = sv_spell_world(w);
    if (sw) {
        RecordWriter r(out, "spells");
        r.hex("defs_hash", sw->spells.sim_hash(), 16);
        r.u("casts", sw->stats.casts);
        r.u("shots", sw->stats.shots);
        r.u("character_hits", sw->stats.character_hits);
        r.u("world_hits", sw->stats.world_hits);
        r.u("projectiles", sw->stats.projectiles);
        r.u("explosions", sw->stats.explosions);
        r.u("rewinds", sw->stats.rewinds);
        r.u("penetrations", sw->stats.penetrations);
        r.u("history", sw->history.frame_count());
    }
    if (game_rules_sunder(w.rules())) write_sunder(out, w.sunder());
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        if (w.entities().at(i).type == EntityType::None) continue;
        write_entity(out, w, sw, i);
    }
    for (u32 i = 0; sw && i < std::size(sw->fields); ++i) {
        if (sw->fields[i].entity.valid()) write_field(out, sw->fields[i]);
    }
    out.append("end\n");
}

// ---- Public: parsing ----

grim::Status StateDump::parse(std::string_view text, u32 line_base) {
    records_.clear();
    fields_.clear();
    version_ = 0;
    tick_ = 0;
    u32 line_no = line_base;
    bool have_header = false;
    bool have_tick = false;
    while (text.data() && !text.empty()) {
        std::string_view line = next_line(text);
        ++line_no;
        std::string_view rest = line;
        const std::string_view kind = next_token(rest);
        if (kind.empty() || kind[0] == '#') continue;
        if (!have_header) {
            if (kind != "statedump" || !grim::parse_u32(next_token(rest), &version_)) {
                return grim::make_error(grim::ErrorCode::Corrupt, "state dump line %u: expected 'statedump <version>'",
                                        line_no);
            }
            if (version_ != kStateDumpVersion) {
                return grim::make_error(grim::ErrorCode::Unsupported,
                                        "state dump line %u: version %u, this build reads version %u", line_no,
                                        version_, kStateDumpVersion);
            }
            have_header = true;
            continue;
        }
        if (!have_tick) {
            if (kind != "tick" || !grim::parse_u32(next_token(rest), &tick_)) {
                return grim::make_error(grim::ErrorCode::Corrupt, "state dump line %u: expected 'tick <n>'", line_no);
            }
            have_tick = true;
            continue;
        }
        if (kind == "end") return {};
        DumpRecord rec;
        rec.kind = kind;
        rec.line = line_no;
        rec.first_field = static_cast<u32>(fields_.size());
        bool first = true;
        for (;;) {
            const std::string_view tok = next_token(rest);
            if (tok.empty()) break;
            const usize eq = tok.find('=');
            if (eq == std::string_view::npos) {
                if (!first) {
                    return grim::make_error(grim::ErrorCode::Corrupt,
                                            "state dump line %u: token '%.*s' is not a field (name=value)", line_no,
                                            static_cast<int>(tok.size() > 40 ? 40 : tok.size()), tok.data());
                }
                rec.key = tok;
            } else {
                DumpField f;
                f.name = tok.substr(0, eq);
                f.value = tok.substr(eq + 1);
                fields_.push_back(f);
            }
            first = false;
        }
        rec.field_count = static_cast<u32>(fields_.size()) - rec.first_field;
        records_.push_back(rec);
    }
    return grim::make_error(grim::ErrorCode::Corrupt, "state dump: %s", have_header ? "no 'end' line" : "empty");
}

const DumpRecord* StateDump::find(std::string_view kind, std::string_view key) const {
    for (const DumpRecord& r : records_) {
        if (r.kind == kind && r.key == key) return &r;
    }
    return nullptr;
}

bool StateDump::value(const DumpRecord& r, std::string_view name, std::string_view* out) const {
    for (u32 i = 0; i < r.field_count; ++i) {
        const DumpField& f = fields_[r.first_field + i];
        if (f.name == name) {
            *out = f.value;
            return true;
        }
    }
    *out = std::string_view();
    return false;
}

u32 state_dump_schema_violations(const StateDump& dump, grim::TextBuilder* first) {
    u32 violations = 0;
    auto report = [&](const DumpRecord& r, const char* what, std::string_view detail) {
        if (violations++ == 0 && first) {
            first->appendf("line %u: %.*s %.*s: %s '%.*s'", r.line, static_cast<int>(r.kind.size()), r.kind.data(),
                           static_cast<int>(r.key.size()), r.key.data(), what, static_cast<int>(detail.size()),
                           detail.data());
        }
    };
    for (u32 i = 0; i < dump.record_count(); ++i) {
        const DumpRecord& r = dump.record(i);
        const RecordSpec* s = find_spec(r.kind);
        if (!s) {
            report(r, "unknown record kind", r.kind);
            continue;
        }
        if (s->keyed != !r.key.empty()) {
            report(r, s->keyed ? "missing key" : "unexpected key", r.key);
            continue;
        }
        if (r.field_count != s->count) {
            report(r, "wrong field count", r.kind);
            continue;
        }
        for (u32 k = 0; k < s->count; ++k) {
            if (dump.field(r, k).name != s->fields[k].name) report(r, "unexpected field", dump.field(r, k).name);
        }
    }
    return violations;
}

// ---- Public: comparison ----

bool state_dump_compare(const StateDump& expected, const StateDump& actual, const DumpTolerances& tol,
                        DumpCompareResult* res) {
    *res = DumpCompareResult{};
    DumpDifference d;
    d.tick = expected.tick();
    if (expected.version() != actual.version() || expected.tick() != actual.tick()) {
        d.kind = DumpDiffKind::Layout;
        d.record.assign(expected.version() != actual.version() ? "statedump" : "tick");
        char a[32], b[32];
        grim::str_format(a, sizeof(a), "%u",
                         expected.version() != actual.version() ? expected.version() : expected.tick());
        grim::str_format(b, sizeof(b), "%u", expected.version() != actual.version() ? actual.version() : actual.tick());
        d.expected.assign(a);
        d.actual.assign(b);
        note_difference(res, d);
        return false;
    }
    grim::Array<u8> matched(grim::MemTag::Temp);
    matched.resize(actual.record_count(), 0);
    u32 cursor = 0;
    for (u32 i = 0; i < expected.record_count(); ++i) {
        const DumpRecord& er = expected.record(i);
        // Canonical order: the match is normally at the cursor.
        i32 found = -1;
        for (u32 n = 0; n < actual.record_count(); ++n) {
            const u32 j = (cursor + n) % actual.record_count();
            const DumpRecord& ar = actual.record(j);
            if (!matched[j] && ar.kind == er.kind && ar.key == er.key) {
                found = static_cast<i32>(j);
                break;
            }
        }
        d = DumpDifference{};
        d.tick = expected.tick();
        d.record.assign(er.kind.substr(0, 31));
        d.key.assign(er.key.substr(0, 31));
        d.expected_line = er.line;
        if (found < 0) {
            d.kind = DumpDiffKind::MissingRecord;
            record_context(expected, er, d.context);
            note_difference(res, d);
            continue;
        }
        matched[static_cast<u32>(found)] = 1;
        cursor = static_cast<u32>(found) + 1;
        const DumpRecord& ar = actual.record(static_cast<u32>(found));
        d.actual_line = ar.line;
        bool layout_ok = er.field_count == ar.field_count;
        for (u32 k = 0; layout_ok && k < er.field_count; ++k) {
            layout_ok = expected.field(er, k).name == actual.field(ar, k).name;
        }
        if (!layout_ok) {
            d.kind = DumpDiffKind::Layout;
            record_context(expected, er, d.context);
            note_difference(res, d);
            continue;
        }
        for (u32 k = 0; k < er.field_count; ++k) {
            const DumpField& ef = expected.field(er, k);
            const DumpField& af = actual.field(ar, k);
            const DumpClass cls = state_dump_field_class(er.kind, ef.name);
            if (cls == DumpClass::Info) continue;  // derived aid, never compared
            if (ef.value == af.value) {
                if (cls != DumpClass::Exact) res->compared_values += count_components(ef.value);
                continue;
            }
            d.field.assign(ef.name.substr(0, 31));
            d.cls = cls;
            d.component = -1;
            d.abs_diff = 0.0;
            d.tolerance = 0.0;
            if (cls == DumpClass::Exact) {
                // Exact numbers may be spelled differently (e.g. by another printf): compare numerically.
                f64 x = 0.0, y = 0.0;
                if (grim::parse_f64(ef.value, &x) && grim::parse_f64(af.value, &y) && x == y) continue;
                d.kind = DumpDiffKind::Value;
                set_clipped(d.expected, ef.value);
                set_clipped(d.actual, af.value);
                record_context(expected, er, d.context);
                note_difference(res, d);
                continue;
            }
            const f64 limit = dump_class_tolerance(cls, tol);
            std::string_view ev = ef.value, av = af.value;
            if (count_components(ev) != count_components(av)) {
                d.kind = DumpDiffKind::Value;
                set_clipped(d.expected, ef.value);
                set_clipped(d.actual, af.value);
                record_context(expected, er, d.context);
                note_difference(res, d);
                continue;
            }
            std::string_view ec, ac;
            i32 component = 0;
            while (next_component(ev, &ec) && next_component(av, &ac)) {
                ++res->compared_values;
                f64 x = 0.0, y = 0.0;
                const bool numeric = grim::parse_f64(ec, &x) && grim::parse_f64(ac, &y);
                const f64 diff = numeric ? std::fabs(x - y) : 0.0;
                const bool same = numeric ? diff <= limit : ec == ac;
                if (numeric && diff > res->max_diff[static_cast<u32>(cls)]) res->max_diff[static_cast<u32>(cls)] = diff;
                if (same) {
                    if (numeric && diff > 0.0) ++res->inexact;
                } else {
                    d.kind = DumpDiffKind::Value;
                    d.component = component;
                    d.abs_diff = numeric ? diff : 0.0;
                    d.tolerance = limit;
                    set_clipped(d.expected, ec);
                    set_clipped(d.actual, ac);
                    record_context(expected, er, d.context);
                    note_difference(res, d);
                }
                ++component;
            }
        }
    }
    for (u32 j = 0; j < actual.record_count(); ++j) {
        if (matched[j]) continue;
        const DumpRecord& ar = actual.record(j);
        d = DumpDifference{};
        d.kind = DumpDiffKind::ExtraRecord;
        d.tick = actual.tick();
        d.record.assign(ar.kind.substr(0, 31));
        d.key.assign(ar.key.substr(0, 31));
        d.actual_line = ar.line;
        record_context(actual, ar, d.context);
        note_difference(res, d);
    }
    res->within_tolerance = res->differences == 0;
    return res->within_tolerance;
}

bool state_dump_compare_text(std::string_view expected, std::string_view actual, const DumpTolerances& tol,
                             DumpCompareResult* res) {
    *res = DumpCompareResult{};
    StateDump e, a;
    const grim::Status se = e.parse(expected);
    const grim::Status sa = se ? a.parse(actual) : grim::Status();
    if (!se || !sa) {
        res->differences = 1;
        res->first.kind = DumpDiffKind::Layout;
        res->first.record.assign(!se ? "expected" : "actual");
        set_clipped(res->first.expected, !se ? se.error().message : "");
        set_clipped(res->first.actual, !se ? "" : sa.error().message);
        return false;
    }
    const bool ok = state_dump_compare(e, a, tol, res);
    res->identical = expected == actual;
    return ok;
}

void state_dump_format_difference(const DumpDifference& d, grim::TextBuilder& out) {
    out.appendf("tick %u: %s", d.tick, d.record.c_str());
    if (!d.key.empty()) out.appendf(" %s", d.key.c_str());
    if (!d.context.empty()) out.appendf(" (%s)", d.context.c_str());
    switch (d.kind) {
        case DumpDiffKind::None: out.append(": no difference"); return;
        case DumpDiffKind::MissingRecord:
            out.appendf(": record missing from the actual dump (expected line %u)", d.expected_line);
            return;
        case DumpDiffKind::ExtraRecord:
            out.appendf(": unexpected record in the actual dump (actual line %u)", d.actual_line);
            return;
        case DumpDiffKind::Layout:
            if (!d.expected.empty() || !d.actual.empty()) {
                out.appendf(": layout differs: expected '%s', actual '%s'", d.expected.c_str(), d.actual.c_str());
            } else {
                out.appendf(": fields differ (dump format change?) (expected line %u, actual line %u)", d.expected_line,
                            d.actual_line);
            }
            return;
        case DumpDiffKind::Value: break;
    }
    out.appendf(" %s", d.field.c_str());
    if (d.component >= 0) out.appendf("[%d]", d.component);
    out.appendf(" [%s]: expected %s, actual %s", dump_class_name(d.cls), d.expected.c_str(), d.actual.c_str());
    if (d.cls != DumpClass::Exact && d.tolerance > 0.0) out.appendf(" (|diff| %.9g > %.9g)", d.abs_diff, d.tolerance);
    out.appendf(" (expected line %u, actual line %u)", d.expected_line, d.actual_line);
}

}  // namespace game
