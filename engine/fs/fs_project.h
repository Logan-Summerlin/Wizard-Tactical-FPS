// Loading the project manifest (game.gdf, engine/core/project.h) through the
// VFS, for host executables at start-up (ADR-0016, docs/design/projects.md).
//
//   fs_init(...);                                     // base dir mounted
//   ProjectHost host;  host.expected_id = "spellstrike";
//   auto m = fs_load_project_manifest_or_fallback(host, "Spellstrike");
//   if (!m) fatal(m.error().message);                 // invalid or incompatible
//   platform_set_app_name(m->name.c_str());  ...
#pragma once

#include <string_view>

#include "engine/core/project.h"
#include "engine/core/result.h"

namespace grim {

// Reads, parses and host-checks the manifest at `path` (default
// kProjectManifestPath). NotFound when no mount has the file; the parse and
// check errors of engine/core/project.h otherwise.
Result<ProjectManifest> fs_load_project_manifest(const ProjectHost& host, std::string_view path = kProjectManifestPath);

// Like fs_load_project_manifest, but a missing file yields
// project_manifest_fallback(host.expected_id, fallback_name) and a warning
// (content built before manifests existed). An invalid or incompatible
// manifest is still an error.
Result<ProjectManifest> fs_load_project_manifest_or_fallback(const ProjectHost& host, std::string_view fallback_name);

}  // namespace grim
