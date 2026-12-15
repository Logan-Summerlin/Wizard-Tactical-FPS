// Canonical simulation state dumps (QA principles 7 and 16; replay goldens in
// tests/golden/replay/README.md).
//
// A state dump is a versioned, fixed-order, human-readable text description
// of everything a GameWorld simulates: the tick, the settings, every player
// (pmove state, health, ward, items, statuses, spell state), every non-free
// entity (core fields plus its mover / trigger / dummy / breakable / light /
// projectile component and spell burn state) and the world-level state that
// affects the simulation (RNG seed, config string hash, switched light
// styles). Unlike GameWorld::state_hash() it can be compared within
// tolerances, so the same golden works on every compiler (ADR-0012: bit
// equality is informational, consistency within 1/64 u is the gate), and a
// difference names the first differing entity and field.
//
// Format (version kStateDumpVersion), one record per line:
//
//   statedump 1
//   tick 128
//   world map=corridor checksum=... seed=... ...
//   <kind> [<key>] <field>=<value> <field>=<value> ...
//   ...
//   end
//
// Values never contain spaces: vectors and lists are comma separated, floats
// use the shortest text that round-trips (std::to_chars), strings escape
// every byte outside '!'..'~' and '\', '=' as \xHH, entity references are
// "index:generation" ('-' = none). Records appear in a fixed order: world,
// movevars, rules, cs, lightstyle*, spells, sunder (GameMode::Sunder only),
// then every live entity in index order, each "ent" line followed by its
// components (player / economy (Sunder) / pmove / spell for players, mover,
// trigger, dummy, breakable, light, dropped, projectile, burn).
//
// Every field has a comparison class (state_dump_field_class): positions and
// distances, velocities, angles, amounts (health, ward, damage), fractions,
// timers, or exact (integers, enums, flags, ticks, counts, names, hashes,
// settings). Tolerances are absolute per component (DumpTolerances; the
// reasoning is in tests/golden/replay/README.md).
//
// Writing a dump reads the world only (const) and allocates (TextBuilder):
// diagnostics/tools code, never called per tick by the simulation.
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/string_util.h"
#include "game/server/game_world.h"

namespace game {

inline constexpr u32 kStateDumpVersion = 1;

// Info: never compared. Either a derived, human-readable aid ("movevars
// nondefault", relative to the build's defaults; the movevars hash covers the
// values exactly) or the identity of an input whose change is reported
// separately and gated by its effect ("spells defs_hash").
enum class DumpClass : u8 { Exact, Position, Velocity, Angle, Amount, Fraction, Time, Info, Count };
inline constexpr u32 kDumpClassCount = static_cast<u32>(DumpClass::Count);

// Absolute per-component tolerances (README "Tolerance policy").
struct DumpTolerances {
    f64 position = 1.0 / 64.0;    // u: ADR-0012 golden tolerance
    f64 velocity = 1.0 / 16.0;    // u/s: half the 1/8 u/s wire quantum; moves 1/1024 u per tick
    f64 angle = 1.0 / 256.0;      // degrees: below the 360/65536 deg wire quantum
    f64 amount = 1.0 / 64.0;      // health, ward, damage points
    f64 fraction = 1.0 / 1024.0;  // dimensionless 0..1 values and unit vectors
    f64 time = 1.0 / 1024.0;      // seconds (timers): 1/16 of a tick
};

const char* dump_class_name(DumpClass cls);
f64 dump_class_tolerance(DumpClass cls, const DumpTolerances& tol);
// Comparison class of `field` in records of `kind` (Exact for unknown names).
DumpClass state_dump_field_class(std::string_view kind, std::string_view field);

// Identity of a compiled map for simulation purposes: a hash of exactly what
// the simulation reads from the .gbsp (entities, planes, materials, models,
// brushes, brush sides, and each face's plane, material, flags and bounds),
// leaving out render and network data (vertices, indices, lightmap placement,
// the BSP tree, the PVS, lighting). A GDEM demo names its map by the .gbsp
// source checksum, which covers the whole .bsp; ericw's light and vis are not
// deterministic (two compiles of the same .map differ in the lightmaps and,
// sometimes, in PVS bits), so a recompiled map has a new checksum although
// nothing the simulation reads changed. State dumps print this hash instead
// of the checksum, and replay_demo() (sv_replay.h) accepts such a relit map
// when this hash matches the recorded one while refusing any map whose
// collision, surfaces or entities differ.
u64 map_simulation_hash(const grim::BspMap& bsp);

// Appends the canonical dump of `world` ("statedump" .. "end", newline
// terminated). Includes the spell system's state when the world has one.
void state_dump_write(const GameWorld& world, grim::TextBuilder& out);

class StateDump;
// Checks a parsed dump against the record schema (every record kind known,
// its fields present in schema order).
// Returns the number of violations; the first is described in `first`.
u32 state_dump_schema_violations(const StateDump& dump, grim::TextBuilder* first);

// ---- Parsing ------------------------------------------------------------------------------
struct DumpField {
    std::string_view name;
    std::string_view value;
};

struct DumpRecord {
    std::string_view kind;  // first token
    std::string_view key;   // second token when it is not a field ("" otherwise)
    u32 line = 0;           // 1-based line in the parsed text
    u32 first_field = 0;    // index into StateDump::fields()
    u32 field_count = 0;
};

// One parsed dump. Views point into the parsed text, which must outlive it.
class StateDump {
public:
    StateDump() : records_(grim::MemTag::Temp), fields_(grim::MemTag::Temp) {}
    // Parses one dump: "statedump <version>" ... "end" (lines before
    // "statedump" are not allowed; text after "end" is ignored). `line_base`
    // is added to reported line numbers (dumps inside a larger file).
    grim::Status parse(std::string_view text, u32 line_base = 0);

