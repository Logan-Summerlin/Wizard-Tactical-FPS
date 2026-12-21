// Spell definitions: the cast blocks of defs/items.gdf turned into fixed
// tables (PROJECT_PLAN 10.2-10.3, ADR-0010; docs/design/spells.md 3).
//
// One SpellTable describes every item of an ItemTable: its resource
// (charges / reserve / recharge, per-charge refill, heat, round charge) and
// up to two casts (primary_cast, alt_cast). A cast names an effect primitive
// (`delivery`: hitscan, projectile, melee, cone, beam, stream, thrown, action) and its
// parameters; cosmetic outputs (fx, sounds, decals, dynamic lights, tracers)
// are names that the server registers as config strings at map load.
//
//   SpellTable* spells = grim::mem_new<SpellTable>(grim::MemTag::Game);
//   GRIM_TRY(spells->load_gdf(text, "defs/items.gdf", world.items()));   // or load_builtin(items)
//   spells->register_ids(world.config_strings());                         // server; client: lookup_ids()
//   const ItemSpellDef* def = spells->item(item_id);                      // nullptr: not a spell item
//
// The table is indexed by ItemTable id, so it must be built from the same
// ItemTable the world uses. Strings are resolved to indices once (drift
// pattern index, status effects, material masks, config string ids), so the
// simulation never compares strings. Unknown keys and malformed values are
// reported as warnings (file:line) and replaced by defaults; only a GDF
// syntax error fails the load. Every numeric value is range-checked.
//
// game/shared: load-time code allocates (the GDF document); queries never
// allocate and read no cvars.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "game/shared/config_strings.h"
#include "game/shared/damage.h"
#include "game/shared/entity_state.h"
#include "game/shared/items.h"

