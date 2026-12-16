// Scripted replay scenarios: the loader, the parser and the driver that plays a script (replay_script.h).
#include "replay_script.h"

#include <algorithm>
#include <deque>
#include <filesystem>
#include <map>

#include "engine/core/gdf.h"
#include "engine/core/string_util.h"
#include "game/shared/sunder.h"

namespace rtest {

namespace {

using game::GameWorld;
using game::PlayerComponent;
using grim::f64;

constexpr u32 kMaxScriptTicks = 15u * 64u;
constexpr i32 kWorld = -1;  // `at <tick> world ...`

// A player's held command.
struct HeldCmd {
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    grim::i8 forward = 0;
    grim::i8 side = 0;
    grim::i8 up = 0;
    u16 buttons = 0;
    bool toward = false;  // aim the yaw at `target` every tick
    Vec3 target;
    f32 stop = 0.0f;  // with toward: no movement within this distance
};

enum class InputKind : u8 { Cmd, Select, Action, Kill, Fire };

struct Input {
    u32 tick = 0;
    i32 player = kWorld;
    InputKind kind = InputKind::Cmd;
    HeldCmd cmd;
    u8 select = 0;
    game::PlayerAction action = game::PlayerAction::None;
    std::string arg;  // item (action) or targetname (fire)
    u32 line = 0;
};

struct Expect {
    std::string text;  // the statement, as the coverage line
    bool event = false;
    std::string name;  // event name, or the player field
    i32 player = kWorld;
    u32 tick = 0;
    std::string op;
    f64 value = 0.0;
};

struct ScriptPlayer {
    std::string name;
    u8 team = game::kTeamNone;
    bool bot = false;
};

struct Script {
    std::string name, covers, file;
    u32 ticks = 0;
    std::vector<ScriptPlayer> players;
    std::vector<Input> inputs;  // sorted by tick (stable: file order within a tick)
    std::vector<Expect> expects;
};

// ---- Parsing ---------------------------------------------------------------------------------------------------

struct Parser {
    const std::string& file;
    std::vector<std::string>* errors;
    Script script;
    u32 line = 0;

    bool fail(const std::string& message) {
        errors->push_back(file + ":" + std::to_string(line) + ": " + message);
        return false;
    }

    bool number(std::string_view s, f32* out) {
        return grim::parse_f32(s, out) || fail("not a number: " + std::string(s));
    }

    bool tick_value(std::string_view s, u32* out) {
        if (!grim::parse_u32(s, out)) return fail("not a tick: " + std::string(s));
        return *out < script.ticks || fail("tick " + std::string(s) + " is not below `ticks`");
    }

    bool player_index(std::string_view name, i32* out) {
        if (name == "world") {
            *out = kWorld;
            return true;
        }
        for (size_t i = 0; i < script.players.size(); ++i) {
            if (script.players[i].name == name) {
                *out = static_cast<i32>(i);
                return true;
            }
        }
        return fail("no player '" + std::string(name) + "' (declare it with `player` first)");
    }

    bool buttons(std::string_view list, u16* out) {
        static const std::pair<const char*, u16> kNames[] = {
            {"attack", game::kButtonCast},     {"attack2", game::kButtonAlt},     {"jump", game::kButtonJump},
            {"duck", game::kButtonDuck},       {"walk", game::kButtonWalk},       {"use", game::kButtonUse},
            {"reload", game::kButtonRecharge}, {"inspect", game::kButtonInspect}, {"drop", game::kButtonDrop},
        };
        *out = 0;
        while (!list.empty()) {
            const size_t plus = list.find('+');
            const std::string_view name = list.substr(0, plus);
            list = plus == std::string_view::npos ? std::string_view() : list.substr(plus + 1);
            const auto* it =
                std::find_if(std::begin(kNames), std::end(kNames), [&](const auto& n) { return name == n.first; });
            if (it == std::end(kNames)) return fail("unknown button '" + std::string(name) + "'");
            *out = static_cast<u16>(*out | it->second);
        }
        return true;
    }

    bool axis(std::string_view s, grim::i8* out) {
        f32 v = 0.0f;
        if (!number(s, &v)) return false;
        if (v < -127.0f || v > 127.0f) return fail("movement values are -127..127");
        *out = static_cast<grim::i8>(v);
        return true;
    }

