// Types shared by the Sunder bot brain and the director (docs/design/bots.md):
// a bot's output, what a team knows, a bot's sight, a team's plan, the
// read-only context a brain thinks with.
#pragma once

#include "game/server/bot_annotations.h"
#include "game/server/bot_defs.h"
#include "game/server/game_world.h"

namespace game {

class SpellTable;

// What a utility is for the bots' rules (bot_utility.h utility_kind: from its definition).
// Frost: a field that slows and grounds (the Rime Rune); Heal: a field that heals (the Sanctuary
// Rune); Trap: a proximity fuse (the Snare Glyph); arsenal v2.
enum class UtilityKind : u8 { None = 0, Fog, Flash, Fire, Blast, Summon, Frost, Heal, Trap, Count };

// What a bot does this tick.
struct BotOutput {
    UserCmd cmd{};
    PlayerAction action = PlayerAction::None;  // a player action between ticks (buy, drop)
    u16 action_arg = 0;
    i8 blocked_by = -1;                     // a teammate it has been stuck behind for a second (asks it to step aside)
    UtilityKind claim = UtilityKind::None;  // it starts a throw of this kind at claim_at (teammates leave it)
    Vec3 claim_at;
};

// A teammate asked this bot to step aside (bots.md 5): until `until`, away from `from`.
struct BotYield {
    u32 until = 0;
    Vec3 from;
};

// What a team knows about one enemy (bots.md 3).
struct EnemyInfo {
    Vec3 pos;              // last known feet position
    u32 tick = 0;          // when it was last seen or heard (0 = never)
    bool seen = false;     // the last report was a sighting (else a sound)
    bool visible = false;  // a teammate sees it now
};

struct TeamKnowledge {
    EnemyInfo enemy[kMaxPlayers];
};

// The latest enemy one bot heard (footsteps, a cast) or was hit by (bots.md 3): where it
// seemed to be, with the hearing error. The bot turns toward it while it sees nobody.
struct BotAlert {
    Vec3 pos;             // the enemy's eye position as heard
    u32 tick = 0;         // when (0 = never)
    i8 slot = -1;         // the enemy
    f32 distance = 0.0f;  // how far away it was
};

// One bot's sight (refreshed at 10 Hz) and hearing (every tick).
struct BotSight {
    bool visible[kMaxPlayers] = {};
    u32 first_seen[kMaxPlayers] = {};  // tick the current sighting began
    BotAlert alert;
    u32 hit_tick = 0;  // when an enemy last hit the bot (0 = never)
};

enum class BotEconomy : u8 { Pistol, Eco, Force, Full };
const char* bot_economy_name(BotEconomy e);

// How the Covenant's bots are grouped on their way to the site (bots.md 4).
enum class BotFormation : u8 {
    Stack,  // everyone takes one route
    Split,  // the second group takes another route to the same site
    Lurk,   // one bot waits on a route to the other site and comes over with the execute
    Fake,   // two bots show at the other site before the execute, then come over
    Count,
};
// When the Covenant moves onto the site.
enum class BotTempo : u8 {
    Rush,     // at once, without staging
    Default,  // staged, 4-11 s after both groups can be in place
    Late,     // staged, 13-21 s after that
    Count,
};
const char* bot_formation_name(BotFormation f);
const char* bot_tempo_name(BotTempo t);

// Where a group of the Covenant goes before the execute: a route (BotSite::route) to a site.
struct BotApproach {
    char site = 'A';
    u8 route = 0;
};
inline bool operator==(BotApproach a, BotApproach b) { return a.site == b.site && a.route == b.route; }

// The Covenant's play for one round (bots.md 4): the site it plants on, how the team is
// grouped, each group's approach and the tempo.
struct BotPlay {
    char site = 'A';
    BotFormation formation = BotFormation::Stack;
    BotTempo tempo = BotTempo::Default;
    // [0]: the main group (with the carrier), a route to `site`. [1]: the second group: another
    // route to `site` (split) or a route to the other site (lurk, fake); as [0] for a stack.
    BotApproach approach[2];
};
inline bool operator==(const BotPlay& a, const BotPlay& b) {
    return a.site == b.site && a.formation == b.formation && a.tempo == b.tempo && a.approach[0] == b.approach[0] &&
           a.approach[1] == b.approach[1];
}

// A team's plan for one round (bots.md 4).
struct TeamPlan {
    u16 round = 0xFFFF;  // round number the plan was made for
    BotEconomy economy = BotEconomy::Pistol;
    // Covenant.
    BotPlay play;
    u8 group[kMaxPlayers] = {};  // the group of each Covenant bot: 0 main, 1 second
    u32 execute_tick = 0;        // staged tempos: every group moves onto play.site from this tick
    // Wardens: the site each slot holds ('A', 'B', or 'M' for the rotator) and which hold.
    char hold_site[kMaxPlayers] = {};
    u8 hold_index[kMaxPlayers] = {};
    char rotate_to = 0;      // a site the Wardens rotate to (enemies seen there), 0 = none
    i8 sealer = -1;          // after a plant: the Warden bot that Seals the Rift (the others cover it), -1 = none
    bool retake_go = false;  // after a plant: the Wardens have gathered (or waited long enough): they go in together
    // Throws teammates have started, per UtilityKind: where, and until when the claim holds.
    Vec3 claim_at[static_cast<u32>(UtilityKind::Count)];
    u32 claim_until[static_cast<u32>(UtilityKind::Count)] = {};
};

// Per-bot statistics for tests and the headless matches.
struct BotRunStats {
    u32 max_stuck_ticks = 0;  // longest time wanting to move without moving
    u32 stuck_reports = 0;    // times it was stuck for 10 s
    u32 casts = 0;
    u32 buys = 0;
    u32 plants_started = 0;
    u32 seals_started = 0;
    u32 barriers = 0;   // Arcane Barriers raised (M8)
    u32 hex_marks = 0;  // Hex Marks thrown (M8)
};

// Read-only view a brain thinks with.
struct BotContext {
    const GameWorld& world;
    const BotAnnotations& ann;
    const BotDefs& defs;
    const SpellTable* spells;  // nullptr: no spell system
    const TeamPlan& plan;
    const TeamKnowledge& know;
    const BotSight& sight;
    const BotYield& yield;
};

}  // namespace game
