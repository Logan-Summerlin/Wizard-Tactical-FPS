// Footstep/impact surface types per collision brush (docs/design/game.md 5.5).
//
// .gbsp collision brushes carry no material, but pmove reports the ground
// brush of every footstep (PmoveWorld::surface_at). At map load the game
// maps each brush to a surface type of defs/surfaces.gdf through the render
// faces that lie on the brush's sides and the `surface` statement of their
// material in defs/materials.gdf. Surface ids are 1-based indices in
// surfaces.gdf file order (0 = unknown), so server and client agree.
//
// Load-time code (allocates through the GDF parser and the output Array).
#pragma once

#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/gdf.h"
#include "engine/core/result.h"
#include "game/shared/game_types.h"

namespace game {

inline constexpr u32 kMaxSurfaceTypes = 32;

class SurfaceTable {
public:
    // Parses surfaces.gdf (`surface <name> { ... }` blocks, file order).
    grim::Status parse(std::string_view text, const char* source_name);
    // Built-in fallback: stone, wood, metal, dirt, grass, plaster, water.
    void load_builtin();
    u32 count() const { return count_; }
    // 1-based id, 0 when unknown.
    u8 find(std::string_view name) const;
    std::string_view name(u8 id) const { return id >= 1 && id <= count_ ? names_[id - 1].view() : std::string_view(); }

private:
    grim::FixedString<32> names_[kMaxSurfaceTypes];
    u32 count_ = 0;
};

// Surface id per collision brush (indexed like the .gbsp Brushes lump, the
// TraceResult::brush value). `materials` is the parsed materials.gdf (may be
// null: every brush is then unknown). Brushes whose upward-facing sides
// carry a render face take that face's material; otherwise any side's face;
// otherwise 0.
void compute_brush_surfaces(const grim::BspMap& map, const grim::GdfDocument* materials, const SurfaceTable& surfaces,
                            grim::Array<u8>& out);

}  // namespace game
