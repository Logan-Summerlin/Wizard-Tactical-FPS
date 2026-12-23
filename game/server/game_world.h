// GameWorld: the authoritative simulation of one map (PROJECT_PLAN 5.4, 5.7,
// 9.6; docs/design/game.md).
//
// One GameWorld = one loaded map: the BspMap, its CollisionWorld, the parsed
// map entities, the entity table with its component pools, players, movers,
// triggers, training dummies, config strings and the events of the current
// tick. It is deterministic: the same map, settings and per-tick inputs
// (players added/removed, UserCmds, MoveVars, GameRules, cheats) produce
// bit-identical states (state_hash()) on every compiler. It reads no cvars
// and never allocates after load_map() returns.
//
//   GameWorld* w = grim::mem_new<GameWorld>(grim::MemTag::Game);
//   GameWorldConfig cfg;  cfg.move_vars = sv_move_vars();  cfg.rules = rules;  cfg.items = &items;
//   GRIM_TRY(w->load_map("ashford_gb", cfg));          // VFS maps/ashford_gb.gbsp
//   i32 slot = w->add_player("runner", kTeamNone, true);
//   each tick:  w->set_player_cmd(slot, cmd);  w->run_tick();  read w->events()
//
// Tick order (run_tick, docs/design/game.md 5.1):
//   1. clear the event list and per-tick flags; GameSystem::on_tick_begin
//   2. movers (entity index order): door/plat/portcullis state machines, move,
//      push riders and overlapping players, block/crush/reverse
//   3. training dummies (index order): respawn, strafe/crouch motion
//   4. players (slot order): respawn when due; for each command (normally one
//      per tick): item switch, pmove (world + movers + other characters'
//      hulls) or noclip, movement events and fall damage, touch triggers /
//      doors / plats, +use, GameSystem::on_player_cmd
//   5. think callbacks (index order) whose next_think <= tick
//   6. GameSystem::on_tick_end
//   7. tick() advances; an attached recorder gets the state hash
//
// Extension points for the spell system (Spike D) and the netcode (Spike C)
// that need no edits here: GameSystem (game_system.h) hooks, per-entity
// think/touch/use callbacks (EntityFuncs), the Projectile component pool,
// PlayerComponent::spell / status timers, apply_damage / apply_radius_damage
// / apply_knockback, trace_shot / trace_hull, the event list, config strings,
// fill_entity_state / fill_player_state, and WorldInputRecorder (demos).
#pragma once

#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/collision/collision.h"
#include "engine/core/array.h"
#include "engine/core/fixed_array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/rng.h"
#include "engine/nav/nav_mesh.h"
#include "game/shared/buy_menu.h"
#include "game/shared/config_strings.h"
#include "game/shared/damage.h"
#include "game/shared/entity.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/game_rules.h"
#include "game/shared/hitbox.h"
#include "game/shared/items.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "game/shared/sunder.h"
#include "game/shared/surfaces.h"
#include "game/shared/usercmd.h"

