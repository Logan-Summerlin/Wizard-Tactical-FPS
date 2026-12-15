// Process command line.
//
//   spellstrike -dev -basedir ../base +map gb_sandbox +set sv_cheats 1
//
//   cmdline_has("-dev")              true (case-insensitive exact match)
//   cmdline_value("-basedir")        "../base" (the argument after the flag)
//   cmdline_plus_commands(text)      appends "map gb_sandbox\nset sv_cheats 1\n"
//
// '+' starts a console command; its arguments are the following words up to
// the next word starting with '+' or '-' (a '-' followed by a digit or '.' is
// a negative number and stays an argument). Arguments are quoted when needed
// and line breaks inside any word become spaces, so each '+command' yields
// exactly one command line. The caller executes the collected text after the
// configs (default.cfg, config.cfg, autoexec.cfg).
//
// argv is referenced, not copied: it must outlive the program (it does when
// passed straight from main).
#pragma once

#include "engine/core/types.h"

namespace grim {

class TextBuilder;

void cmdline_init(int argc, const char* const* argv);
int cmdline_argc();
const char* cmdline_argv(int index);  // nullptr when out of range

bool cmdline_has(const char* flag);
// Value following `flag`, or nullptr when the flag is absent, last, or
// followed by another '+command' / '-flag'.
const char* cmdline_value(const char* flag);
// Integer value of `flag`, or `fallback` when absent/invalid.
i32 cmdline_int(const char* flag, i32 fallback);

// Appends every +command (one per line, arguments quoted when needed).
void cmdline_plus_commands(TextBuilder& out);

}  // namespace grim
