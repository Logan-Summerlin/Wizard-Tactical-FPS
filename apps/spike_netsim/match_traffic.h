// Counts what a server sends in a match of Sunder between ten bots, without a network: the snapshots that each player
// would get are made by the server's own code and their bytes added up. A seed is fixed, so the sum is the same on every
// run, unlike a measurement with clients.
#pragma once

#include <string_view>

#include "engine/core/types.h"

struct MatchTrafficOptions {
    std::string_view map;
    grim::f64 seconds = 0.0;  // of the match
    grim::f32 lag_ms = 0.0f;  // one way
    grim::f32 loss_pct = 0.0f;
    grim::f64 expect_kbs = 0.0;  // kB/s per player; 0 = anything
};

// Prints the traffic. False when the match cannot run, or when there is more than 5% more traffic than expected.
bool match_traffic_run(const MatchTrafficOptions& o);
