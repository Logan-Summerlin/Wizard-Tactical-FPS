// Project settings for grimc: the manifest and the schema's class roles (see project_settings.h).
#include "tools/grimc/project_settings.h"

#include "engine/core/entity_schema.h"
#include "tools/grimc/entity_check.h"

namespace grimc {

NavBakeOptions ProjectSettings::nav_options() const {
    NavBakeOptions o;
    o.agent = manifest.nav;
    o.blocker_classes = blocker_classes;
    o.spawn_classes = spawn_classes;
    return o;
}

ProjectSettings load_project_settings(const fs::path& manifest_path, const fs::path& schema_path) {
    ProjectSettings s;
    if (!manifest_path.empty()) {
        const std::string text = read_text_file(manifest_path);
        grim::Result<grim::ProjectManifest> m = grim::project_manifest_parse(text, manifest_path.string().c_str());
        if (!m) fail("%s", m.error().message);
        s.manifest = m.value();
        s.has_manifest = true;
    }
    if (!schema_path.empty()) {
        grim::EntitySchema schema(grim::MemTag::Tools);
        load_entity_schema(schema_path, schema);
        for (const grim::SchemaClass& c : schema.classes()) {
            if ((c.roles & grim::kRoleSpawnPoint) != 0) s.spawn_classes.emplace_back(c.name);
            if ((c.roles & grim::kRoleNavBlocker) != 0) s.blocker_classes.emplace_back(c.name);
        }
        s.has_schema = true;
    }
    return s;
}

}  // namespace grimc