namespace game {

class GameWorld;

// ---- Map entity classes (gw_spawn.cpp) -----------------------------------------------------
// The classes the spawner handles, by exact classname, in table order; a
// classname starting with kSpawnWorldPrefix (ericw-tools detail variants) is
// accepted too. The entity schema (content/defs/entities.gdf, ADR-0016)
// declares exactly these classes (unit_game: spawn_schema_test.cpp).
inline constexpr std::string_view kSpawnWorldPrefix = "func_detail_";
u32 spawn_class_count();
std::string_view spawn_class_name(u32 index);  // "" past the end

// ---- Per-entity callbacks ------------------------------------------------------------------
using ThinkFn = void (*)(GameWorld& world, EntityHandle self);
using TouchFn = void (*)(GameWorld& world, EntityHandle self, EntityHandle other);
using UseFn = void (*)(GameWorld& world, EntityHandle self, EntityHandle activator);

struct EntityFuncs {
    ThinkFn think = nullptr;  // runs in step 5 when next_think <= tick (set EntityCore::next_think)
    TouchFn touch = nullptr;  // a player touched this entity's volume/brush (step 4)
    UseFn use = nullptr;      // +use, or fired as a target by name
    void* user = nullptr;     // free for the owner of the entity
};

// ---- Components -----------------------------------------------------------------------------
inline constexpr u8 kNoHeldItem = 0xFF;
// UserCmd::item_select codes (kItemSelectNext, ... kItemSelectSlotBase) and
// inventory_select_index() are in game/shared/items.h.

struct PlayerComponent {
    u8 slot = 0;
    u8 team = kTeamNone;
    bool alive = false;
    bool bot = false;
    grim::FixedString<kMaxPlayerNameLength> name;
    PmoveState pm;
    f32 health = 0.0f;
    f32 ward = 0.0f;
    bool has_hood = false;
    u8 held_index = kNoHeldItem;  // inventory index
    u8 last_held_index = kNoHeldItem;
    u8 inventory_count = 0;
    u16 inventory[kMaxInventory] = {};  // ItemTable ids
    u32 item_switch_tick = 0;           // deploy finishes (Spike D may refuse casts before it)
    f32 speed_scale = 1.0f;             // status effects (Spike D writes it; pmove reads it)
    u32 status_end_tick[kStatusCount] = {};
    u16 cheats = 0;  // kEntNoclip | kEntGod
    // Commands.
    UserCmd queue[kMaxCmdQueue] = {};  // pending commands (FIFO)
    u32 queue_head = 0;
    u32 queue_count = 0;
    UserCmd last_cmd{};  // last executed command
    u32 commands_executed = 0;
    // Game modes (Sunder; docs/design/sunder.md).
    u32 gold = 0;
    u16 mode_flags = 0;  // PlayerModeFlags (entity_state.h)
    u16 assists = 0;
    u16 mvps = 0;
    u16 round_kills = 0;                      // kills this round (round MVP)
    f32 round_damage_from[kMaxPlayers] = {};  // damage taken this life per attacker slot (assists)
    EntityHandle last_enemy_attacker;         // the last enemy player that damaged this player ...
    u32 last_enemy_damage_tick = 0;           // ... at this tick ...
    u16 last_enemy_item = 0;                  // ... with this item (id + 1): kill credit for falls (economy.md 2.1)
    // Life cycle and stats.
    u32 spawn_tick = 0;
    u32 death_tick = 0;
    u32 respawn_tick = 0;  // 0 = no respawn pending
    u16 kills = 0;
    u16 deaths = 0;
    f32 damage_dealt = 0.0f;
    f32 damage_taken = 0.0f;
    EntityHandle last_attacker;
    u32 next_lava_tick = 0;
    Vec3 punch_angles;     // view punch (Spike D drift); not decayed by the world
    Angles forced_angles;  // set by spawns/teleports
    u32 forced_angles_seq = 0;
    PlayerSpellState spell;  // owned by the spell system (Spike D)
    // Archetypes (docs/design/archetypes.md; game/server/sv_archetypes.cpp owns them).
    u8 archetype = 0;          // ArchetypeTable id + 1 (0: none: the Classic rule set, or not chosen yet)
    u8 signature_charges = 0;  // signature casts left this round
    u8 signature_flags = 0;    // sv_archetypes.cpp: the button was down, a cast is held
    u8 pad_archetype = 0;
    EntityHandle marked_by;         // the caster of the Hex Mark on this player (kStatusMarked)
    f32 marked_damage_mult = 1.0f;  // damage taken while Marked
    Vec3 marked_from;               // where the marking bolt was cast (the victim's tether)
};

enum class MoverKind : u8 { Door, Plat, Portcullis };
// "Closed" = at pos1 (door shut, plat down... see MoverComponent), "Open" = at pos2.
enum class MoverState : u8 { Closed, Opening, Open, Closing };

struct MoverComponent {
    MoverKind kind = MoverKind::Door;
    MoverState state = MoverState::Closed;
    u8 sounds = 0;             // FGD "sounds" choice
    bool toggle = false;       // door spawnflag 32: waits for the next trigger
    bool use_only = false;     // door spawnflag 256: not opened by touch
    bool low_trigger = false;  // plat spawnflag 1
    bool use_opens = true;     // portcullis spawnflag 2 / doors without a targetname
    u8 pad = 0;
    u32 spawnflags = 0;
    Vec3 pos1;       // closed offset (from the compiled position)
    Vec3 pos2;       // open offset
    Vec3 offset;     // current offset
    Vec3 move_from;  // current move
    Vec3 move_to;
    u32 move_start_tick = 0;
    u32 move_ticks = 0;  // ticks the current move takes (>= 1)
    f32 speed = 100.0f;  // u/s
    f32 wait = 3.0f;     // seconds open before returning (< 0: stays)
    f32 dmg = 2.0f;      // crush damage per tick
    f32 lip = 8.0f;
    f32 health = 0.0f;      // > 0: opens when damaged (doors)
    u32 return_tick = 0;    // Open: start closing at this tick (0 = never)
    u32 open_tick = 0;      // portcullis: open at this tick (0 = never)
    f32 open_delay = 0.0f;  // portcullis: seconds after the freeze time ends (Sunder) or the map start
    u16 move_sound = 0;     // ConfigStrings sound ids
    u16 stop_sound = 0;
    EntityHandle activator;
    EntityHandle link_next;  // linked doors (touching doors move together), ring
    u32 blocked_ticks = 0;   // consecutive ticks blocked
};

enum class TriggerKind : u8 { Hurt, Push, Teleport, BuyZone, Nexus, Water };

struct TriggerComponent {
    TriggerKind kind = TriggerKind::Hurt;
    u8 damage_type = 0;   // trigger_hurt FGD damagetype 0..5
    u8 team = kTeamNone;  // func_buyzone
    char site = 0;        // func_nexus 'A' / 'B'
    u8 liquid = 0;        // func_water liquid 0 water, 1 murky, 2 lava
    bool enabled = true;
    bool once = false;  // trigger_push spawnflag 1
    bool players_only = false;
    bool silent = false;         // trigger_teleport spawnflag 2
    bool keep_momentum = false;  // trigger_teleport spawnflag 4
    u16 target = 0;              // NameTable id of the destination (teleport)
    u32 spawnflags = 0;
    f32 dmg = 10.0f;      // damage per second (hurt)
    f32 speed = 1000.0f;  // push speed (u/s)
    Vec3 push_dir;        // unit push direction
    u32 next_hurt_tick[kMaxPlayers] = {};
    u32 fired = 0;  // activations
};

struct DummyComponent {
    f32 health = 100.0f;
    f32 max_health = 100.0f;
    f32 ward = 0.0f;
    f32 max_ward = 0.0f;
    bool hood = false;
    bool dead = false;
    bool ducked = false;
    u8 pad = 0;
    f32 respawn_delay = 3.0f;  // seconds (< 0: never)
    u32 respawn_tick = 0;
    u32 spawnflags = 0;  // 1 strafe, 2 crouch
    Vec3 home;           // hull centre at rest (on the floor)
    f32 yaw = 0.0f;
    // Damage report (Spike D's tests read these).
    u32 hits = 0;
    f32 total_damage = 0.0f;  // health damage since the map started
    f32 last_damage = 0.0f;
    f32 last_raw = 0.0f;  // scaled damage before the ward
    u8 last_group = kHitGeneric;
    u32 last_hit_tick = 0;
    EntityHandle last_attacker;
};

struct BreakableComponent {
    f32 health = 100.0f;
    u8 material = 0;  // FGD material 0 wood, 1 glass, 2 stone, 3 metal, 4 plaster
    bool broken = false;
    u16 pad = 0;
    u32 spawnflags = 0;  // 1 only fire, 2 immune to melee, 4 breaks when touched by a moving player
};

// A summoned minion (PROJECT_PLAN 9.11, 11.1; game/server/sv_minions.cpp drives it). The world
// stores it, collides with it, traces its hit boxes and damages it like a character; any
// headshot kills it.
enum class MinionState : u8 { Rise = 0, Advance, Engage, Guard, Collapse };
inline constexpr u32 kMaxMinionPath = 16;
struct MinionComponent {
    u8 kind = 0;  // MinionTable id
    MinionState state = MinionState::Rise;
    bool dead = false;
    u8 path_count = 0;
    u8 path_index = 0;
    u8 pressed = 0;  // ticks in a row a teammate has walked into it (it steps aside: docs/design/minions.md 3)
    u8 pad[2] = {};
    f32 health = 0.0f;
    f32 max_health = 0.0f;
    u32 kill_reward = 0;  // gold for destroying it (Sunder)
    u16 item = 0;         // ItemTable id + 1 of what raised it (kill credit: its kill_reward)
    u16 pad2 = 0;
    EntityHandle owner;   // the player who raised it: its kills are credited to them
    EntityHandle target;  // the enemy it engages
    u32 state_tick = 0;   // entered the current state
    u32 end_tick = 0;     // collapses at this tick
    u32 next_think_tick = 0;
    u32 swing_tick = 0;  // a swing lands at this tick (0 = none: the wind-up telegraphs it)
    u32 next_swing_tick = 0;
    u32 death_tick = 0;
    u32 path_tick = 0;  // when the path was planned
    Vec3 dir;           // advance direction (unit, horizontal)
    Vec3 goal;          // advance goal, then the guard spot
    Vec3 path[kMaxMinionPath];
    u32 yield_until = 0;  // stepping aside for a blocked teammate until this tick (0: not) ...
    Vec3 yield_dir;       // ... along this (unit, horizontal)
    PmoveState pm;        // moves with pmove and a command it makes itself
};

// A barrier: the Wizard's Arcane Barrier (archetypes.md 2) or an item's (arsenal-v2 2.10);
// game/server/sv_barrier.cpp drives both. Its entity's
// bounds are its current box (it rises from the floor): the world collides players, minions,
// shots and sight with it while it is solid, and damages it at face value.
inline constexpr f32 kBarrierSlideSpeed = 160.0f;  // u/s off the top of a barrier that is not walkable
struct BarrierComponent {
    Vec3 base;  // the floor point under its centre
    Vec3 half;  // half extents at full height on the world axes (z: half the height)
    f32 health = 0.0f;
    f32 max_health = 0.0f;
    u32 start_tick = 0;  // cast
    u32 rise_ticks = 0;
    u32 end_tick = 0;   // stops blocking and sinks away
    u32 free_tick = 0;  // gone
    u16 signature = 0;  // ArchetypeTable signature index + 1
    bool broken = false;
    u8 pad = 0;
    // Arsenal v2 (hashed only when `item` is set, so the Wizard's Barrier keeps its world hash).
    u16 item = 0;       // ItemTable id + 1 of the item that raised it
    u16 end_sound = 0;  // config string sound played when it goes down
    u32 dissolve_ticks = 0;
    u8 weak_type = 0;       // DamageType + 1 that hurts it more (0: none) ...
    bool walkable = false;  // characters can stand on it (else one on top slides off)
    u16 pad2 = 0;
    f32 weak_mult = 1.0f;  // ... by this factor
};

struct LightComponent {
    u8 style = 0;  // light style index 0..63
    bool on = true;
    bool controller = false;  // light_style_controller
    u8 pad = 0;
    grim::FixedString<64> pattern;  // controller pattern ("" = lightstyles.gdf default)
};

// Projectiles (Spike D fills them; the world only stores, iterates and frees
// them). Movement and collision are the spell system's job (on_tick_end);
// fill_entity_state replicates `traj`.
struct ProjectileComponent {
    Trajectory traj;
    EntityHandle owner;
    u16 item = 0;   // ItemTable id + 1
    u16 spell = 0;  // spell-system id
    u32 expire_tick = 0;
    u32 predict_id = 0;  // command number + slot of the cast (PROJECT_PLAN 8.5)
    u32 flags = 0;
    f32 radius = 0.0f;
    f32 direct_damage = 0.0f;
    f32 splash_damage = 0.0f;
    f32 splash_radius = 0.0f;
    f32 ward_penetration = 0.0f;
    u32 user[8] = {};  // spell-system scratch
};

// An item lying on the ground (a drop, a dead player's items, the Rift Seed).
// It falls, bounces off the world and comes to rest; living players pick it
// up by touching it (GameWorld::run_dropped_items).
struct DroppedItemComponent {
    u16 item = 0;  // ItemTable id + 1
    u16 charges = 0;
    u16 reserve = 0;
    bool resting = false;
    bool fresh = false;          // never used: give it full charges when picked up
    EntityHandle dropper;        // the player who dropped it (pickup lock)
    u32 pickup_tick = 0;         // nobody picks it up before this tick (the dropper: see lock_until)
    u32 dropper_lock_until = 0;  // the dropper cannot pick it up before this tick
    u32 spawn_tick = 0;
    u32 rest_tick = 0;  // tick it came to rest (0 = moving)
};

struct SpawnPoint {
    Vec3 origin;  // as authored (hull centre, 40 above the floor)
    f32 yaw = 0.0f;
    u8 team = kTeamNone;  // kTeamNone for info_player_start
    EntityHandle entity;
};

// ---- Traces --------------------------------------------------------------------------------
struct WorldTrace {
    grim::TraceResult tr;        // world/brush part (fraction, end_pos, normal, model, brush)
    EntityHandle entity;         // hit entity: a character, a brush entity (mover/breakable), or invalid (world/miss)
    u8 hit_group = kHitGeneric;  // for characters
    bool hit_character = false;
};

// ---- World input recording (demos) ------------------------------------------------------------
// Receives every input in application order. Implemented by the demo
// recorder (game/server/sv_demo.h); tests may implement it too.
class WorldInputRecorder {
public:
    virtual ~WorldInputRecorder() = default;
    virtual void on_tick_begin(u32 tick) = 0;  // first input of `tick` (or its start)
    virtual void on_cmd(u32 slot, const UserCmd& cmd) = 0;
    virtual void on_add_player(u32 slot, u8 team, bool bot, std::string_view name) = 0;
    virtual void on_remove_player(u32 slot) = 0;
    virtual void on_move_vars(const MoveVars& vars) = 0;
    virtual void on_rules(const GameRules& rules) = 0;
    virtual void on_cheats(u32 slot, u16 cheats) = 0;
    virtual void on_kill_player(u32 slot) = 0;
    virtual void on_fire_targets(std::string_view targetname) = 0;
    virtual void on_player_action(u32 slot, PlayerAction action, u16 arg) = 0;
    virtual void on_set_pose(u32 slot, u8 parts, Vec3 origin, Angles angles) = 0;
    virtual void on_tick_end(u32 tick, u64 state_hash) = 0;
};

// ---- Configuration ----------------------------------------------------------------------------
struct GameWorldConfig {
    MoveVars move_vars = move_vars_default();
    GameRules rules;
    u64 rng_seed = 0x5350454C4C534545ull;          // "SPELLSEE"
    const ItemTable* items = nullptr;              // borrowed; nullptr: the world's built-in table
    const SurfaceTable* surfaces = nullptr;        // borrowed; nullptr: brush surfaces stay 0
    const grim::GdfDocument* materials = nullptr;  // parsed materials.gdf for brush surfaces
    const BuyMenu* buy_menu = nullptr;             // borrowed; the kCsBuyMenu strings in Sunder (nullptr: none)
};

// ---- The world ----------------------------------------------------------------------------------
class GameWorld {
public:
    static constexpr f32 kUseRange = 72.0f;  // +use reach from the eye
    static constexpr f32 kTeleportDropMax = 64.0f;