    // "cmd key value ...": the keys of HeldCmd.
    bool held_cmd(std::span<const std::string_view> v, HeldCmd* c) {
        size_t i = 0;
        const auto next = [&](std::string_view* out) {
            if (i >= v.size()) return fail("'" + std::string(v[i - 1]) + "' needs a value");
            *out = v[i++];
            return true;
        };
        while (i < v.size()) {
            const std::string_view key = v[i++];
            std::string_view a, b;
            bool ok = next(&a);
            if (key == "yaw") {
                ok = ok && number(a, &c->yaw);
            } else if (key == "pitch") {
                ok = ok && number(a, &c->pitch);
            } else if (key == "forward" || key == "side" || key == "up") {
                ok = ok && axis(a, key == "forward" ? &c->forward : key == "side" ? &c->side : &c->up);
            } else if (key == "buttons") {
                ok = ok && buttons(a, &c->buttons);
            } else if (key == "toward") {
                c->toward = true;
                ok = ok && next(&b) && number(a, &c->target.x) && number(b, &c->target.y);
            } else if (key == "stop") {
                ok = ok && number(a, &c->stop);
            } else {
                ok = fail("unknown cmd key '" + std::string(key) + "'");
            }
            if (!ok) return false;
        }
        return true;
    }

    bool select_value(std::string_view s, u8* out) {
        if (s == "next") *out = game::kItemSelectNext;
        if (s == "prev") *out = game::kItemSelectPrev;
        if (s == "last") *out = game::kItemSelectLast;
        if (*out) return true;
        const game::ItemSlot slot = game::item_slot_from_name(s);
        if (slot == game::ItemSlot::None) return fail("unknown item slot '" + std::string(s) + "'");
        *out = game::item_select_for_slot(slot);
        return true;
    }

    bool action_value(std::string_view s, game::PlayerAction* out) {
        for (u8 a = 1; a < static_cast<u8>(game::PlayerAction::Count); ++a) {
            if (s == game::player_action_name(a)) {
                *out = static_cast<game::PlayerAction>(a);
                return true;
            }
        }
        return fail("unknown action '" + std::string(s) + "'");
    }

    // "at <tick> <player|world> <verb> ..."
    bool at(const grim::GdfNode& n) {
        Input in;
        in.line = line;
        if (n.value_count() < 3) return fail("expected 'at <tick> <player|world> <verb> ...'");
        if (!tick_value(n.value(0), &in.tick) || !player_index(n.value(1), &in.player)) return false;
        const std::string_view verb = n.value(2);
        const std::span<const std::string_view> args = n.values.subspan(3);
        const bool needs_player = verb != "fire";
        if (needs_player && in.player == kWorld) return fail("'" + std::string(verb) + "' needs a player");
        if (verb == "cmd") {
            in.kind = InputKind::Cmd;
            if (!held_cmd(args, &in.cmd)) return false;
        } else if (verb == "select" && args.size() == 1) {
            in.kind = InputKind::Select;
            if (!select_value(args[0], &in.select)) return false;
        } else if (verb == "action" && (args.size() == 1 || args.size() == 2)) {
            in.kind = InputKind::Action;
            if (!action_value(args[0], &in.action)) return false;
            if (args.size() == 2) in.arg = std::string(args[1]);
        } else if (verb == "kill" && args.empty()) {
            in.kind = InputKind::Kill;
        } else if (verb == "fire" && args.size() == 1 && in.player == kWorld) {
            in.kind = InputKind::Fire;
            in.arg = std::string(args[0]);
        } else {
            return fail("unknown input '" + std::string(verb) +
                        "' or wrong arguments (cmd, select <slot>, "
                        "action <name> [item], kill; world fire <targetname>)");
        }
        script.inputs.push_back(in);
        return true;
    }

