// The built-in hit box table equals the compiled blockout model's boxes. --update-goldens rewrites the rows of
// game/shared/hitbox_builtin.h from the model (run clang-format on it afterwards).
#include <doctest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/string_util.h"
#include "game/shared/hitbox.h"
#include "test_support.h"

using namespace game;

namespace {

// A blockout.gmdl built by the content pipeline into build/<preset>/base (empty when none exists).
std::vector<char> compiled_blockout() {
    for (const char* preset : {"linux-gcc", "linux-clang", "dev", "linux-release", "windows-msvc"}) {
        const std::string path = std::string("build/") + preset + "/base/models/characters/blockout.gmdl";
        std::ifstream in(grim_test::source_path(path.c_str()), std::ios::binary);
        if (in) return {std::istreambuf_iterator<char>(in), {}};
    }
    return {};
}

void append_vec(grim::TextBuilder& out, grim::Vec3 v, int digits) {
    out.appendf("{%.*ff, %.*ff, %.*ff}, ", digits, static_cast<double>(v.x), digits, static_cast<double>(v.y), digits,
                static_cast<double>(v.z));
}

void write_builtin_rows(const CharacterHitboxModel& m) {
    const std::string path = grim_test::source_path("game/shared/hitbox_builtin.h");
    const std::string old = grim_test::read_source_text("game/shared/hitbox_builtin.h");
    const std::string table = "kBuiltinHitboxes[kHitboxPoseCount][16] = {\n";
    const size_t rows = old.find(table);
    REQUIRE(rows != std::string::npos);
    static const char* const kPoses[] = {"idle", "run", "crouch"};
    static const char* const kGroups[] = {"kHitGeneric", "kHitHead", "kHitChest", "kHitStomach", "kHitArm", "kHitLeg"};
    grim::TextBuilder out;
    for (u32 pose = 0; pose < kHitboxPoseCount; ++pose) {
        out.appendf("    {\n        // %s\n", kPoses[pose]);
        for (u32 i = 0; i < m.count(); ++i) {
            const ModelHitbox& b = m.box(static_cast<HitboxPose>(pose), i);
            out.append("        {");
            append_vec(out, b.center, 4);
            for (const grim::Vec3& axis : b.axes) append_vec(out, axis, 5);
            append_vec(out, b.half_extents, 4);
            out.appendf("%s},\n", kGroups[b.group < 6 ? b.group : 0]);
        }
        out.append("    },\n");
    }
    std::ofstream(path, std::ios::binary)
        << old.substr(0, rows + table.size()) << out.view() << "};\n\n}  // namespace\n}  // namespace game\n";
}

}  // namespace

TEST_CASE("hitbox builtin table matches the compiled blockout model") {
    const std::vector<char> bytes = compiled_blockout();
    if (bytes.empty()) {
        MESSAGE("no compiled blockout.gmdl under build/: skipping the comparison");
        return;
    }
    grim::Model model;
    REQUIRE(model.load(std::span<const u8>(reinterpret_cast<const u8*>(bytes.data()), bytes.size())).ok());
    CharacterHitboxModel from_model;
    REQUIRE(from_model.load_from_model(model).ok());
    CHECK(from_model.from_model());
    if (grim_test::g_update_goldens) write_builtin_rows(from_model);
    CharacterHitboxModel builtin;
    builtin.load_builtin();
    REQUIRE(builtin.count() == from_model.count());
    for (u32 p = 0; p < kHitboxPoseCount; ++p) {
        for (u32 i = 0; i < builtin.count(); ++i) {
            const ModelHitbox& a = builtin.box(static_cast<HitboxPose>(p), i);
            const ModelHitbox& b = from_model.box(static_cast<HitboxPose>(p), i);
            CHECK(a.group == b.group);
            CHECK(grim::length(a.center - b.center) < 0.01f);
            CHECK(grim::length(a.half_extents - b.half_extents) < 0.01f);
            for (int k = 0; k < 3; ++k) CHECK(grim::length(a.axes[k] - b.axes[k]) < 0.001f);
        }
    }
}
