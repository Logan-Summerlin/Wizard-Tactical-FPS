// Key bindings of the game client (Quake semantics; docs/design/client.md 3).
// The app feeds key transitions to binds_key_event after the console and the
// menus (cl_key_event) had their turn; the key settings menu (cl_menu.cpp)
// reads and changes them with binds_find / binds_set.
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

namespace game {

void binds_init();                                   // registers the commands
bool binds_set(grim::Key key, const char* command);  // nullptr/"" unbinds
const char* binds_get(grim::Key key);                // nullptr when unbound
// The keys bound to exactly `command` (case-insensitive), in key code order:
// writes at most `capacity` of them to `out` and returns how many there are.
grim::u32 binds_find(std::string_view command, grim::Key* out, grim::u32 capacity);
void binds_clear();
// Runs the binding of a key transition. Returns true if a command ran.
bool binds_key_event(grim::Key key, bool down);
// Releases every held +command (focus loss, console opening).
void binds_release_all();
// Appends "unbindall" and one `bind` line per binding (config.cfg).
void binds_write(grim::TextBuilder& out);

}  // namespace game