namespace game {

// ---- Capacities ------------------------------------------------------------------------------
inline constexpr u32 kMaxDriftPatterns = 16;
inline constexpr u32 kMaxDriftPoints = 32;  // casts in a learnable pattern (plan: ~20)
inline constexpr u32 kMaxOnHitEffects = 6;
inline constexpr u32 kMaxPellets = 16;       // cone pellets per cast
inline constexpr u32 kSpellNameLength = 48;  // fx / sound / drift names (including the terminator)

// ---- Enums -------------------------------------------------------------------------------------
enum class SpellSchool : u8 { None = 0, Fire, Frost, Storm, Arcane, Death, Martial, Wind };
const char* spell_school_name(SpellSchool school);
SpellSchool spell_school_from_name(std::string_view name);
// Damage type of a school (Fire -> DamageType::Fire, Martial -> Martial, Wind/None -> Generic).
DamageType spell_school_damage_type(SpellSchool school);

enum class ResourceType : u8 {
    None = 0,   // unlimited (melee)
    Charges,    // charges + reserve, recharge refills the charges from the reserve at once (a reload)
    PerCharge,  // charges refill one at a time from the reserve; casting interrupts the refill
    Heat,       // continuous casting builds heat; overheating locks the item (Chain Lightning)
    Round,      // one charge per round (signatures)
};
const char* resource_type_name(ResourceType type);

enum class CastDelivery : u8 {
    None = 0,    // no cast block
    Hitscan,     // ray: spread, drift, falloff, penetration, hit groups (Stormcaller, wands, Void Lance)
    Projectile,  // trajectory + radius, on impact: direct damage and splash (Fireball, darts, arrows)
    Melee,       // short ray, no spread, backstab (Dagger, Arming Sword)
    Cone,        // N hitscan pellets inside a cone (Gale Staff)
    Beam,        // a channelled ray: no spread, no penetration, hit groups (Chain Lightning Tome; arsenal-v2 2.3)
    Thrown,      // thrown rune/scroll: bounces, a fuse, then a field, a flash or a blast (MVP M6)
    Action,      // non-cast alt action such as zoom (parsed; not a cast)
    Stream,      // a flame jet: every character in a cone, once per tick (Hellfire Censer; arsenal-v2 2.2)
    Barrier,     // a wall that rises on the floor point under the crosshair (Ice Wall, Stone Bulwark; 2.10)
    Leap,        // an impulse to the caster, away from the aim (Wind Leap; 2.11)
};
const char* cast_delivery_name(CastDelivery delivery);
// Deliveries the cast step executes.
inline bool cast_delivery_executable(CastDelivery d) {
    return d == CastDelivery::Hitscan || d == CastDelivery::Projectile || d == CastDelivery::Melee ||
           d == CastDelivery::Cone || d == CastDelivery::Thrown || d == CastDelivery::Beam ||
           d == CastDelivery::Stream || d == CastDelivery::Barrier || d == CastDelivery::Leap;
}

// Movement states of the spread table (PROJECT_PLAN 7.6).
enum class SpellMoveState : u8 { Stand = 0, Crouch, Walk, Run, Air, Count };
const char* spell_move_state_name(SpellMoveState state);

// Material bits for `breaks [ wood ]` (func_breakable material numbers 0 wood, 1 glass, 2 stone, 3 metal, 4 plaster).
enum MaterialMask : u8 {
    kMaterialWood = 1u << 0,
    kMaterialGlass = 1u << 1,
    kMaterialStone = 1u << 2,
    kMaterialMetal = 1u << 3,
    kMaterialPlaster = 1u << 4,
};

// Field tags of the elemental interactions (PROJECT_PLAN 9.10: tag rules between fields and impacts).
enum FieldTag : u8 {
    kFieldTagFog = 1u << 0,
    kFieldTagFire = 1u << 1,
    kFieldTagFrost = 1u << 2,
    kFieldTagHoly = 1u << 3,  // the Sanctuary (arsenal-v2 2.8)
};

// When a thrown item goes off: after `fuse` seconds, when it comes to rest, or on its first impact.
// When a thrown item goes off: after `fuse` seconds, when it comes to rest, on its first impact, or
// when an enemy comes near it once it is armed (the Snare Glyph; arsenal-v2 2.9).
enum class FuseKind : u8 { Timer = 0, Rest, Impact, Proximity };

// Throw strengths (MVP_PLAN M6: primary long, alt short, both medium).
enum class ThrowStrength : u8 { Long = 0, Medium, Short, Count };

// ---- Definition structs ------------------------------------------------------------------------
using SpellName = grim::FixedString<kSpellNameLength>;

struct SpreadTable {
    f32 deg[static_cast<u32>(SpellMoveState::Count)] = {};  // cone half-angle in degrees per SpellMoveState
};

struct DriftPattern {
    SpellName name;                   // "drift/storm_arc_v1"
    f32 view_punch = 0.5f;            // fraction of the drift that moves the camera
    f32 wander = 0.0f;                // +- degrees per cast after the pattern
    f32 recovery = 7.0f;              // degrees per second the aim settles back when not casting
    u32 count = 0;                    // pattern points
    f32 up[kMaxDriftPoints] = {};     // cumulative offsets (degrees): + = the aim climbs
    f32 right[kMaxDriftPoints] = {};  // + = the aim drifts right
};

enum class OnHitKind : u8 { None = 0, Status, Decal, Fx, Sound };
struct OnHitEffect {
    OnHitKind kind = OnHitKind::None;
    u8 status = 0;       // StatusEffect (kind Status)
    u16 id = 0;          // config string id (Fx/Decal: fx index, Sound: sound index), set by register_ids
    f32 seconds = 0.0f;  // status duration
    SpellName name;      // fx / decal / sound name
};

struct SoundRef {
    SpellName name;       // sounds.gdf name ("" = none)
    SpellName far_layer;  // distant layer ("" = none)
    f32 audible = 0.0f;   // design audible distance (units); informational for clients
    u16 id = 0;           // config string sound ids (register_ids)
    u16 far_id = 0;
};

struct FxRef {
    SpellName name;  // fx.gdf effect name ("" = none)
    u16 id = 0;      // config string fx id
};

struct DlightDef {
    bool enabled = false;
    Vec3 color = Vec3(1.0f, 1.0f, 1.0f);
    f32 radius = 0.0f;
    f32 time = 0.0f;  // seconds; 0 = while the projectile lives / a single frame flash for casts
};

struct TracerDef {
    FxRef beam;  // beam effect drawn from the caster to the end point ("storm_bolt")
    u8 segments = 0;
    f32 noise = 0.0f;
};

struct ProjectileFxDef {
    FxRef sprite;  // flight sprite, also the flight effect of that name ("fireball")
    FxRef effect;  // the flight effect when its name is not the sprite's ("scroll_thrown")
    FxRef trail;   // trail effect ("ember")
    FxRef rest;    // a proximity glyph's look while armed ("glyph_armed"; arsenal-v2 2.9)
    f32 scale = 1.0f;
    // The effect drawn along the flight (EntityState::anim_seq, the Projectile event's id).
    u16 flight_fx() const { return effect.id ? effect.id : sprite.id; }
};

struct SplashDef {
    bool enabled = false;
    f32 radius = 0.0f;
    f32 damage = 0.0f;             // at the centre, linear falloff to 0 at radius
    f32 self_damage_scale = 1.0f;  // Fireball 0.45 (about 25 HP point blank)
    f32 knockback = 0.0f;          // u/s at the centre for others
    f32 self_knockback = 0.0f;     // u/s at the centre for the caster (fireball jumping)
};

struct ElectrifyDef {
    bool enabled = false;  // on_water [ electrify radius R damage D ] (PROJECT_PLAN 9.10)
    f32 radius = 96.0f;
    f32 damage = 15.0f;
};

// Draw (Hunter's Longbow, PROJECT_PLAN 9.7; D-20): hold to draw, release after
// min_time to cast; damage and speed grow linearly from the *_min values at
// min_time to the full values at draw_time.
struct DrawDef {
    f32 time = 0.0f;      // seconds to a full draw (0 = not a draw cast)
    f32 min_time = 0.0f;  // the earliest release that casts
    f32 speed_min = 0.0f;
    f32 damage_min = 0.0f;
};

inline constexpr u32 kMaxZoomLevels = 3;
// Zoom action (alt_cast { action zoom  zoom_levels [ 2.5 6.0 ] }): each alt press steps to the next level, then back
// to unzoomed. Zoomed casts use spread_zoomed and the item's move_speed_zoomed.
struct ZoomDef {
    u8 count = 0;        // levels (0 = no zoom)
    bool glint = false;  // zoomed holders show a scope glint (PROJECT_PLAN 9.14)
    u16 pad = 0;
    f32 levels[kMaxZoomLevels] = {};  // magnification per level (FOV divisor)
};

// An area field (PROJECT_PLAN 10.3 AreaField): a sphere on the ground for `duration` seconds.
struct FieldDef {
    bool enabled = false;
    bool blocks_vision = false;  // fog: no line of sight through it (players, bots, radar)
    bool later_phase = false;    // has an effect of a later phase (loud footsteps)
    bool slow = false;           // characters inside are Rimed (arsenal-v2 2.8)
    bool no_jump = false;        // characters inside are Grounded
    u8 tag = 0;                  // FieldTag
    u8 touch_status = 0;         // StatusEffect of characters inside (on_touch [ status burn 3.0 ])
    f32 radius = 0.0f;
    f32 duration = 0.0f;
    f32 dps = 0.0f;            // damage per second to characters inside (fire)
    f32 touch_seconds = 0.0f;  // its seconds; 0: no status (kStatusBurn is 0, so not touch_status)
    f32 heal = 0.0f;           // health per second to the owner's team inside (their Burn ends)
    FxRef fx;                  // the field's look, drawn by the client while it lasts ("fog_cloud")
};

// The flash target selector (D-20; PROJECT_PLAN 10.3 ApplyStatus `flash`): every player with a
// line of sight to the burst is blinded for max_duration x angle factor x distance factor
// (spell_flash_duration). The client draws the Blind as a whiteout that fades over its last
// kBlindFadeSeconds (status.h); `afterimage` and `muffle` are schema only (after the MVP).
struct BlindDef {
    bool enabled = false;
    f32 max_duration = 4.5f;
    f32 range = 2048.0f;  // no blindness from this distance on
    f32 min_dot = -0.2f;  // view direction . direction to the burst at which the blindness reaches 0
};

// Minions raised where a thrown item goes off (the Grave Bell, MVP M8; PROJECT_PLAN 9.11):
// summon { minion skeleton  count 2  lifetime 20  advance 1500 }. They advance along the throw.
struct SummonDef {
    bool enabled = false;
    u8 count = 0;
    u16 pad = 0;
    f32 lifetime = 20.0f;   // seconds before they collapse
    f32 advance = 1500.0f;  // walking units along the throw before they guard
    SpellName minion;       // a `minion` block of items.gdf ("skeleton")
};

inline constexpr u32 kMaxOnBlast = 4;

// Thrown delivery (PROJECT_PLAN 10.3 Thrown): a gravity projectile that bounces, then goes off.
struct ThrownDef {
    FuseKind fuse = FuseKind::Timer;
    bool stick = false;   // stops where it first hits
    u8 extinguishes = 0;  // FieldTag mask of fields this item's field puts out
    u8 on_blast_count = 0;
    f32 arm_time = 0.0f;                   // FuseKind::Proximity: seconds after it settles until it is armed
    f32 trigger_radius = 0.0f;             // ... then an enemy this near in clear sight sets it off
    u8 on_blast_status[kMaxOnBlast] = {};  // statuses the blast applies to every enemy it reaches
    f32 on_blast_seconds[kMaxOnBlast] = {};
    f32 strength[static_cast<u32>(ThrowStrength::Count)] = {1.0f, 0.65f, 0.4f};  // x speed
    f32 fuse_time = 1.6f;  // FuseKind::Timer: seconds after the throw
    f32 bounce = 0.45f;    // restitution: share of the speed kept along the normal
    f32 airburst = 0.0f;   // FuseKind::Impact: goes off in the air after this many seconds (0 = never)
    f32 parts_fog = 0.0f;  // the blast parts fog fields it reaches for this many seconds
    FieldDef field;
    BlindDef blind;
    SummonDef summon;
};

// Chain (arsenal-v2 2.4): a hitscan or beam hit on a character jumps up to `count` times to the
// nearest other enemy within `radius` of the last target (clear line); each jump deals the previous
// damage x damage_mult, no hit group.
struct ChainDef {
    u8 count = 0;  // 0 = no chain
    f32 radius = 0.0f;
    f32 damage_mult = 0.5f;
};

// Aura (arsenal-v2 2.5): a projectile that hurts every enemy within `radius` of it every
// `interval` seconds while it flies (area damage, line of sight, never the caster's team).
struct AuraDef {
    bool enabled = false;
    f32 radius = 0.0f;
    f32 damage = 0.0f;
    f32 interval = 0.25f;
};

// Barrier delivery (arsenal-v2 2.10): a wall like the Wizard's Arcane Barrier, cast from an item.
struct BarrierDef {
    bool enabled = false;
    bool walkable = false;                        // can be stood on (the Bulwark); else a character on top slides off
    SpellSchool weak_school = SpellSchool::None;  // weak_to <school> <mult>: that school's damage x weak_mult
    f32 weak_mult = 1.0f;
    f32 width = 192.0f;  // across the caster's view
    f32 height = 112.0f;
    f32 thickness = 16.0f;
    f32 health = 250.0f;
    f32 duration = 6.0f;
    f32 rise_time = 0.5f;
    f32 range = 600.0f;
    SpellName model;  // the wall's model (presentation; the client tints it by the item's school)
};

struct CastDef {
    bool defined = false;
    CastDelivery delivery = CastDelivery::None;
    bool automatic = false;     // holds to repeat (else one cast per press)
    bool telegraph = false;     // charge-up visible to enemies
    bool hit_groups = false;    // damage uses the hit group multiplier (headshot_mult given)
    bool later_phase = false;   // uses a gameplay key of a later phase (kLaterCastKeys): not executed
    bool channel = false;       // held: one tick per interval while the trigger stays down (arsenal-v2 2.1)
    bool pass_through = false;  // projectiles: characters do not stop it, the world does (Ball Lightning)
    u8 bounces = 0;             // projectiles: reflections off the world before it impacts (ricochet)
    u8 charges_used = 1;
    u8 burst = 1;        // casts per trigger pull (each spends charges_used)
    u8 penetration = 0;  // wall penetration power (PROJECT_PLAN 9.9)
    u8 pellets = 1;      // cone pellets
    u8 breaks = 0;       // MaterialMask of func_breakable materials it destroys
    u8 on_hit_count = 0;
    u8 pad = 0;
    f32 interval = 1.0f;        // seconds between casts (refire)
    f32 burst_interval = 0.0f;  // seconds between the casts of a burst
    f32 charge_time = 0.0f;     // hold this long, release to cast (Greater Fireball); 0 = instant
    f32 windup = 0.0f;          // parsed (Arming Sword overhead); Phase 2
    // Damage.
    f32 damage = 0.0f;           // per hit / pellet / direct projectile hit
    f32 backstab_damage = 0.0f;  // melee from behind (0 = damage * backstab_mult)
    f32 backstab_mult = 1.0f;
    f32 headshot_mult = 0.0f;  // head multiplier (0: no hit groups)
    f32 ward_pen = 0.0f;       // fraction of damage that passes a ward
    f32 falloff_base = 1.0f;   // damage x base^(distance / falloff_range)
    f32 falloff_range = 500.0f;
    f32 range = 8192.0f;      // hitscan / melee / cone reach
    f32 knockback = 0.0f;     // direct hit impulse (u/s)
    f32 cone_angle = 0.0f;    // cone half-angle (degrees); a stream's cone too
    f32 bounce_mult = 1.0f;   // damage x this per ricochet
    f32 self_impulse = 0.0f;  // Leap: u/s added to the caster, away from the aim
    BarrierDef barrier;
    ChainDef chain;
    AuraDef aura;
    // Accuracy.
    SpreadTable spread;
    bool has_spread_zoomed = false;
    SpreadTable spread_zoomed;  // while the item is zoomed (Void Lance)
    DrawDef draw;
    ZoomDef zoom;  // alt_cast `action zoom`
    bool has_first_cast = false;
    f32 first_cast_idle = 0.0f;    // seconds standing still and not casting ...
    f32 first_cast_spread = 0.0f;  // ... for this spread (degrees)
    i32 drift = -1;                // index into SpellTable::drift(), -1 = none
    f32 view_kick = 0.0f;          // extra camera kick per cast (degrees up)
    // Projectile.
    f32 speed = 0.0f;     // u/s
    f32 gravity = 0.0f;   // x MoveVars::gravity
    f32 radius = 0.0f;    // collision half-size (box) against the world, hit box inflation
    f32 lifetime = 5.0f;  // seconds before it fizzles
    SplashDef splash;     // also the thrown `explosion` block
    ElectrifyDef electrify;
    ThrownDef thrown;  // delivery Thrown (speed = throw_speed, gravity 1, lifetime: the fuse limit); its field
                       // also on projectiles (a field where it lands: the Flame Carpet)
    OnHitEffect on_hit[kMaxOnHitEffects];
    // Cosmetics (client only; ids resolved by register_ids / lookup_ids).
    FxRef cast_fx;
    SoundRef cast_sound;
    SoundRef loop_sound;
    SoundRef impact_sound;
    SoundRef hit_sound;
    FxRef impact_fx;
    FxRef decal;
    ProjectileFxDef projectile_fx;
    DlightDef dlight;
    TracerDef tracer;
    FxRef channel_fx;  // drawn from the focus along the view while a channel lasts
    u32 gdf_line = 0;
};

// Casts the cast step executes: an executable delivery and no gameplay key of a later phase
// (a Rime field's slow, a Scrying Eye's reveal).
inline bool cast_executable(const CastDef& c) { return cast_delivery_executable(c.delivery) && !c.later_phase; }

struct ResourceDef {
    ResourceType type = ResourceType::None;
    u16 charges = 0;            // capacity
    u16 reserve = 0;            // starting reserve
    f32 recharge_time = 0.0f;   // Charges: whole refill; PerCharge: per charge
    f32 recharge_start = 0.0f;  // PerCharge: delay before the first charge
    f32 overheat_time = 0.0f;   // Heat (parsed)
    f32 lockout = 0.0f;
    f32 cool_rate = 0.0f;
};

struct ItemSpellDef {
    bool defined = false;  // the item has at least one cast block
    u16 item_id = 0;       // ItemTable id
    SpellSchool school = SpellSchool::None;
    DamageType damage_type = DamageType::Generic;
    ResourceDef resource;
    CastDef cast[2];             // 0 = primary_cast, 1 = alt_cast
    grim::FixedString<32> name;  // item name (diagnostics)
};

// Surface penetration resistances (PROJECT_PLAN 9.9; surfaces.gdf `penetration`),
// indexed by surface id (1-based, 0 = unknown).
inline constexpr u32 kMaxPenetrationSurfaces = 64;
struct PenetrationTable {
    f32 resistance[kMaxPenetrationSurfaces] = {};  // per surface id; [0] = unknown surfaces
    u32 count = 0;
    // Parses surfaces.gdf (file order, as SurfaceTable does). Missing values use load_builtin's numbers.
    grim::Status load_gdf(std::string_view text, const char* source_name);
    // stone 4, wood 1, metal 2, dirt 4, grass 4, plaster 1, water 0.5 (SurfaceTable::load_builtin order);
    // unknown surfaces count as stone.
    void load_builtin();
    f32 at(u32 surface_id) const {
        return surface_id < count && surface_id < kMaxPenetrationSurfaces ? resistance[surface_id] : resistance[0];
    }
};

class SpellTable {
public:
    SpellTable() = default;
    ~SpellTable() = default;
    SpellTable(const SpellTable&) = delete;
    SpellTable& operator=(const SpellTable&) = delete;