    GameWorld();
    ~GameWorld();
    GameWorld(const GameWorld&) = delete;
    GameWorld& operator=(const GameWorld&) = delete;

    // -- Loading (allocates) ---------------------------------------------------------------
    // Reads maps/<name>.gbsp through the VFS.
    grim::Status load_map(std::string_view name, const GameWorldConfig& config);
    // From bytes in memory (tests, tools). `name` names the map.
    grim::Status load_map_from_memory(grim::Span<const u8> gbsp, std::string_view name, const GameWorldConfig& config);
    // Respawns every map entity from the loaded map and resets the tick to 0
    // (players are removed; the caller re-adds them). Keeps the map, the
    // collision world and the config.
    grim::Status restart(const GameWorldConfig& config);
    void unload();
    bool loaded() const { return loaded_; }

    // -- Inputs (recorded when a recorder is attached) ---------------------------------------
    void set_move_vars(const MoveVars& vars);
    const MoveVars& move_vars() const { return move_vars_; }
    void set_rules(const GameRules& rules);
    const GameRules& rules() const { return rules_; }
    // Adds a player and spawns it. `slot` -1 = lowest free slot. Returns the
    // slot or -1 (full, slot taken, not loaded).
    i32 add_player(std::string_view name, u8 team, bool bot, i32 slot = -1);
    bool remove_player(u32 slot);
    // Queues a command for the player (sanitised). Returns false when the
    // slot is empty or the queue is full (the command is dropped).
    bool set_player_cmd(u32 slot, const UserCmd& cmd);
    // kEntNoclip | kEntGod. Refused (false) unless rules().cheats.
    bool set_player_cheats(u32 slot, u16 cheats);
    // Console actions that change the simulation outside of UserCmds. They are
    // recorded (demo ops KillPlayer / FireTargets) so demos stay deterministic;
    // server code that acts on behalf of the console must use these, not
    // kill()/fire_targets() directly.
    // "kill": the player dies now (self-inflicted, ignores god). False if not alive.
    bool kill_player(u32 slot);
    // "ent_fire": uses every entity whose targetname is `targetname` (activator
    // none). Returns the number of entities used (0 for an unknown name; names
    // with non-printable characters are refused: demos cannot record them).
    u32 console_fire(std::string_view targetname);
    // A player action that is not part of a UserCmd (give, drop, buy, sell,
    // ready; recorded as demo op PlayerAction). `arg` is an item id + 1 for
    // give/buy/sell. Give (cheats only) and Drop are handled by the world, the
    // rest by the GameSystems (on_player_action). Returns false when refused
    // by the world (no such player, not alive, no cheats, unknown action).
    bool player_action(u32 slot, PlayerAction action, u16 arg);
    // "setpos" / "setang" (cheats only; recorded as demo op SetPose): moves a
    // living player to `origin` (kPoseOrigin: velocity cleared, no telefrag,
    // no drop to the floor) and/or turns its view to `angles` (kPoseAngles:
    // the forced angles the client adopts, like a spawn). `parts` is
    // DemoPoseParts. False when refused (no cheats, no such player, dead,
    // non-finite values, no parts).
    bool set_player_pose(u32 slot, u8 parts, Vec3 origin, Angles angles);

