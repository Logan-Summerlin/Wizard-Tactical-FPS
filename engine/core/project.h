// Project manifest: game.gdf. Every game built on Grimoire describes itself in one versioned GDF file at the root of
// its content (content/game.gdf; the content build copies it to <build>/base/game.gdf).
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

// Generation of the public engine API a project can target. Bump it when a documented interface changes incompatibly.
inline constexpr u32 kEngineApiVersion = 1;
// Oldest generation this engine still accepts.
inline constexpr u32 kEngineApiMinSupported = 1;
// game.gdf format version understood by project_manifest_parse.
inline constexpr u32 kProjectManifestVersion = 1;
// Conventional virtual path of the manifest.
inline constexpr const char* kProjectManifestPath = "game.gdf";

// The navigation agent (`nav` block): what grimc bakes the navmesh for.
struct ProjectNav {
    bool enabled = false;  // the manifest has a nav block
    u32 agent_radius = 16;
    u32 agent_height = 72;
    u32 agent_climb = 18;
    u32 agent_max_slope = 45;  // degrees
    u32 cell_size = 8;
    u32 cell_height = 2;
};

// A map budget profile (`budget <id>` block).
inline constexpr u32 kMaxBudgetProfiles = 8;  // `budget` blocks per manifest
inline constexpr u32 kMaxBudgetMaps = 16;     // names in one profile's `maps` list
inline constexpr u32 kDefaultLightFloorPercent = 12;
struct ProjectBudget {
    bool defined = false;  // the manifest defines the profile
    FixedString<32> id;
    u32 map_memory_mb = 48;
    u32 lightmap_pages = 8;
    u32 entities = 512;
    u32 max_dark_percent = 1;
    u32 light_floor_percent = kDefaultLightFloorPercent;  // a luxel darker than this share of full brightness is dark
    // Maps that use this profile instead of the project's budget_profile (`maps [ ... ]`).
    FixedString<32> maps[kMaxBudgetMaps];
    u32 map_count = 0;
};

struct ProjectManifest {
    FixedString<32> id;       // [a-z][a-z0-9_]*, at most 31 characters
    FixedString<64> name;     // display name, printable, at most 63 bytes
    FixedString<32> version;  // [0-9][0-9A-Za-z.+-]*
    u32 engine_api = kEngineApiVersion;
    u32 content_version = 1;
    FixedString<64> user_dir;   // one path segment; defaults to name
    FixedString<64> start_map;  // "" = none; [A-Za-z0-9_-]+
    u32 tick_rate = static_cast<u32>(kTickRate);
    FixedString<32> budget_profile;  // "" = none; identifier
    ProjectNav nav;
    ProjectBudget budget;  // the profile named by budget_profile (defaults when not defined)
    // The profiles that list maps (`maps [ ... ]`), in file order; a map is in at most one.
    ProjectBudget map_budgets[kMaxBudgetProfiles];
    u32 map_budget_count = 0;
};

// What the executable that loads a manifest supports.
struct ProjectHost {
    std::string_view expected_id;                 // "" accepts any project
    u32 tick_rate = static_cast<u32>(kTickRate);  // 0 accepts any rate (the host runs the manifest's)
};

// Parses and validates game.gdf text. Errors (InvalidArgument, Unsupported
// for a newer manifest version) read "<source_name>:<line>: <what>".
Result<ProjectManifest> project_manifest_parse(std::string_view text, const char* source_name);

// The budget profile map `map` (a name without directory or extension) is checked against: the
// profile whose `maps` list names it, else the project's budget_profile.
const ProjectBudget& project_budget_for_map(const ProjectManifest& manifest, std::string_view map);

// Checks that `manifest` can run in `host`: the id matches, engine_api lies in [kEngineApiMinSupported,
// kEngineApiVersion] and the tick rate is the host's (any rate when host.tick_rate is 0). Unsupported on a mismatch.
Status project_manifest_check_host(const ProjectManifest& manifest, const ProjectHost& host);

// The manifest a host uses when its content has no game.gdf (old build directories): the given id ("unnamed" when
// empty) and name, everything else default.
ProjectManifest project_manifest_fallback(std::string_view id, std::string_view name);

// Validators shared with the tools (defc) and the schema loader.
bool project_is_identifier(std::string_view s, usize max_length);  // [a-z][a-z0-9_]*
// One path segment every supported OS accepts: no separators or: * ?
bool project_is_path_segment(std::string_view s, usize max_length);
bool project_is_map_name(std::string_view s, usize max_length);

}  // namespace grim