    // "expect event <name> <op> <n>" or "expect at <tick> <player> <field> <op> <n>".
    bool expect(const grim::GdfNode& n) {
        static const char* const kOps[] = {"==", "!=", "<", "<=", ">", ">="};
        static const char* const kFields[] = {"alive", "health", "ward", "gold", "kills", "deaths", "x", "y", "z"};
        Expect e;
        std::span<const std::string_view> v = n.values;
        if (v.size() == 4 && v[0] == "event") {
            e.event = true;
            e.name = std::string(v[1]);
            v = v.subspan(2);
        } else if (v.size() == 6 && v[0] == "at") {
            if (!tick_value(v[1], &e.tick) || !player_index(v[2], &e.player)) return false;
            if (e.player == kWorld) return fail("expect at: a player, not world");
            e.name = std::string(v[3]);
            if (std::find(std::begin(kFields), std::end(kFields), e.name) == std::end(kFields)) {
                return fail("unknown player field '" + e.name + "' (alive health ward gold kills deaths x y z)");
            }
            v = v.subspan(4);
        } else {
            return fail("expected 'expect event <name> <op> <n>' or 'expect at <tick> <player> <field> <op> <n>'");
        }
        e.op = std::string(v[0]);
        if (std::find(std::begin(kOps), std::end(kOps), e.op) == std::end(kOps))
            return fail("unknown operator " + e.op);
        f32 value = 0.0f;
        if (!number(v[1], &value)) return false;
        e.value = value;
        e.text = "expect";
        for (const std::string_view s : n.values) e.text += " " + std::string(s);
        script.expects.push_back(e);
        return true;
    }

    bool player(const grim::GdfNode& n) {
        if (n.value_count() < 2 || n.value_count() > 3 || (n.value_count() == 3 && n.value(2) != "bot")) {
            return fail("expected 'player <name> none|covenant|wardens [bot]'");
        }
        ScriptPlayer p;
        p.name = std::string(n.value(0));
        const std::string_view team = n.value(1);
        p.team = team == "covenant" ? game::kTeamCovenant : team == "wardens" ? game::kTeamWardens : game::kTeamNone;
        if (p.team == game::kTeamNone && team != "none") return fail("team must be none, covenant or wardens");
        p.bot = n.value_count() == 3;
        if (p.name == "world") return fail("'world' is not a player name");
        for (const ScriptPlayer& q : script.players) {
            if (q.name == p.name) return fail("player '" + p.name + "' declared twice");
        }
        script.players.push_back(p);
        return true;
    }
};

template <typename T>
const T* find_named(std::span<const T> table, std::string_view name) {
    for (const T& t : table) {
        if (name == t.name) return &t;
    }
    return nullptr;
}

// The settings statements: scenario, covers, map, config, spells, ticks.
bool parse_setting(Parser& p, const grim::GdfNode& n, Scenario* out) {
    if (n.value_count() != 1) return p.fail("'" + std::string(n.key) + "' takes one value");
    const std::string_view v = n.value(0);
    if (n.key == "scenario") {
        p.script.name = std::string(v);
    } else if (n.key == "covers") {
        p.script.covers = std::string(v);
    } else if (n.key == "ticks") {
        if (!grim::parse_u32(v, &p.script.ticks) || p.script.ticks == 0 || p.script.ticks > kMaxScriptTicks) {
            return p.fail("ticks must be 1.." + std::to_string(kMaxScriptTicks));
        }
    } else if (n.key == "map") {
        const NamedMap* m = find_named(scenario_maps(), v);
        if (!m) return p.fail("unknown map '" + std::string(v) + "'");
        out->map_name = m->map_name;
        out->build_map = m->build;
    } else if (n.key == "config") {
        const NamedConfig* c = find_named(scenario_configs(), v);
        if (!c) return p.fail("unknown config '" + std::string(v) + "'");
        out->config = c->config;
    } else {
        const NamedSpellDefs* d = find_named(scenario_spell_defs(), v);
        if (!d) return p.fail("unknown spell definitions '" + std::string(v) + "'");
        out->spell_defs = d->defs;
    }
    return true;
}

// ---- Playing ----------------------------------------------------------------------------------------------------

bool compare(f64 a, const std::string& op, f64 b) {
    if (op == "==") return a == b;
    if (op == "!=") return a != b;
    if (op == "<") return a < b;
    if (op == "<=") return a <= b;
    if (op == ">") return a > b;
    return a >= b;
}

f64 player_field(const PlayerComponent& p, const std::string& field) {
    if (field == "alive") return p.alive ? 1.0 : 0.0;
    if (field == "health") return p.health;
    if (field == "ward") return p.ward;
    if (field == "gold") return p.gold;
    if (field == "kills") return p.kills;
    if (field == "deaths") return p.deaths;
    if (field == "x") return p.pm.origin.x;
    if (field == "y") return p.pm.origin.y;
    return p.pm.origin.z;
}

class ScriptDriver final : public Driver {
public:
    explicit ScriptDriver(const Script& s)
        : s_(s),
          held_(s.players.size()),
          numbers_(s.players.size(), 0),
          select_(s.players.size(), 0),
          seen_(s.expects.size(), -1.0) {}

