// Shared helpers of the replay regression tests: the game systems the scenarios run with, golden files, and wrappers
// over the state dump and checkpoint text (game/server/sv_state_dump.h, sv_replay.h).
#pragma once

#include <cstdio>
#include <cstdlib>

#include "game/server/sv_replay.h"
#include "game/server/sv_state_dump.h"
#include "game/shared/builtin_defs.h"
#include "unit/spells/spell_test_util.h"

namespace rtest {

using namespace stest;

// The scenarios run like the real server: with every game system, and `spell_defs` or else the built-in spell
// definitions, whatever is mounted.
struct ReplayEnvironment {
    SystemsOn systems;
    explicit ReplayEnvironment(std::string_view spell_defs = {}) {
        game::sv_spells_set_definitions_override(spell_defs.empty() ? game::builtin_items_gdf() : spell_defs);
    }
    ~ReplayEnvironment() { game::sv_spells_set_definitions_override({}); }
    ReplayEnvironment(const ReplayEnvironment&) = delete;
    ReplayEnvironment& operator=(const ReplayEnvironment&) = delete;
};

// tests/golden/replay/<name><ext>.
inline std::string golden_path(const char* name, const char* ext) {
    return std::string("tests/golden/replay/") + name + ext;
}
inline std::string read_golden(const char* name, const char* ext) {
    std::string text = grim_test::read_source_text(golden_path(name, ext).c_str());
    REQUIRE_MESSAGE(!text.empty(), "missing " << golden_path(name, ext)
                                              << "; record it with tools/ci/replay.py --update --reason \"...\"");
    return text;
}
inline grim::Span<const u8> as_span(const std::string& bytes) {
    return {reinterpret_cast<const u8*>(bytes.data()), bytes.size()};
}

// What `write` appends to a text builder.
template <typename Write>
std::string text_of(Write write) {
    grim::TextBuilder t(grim::MemTag::Temp);
    write(t);
    return std::string(t.view());
}
inline std::string dump_text(const game::GameWorld& w) {
    return text_of([&](grim::TextBuilder& t) { game::state_dump_write(w, t); });
}
inline std::string describe(const game::DumpDifference& d) {
    return text_of([&](grim::TextBuilder& t) { game::state_dump_format_difference(d, t); });
}
// A checkpoint file of `dumps`, in the compact form.
inline std::string checkpoints_text(const game::CheckpointHeader& h, std::string_view dumps) {
    return text_of([&](grim::TextBuilder& t) {
        game::checkpoints_write_header(h, t);
        game::checkpoints_write_dumps(dumps, t);
    });
}

}  // namespace rtest
