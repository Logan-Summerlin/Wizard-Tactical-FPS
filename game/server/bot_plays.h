// The Covenant's play for a round: which site, how the bots are grouped (BotFormation), the route each group takes
// (BotSite::route) and the tempo.
#pragma once

#include "engine/core/rng.h"
#include "game/server/bot_context.h"

namespace game {

// Bots in the second group of `formation` in a team of `bots` Covenant bots (a stack has none);
// 0 for another formation: the team is too small for it.
u32 bot_second_group_size(BotFormation formation, u32 bots);

// A play for a team of `bots` Covenant bots on the map of `ann` (which must be ready()).
// `previous`: the play of the round before, which is not drawn again (nullptr: none).
BotPlay bot_choose_play(const BotAnnotations& ann, BotEconomy economy, u32 bots, const BotPlay* previous,
                        grim::Rng* rng);

// One line for the log: "split A (routes 0 and 2), default".
void bot_describe_play(const BotPlay& play, char* out, usize size);

}  // namespace game