    // Simulates one 64 Hz tick (see the order above). Never allocates.
    void run_tick();

    // -- Time ------------------------------------------------------------------------------------
    // Ticks simulated so far; during run_tick, the tick being simulated.
    u32 tick() const { return tick_; }
    f64 time() const { return static_cast<f64>(tick_) * grim::kTickSeconds; }

    // -- Map data ----------------------------------------------------------------------------------
    std::string_view map_name() const { return map_name_.view(); }
    u64 map_checksum() const;  // .gbsp source checksum
    const grim::BspMap& bsp() const { return bsp_; }
    const grim::EntityList& map_entities() const { return map_entities_; }
    const grim::CollisionWorld& collision() const { return collision_; }
    // The map's navmesh (not loaded() when the map has none): bot and minion paths (docs/design/nav.md).
    const grim::NavMesh& nav() const { return nav_; }
    grim::CollisionWorld& collision() { return collision_; }
    const ItemTable& items() const { return *items_; }
    grim::Span<const u8> brush_surfaces() const { return brush_surfaces_.span(); }
    u64 rng_seed() const { return rng_seed_; }
    // Deterministic RNG stream for simulation code: rng_stream(seed, a, b).
    grim::Rng rng(u64 key_a, u64 key_b = 0) const { return grim::rng_stream(rng_seed_, key_a, key_b); }