    // Parses items.gdf text. Item blocks are matched to `items` by name
    // (ids follow the ItemTable); unknown items are skipped with a warning.
    // Only a syntax error fails (the table is then empty); everything else
    // warns and uses defaults.
    grim::Status load_gdf(std::string_view text, const char* source_name, const ItemTable& items);
    // The Phase 1 defaults: the items.gdf cast blocks of dagger, hex_wand,
    // warden_wand, fireball_staff, stormcaller_staff and the storm drift
    // pattern, compiled in (kept identical to content/defs/items.gdf by a test).
    void load_builtin(const ItemTable& items);
    void clear();

    // nullptr when the item has no cast blocks or the id is out of range.
    const ItemSpellDef* item(u32 item_id) const {
        return item_id < kMaxItemDefs && defs_[item_id].defined ? &defs_[item_id] : nullptr;
    }
    const DriftPattern* drift(i32 index) const {
        return index >= 0 && static_cast<u32>(index) < drift_count_ ? &drifts_[index] : nullptr;
    }
    i32 find_drift(std::string_view name) const;
    u32 drift_count() const { return drift_count_; }
    u32 item_count() const { return item_count_; }  // items with cast blocks
    u32 warnings() const { return warnings_; }

    // Registers every fx/sound name with the config strings (server, map
    // load) and stores the ids in the definitions.
    void register_ids(ConfigStrings& cs);
    // Client side: looks the names up without adding (ids 0 when missing).
    void lookup_ids(const ConfigStrings& cs);

