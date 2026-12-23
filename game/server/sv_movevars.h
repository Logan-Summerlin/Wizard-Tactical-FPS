// Server movement cvars: one REPLICATED sv_* cvar per MoveVars field (game/shared/move_vars.h), and the MoveVars built
// from them.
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

// Resets every movement cvar to its default.
void sv_movevars_reset();

}  // namespace game
