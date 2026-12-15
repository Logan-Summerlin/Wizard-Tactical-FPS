// Reads game.gdf through the virtual filesystem and parses it (see fs_project.h).
#include "engine/fs/fs_project.h"

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"

namespace grim {

Result<ProjectManifest> fs_load_project_manifest(const ProjectHost& host, std::string_view path) {
    Result<Blob> text = fs_read_text(path, MemTag::Temp);
    if (!text) return text.error();
    char source[kFsMaxPath];
    str_format(source, sizeof(source), "%.*s", static_cast<int>(path.size()), path.data());
    Result<ProjectManifest> m = project_manifest_parse(std::string_view(text->c_str(), text->size()), source);
    if (!m) return m.error();
    GRIM_TRY(project_manifest_check_host(*m, host));
    return m;
}

Result<ProjectManifest> fs_load_project_manifest_or_fallback(const ProjectHost& host, std::string_view fallback_name) {
    Result<ProjectManifest> m = fs_load_project_manifest(host);
    if (m || m.code() != ErrorCode::NotFound) return m;
    log_warn("no %s in the game data; using the built-in identity of '%.*s'", kProjectManifestPath,
             static_cast<int>(fallback_name.size()), fallback_name.data());
    return project_manifest_fallback(host.expected_id, fallback_name);
}

}  // namespace grim
