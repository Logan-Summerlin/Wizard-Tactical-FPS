// Project manifest: game.gdf (ADR-0016, docs/design/projects.md).
//
// Every game built on Grimoire describes itself in one versioned GDF file at
// the root of its content (content/game.gdf; the content build copies it to
// <build>/base/game.gdf). The host executable reads it at start-up and takes
// the project's identity from it instead of compiling a game name into the
// engine:
//
//   manifest 1
//   project spellstrike {
//       name            "Spellstrike"      // window title, SDL app name, log lines
//       version         "0.1.0"            // the game's own version
//       engine_api      1                  // Grimoire API generation it targets
//       content_version 1                  // bumped when old content no longer loads
//       user_dir        "Spellstrike"      // per-user directory name (default: name)
//       start_map       ""                 // map a host may load with no +map ("" = none)
//       tick_rate       64                 // simulation profile (Hz)
//       budget_profile  min_spec_720p      // hardware/memory budget profile (identifier)
//       nav {                              // optional: grimc bakes a navmesh for this agent
//           agent_radius    16             // world units and degrees, one key per line:
//           agent_height    72             // agent_climb, agent_max_slope, cell_size and
//           ...                            // cell_height too (docs/design/nav.md)
//       }
//   }
//   budget min_spec_720p {                 // optional: the map limits grimc validate checks
//       map_memory_mb   48                 // also lightmap_pages, entities, max_dark_percent,
//   }                                      // light_floor_percent
//   budget test_maps {                     // more profiles: `base` copies an earlier one's values,
//       base                min_spec_720p  // `maps` names the maps that use this one instead of
//       light_floor_percent 12             // the budget_profile (grimc validate --project)
//       maps [ "gb_box" "lab_movement" ]
//   }
//
// A budget_profile must name a `budget` block of the manifest when the
// manifest has any; with none the tools use their own defaults (the values
// above).
//
// Parsing is strict so a typo cannot silently change behaviour: unknown or
// repeated keys, missing required keys (name, version, engine_api), keys with
// blocks, lists or the wrong number of values are errors naming the line.
// Values are checked too: the id is a lower-case identifier, user_dir a single
// portable path segment, start_map a plain map name.
//
// project_manifest_check_host() is the compatibility gate between a manifest
// and the executable that loads it (expected id, engine API window, supported
// tick rate). Nothing here allocates outside the parse's temporary GDF arena;
// ProjectManifest is plain fixed-size data.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

// Generation of the public engine API a project can target. Bump it when a
// documented interface changes incompatibly (docs/design/projects.md §4).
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

// Checks that `manifest` can run in `host`: the id matches, engine_api lies
// in [kEngineApiMinSupported, kEngineApiVersion] and the tick rate is the
// host's (any rate when host.tick_rate is 0). Unsupported on a mismatch.
Status project_manifest_check_host(const ProjectManifest& manifest, const ProjectHost& host);

// The manifest a host uses when its content has no game.gdf (old build
// directories): the given id ("unnamed" when empty) and name, everything else
// default.
ProjectManifest project_manifest_fallback(std::string_view id, std::string_view name);

// Validators shared with the tools (defc) and the schema loader.
bool project_is_identifier(std::string_view s, usize max_length);  // [a-z][a-z0-9_]*
// One path segment every supported OS accepts: no separators or : * ? " < > |,
// no control characters, not "." / "..", no trailing dot or space, and not a
// Windows reserved device name (CON, PRN, AUX, NUL, COM1-9, LPT1-9, in any
// case, with or without an extension).
bool project_is_path_segment(std::string_view s, usize max_length);
bool project_is_map_name(std::string_view s, usize max_length);

}  // namespace grim
