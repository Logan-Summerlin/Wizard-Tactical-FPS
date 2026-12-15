// Minimal key binding table for the bootstrap client (Quake semantics). The
// game client agent replaces/extends this in game/client; it is kept small
// and self-contained so it can be lifted as is.
//
//   bind <key> [command]   show or set a binding (key names: engine/platform/keys.h)
//   unbind <key>
//   unbindall
//   bindlist
//
// A key bound to "+name ..." runs "+name" on press and "-name" on release
// (so `bind MOUSE1 +attack` works); other commands run on press only.
// Auto-repeat never re-triggers binds.
#pragma once

#include "engine/core/string_util.h"
#include "engine/platform/keys.h"

namespace app {

void binds_init();                                   // registers the commands
bool binds_set(grim::Key key, const char* command);  // nullptr/"" unbinds
const char* binds_get(grim::Key key);                // nullptr when unbound
void binds_clear();
// Runs the binding of a key transition. Returns true if a command ran.
bool binds_key_event(grim::Key key, bool down);
// Releases every held +command (focus loss, console opening).
void binds_release_all();
// Appends "unbindall" and one `bind` line per binding (config.cfg).
void binds_write(grim::TextBuilder& out);

}  // namespace app
