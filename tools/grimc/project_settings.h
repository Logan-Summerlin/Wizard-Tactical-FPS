// What grimc takes from the project: the manifest's navigation agent and budget profile, and the schema's class roles
// (spawn points, navmesh blockers). grimc itself knows no game.
#pragma once

#include <string>
#include <vector>

#include "engine/core/project.h"
#include "tools/grimc/grimc_common.h"
#include "tools/grimc/navmesh_bake.h"

namespace grimc {

struct ProjectSettings {
    bool has_manifest = false;
    grim::ProjectManifest manifest;
    bool has_schema = false;
    std::vector<std::string> spawn_classes;    // schema classes with `role spawn_point`
    std::vector<std::string> blocker_classes;  // schema classes with `role nav_blocker`

    NavBakeOptions nav_options() const;
};

// Either path may be empty (then that part stays default). Throws Error on a
// file that does not parse.
ProjectSettings load_project_settings(const fs::path& manifest_path, const fs::path& schema_path);

}  // namespace grimc
