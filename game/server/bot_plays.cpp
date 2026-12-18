// The Covenant's play for a round: site, formation, routes and tempo (see bot_plays.h).
#include "game/server/bot_plays.h"

#include "engine/core/string_util.h"

namespace game {

namespace {

constexpr u32 kPlayDraws = 8;  // draws to find a play that differs from the previous round's
// How often each formation is played when every one is allowed (by BotFormation).
constexpr f32 kFormationWeight[] = {0.30f, 0.30f, 0.20f, 0.20f};
static_assert(sizeof(kFormationWeight) / sizeof(kFormationWeight[0]) == static_cast<u32>(BotFormation::Count),
              "a weight per formation");
constexpr f32 kRushShare = 0.25f;  // of the rounds the team can stage in
constexpr f32 kLateShare = 0.25f;

const char* const kFormationNames[] = {"stack", "split", "lurk", "fake"};
const char* const kTempoNames[] = {"rush", "default", "late"};
static_assert(sizeof(kFormationNames) / sizeof(kFormationNames[0]) == static_cast<u32>(BotFormation::Count),
              "formation names");
static_assert(sizeof(kTempoNames) / sizeof(kTempoNames[0]) == static_cast<u32>(BotTempo::Count), "tempo names");

// An eco round rushes, and so does a team whose site is too close to stage short of it.
BotTempo choose_tempo(const BotSite& target, BotEconomy economy, grim::Rng* rng) {
    const f32 r = rng->next_f32();  // drawn in every case: the draws after it do not depend on the economy
    const f32 walk = target.path_from_spawn[kTeamCovenant];
    if (economy == BotEconomy::Eco || (walk > 0.0f && walk < kStageBack * 1.5f)) return BotTempo::Rush;
    if (r < kRushShare) return BotTempo::Rush;
    return r < 1.0f - kLateShare ? BotTempo::Default : BotTempo::Late;
}

// A split needs a second route to the site. A lurker or a fake is a staged play: in a rush
// nobody waits for them.
bool formation_allowed(BotFormation f, const BotSite& target, BotTempo tempo, u32 bots) {
    if (f == BotFormation::Stack) return true;
    if (bot_second_group_size(f, bots) == 0) return false;
    return f == BotFormation::Split ? target.route_count >= 2 : tempo != BotTempo::Rush;
}

BotFormation choose_formation(const BotSite& target, BotTempo tempo, u32 bots, grim::Rng* rng) {
    f32 total = 0.0f;
    for (u32 i = 0; i < static_cast<u32>(BotFormation::Count); ++i) {
        if (formation_allowed(static_cast<BotFormation>(i), target, tempo, bots)) total += kFormationWeight[i];
    }
    f32 r = rng->next_f32() * total;
    for (u32 i = 0; i < static_cast<u32>(BotFormation::Count); ++i) {
        if (!formation_allowed(static_cast<BotFormation>(i), target, tempo, bots)) continue;
        if (r < kFormationWeight[i]) return static_cast<BotFormation>(i);
        r -= kFormationWeight[i];
    }
    return BotFormation::Stack;
}

// One play: the site (the shorter walk is a little likelier), the tempo, the formation, a route
// for the main group and, with a second group, its route.
BotPlay draw_play(const BotAnnotations& ann, BotEconomy economy, u32 bots, grim::Rng* rng) {
    const f32 a = ann.site_at(0).path_from_spawn[kTeamCovenant];
    const f32 b = ann.site_at(1).path_from_spawn[kTeamCovenant];
    const f32 bias = (a > 0.0f && b > 0.0f) ? (a < b ? 0.55f : 0.45f) : 0.5f;
    const bool first = rng->next_f32() < bias;
    const BotSite& target = ann.site_at(first ? 0 : 1);
    const BotSite& other = ann.site_at(first ? 1 : 0);
    BotPlay play;
    play.site = target.letter;
    play.tempo = choose_tempo(target, economy, rng);
    play.formation = choose_formation(target, play.tempo, bots, rng);
    const u32 route = rng->next_below(target.route_count);
    play.approach[0] = BotApproach{target.letter, static_cast<u8>(route)};
    play.approach[1] = play.approach[0];
    if (play.formation == BotFormation::Split) {
        const u32 step = 1u + rng->next_below(target.route_count - 1u);  // another route to the same site
        play.approach[1].route = static_cast<u8>((route + step) % target.route_count);
    } else if (play.formation != BotFormation::Stack) {
        const u32 other_route = rng->next_below(other.route_count);
        play.approach[1] = BotApproach{other.letter, static_cast<u8>(other_route)};
    }
    return play;
}

}  // namespace

const char* bot_formation_name(BotFormation f) {
    const u32 i = static_cast<u32>(f);
    return i < static_cast<u32>(BotFormation::Count) ? kFormationNames[i] : "?";
}

const char* bot_tempo_name(BotTempo t) {
    const u32 i = static_cast<u32>(t);
    return i < static_cast<u32>(BotTempo::Count) ? kTempoNames[i] : "?";
}

u32 bot_second_group_size(BotFormation formation, u32 bots) {
    switch (formation) {
        case BotFormation::Split: return bots >= 4 ? 2 : (bots >= 2 ? 1 : 0);
        case BotFormation::Lurk: return bots >= 3 ? 1 : 0;
        case BotFormation::Fake: return bots >= 4 ? 2 : 0;
        default: return 0;
    }
}

BotPlay bot_choose_play(const BotAnnotations& ann, BotEconomy economy, u32 bots, const BotPlay* previous,
                        grim::Rng* rng) {
    BotPlay play = draw_play(ann, economy, bots, rng);
    for (u32 i = 1; i < kPlayDraws && previous && play == *previous; ++i) play = draw_play(ann, economy, bots, rng);
    return play;
}

void bot_describe_play(const BotPlay& play, char* out, usize size) {
    const BotApproach& main = play.approach[0];
    const BotApproach& second = play.approach[1];
    const char* formation = bot_formation_name(play.formation);
    const char* tempo = bot_tempo_name(play.tempo);
    switch (play.formation) {
        case BotFormation::Split:
            grim::str_format(out, size, "%s %c (routes %u and %u), %s", formation, play.site, main.route, second.route,
                             tempo);
            break;
        case BotFormation::Lurk:
        case BotFormation::Fake:
            grim::str_format(out, size, "%s %c (route %u, the second group at %c route %u), %s", formation, play.site,
                             main.route, second.site, second.route, tempo);
            break;
        default: grim::str_format(out, size, "%s %c (route %u), %s", formation, play.site, main.route, tempo); break;
    }
}

}  // namespace game