    // xxHash64 of every simulation-relevant value (not cosmetics): demos and
    // the netcode compare it to detect definition mismatches.
    u64 sim_hash() const;
    // Hash of one item's simulation values (0 when it has no cast blocks).
    u64 item_hash(u32 item_id) const;

    // The compiled-in GDF text used by load_builtin (tests compare it to items.gdf).
    static std::string_view builtin_gdf();

private:
    struct CastKeysSeen;  // what parse_cast settles after the last key of a block (spell_defs.cpp)

    void warn(const char* source, u32 line, const char* fmt, ...) GRIM_PRINTF_FMT(4, 5);
    void parse_item(const grim::GdfNode& node, const char* source, u32 item_id);
    void parse_cast(const grim::GdfNode& node, const char* source, const char* item, CastDef& c);
    // The keys of a cast block, one group of related keys each. `k` is one statement of the
    // block and `what` names the block in warnings. True when the key belongs to the group.
    bool parse_cast_delivery_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                 CastKeysSeen& seen);
    bool parse_cast_damage_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                               CastKeysSeen& seen);
    bool parse_cast_accuracy_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_effect_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_cosmetic_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_number_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_impact_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_thrown_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    bool parse_cast_arsenal_key(const grim::GdfNode& k, const char* source, const char* what, CastDef& c,
                                CastKeysSeen& seen);
    void parse_chain(const grim::GdfNode& k, const char* source, const char* what, ChainDef& chain);
    void parse_aura(const grim::GdfNode& k, const char* source, const char* what, AuraDef& aura);
    // Settles the arsenal v2 keys once the block is read: what each needs of the delivery.
    void check_cast_arsenal(const grim::GdfNode& node, const char* source, const char* what, CastDef& c);
    void parse_field(const grim::GdfNode& k, const char* source, const char* what, FieldDef& f);
    void parse_barrier(const grim::GdfNode& k, const char* source, const char* what, BarrierDef& b);
    void parse_on_blast(const grim::GdfNode& k, const char* source, const char* what, ThrownDef& t);
    void parse_blind(const grim::GdfNode& k, const char* source, const char* what, BlindDef& b);
    void parse_on_hit(const grim::GdfNode& k, const char* source, const char* what, CastDef& c);
    void parse_resource(const grim::GdfNode& node, const char* source, const char* item, ResourceDef& r);
    void parse_drift(const grim::GdfNode& node, const char* source);
    f32 num(const grim::GdfNode& node, usize index, f32 fallback, f32 lo, f32 hi, const char* source, const char* what);

    ItemSpellDef defs_[kMaxItemDefs];
    DriftPattern drifts_[kMaxDriftPatterns];
    u32 drift_count_ = 0;
    u32 item_count_ = 0;
    u32 warnings_ = 0;
};

