// The commands that hold, step and slow the world (see cl_clock.h).
#include "game/client/cl_clock.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

namespace game {
namespace {

grim::Cvar timescale("timescale", "1", grim::CVAR_NONE,
                     "Speed of the world in demos and in local games with sv_cheats 1 (0.1 = slow motion)", 0.05f,
                     4.0f);

struct ClockState {
    WorldClock clock;
    bool allowed = false;
};

ClockState& ck() {
    static ClockState s;
    return s;
}

bool may_control(const char* command) {
    if (!ck().allowed) grim::log_info("%s: needs a demo, or a local game with sv_cheats 1", command);
    return ck().allowed;
}

void cmd_pause(const grim::CmdArgs&) {
    if (may_control("pause")) ck().clock.hold(!ck().clock.held());
}

void cmd_step(const grim::CmdArgs& args) {
    if (!may_control("step")) return;
    grim::u32 ticks = 1;
    if (args.argc() > 1 && (!grim::parse_u32(args.argv(1), &ticks) || ticks == 0 || ticks > 6400)) {
        grim::log_info("usage: step [ticks]   (1 to 6400)");
        return;
    }
    ck().clock.hold(true);
    ck().clock.step(ticks);
}

}  // namespace

grim::f64 WorldClock::advance(grim::f64 dt, grim::f64 speed) {
    if (!held_) return dt * speed;
    if (steps_ == 0) return 0.0;
    --steps_;
    return grim::kTickSeconds;
}

void WorldClock::hold(bool held) {
    held_ = held;
    steps_ = 0;
}

void clock_init() {
    static grim::ConCommand pause_cmd("pause", cmd_pause, "Holds the world or lets it run again (demos, local cheats)");
    static grim::ConCommand step_cmd("step", cmd_step, "Holds the world and runs single ticks: step [ticks]");
}

grim::f64 clock_advance(grim::f64 dt, bool allowed) {
    ClockState& s = ck();
    s.allowed = allowed;
    if (!allowed) {
        s.clock.hold(false);
        return dt;
    }
    return s.clock.advance(dt, static_cast<grim::f64>(timescale.f()));
}

const char* clock_status() {
    static grim::FixedString<32> line;
    if (!ck().allowed || (!ck().clock.held() && timescale.f() == 1.0f)) return "";
    if (ck().clock.held()) return "^3held^7 (pause, step)";
    line.format("^3speed %.2f^7", static_cast<grim::f64>(timescale.f()));
    return line.c_str();
}

}  // namespace game
