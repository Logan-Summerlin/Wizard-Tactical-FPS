// Process command line.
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