    // -- Entities ---------------------------------------------------------------------------------
    EntityTable& entities() { return entities_; }
    const EntityTable& entities() const { return entities_; }
    EntityCore* entity(EntityHandle h) { return entities_.core(h); }
    const EntityCore* entity(EntityHandle h) const { return entities_.core(h); }
    EntityFuncs& funcs(u32 index) { return funcs_[index < kMaxEntities ? index : 0]; }
    // Runtime entity creation/destruction for systems (projectiles, fields).
    EntityHandle spawn_entity(EntityType type, const char* classname);
    // Frees the entity and its components; GameSystem::on_entity_free runs
    // first. Players are removed with remove_player().
    void free_entity(EntityHandle h);
    // Brush entity of collision model `model` (invalid for the world/unknown).
    EntityHandle entity_for_model(i32 model) const;

    // Component pools (index = entity index).
    ComponentPool<PlayerComponent, kMaxPlayers>& players() { return players_; }
    ComponentPool<MoverComponent, kMaxMovers>& movers() { return movers_; }
    ComponentPool<TriggerComponent, kMaxTriggers>& triggers() { return triggers_; }
    ComponentPool<DummyComponent, kMaxDummies>& dummies() { return dummies_; }
    ComponentPool<BreakableComponent, kMaxBreakables>& breakables() { return breakables_; }
    ComponentPool<LightComponent, kMaxLights>& lights() { return lights_; }
    ComponentPool<ProjectileComponent, kMaxProjectiles>& projectiles() { return projectiles_; }
    ComponentPool<DroppedItemComponent, kMaxDroppedItems>& dropped_items() { return dropped_; }
    const ComponentPool<DroppedItemComponent, kMaxDroppedItems>& dropped_items() const { return dropped_; }
    ComponentPool<MinionComponent, kMaxMinions>& minions() { return minions_; }
    const ComponentPool<MinionComponent, kMaxMinions>& minions() const { return minions_; }
    ComponentPool<BarrierComponent, kMaxBarriers>& barriers() { return barriers_; }
    const ComponentPool<BarrierComponent, kMaxBarriers>& barriers() const { return barriers_; }
    const ComponentPool<PlayerComponent, kMaxPlayers>& players() const { return players_; }
    const ComponentPool<MoverComponent, kMaxMovers>& movers() const { return movers_; }
    const ComponentPool<TriggerComponent, kMaxTriggers>& triggers() const { return triggers_; }
    const ComponentPool<DummyComponent, kMaxDummies>& dummies() const { return dummies_; }
    const ComponentPool<BreakableComponent, kMaxBreakables>& breakables() const { return breakables_; }
    const ComponentPool<LightComponent, kMaxLights>& lights() const { return lights_; }
    const ComponentPool<ProjectileComponent, kMaxProjectiles>& projectiles() const { return projectiles_; }

