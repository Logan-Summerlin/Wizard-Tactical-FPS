// Platform services of the dedicated server (ds_sys_posix.cpp / ds_sys_win32.cpp): memory, non-blocking console input,
// the per-user directory and Ctrl+C handling. The server links no SDL, so it computes these itself.
#pragma once

#include "engine/core/types.h"

namespace ds {

using grim::usize;

// Large blocks go back to the system as soon as they are freed, so that a server needs no more memory after many maps
// than on its first. Call before anything large is allocated.
void init_memory();

// Starts reading stdin without blocking the tick loop. Safe to call when
// stdin is not a terminal (pipes, /dev/null).
void console_init();
// Copies the next complete input line (without the newline) into `line`.
// Returns false when no complete line is available.
bool console_read_line(char* line, usize cap);

// The per-user writable directory for the project's user_dir name (game.gdf): $XDG_DATA_HOME/<name> or
// ~/.local/share/<name> with the name in ASCII lower case on POSIX; %APPDATA%/<name> on Windows (UTF-8).
bool user_dir(const char* name, char* out, usize cap);

// Ctrl+C / SIGTERM / console close set a flag instead of killing the process.
void install_quit_handler();
bool quit_requested();
// The last call of main: everything is saved. On Windows the handler of a closing console waits for it, because the
// system ends the process as soon as the handler returns.
void quit_complete();

}  // namespace ds
