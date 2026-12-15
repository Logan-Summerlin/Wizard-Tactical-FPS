// Fuzz target: project manifest parser (engine/core/project.h, game.gdf).
//
// Input: manifest text. Parses it and, on success, checks the invariants the
// validation promises to every host: the id is an identifier, the user
// directory is one portable path segment, the start map is empty or a plain
// map name, every string fits its field, the integers are in range. A parsed
// manifest is then checked against a few hosts; the check never crashes and
// accepts exactly the matching id / API / tick rate.
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "engine/core/project.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();  // invariant violated: a real bug, keep the crash
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    const grim::Result<grim::ProjectManifest> r = grim::project_manifest_parse(text, "fuzz.gdf");
    if (!r) {
        check(r.error().message[0] != '\0');
        return 0;
    }
    const grim::ProjectManifest& m = *r;
    check(grim::project_is_identifier(m.id.view(), 31));
    check(!m.name.empty() && m.name.size() <= 63);
    check(!m.version.empty() && m.version.size() <= 31);
    check(grim::project_is_path_segment(m.user_dir.view(), 63));
    check(m.start_map.empty() || grim::project_is_map_name(m.start_map.view(), 63));
    check(m.budget_profile.empty() || grim::project_is_identifier(m.budget_profile.view(), 31));
    check(m.engine_api >= 1 && m.content_version >= 1);
    check(m.tick_rate >= 1 && m.tick_rate <= 1000);

    grim::ProjectHost any;
    any.tick_rate = m.tick_rate;
    const bool api_ok = m.engine_api >= grim::kEngineApiMinSupported && m.engine_api <= grim::kEngineApiVersion;
    check(grim::project_manifest_check_host(m, any).ok() == api_ok);
    grim::ProjectHost same = any;
    same.expected_id = m.id.view();
    check(grim::project_manifest_check_host(m, same).ok() == api_ok);
    grim::ProjectHost other = any;
    other.expected_id = "zz_not_this_project_zz";
    check(!grim::project_manifest_check_host(m, other).ok());
    grim::ProjectHost slow = any;
    slow.tick_rate = m.tick_rate + 1;
    check(!grim::project_manifest_check_host(m, slow).ok());
    grim_fuzz::consume(m.name.size() + m.version.size());
    return 0;
}
