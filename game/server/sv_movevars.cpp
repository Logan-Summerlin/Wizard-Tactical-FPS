// Server movement cvars (see sv_movevars.h).
#include "game/server/sv_movevars.h"

namespace game {

namespace {

constexpr u32 kFlags = grim::CVAR_REPLICATED | grim::CVAR_SERVER;

// One cvar per MoveVars field, generated from the same X-macro as the struct
// so names, defaults and ranges can never drift apart.
#define GAME_SV_MOVE_CVAR(type, field, def, def_text, cvar, lo, hi, help) \
    grim::Cvar(cvar, def_text, kFlags, help, lo, hi),
grim::Cvar g_move_cvars[kMoveVarCount] = {GAME_MOVE_VARS(GAME_SV_MOVE_CVAR)};
#undef GAME_SV_MOVE_CVAR

}  // namespace

MoveVars sv_move_vars() {
    MoveVars vars;
    for (u32 i = 0; i < kMoveVarCount; ++i) move_var_set(vars, i, g_move_cvars[i].f());
    move_vars_sanitize(vars);
    return vars;
}

grim::Cvar* sv_movevar_cvar(u32 index) { return index < kMoveVarCount ? &g_move_cvars[index] : nullptr; }

u32 sv_movevars_modified_count() {
    u32 total = 0;
    for (const grim::Cvar& c : g_move_cvars) total += c.modified_count();
    return total;
}

void sv_movevars_reset() {
    for (grim::Cvar& c : g_move_cvars) c.reset();
}

}  // namespace game
