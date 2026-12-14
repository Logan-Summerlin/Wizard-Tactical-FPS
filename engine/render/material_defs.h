// World material definitions (PROJECT_PLAN 6.5): content/defs/materials.gdf
// parsing and the name rules that map a .gbsp material (a map texture name)
// to its textures, flags and surface type. CPU only (no GPU state), so the
// parser and the fallbacks are unit-tested; engine/render/material.h loads
// the textures for the current world.
//
// materials.gdf (one block per map texture name):
//
//   material "<name>" {
//       albedo          "textures/<file>"     // VFS path, no extension
//       surface         <type>                // surfaces.gdf name (footsteps, impacts)
//       detail          "textures/<file>"     // optional detail texture (Medium preset+)
//       detail_scale    <n>                   // detail repeats per albedo repeat
//       flags           <flag> [<flag> ...]   // alphatest fullbright nodraw sky liquid animated
//       scroll          <u> <v>               // texture repeats per second (animated UVs)
//       alpha           <0..1>                // liquids: opacity at the default r_wateralpha
//       warp            true|false            // liquids: turbulent UV warp (default true)
//       fog_color       <r> <g> <b>           // liquids: underwater tint (0..1)
//       skybox          "textures/sky/<name>" // sky materials: cube map
//       lightmap_scale  16                    // read by the compiler only
//   }
//
// PROJECT_PLAN's one-line form `detail "<file>" scale 8` is accepted too.
// Unknown statements are ignored (forward compatible).
//
// Name rules (tools/content_gen/README.md, architecture.md section 6):
//   * a material entry matches by exact name; a liquid '*x' also matches an
//     entry "x" and vice versa (the bridge's alias rule);
//   * without an entry the albedo is textures/<name> where a leading '*' is
//     dropped from the FILE name ('*' is not legal on Windows); '{' is kept;
//   * prefix flags: "sky" sky, '*' or '!' liquid, '{' alpha test, "+0".."+9"
//     animated, tool names (clip skip hint trigger origin nodraw) nodraw.
//   * the final flags are the .gbsp material flags (grimc already applied
//     prefixes and the GDF) OR the GDF flags OR the prefix flags.
//   * surface fallback: liquid -> "water", sky -> "sky", nodraw -> "none",
//     else "stone".
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

// Same bits as gbsp::MaterialFlags.
using MaterialFlagBits = u32;

struct MaterialDef {
    FixedString<64> name;
    FixedString<128> albedo;      // "" = default rule (textures/<name>)
    FixedString<128> detail;      // "" = none
    f32 detail_scale = 0.0f;      // 0 = no detail texture
    FixedString<32> surface;      // "" = fallback rule
    FixedString<128> skybox;      // sky materials
    u32 flags = 0;                // gbsp::MaterialFlags from the `flags` statement
    Vec2 scroll;                  // texture repeats per second
    f32 alpha = -1.0f;            // < 0 = not set
    bool warp = true;
    bool has_fog_color = false;
    Vec3 fog_color;
};

class MaterialLibrary {
public:
    explicit MaterialLibrary(MemTag tag = MemTag::Game) : defs_(tag) {}

    // Parses materials.gdf text (replacing the current contents). Malformed
    // blocks are skipped with a warning; GDF syntax errors fail the parse
    // (the library is then empty).
    Status parse(std::string_view text, const char* source_name);
    void clear() { defs_.clear(); }

    u32 count() const { return static_cast<u32>(defs_.size()); }
    const MaterialDef& at(u32 i) const { return defs_[i]; }
    // Exact name, then the liquid alias ('*x' <-> 'x'). nullptr when absent.
    const MaterialDef* find(std::string_view name) const;

private:
    Array<MaterialDef> defs_;
};

// Everything the renderer needs to know about one map material.
struct MaterialResolved {
    FixedString<128> albedo;       // VFS texture path without extension
    FixedString<128> detail;       // "" = none
    f32 detail_scale = 0.0f;
    u32 flags = 0;                 // gbsp::MaterialFlags (final)
    FixedString<32> surface;
    FixedString<128> skybox;       // "" = none
    Vec2 scroll;
    f32 alpha = 0.6f;              // liquids: opacity at the default r_wateralpha
    bool warp = true;
    bool has_fog_color = false;
    Vec3 fog_color;
    i32 anim_frame = -1;           // '+N' names: N (0..9), else -1
    bool from_gdf = false;         // a materials.gdf entry was found
};

// Flags implied by the name prefixes alone.
u32 material_prefix_flags(std::string_view name);
// "textures/<file>" for a map texture name ('*' dropped, '{' kept).
void material_default_albedo(std::string_view name, FixedString<128>* out);
// Resolves `name` (as stored in the .gbsp) with the .gbsp flags.
void material_resolve(const MaterialLibrary* library, std::string_view name, u32 gbsp_flags, MaterialResolved* out);
// Name of animation frame `frame` (0..9) of a '+N' material: "+3lava" ->
// "+<frame>lava". Returns false for names that are not '+N' sequences.
bool material_anim_frame_name(std::string_view name, u32 frame, FixedString<64>* out);

}  // namespace grim