    // -- Players ----------------------------------------------------------------------------------
    static constexpr u32 player_entity_index(u32 slot) { return EntityTable::kFirstPlayerIndex + slot; }
    PlayerComponent* player(u32 slot);
    const PlayerComponent* player(u32 slot) const;
    EntityHandle player_handle(u32 slot) const;
    // Slot of a player entity, -1 if `h` is not a live player.
    i32 player_slot(EntityHandle h) const;
    u32 player_count() const { return players_.size(); }
    // Inventory helpers.
    const ItemDef* held_item(u32 slot) const;
    bool select_item(u32 slot, u8 item_select);
    f32 player_max_speed(const PlayerComponent& p) const;
    // Inventory index of the first item of `slot` (or of item `item_id` when >= 0), -1 if none.
    i32 find_inventory(u32 slot, ItemSlot item_slot) const;
    i32 find_inventory_item(u32 slot, u16 item_id) const;
    // Adds an item to a player's inventory in slot order (primary, secondary,
    // melee, utility, objective). `charges`/`reserve` < 0: a fresh item (the
    // spell system fills them). Returns the inventory index or -1 (full, not
    // alive, equipment). Does not select it.
    i32 add_inventory_item(u32 slot, u16 item_id, i32 charges = -1, i32 reserve = -1);
    // Removes inventory index `index` (charges move with the following items).
    // The held item stays held when it is another item; otherwise the player
    // holds the best remaining one.
    bool remove_inventory_item(u32 slot, u32 index);
    // Clears a player's inventory, ward, hood and mode equipment.
    void clear_inventory(u32 slot);
    // Spawns a dropped item at `origin` moving at `velocity`.
    EntityHandle spawn_dropped_item(u16 item_id, Vec3 origin, Vec3 velocity, u16 charges, u16 reserve, bool fresh,
                                    EntityHandle dropper);
    // Drops inventory index `index` of a player: thrown forward (`toss`) or
    // falling where the player stands (death). Returns the dropped entity.
    EntityHandle drop_inventory_item(u32 slot, u32 index, bool toss);
    // Respawns a player now at a spawn point of its team (modes: round start).
    void respawn_player(u32 slot) { spawn_player(slot); }
    // Takes a player out of play without a death (a spectator until the next
    // respawn): not alive, not solid, hidden, no corpse, no events.
    void despawn_player(u32 slot);
    // Moves a player to another team (modes: halftime side swap, joining).
    // Updates the entity and the player config string.
    void set_player_team(u32 slot, u8 team);
    // Writes the player config string: "name\team\bot", plus `extra` ("\k\d\...") when not empty.
    void set_player_info(u32 slot, std::string_view extra);

    // Spawn points (in map order) and selection (round-robin, skipping occupied points).
    u32 spawn_point_count() const { return static_cast<u32>(spawn_points_.size()); }
    const SpawnPoint& spawn_point(u32 i) const { return spawn_points_[i]; }
    i32 select_spawn_point(u8 team);