    void start(GameWorld& w) override {
        for (size_t i = 0; i < s_.players.size(); ++i) {
            const ScriptPlayer& p = s_.players[i];
            REQUIRE_MESSAGE(w.add_player(p.name, p.team, p.bot) == static_cast<i32>(i),
                            s_.file << ": player " << p.name);
        }
    }

    void inputs(GameWorld& w) override {
        while (next_ < s_.inputs.size() && s_.inputs[next_].tick == w.tick()) apply(w, s_.inputs[next_++]);
        for (size_t i = 0; i < held_.size(); ++i) send(w, static_cast<u32>(i));
    }

    void observe(const GameWorld& w) override {
        for (const game::GameEvent& e : w.events()) {
            ++events_[game::game_event_name(e.type)];
            if (e.type == game::GameEventType::Mode) {
                ++events_[game::mode_event_name(static_cast<game::ModeEventKind>(e.flags))];
            }
        }
        for (size_t i = 0; i < s_.expects.size(); ++i) {
            const Expect& e = s_.expects[i];
            if (e.event || w.tick() != e.tick + 1) continue;  // after the run of tick e.tick
            const PlayerComponent* p = w.player(static_cast<u32>(e.player));
            seen_[i] = p ? player_field(*p, e.name) : -1.0;
        }
    }

    void coverage(std::vector<Coverage>& out) const override {
        for (size_t i = 0; i < s_.expects.size(); ++i) {
            const Expect& e = s_.expects[i];
            f64 actual = seen_[i];
            if (e.event) {
                const auto it = events_.find(e.name);
                actual = it == events_.end() ? 0.0 : it->second;
            }
            char detail[64];
            std::snprintf(detail, sizeof(detail), "actual %g", actual);
            out.push_back({e.text, compare(actual, e.op, e.value), detail});
        }
    }

private:
    void apply(GameWorld& w, const Input& in) {
        const u32 slot = static_cast<u32>(in.player);
        switch (in.kind) {
            case InputKind::Cmd: held_[slot] = in.cmd; break;
            case InputKind::Select: select_[slot] = in.select; break;
            case InputKind::Kill: w.kill_player(slot); break;
            case InputKind::Fire: w.console_fire(in.arg); break;
            case InputKind::Action: {
                u16 arg = 0;
                if (!in.arg.empty()) {
                    const i32 id = w.items().find_id(in.arg);
                    REQUIRE_MESSAGE(id >= 0, s_.file << ":" << in.line << ": unknown item " << in.arg);
                    arg = static_cast<u16>(id + 1);
                }
                w.player_action(slot, in.action, arg);
                break;
            }
        }
    }

    void send(GameWorld& w, u32 slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p) return;
        const HeldCmd& h = held_[slot];
        f32 yaw = h.yaw;
        grim::i8 forward = h.forward, side = h.side;
        if (h.toward) {
            const Vec3 at(h.target.x, h.target.y, p->pm.origin.z);
            yaw = aim_yaw(p->pm.origin, at);
            const f32 dx = at.x - p->pm.origin.x, dy = at.y - p->pm.origin.y;
            if (grim::det_sqrt(dx * dx + dy * dy) <= h.stop) forward = side = 0;
        }
        game::UserCmd c = cmd(yaw, h.pitch, forward, side, h.buttons);
        c.up = h.up;
        c.item_select = select_[slot];
        select_[slot] = 0;
        c.command_number = ++numbers_[slot];
        c.tick = w.tick();
        w.set_player_cmd(slot, c);
    }

