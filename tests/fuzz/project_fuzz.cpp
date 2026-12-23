// Fuzz target: the project manifest parser (engine/core/project.h). Input: game.gdf text. An accepted manifest keeps the
// promises of the validation (identifiers, path segments, ranges), and the host check accepts exactly the right hosts.
#include "engine/core/project.h"

#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

void check_manifest(const ProjectManifest& m) {
    check(project_is_identifier(m.id.view(), 31));
    check(!m.name.empty() && !m.version.empty());
    check(project_is_path_segment(m.user_dir.view(), 63));
    check(m.start_map.empty() || project_is_map_name(m.start_map.view(), 63));
    check(m.budget_profile.empty() || project_is_identifier(m.budget_profile.view(), 31));
    check(m.engine_api >= 1 && m.content_version >= 1);
    check(m.tick_rate >= 1 && m.tick_rate <= 1000);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const Result<ProjectManifest> r = project_manifest_parse(as_text(data, size), "fuzz.gdf");
    if (!r) {
        check(r.error().message[0] != '\0');
        return 0;
    }
    const ProjectManifest& m = *r;
    check_manifest(m);
    const bool api_ok = m.engine_api >= kEngineApiMinSupported && m.engine_api <= kEngineApiVersion;
    ProjectHost host;
    host.tick_rate = m.tick_rate;
    check(project_manifest_check_host(m, host).ok() == api_ok);
    host.expected_id = m.id.view();
    check(project_manifest_check_host(m, host).ok() == api_ok);
    host.expected_id = "zz_not_this_project_zz";
    check(!project_manifest_check_host(m, host).ok());
    host.expected_id = {};
    host.tick_rate = m.tick_rate + 1;
    check(!project_manifest_check_host(m, host).ok());
    return 0;
}
