// The Covenant's play for a round (docs/design/bots.md 4): which site, how
// the bots are grouped (BotFormation), the route each group takes
// (BotSite::route) and the tempo. Drawn at random from what the map's routes,
// the team's economy and the number of bots allow, so rounds differ:
//
//   grim::Rng rng = ...;                                  // the team's stream for this round
//   BotPlay play = bot_choose_play(ann, economy, bots, &last_play, &rng);
//   u32 second = bot_second_group_size(play.formation, bots);   // bots that leave the main group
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