    const Script& s_;
    std::vector<HeldCmd> held_;
    std::vector<u32> numbers_;
    std::vector<u8> select_;
    std::vector<f64> seen_;  // expect at: the value seen (-1 until then)
    std::map<std::string, u32> events_;
    size_t next_ = 0;
};

// Scripts and their scenarios stay alive for the process (Scenario holds pointers into them).
std::deque<Script>& loaded_scripts() {
    static std::deque<Script> scripts;
    return scripts;
}

std::vector<std::string>& load_errors() {
    static std::vector<std::string> errors;
    return errors;
}

}  // namespace

bool scripted_scenario_parse(const std::string& text, const std::string& file, Scenario* out,
                             std::vector<std::string>* errors) {
    grim::GdfDocument doc;
    if (grim::Status st = grim::gdf_parse(text, file.c_str(), doc); !st) {
        errors->push_back(st.error().message);
        return false;
    }
    Parser p{file, errors, {}};
    p.script.file = file;
    *out = Scenario{};
    const size_t errors_before = errors->size();
    for (const grim::GdfNode& n : doc.root().children()) {
        p.line = n.line;
        if (n.has_block || n.has_list) {
            p.fail("statements are single lines (no blocks or lists)");
        } else if (n.key == "scenario" || n.key == "covers" || n.key == "map" || n.key == "config" ||
                   n.key == "spells" || n.key == "ticks") {
            parse_setting(p, n, out);
        } else if (n.key == "player") {
            p.player(n);
        } else if (n.key == "at") {
            if (p.script.ticks == 0) {
                p.fail("'ticks' must come before the inputs");
            } else {
                p.at(n);
            }
        } else if (n.key == "expect") {
            if (p.script.ticks == 0) {
                p.fail("'ticks' must come before the expectations");
            } else {
                p.expect(n);
            }
        } else {
            p.fail("unknown statement '" + std::string(n.key) + "'");
        }
    }
    p.line = 1;
    if (p.script.name.empty() || p.script.covers.empty() || !out->build_map || p.script.ticks == 0) {
        p.fail("needs scenario, covers, map and ticks");
    }
    if (p.script.players.empty()) p.fail("needs at least one player");
    if (p.script.expects.empty()) p.fail("needs at least one expect (what the scenario covers)");
    if (errors->size() != errors_before) return false;
    std::stable_sort(p.script.inputs.begin(), p.script.inputs.end(),
                     [](const Input& a, const Input& b) { return a.tick < b.tick; });
    Script& kept = loaded_scripts().emplace_back(std::move(p.script));
    out->name = kept.name.c_str();
    out->script = kept.file.c_str();
    out->covers = kept.covers.c_str();
    out->ticks = kept.ticks;
    out->make_driver = [&kept] { return std::unique_ptr<Driver>(std::make_unique<ScriptDriver>(kept)); };
    return true;
}

void scripted_scenarios_append(std::vector<Scenario>& out) {
    const std::filesystem::path dir = grim_test::source_path("tests/data/replay");
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = e.path().filename().string();
        if (name.size() > 11 && name.ends_with(".replay.gdf")) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& f : files) {
        std::string text;
        const std::string rel = "tests/data/replay/" + f.filename().string();
        if (!read_file(f.string(), &text)) {
            load_errors().push_back(rel + ": cannot read");
            continue;
        }
        Scenario s;
        if (!scripted_scenario_parse(text, rel, &s, &load_errors())) continue;
        const std::string stem = f.filename().string().substr(0, f.filename().string().size() - 11);
        if (stem != s.name) {
            load_errors().push_back(rel + ": scenario '" + s.name + "' must be named like its file ('" + stem + "')");
            continue;
        }
        if (std::any_of(out.begin(), out.end(), [&](const Scenario& o) { return std::string(o.name) == s.name; })) {
            load_errors().push_back(rel + ": scenario '" + s.name + "' exists already");
            continue;
        }
        out.push_back(s);
    }
}

const std::vector<std::string>& scripted_scenario_errors() { return load_errors(); }

}  // namespace rtest
