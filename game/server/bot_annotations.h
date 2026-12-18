// Bot annotations: what the Sunder bots know about a map's layout
// (docs/design/bots.md 2): the two sites (Nexus volumes) with their plant
// spots and holds per side, choke points, sniper spots and retake paths,
// the Covenant's routes to each site, the spawn centres per team. Built once
// per map load from the compiled map: `info_nav_hint` points where the mapper
// placed them, the rest derived from the Nexus volumes and the navmesh. Every point lies on
// the navmesh (snapped; points off it are dropped).
//
//   BotAnnotations a;
//   a.build(world);                          // after the map loaded
//   const BotSite* site = a.site('A');
//   Vec3 spot = site->plant[0];
//
// Game code (game/server): engine/nav knows no sites. Fixed-size, no
// allocation after build.
#pragma once

#include "engine/core/math.h"
#include "game/server/game_world.h"

namespace game {

// info_nav_hint `hint` values (content/defs/entities.gdf).
enum class NavHintKind : u8 { Cover = 0, Sniper, Choke, PlantSpot, RetakePath, JumpLink, CrouchJumpLink, Avoid };

inline constexpr u32 kMaxSitePoints = 8;
inline constexpr f32 kStageBack = 900.0f;  // walking distance from a site to the Covenant's staging point
inline constexpr f32 kEntryBack = 480.0f;  // walking distance from a site to where the Wardens come onto it
inline constexpr u32 kMaxMapPoints = 32;
inline constexpr u32 kMaxSiteRoutes = 4;

struct BotPoint {
    Vec3 pos;             // on the navmesh (feet height)
    u8 team = kTeamNone;  // kTeamNone: both
    f32 radius = 64.0f;
};

// One way the Covenant walks from its spawn to a site (bot_routes.h).
struct BotRoute {
    Vec3 via;    // a point of this route's own lane: a bot on the route walks to it first, then on to the site
    Vec3 stage;  // where a group on the route waits before an execute: on the route, kStageBack short of the site
    bool stage_past_via = false;  // `stage` lies between `via` and the site
    f32 length = 0.0f;            // walking distance from the Covenant spawn centre to the site centre
    f32 stage_seconds = 0.0f;     // from the spawn centre to `stage` at a run, waiting at timed gates
};

struct BotSite {
    char letter = 0;  // 'A' / 'B'
    grim::Bounds box;
    Vec3 center;  // the Nexus centre on the mesh
    BotPoint plant[kMaxSitePoints];
    u32 plant_count = 0;
    BotPoint hold[kMaxSitePoints];  // Warden holds (hints with team wardens or both, then derived)
    u32 hold_count = 0;
    BotPoint retake[kMaxSitePoints];  // where Wardens gather to retake
    u32 retake_count = 0;
    BotPoint guard[kMaxSitePoints];  // Covenant post-plant positions (cover hints with team covenant)
    u32 guard_count = 0;
    BotRoute route[kMaxSiteRoutes];        // the Covenant's ways to the site; route[0] is the shortest
    u32 route_count = 0;                   // at least 1 once built
    Vec3 warden_entry;                     // where Wardens come onto the site: on their path, kEntryBack short of it
    f32 path_from_spawn[kTeamCount] = {};  // walking distance from each team's spawn centre (-1: none)
};

class BotAnnotations {
public:
    // Reads the map of `world` (needs world.nav()). Clears everything first.
    void build(const GameWorld& world);
    void clear() { *this = BotAnnotations{}; }

    bool ready() const { return site_count_ == 2; }  // two sites on the mesh
    u32 site_count() const { return site_count_; }
    const BotSite& site_at(u32 i) const { return sites_[i < site_count_ ? i : 0]; }
    const BotSite* site(char letter) const;
    // The site nearest to `p` by straight distance.
    const BotSite& nearest_site(Vec3 p) const;
    // The middle of the map between the two sites (on the mesh).
    Vec3 mid() const { return mid_; }
    Vec3 spawn_center(u8 team) const { return spawn_[team < kTeamCount ? team : 0]; }

    u32 choke_count() const { return choke_count_; }
    const BotPoint& choke(u32 i) const { return chokes_[i]; }
    u32 sniper_count() const { return sniper_count_; }
    const BotPoint& sniper(u32 i) const { return snipers_[i]; }
    u32 hint_count() const { return hints_; }       // info_nav_hint points read
    u32 dropped_count() const { return dropped_; }  // hints off the mesh

private:
    void read_sites(const GameWorld& w);
    void read_spawns(const GameWorld& w);
    void read_hints(const GameWorld& w);
    void derive(const GameWorld& w);
    void add_hint(BotSite& site, NavHintKind kind, const BotPoint& p);

    BotSite sites_[2];
    u32 site_count_ = 0;
    Vec3 spawn_[kTeamCount];
    Vec3 mid_;
    BotPoint chokes_[kMaxMapPoints];
    u32 choke_count_ = 0;
    BotPoint snipers_[kMaxMapPoints];
    u32 sniper_count_ = 0;
    u32 hints_ = 0;
    u32 dropped_ = 0;
};

// Feet position of a player (hull bottom) and its eye.
Vec3 bot_feet(const PlayerComponent& p);
Vec3 bot_eye(const PlayerComponent& p);

}  // namespace game
