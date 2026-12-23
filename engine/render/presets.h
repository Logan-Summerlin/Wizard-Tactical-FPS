// Graphics presets: `r_preset classic|low|medium|high` (or `auto`, which currently selects medium) sets the table's
// cvars when it changes; individual cvars may be changed afterwards (they are archived on their own, r_preset itself is
// not, so a restart keeps the individual values and default.cfg's `r_preset auto` does not clobber them).
#pragma once

#include <string_view>

#include "engine/core/cvar.h"
#include "engine/core/types.h"

namespace grim {

enum class GraphicsPreset : u8 { Classic = 0, Low, Medium, High, Count };

extern Cvar r_preset;       // classic | low | medium | high | auto (not archived)
extern Cvar r_detail;       // 0/1 detail textures (Medium and up), ARCHIVE
extern Cvar r_dlights_max;  // 0..8 dynamic lights per surface batch, ARCHIVE

// Makes sure the preset cvars and their change hook are linked in (the
// world renderer calls it from world_init()).
void presets_init();

// Parses a preset name ("classic", "low", "medium", "high", "auto" or
// 0..3); false for anything else.
bool preset_from_name(std::string_view name, GraphicsPreset* out);
const char* preset_name(GraphicsPreset preset);
// Applies a preset's table now (what changing r_preset does).
void preset_apply(GraphicsPreset preset);
// The preset whose table the registered cvars match now (a settings menu shows it; r_preset itself is not archived);
// false when they match none (individual values were changed).
bool preset_matching(GraphicsPreset* out);

}  // namespace grim