// ---- Deterministic helpers shared by the cast step and the damage code ---------------------------
// base^(distance / range) computed with exact IEEE double operations only
// (range-reduced series), so client and server agree bit for bit. base in
// (0, 1], distance >= 0; returns 1 for base >= 1 or range <= 0.
f32 spell_falloff(f32 base, f32 distance, f32 range);

// Blindness of a flash (D-20 flash selector; docs/design/utilities.md 4): `distance` from the
// burst to the eye, `dot` = view direction . direction to the burst. Full blindness up to a
// quarter of the range and within 60 degrees of the view; linear to 0 at the range and at
// min_dot. Returns seconds (0 below a quarter second).
f32 spell_flash_duration(const BlindDef& b, f32 distance, f32 dot);

// Damage of one hitscan/melee/cone hit before hit-group multipliers: damage x falloff x penetration scale.
inline f32 spell_hit_damage(const CastDef& c, f32 distance, f32 penetration_scale) {
    return c.damage * spell_falloff(c.falloff_base, distance, c.falloff_range) * penetration_scale;
}

// Damage of one stream tick at `distance` from the eye: linear from `damage` at the eye to
// damage x falloff at the range (arsenal-v2 2.2).
inline f32 spell_stream_damage(const CastDef& c, f32 distance) {
    const f32 t = c.range > 0.0f ? grim::clamp(distance / c.range, 0.0f, 1.0f) : 0.0f;
    return c.damage * (1.0f - (1.0f - c.falloff_base) * t);
}

}  // namespace game
