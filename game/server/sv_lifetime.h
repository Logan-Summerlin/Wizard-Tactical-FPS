// What a server does over days instead of ticks: the map rotation, the recordings of its last matches, and sleeping
// while nobody is connected.
#pragma once

#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "game/server/game_world.h"

namespace game {

// How many automatic recordings are kept (0: none are made).
extern grim::Cvar sv_autorecord;

// A recording longer than this is ended: the sandbox has no match end.
inline constexpr u32 kAutoRecordTicks = 2u * 60u * 60u * static_cast<u32>(grim::kTickRate);

// The name of a new automatic recording of `map`, "auto_20261229-201530_ashford_keep": sorted by name is sorted by age.
grim::FixedString<96> sv_auto_record_name(std::string_view map);
// Deletes the oldest automatic recordings until fewer than `keep` are left. Other demos are never touched.
void sv_prune_auto_records(u32 keep);

// When a match is over and its result was shown, queues the next map of sv_mapcycle, or a restart when the match is being
// recorded (`auto_recording`) so that every match has its own demo.
class MapRotation {
public:
    void after_tick(const GameWorld& world, bool auto_recording);  // once per tick of the host

private:
    MatchPhase last_phase_ = MatchPhase::Warmup;
};

// Whether a dedicated server may skip its ticks: sv_hibernate seconds have passed without a client. `now` in seconds.
class ServerSleep {
public:
    bool asleep(u32 clients, f64 now);

private:
    f64 last_client_ = -1.0;
    bool asleep_ = false;
};

}  // namespace game