    u32 version() const { return version_; }
    u32 tick() const { return tick_; }
    u32 record_count() const { return static_cast<u32>(records_.size()); }
    const DumpRecord& record(u32 i) const { return records_[i]; }
    const DumpField& field(const DumpRecord& r, u32 i) const { return fields_[r.first_field + i]; }
    // First record with this kind and key (nullptr when absent).
    const DumpRecord* find(std::string_view kind, std::string_view key) const;
    // Value of `name` in `r` ("" and false when absent).
    bool value(const DumpRecord& r, std::string_view name, std::string_view* out) const;

private:
    u32 version_ = 0;
    u32 tick_ = 0;
    grim::Array<DumpRecord> records_;
    grim::Array<DumpField> fields_;
};

// ---- Comparison ------------------------------------------------------------------------------
enum class DumpDiffKind : u8 {
    None,
    Value,          // a field differs beyond its tolerance (or an exact field differs)
    MissingRecord,  // expected record not in the actual dump
    ExtraRecord,    // actual record not in the expected dump
    Layout,         // field names/count differ (format change), or a header differs
};

struct DumpDifference {
    DumpDiffKind kind = DumpDiffKind::None;
    u32 tick = 0;
    grim::FixedString<32> record;   // record kind ("pmove")
    grim::FixedString<32> key;      // record key ("0")
    grim::FixedString<96> context;  // the entity's classname/targetname when the key is an entity index
    grim::FixedString<32> field;    // field name ("origin")
    i32 component = -1;             // vector/list component (-1 = whole value)
    DumpClass cls = DumpClass::Exact;
    grim::FixedString<128> expected;  // expected value text (component or whole value)
    grim::FixedString<128> actual;
    f64 abs_diff = 0.0;  // numeric classes
    f64 tolerance = 0.0;
    u32 expected_line = 0;
    u32 actual_line = 0;
};

struct DumpCompareResult {
    bool identical = false;              // the texts are byte-identical
    bool within_tolerance = false;       // no difference beyond tolerance, same records
    u32 differences = 0;                 // values beyond tolerance + missing/extra/layout records
    u32 inexact = 0;                     // numeric values that differ within tolerance
    u32 compared_values = 0;             // numeric components compared
    f64 max_diff[kDumpClassCount] = {};  // largest |expected - actual| per class (within or beyond tolerance)
    DumpDifference first;                // the first difference in expected order
};

// Compares two parsed dumps field by field. Returns result->within_tolerance.
bool state_dump_compare(const StateDump& expected, const StateDump& actual, const DumpTolerances& tolerances,
                        DumpCompareResult* result);
// Parses and compares two dump texts (a parse error counts as a Layout difference).
bool state_dump_compare_text(std::string_view expected, std::string_view actual, const DumpTolerances& tolerances,
                             DumpCompareResult* result);

// One line describing a difference:
//   "tick 256: pmove 0 (player 'runner') origin[0] [position]: expected 123.25, actual 123.3125
//    (|diff| 0.0625 > 0.015625; expected line 41, actual line 41)"
void state_dump_format_difference(const DumpDifference& diff, grim::TextBuilder& out);

}  // namespace game
