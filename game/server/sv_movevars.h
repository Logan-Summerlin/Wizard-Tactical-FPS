// Server movement cvars: one REPLICATED sv_* cvar per MoveVars field
// (game/shared/move_vars.h, PROJECT_PLAN 7.3 / Appendix A), and the
// MoveVars built from them.
//
//   game::MoveVars vars = game::sv_move_vars();     // each tick (cheap: 43 atomic loads)
//   game::pmove_run(state, input, vars, world, &events);
//
// The cvars carry grim::CVAR_REPLICATED | grim::CVAR_SERVER, so the server
// may push their values to clients (cvar_set with CvarSource::Server) and a
// connected client refuses local changes while replication is locked. The
// client side builds its MoveVars from the replicated values with
// move_vars_from_cvars() style code of its own (or this module, which has no
// render/audio dependencies).
#pragma once

#include "engine/core/cvar.h"
#include "game/shared/move_vars.h"

namespace game {

// MoveVars from the current cvar values, sanitised (move_vars_sanitize).
MoveVars sv_move_vars();

// The cvar of MoveVars field `index` (move_var_infos() order), nullptr when
// out of range. kMoveVarCount cvars exist.
grim::Cvar* sv_movevar_cvar(u32 index);

// Sum of every movement cvar's modified_count(): changes when any of them
// changes (the server re-sends the replicated set, demos record a new hash).
u32 sv_movevars_modified_count();

// Resets every movement cvar to its default (PROJECT_PLAN values).
void sv_movevars_reset();

}  // namespace game