    // -- Damage (PROJECT_PLAN 9.6, docs/design/game.md 7) ----------------------------------------
    DamageResult apply_damage(EntityHandle target, const DamageInfo& info);
    struct RadiusDamage {
        Vec3 center;
        f32 radius = 0.0f;
        f32 damage = 0.0f;          // at the centre, linear falloff to 0 at radius
        f32 knockback = 0.0f;       // u/s at the centre (others), linear falloff
        f32 self_knockback = 0.0f;  // u/s at the centre for the attacker itself
        f32 self_damage_scale = 1.0f;
        f32 ward_penetration = 0.0f;
        EntityHandle attacker;
        EntityHandle inflictor;
        EntityHandle ignore;  // e.g. the entity hit directly
        DamageType type = DamageType::Generic;
        u16 item = 0;
        u32 flags = 0;  // extra DamageFlags (kDamageArea is always added)
        bool require_line_of_sight = true;
    };
    // Damages every damageable entity whose bounds are within `radius`
    // (distance from the centre to the nearest point of its bounds), with a
    // line-of-sight check against the world (kMaskShot). Returns the number hit.
    u32 apply_radius_damage(const RadiusDamage& rd);
    // Adds `dir * speed` to a player's velocity (fireball jumping: more than
    // sv_ground_max_vz upward lifts the player off the ground).
    void apply_knockback(EntityHandle target, Vec3 dir, f32 speed);
    // Kills a character immediately (credited to attacker).
    void kill(EntityHandle target, const DamageInfo& info);

    // -- Queries ------------------------------------------------------------------------------------
    // Ray from start to end against the world (mask), standing Arcane Barriers and the hit
    // boxes of alive characters (players, dummies, minions), ignoring `ignore`. The nearest hit wins.
    WorldTrace trace_shot(Vec3 start, Vec3 end, EntityHandle ignore, u32 mask = grim::gbsp::kMaskShot) const;
    // Box sweep against the world, Barriers and alive characters' hulls (projectiles with a radius).
    WorldTrace trace_hull(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, EntityHandle ignore,
                          u32 mask = grim::gbsp::kMaskShot) const;
    // Damageable entities whose bounds intersect the sphere, in index order.
    u32 entities_in_radius(Vec3 center, f32 radius, EntityHandle* out, u32 capacity) const;
    // Hit boxes of a character (player, dummy or minion); 0 if not a live character.
    u32 character_hitboxes(EntityHandle h, CharacterHitbox* out) const;
    // The solid boxes of the standing Barriers (world space), in entity index order; the count.
    u32 barrier_boxes(grim::Bounds* out, EntityHandle* owners, u32 capacity) const;
    // The nearest Barrier the segment (a box of half size `radius`) hits: its fraction along
    // start-end (1 = none), the entity and the surface normal.
    f32 trace_barriers(Vec3 start, Vec3 end, f32 radius, EntityHandle* hit, Vec3* normal) const;
    // The Barrier whose box, grown by `tolerance`, holds `p` (invalid when none).
    EntityHandle barrier_at(Vec3 p, f32 tolerance) const;
    // Hulls of the other characters and the Barriers for a pmove of `skip` (players, minions).
    u32 build_character_boxes(EntityHandle skip, PmoveBox* boxes, u32* owners, u32 capacity) const;
    // Zones: is the box inside a func_buyzone of `team` (or any team when kTeamNone)?
    bool in_buy_zone(const grim::Bounds& box, u8 team) const;
    // 'A', 'B' or 0.
    char nexus_site_at(const grim::Bounds& box) const;

    // -- Targets and names ------------------------------------------------------------------------
    u16 find_name(std::string_view name) const;  // NameTable id, 0 if unknown
    std::string_view name_text(u16 id) const;
    // Calls the use callback of every entity whose targetname is `name`, in index order.
    u32 fire_targets(u16 name, EntityHandle activator);
    void use_entity(EntityHandle target, EntityHandle activator);
    // Light styles 0..63 (config strings): replace the pattern of a style.
    void set_light_style(u32 style, std::string_view pattern);
    // Movers: open/close by command (round logic, tests).
    void mover_open(EntityHandle h, EntityHandle activator);
    void mover_close(EntityHandle h, EntityHandle activator);

    // -- Game modes --------------------------------------------------------------------------------
    // The Sunder match state (game/server/sv_sunder.cpp drives it; reset by restart()).
    SunderState& sunder() { return sunder_; }
    const SunderState& sunder() const { return sunder_; }

    // -- Presentation / replication -----------------------------------------------------------------
    // Events of the tick being (or last) simulated: those pushed by run_tick()
    // and those pushed by the inputs applied before it (console kill /
    // ent_fire, players joining: GameEvent::tick == that tick). run_tick()
    // drops the events of earlier ticks.
    const EventList& events() const { return events_; }
    EventList& events() { return events_; }
    // Adds an event of this tick (nullptr when the list is full).
    GameEvent* push_event(GameEventType type, EntityHandle entity);
    // Sets the entity's parity event (EntityState::event_*).
    void entity_event(EntityHandle h, GameEventType type, u8 parm);
    ConfigStrings& config_strings() { return config_strings_; }
    const ConfigStrings& config_strings() const { return config_strings_; }
    // False for free or hidden (server-only) entities.
    bool fill_entity_state(u32 index, EntityState& out) const;
    bool fill_player_state(u32 slot, PlayerState& out) const;

    // xxHash64 of the complete simulation state (tick, entities, players,
    // movers, triggers, dummies, breakables, lights, projectiles). Equal
    // hashes = identical simulations.
    u64 state_hash() const;

    // -- Recording and playback ------------------------------------------------------------------------
    void set_recorder(WorldInputRecorder* recorder) { recorder_ = recorder; }
    // Playback mode (demo re-simulation): every queued command of a player is
    // executed in the tick it was queued for and no idle command is
    // synthesised, so the world runs exactly the recorded command sequence.
    void set_playback(bool playback) { playback_ = playback; }
    bool playback() const { return playback_; }
    WorldInputRecorder* recorder() const { return recorder_; }

    // Statistics of the last run_tick (diagnostics, status command).
    struct TickStats {
        u32 cmds = 0;
        u32 pmoves = 0;
        u32 events = 0;
        u32 pushes = 0;
    };

private:
    friend struct WorldAccess;  // implementation helpers in the gw_*.cpp files

    grim::Status finish_load(const GameWorldConfig& config);
    void reset_simulation(const GameWorldConfig& config);
    void spawn_map_entities();
    void note_input();

    // Implementation (gw_*.cpp).
    void run_movers();
    void run_dummies();
    void run_players();
    void run_thinks();
    void run_dropped_items();
    void run_player_cmd(u32 slot, const UserCmd& cmd);
    void spawn_player(u32 slot);
    void touch_after_move(u32 slot);
    void player_use(u32 slot, const UserCmd& cmd);
    void handle_pmove_events(u32 slot, const PmoveEvents& ev);
    void noclip_move(PlayerComponent& p, const UserCmd& cmd);
    // A player standing on a barrier that is not walkable slides off it (kBarrierSlideSpeed).
    void slide_off_barrier(PlayerComponent& p, u32 entity);
    void sync_player_core(u32 slot);

    // Map.
    grim::BspMap bsp_;
    grim::NavMesh nav_;
    grim::EntityList map_entities_;
    grim::CollisionWorld collision_;
    grim::Array<u8> brush_surfaces_;
    grim::Array<i16> model_entity_;  // collision model -> entity index (-1 none)
    grim::FixedString<64> map_name_;
    ItemTable builtin_items_;
    const ItemTable* items_ = nullptr;
    const BuyMenu* buy_menu_ = nullptr;
    bool loaded_ = false;

    // Simulation state.
    MoveVars move_vars_ = move_vars_default();
    GameRules rules_;
    u64 rng_seed_ = 0;
    u32 tick_ = 0;
    EntityTable entities_;
    EntityFuncs funcs_[kMaxEntities];
    ComponentPool<PlayerComponent, kMaxPlayers> players_;
    ComponentPool<MoverComponent, kMaxMovers> movers_;
    ComponentPool<TriggerComponent, kMaxTriggers> triggers_;
    ComponentPool<DummyComponent, kMaxDummies> dummies_;
    ComponentPool<BreakableComponent, kMaxBreakables> breakables_;
    ComponentPool<LightComponent, kMaxLights> lights_;
    ComponentPool<ProjectileComponent, kMaxProjectiles> projectiles_;
    ComponentPool<DroppedItemComponent, kMaxDroppedItems> dropped_;
    ComponentPool<MinionComponent, kMaxMinions> minions_;
    ComponentPool<BarrierComponent, kMaxBarriers> barriers_;
    grim::FixedArray<SpawnPoint, kMaxSpawnPoints> spawn_points_;
    u32 spawn_cursor_[kTeamCount] = {};
    grim::FixedString<kMaxNameLength> names_[kMaxNames];
    u32 name_count_ = 0;
    ConfigStrings config_strings_;
    EventList events_;
    TickStats stats_;
    SunderState sunder_;

    u32 fire_depth_ = 0;  // fire_targets recursion guard
    bool playback_ = false;

    // Recording.
    WorldInputRecorder* recorder_ = nullptr;
    i64 recorder_open_tick_ = -1;

    u16 intern_name(std::string_view name);
};

// ---- Game log ---------------------------------------------------------------------------------
// A log line about the simulation, prefixed with where in the match it
// happened: "[tick 669 0:10.45] ..." (the tick being simulated and the world
// time m:ss.cc), plus " r3" in a Sunder round, so a server log shows how far
// a match got. For lines about loading and the console, use grim::log_*.
// Formats into stack buffers (no allocation); nothing when `level` is off.
void game_log(const GameWorld& w, grim::LogLevel level, const char* fmt, ...) GRIM_PRINTF_FMT(3, 4);
// The prefix alone ("[tick 669 0:10.45 r3]", without a trailing space).
void game_log_prefix(const GameWorld& w, char* out, usize capacity);

}  // namespace game
