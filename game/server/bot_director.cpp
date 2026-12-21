// BotDirector: team plans, perception and the brains of the Sunder bots
// (see bot_director.h, docs/design/bots.md 3-4).
#include "game/server/bot_director.h"

#include <utility>

#include "engine/core/log.h"
#include "game/server/bot_plays.h"
#include "game/server/sv_spell.h"
#include "game/shared/effect_events.h"
#include "game/shared/spell_defs.h"
#include "game/shared/status.h"

namespace game {

namespace {

constexpr f32 kViewRange = 4000.0f;
constexpr f32 kHalfFovCos = 0.5f;         // 120 degree field of view
constexpr u32 kSightTicks = 6;            // ~10 Hz per bot
constexpr u32 kClaimFlightTicks = 192;    // a claimed throw's flight and bloom (3 s)
constexpr u32 kYieldTicks = 64;           // a bot asked to step aside does so for a second
constexpr f32 kFootstepRange = 1100.0f;   // PROJECT_PLAN 12.2
constexpr f32 kCastHearRange = 2000.0f;   // a cast whose item gives no audible distance
constexpr f32 kHearError = 0.15f;         // a heard position is off by up to this share of the distance
constexpr f32 kRotateRadius = 1000.0f;    // enemies this close to a site make Wardens rotate
constexpr u32 kRotateMemory = 64 * 4;     // ... when seen within 4 s (times the map's rotation scale)
constexpr f32 kMvpRotateSeconds = 12.5f;  // the MVP map's site-to-site run: the rotation scale is 1 up to it
constexpr f32 kMaxRotateScale = 1.8f;
constexpr f32 kEarlyScale = 1.2f;           // from this scale one enemy seen near a site makes them rotate
constexpr f32 kChokeContact = 160.0f;       // an enemy seen this close to a choke hint is contact there
constexpr u32 kStackLead = 3;               // the Covenant this many more rounds won on one site: three Wardens hold it
constexpr f32 kRetakeReach = 300.0f;        // a Warden this much further out than its gather point is gathered
constexpr f32 kRetakeWaitBase = 6.0f;       // the Wardens wait for each other this long after a plant ...
constexpr f32 kRetakeWaitPerRotate = 0.5f;  // ... plus this share of the map's rotation time
constexpr f32 kRegroupSeconds = 4.0f;       // the Covenant executes this long after it can have staged at the earliest
constexpr f32 kExecuteFrom = 12.0f;         // a staged execute starts this long into the round ...
constexpr f32 kExecuteTo = 26.0f;           // ... at the latest
constexpr f32 kLateFrom = 0.26f;            // a late one, as a share of the round time (30-42 s of 115 s)
constexpr f32 kLateTo = 0.37f;

Vec3 view_dir(const PlayerComponent& p) {
    const Angles a = usercmd_angles(p.last_cmd);
    const f32 yaw = a.yaw * grim::kPi / 180.0f;
    const f32 pitch = a.pitch * grim::kPi / 180.0f;
    const f32 c = grim::det_cos(pitch);
    return Vec3(grim::det_cos(yaw) * c, grim::det_sin(yaw) * c, -grim::det_sin(pitch));
}

// Whether `q` is Marked by a player of `team` (Hex Mark, archetypes.md 3).
bool marked_for(const GameWorld& w, const PlayerComponent& q, u8 team) {
    if (!status_active(q.status_end_tick, kStatusMarked, w.tick())) return false;
    const EntityCore* by = w.entity(q.marked_by);
    return by && by->team == team;
}

u32 team_gold(const GameWorld& w, u8 team, u32* members) {
    u32 sum = 0;
    *members = 0;
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        const PlayerComponent* p = w.player(s);
        if (!p || p->team != team) continue;
        sum += p->gold;
        ++*members;
    }
    return sum;
}

// The first round of a half or of an overtime half: everyone starts from the same gold.
bool first_round_of_half(const GameWorld& w) {
    const SunderState& s = w.sunder();
    const u32 half = w.rules().sunder.max_rounds / 2u;
    if (s.overtime_index == 0) return s.round_number == 1 || s.round_number == half + 1;
    const u32 ot = w.rules().sunder.overtime_max_rounds;
    const u32 into = s.round_number - w.rules().sunder.max_rounds - (s.overtime_index - 1u) * ot;
    return into == 1 || into == ot / 2 + 1;
}

// A team's stream for this round's plan (the keys are mixed so rounds differ).
grim::Rng round_rng(const GameWorld& w, u8 team) {
    grim::SplitMix64 mix(w.rng_seed() ^ (0xB07Cull << 32) ^ (static_cast<u64>(w.sunder().round_number) << 8) ^ team);
    // One draw per statement: the order of a call's arguments differs between compilers.
    const u64 state = mix.next();
    const u64 stream = mix.next();
    return grim::Rng(state, stream);
}

// The site of a planted Rift or of a plant under way (sunder-rules.md 4: the defenders see both).
const BotSite* planting_site(const GameWorld& w, const BotAnnotations& ann) {
    const SunderState& s = w.sunder();
    if (s.planter == 0) return nullptr;
    const PlayerComponent* q = w.player(s.planter - 1u);
    return q ? &ann.nearest_site(q->pm.origin) : nullptr;
}

}  // namespace

f32 bot_rotation_scale(f32 rotate_seconds) {
    return grim::clamp(rotate_seconds / kMvpRotateSeconds, 1.0f, kMaxRotateScale);
}

u32 bot_rotation_need(f32 scale, bool seen) { return seen && scale >= kEarlyScale ? 1u : 2u; }

const char* bot_economy_name(BotEconomy e) {
    switch (e) {
        case BotEconomy::Pistol: return "pistol";
        case BotEconomy::Eco: return "eco";
        case BotEconomy::Force: return "force";
        case BotEconomy::Full: return "full";
    }
    return "?";
}

BotEconomy bot_team_economy(const GameWorld& w, u8 team) {
    if (first_round_of_half(w) && w.sunder().overtime_index == 0) return BotEconomy::Pistol;
    u32 members = 0;
    const u32 gold = team_gold(w, team, &members);
    const u32 avg = members ? gold / members : 0;
    if (avg >= 3700) return BotEconomy::Full;
    // A team that keeps losing, or would lose the match, forces.
    const SunderState& s = w.sunder();
    const u32 win_at = w.rules().sunder.max_rounds / 2u + 1u;
    const bool match_point = s.score[team_opponent(team)] + 1u >= win_at && s.overtime_index == 0;
    if (avg >= 2000 && (s.loss_level[team] >= 3 || match_point)) return BotEconomy::Force;
    return BotEconomy::Eco;
}

bool bot_can_see(const GameWorld& w, const PlayerComponent& viewer, u32 target_slot) {
    const PlayerComponent* q = w.player(target_slot);
    if (!q || !q->alive || !viewer.alive) return false;
    if (status_active(viewer.status_end_tick, kStatusBlind, w.tick())) return false;
    const Vec3 eye = bot_eye(viewer);
    const Vec3 to = q->pm.origin - eye;
    const f32 dist = grim::length(to);
    if (dist > kViewRange || dist < 1.0f) return dist < 1.0f;
    if (grim::dot(view_dir(viewer), to * (1.0f / dist)) < kHalfFovCos) return false;
    const EntityHandle me = w.player_handle(viewer.slot);
    const EntityHandle them = w.player_handle(target_slot);
    const Vec3 points[3] = {bot_eye(*q), q->pm.origin + Vec3(0.0f, 0.0f, 8.0f), bot_feet(*q) + Vec3(0.0f, 0.0f, 12.0f)};
    for (const Vec3& pt : points) {
        const WorldTrace tr = w.trace_shot(eye, pt, me);
        if ((tr.entity == them || (!tr.tr.hit() && !tr.hit_character)) && !sv_vision_blocked(w, eye, pt)) return true;
    }
    return false;
}

void BotDirector::on_map_loaded(const GameWorld& world, const BotDefs& defs) {
    defs_ = &defs;
    ann_.build(world);
    rotate_seconds_ = 0.0f;
    if (ann_.ready()) {
        const f32 len = world.nav().path_length(ann_.site_at(0).center, ann_.site_at(1).center);
        rotate_seconds_ = len > 0.0f ? len / 250.0f : 0.0f;
    }
    for (TeamPlan& p : plans_) p = TeamPlan{};
    for (TeamKnowledge& k : know_) k = TeamKnowledge{};
    for (BotSight& s : sight_) s = BotSight{};
    for (BotYield& y : yield_) y = BotYield{};
    planned_round_ = 0xFFFF;
    have_last_play_ = false;
    site_lost_[0] = site_lost_[1] = 0;
    recorded_round_ = 0xFFFF;
    still_reported_round_ = 0xFFFF;
    reported_round_end_ = 0xFFFF;
    last_motion_tick_ = world.tick();
    for (bool& g : gold_reported_) g = false;
    if (world.nav().loaded()) {
        grim::log_info("bots: %u site(s), %u hint(s), %u choke(s) on %u navmesh polygons, %.1f s between the sites%s",
                       ann_.site_count(), ann_.hint_count(), ann_.choke_count(), world.nav().poly_count(),
                       static_cast<double>(rotate_seconds_),
                       ann_.ready() ? "" : " -- not playable by bots (needs two Nexus sites)");
    }
}

void BotDirector::add_bot(u32 slot, BotDifficulty difficulty, u64 seed) {
    if (slot >= kMaxPlayers) return;
    active_[slot] = true;
    bots_[slot].reset(seed, difficulty);
    sight_[slot] = BotSight{};
}

void BotDirector::remove_bot(u32 slot) {
    if (slot < kMaxPlayers) active_[slot] = false;
}

// ---- Plans ------------------------------------------------------------------------------------

void BotDirector::make_plans(const GameWorld& w) {
    const SunderState& s = w.sunder();
    if (s.phase != MatchPhase::FreezeTime || s.round_number == planned_round_) return;
    planned_round_ = s.round_number;
    for (u8 team : {static_cast<u8>(kTeamCovenant), static_cast<u8>(kTeamWardens)}) {
        TeamPlan& p = plans_[team];
        p = TeamPlan{};
        p.round = s.round_number;
        p.economy = bot_team_economy(w, team);
        if (team == kTeamCovenant) {
            plan_covenant(w, p);
        } else {
            plan_wardens(w, p);
        }
        know_[team] = TeamKnowledge{};
    }
    const TeamPlan& c = plans_[kTeamCovenant];
    char play[96];
    bot_describe_play(c.play, play, sizeof(play));
    grim::log_info("bots: round %u: covenant %s, %s; wardens %s", s.round_number, bot_economy_name(c.economy), play,
                   bot_economy_name(plans_[kTeamWardens].economy));
}

// Covenant: the round's play (bot_plays.h: site, formation, routes, tempo), who is in the second
// group, and when a staged play executes.
void BotDirector::plan_covenant(const GameWorld& w, TeamPlan& p) {
    if (!ann_.ready()) return;
    grim::Rng rng = round_rng(w, kTeamCovenant);
    u32 bots = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* pl = w.player(slot);
        if (pl && pl->team == kTeamCovenant && active_[slot]) ++bots;
    }
    p.play = bot_choose_play(ann_, p.economy, bots, have_last_play_ ? &last_play_ : nullptr, &rng);
    last_play_ = p.play;
    have_last_play_ = true;
    assign_groups(w, p, &rng);
    // Not before every group can have reached its staging point (a timed gate on the way holds it).
    const f32 r = rng.next_f32();
    const f32 round = w.rules().sunder.round_time;
    const f32 after = p.play.tempo == BotTempo::Late ? round * grim::lerp(kLateFrom, kLateTo, r)
                                                     : grim::lerp(kExecuteFrom, kExecuteTo, r);
    f32 staged = 0.0f;
    for (const BotApproach& approach : p.play.approach) {
        const BotSite* site = ann_.site(approach.site);
        if (site) staged = grim::max(staged, site->route[approach.route].stage_seconds);
    }
    const u32 live_start = w.sunder().phase_end_tick;  // the freeze time ends here
    p.execute_tick = live_start + seconds_to_ticks(grim::max(after, staged + kRegroupSeconds));
}

// The second group of the play: bots drawn at random, never the seed's carrier (it plants with the
// main group).
void BotDirector::assign_groups(const GameWorld& w, TeamPlan& p, grim::Rng* rng) const {
    u8 pool[kMaxPlayers];
    u32 n = 0;
    u32 bots = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* pl = w.player(slot);
        if (!pl || pl->team != kTeamCovenant || !active_[slot]) continue;
        ++bots;
        if (!bot_carries_seed(w, *pl)) pool[n++] = static_cast<u8>(slot);
    }
    const u32 second = grim::min(bot_second_group_size(p.play.formation, bots), n);
    for (u32 i = 0; i < second; ++i) {
        const u32 pick = i + rng->next_below(n - i);
        std::swap(pool[i], pool[pick]);
        p.group[pool[i]] = 1;
    }
}

char bot_stack_site(u32 lost_a, u32 lost_b) {
    if (lost_a >= lost_b + kStackLead) return 'A';
    if (lost_b >= lost_a + kStackLead) return 'B';
    return 0;
}

// The rounds the Covenant won on each site this match (the Wardens' answer: bot_stack_site).
void BotDirector::record_round(const GameWorld& w) {
    const SunderState& s = w.sunder();
    if (s.round_number <= 1 && recorded_round_ != s.round_number) site_lost_[0] = site_lost_[1] = 0;  // a new match
    if (s.phase != MatchPhase::RoundEnd || recorded_round_ == s.round_number || s.winner == kTeamNone) return;
    recorded_round_ = s.round_number;
    if (s.winner == kTeamCovenant && (s.rift_site == 'A' || s.rift_site == 'B'))
        ++site_lost_[s.rift_site == 'A' ? 0 : 1];
}

// Wardens 2-1-2: two per site and a rotator in the middle (a human counts as
// a holder of the site they stand nearest to; bots fill the rest). A site the Covenant keeps
// winning on gets the rotator as a third holder (headless matches: a site with two entrances and
// a long retake lost three rounds in four to the 2-1-2).
void BotDirector::plan_wardens(const GameWorld& w, TeamPlan& p) {
    grim::Rng rng = round_rng(w, kTeamWardens);
    const char first = rng.next_bool() ? 'A' : 'B';
    const char second = first == 'A' ? 'B' : 'A';
    const char stack = bot_stack_site(site_lost_[0], site_lost_[1]);
    if (stack != 0) {
        grim::log_info("bots: wardens stack %c (the Covenant won %u rounds on A, %u on B)", stack, site_lost_[0],
                       site_lost_[1]);
    }
    const char order[5] = {first, second, stack != 0 ? stack : 'M', first, second};
    // Humans take the place in the order of the site they stand nearest to.
    bool taken[5] = {};
    for (u32 slot = 0; slot < kMaxPlayers && ann_.ready(); ++slot) {
        const PlayerComponent* pl = w.player(slot);
        if (!pl || pl->team != kTeamWardens || active_[slot] || !pl->alive) continue;
        const char near = ann_.nearest_site(pl->pm.origin).letter;
        for (u32 i = 0; i < 5; ++i) {
            if (taken[i] || order[i] != near) continue;
            taken[i] = true;
            break;
        }
    }
    u32 n = 0;
    u8 per_site[2] = {};
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* pl = w.player(slot);
        if (!pl || pl->team != kTeamWardens || !active_[slot]) continue;
        while (n < 5 && taken[n]) ++n;
        const char site = order[n++ % 5];
        p.hold_site[slot] = site;
        if (site != 'M') p.hold_index[slot] = per_site[site == 'A' ? 0 : 1]++;
    }
}

// ---- Perception ----------------------------------------------------------------------------------

void BotDirector::update_sight(const GameWorld& w, u32 slot) {
    const PlayerComponent* me = w.player(slot);
    BotSight& sight = sight_[slot];
    if (!me || !me->alive) {
        sight = BotSight{};
        return;
    }
    TeamKnowledge& know = know_[me->team < kTeamCount ? me->team : 0];
    for (u32 o = 0; o < kMaxPlayers; ++o) {
        const PlayerComponent* q = w.player(o);
        const bool enemy = q && q->alive && q->team != me->team && q->team != kTeamNone;
        const bool seen = enemy && bot_can_see(w, *me, o);
        if (seen && !sight.visible[o]) sight.first_seen[o] = w.tick();
        sight.visible[o] = seen;
        if (seen) {
            EnemyInfo& e = know.enemy[o];
            e.pos = bot_feet(*q);
            e.tick = w.tick();
            e.seen = true;
        } else if (enemy && marked_for(w, *q, me->team)) {
            // The team sees a Marked enemy through walls (Hex Mark, archetypes.md 3): a report, not a sighting.
            EnemyInfo& e = know.enemy[o];
            e.pos = bot_feet(*q);
            e.tick = w.tick();
            e.seen = false;
        }
    }
}

namespace {

// How far a sound event of a player carries for the bots (bots.md 3), 0 when the event makes
// no sound they react to. A cast carries as far as its item's cast sound says (`audible`:
// the near-silent Hand Crossbow 400 u, a Stormcaller 2,600 u); signatures and items without
// one, kCastHearRange.
f32 heard_range(const GameEvent& ev, const SpellWorld* sw) {
    if (ev.type == GameEventType::Footstep) return ev.iparam != 0 ? kFootstepRange : 0.0f;
    if (ev.type != GameEventType::Spell) return 0.0f;
    const u8 kind = ev.flags & kSpellEvKindMask;
    if (kind == kSpellEvSignature) return ev.iparam == kSignatureEvCast ? kCastHearRange : 0.0f;
    if (kind != kSpellEvCast && kind != kSpellEvMelee) return 0.0f;
    const ItemSpellDef* def = (sw && ev.id2 != 0) ? sw->spells.item(ev.id2 - 1u) : nullptr;
    const f32 audible = def ? def->cast[(ev.flags & kSpellEvAltFlag) != 0 ? 1 : 0].cast_sound.audible : 0.0f;
    return audible > 0.0f ? audible : kCastHearRange;
}

}  // namespace

// Footsteps and casts the bots hear, and the enemies that hit them: a position with an error
// that grows with the distance (bots.md 3). Each bot that hears one turns toward it (its alert);
// its team knows of the enemy at once (voice).
void BotDirector::hear(const GameWorld& w) {
    const SpellWorld* sw = sv_spell_world(w);
    for (const GameEvent& ev : w.events()) {
        if (ev.type == GameEventType::DamageTaken) {
            hit_by(w, ev);
            continue;
        }
        const f32 range = heard_range(ev, sw);
        if (range <= 0.0f) continue;
        const i32 src = w.player_slot(ev.entity);
        const PlayerComponent* q = src >= 0 ? w.player(static_cast<u32>(src)) : nullptr;
        if (!q || !q->alive) continue;
        for (u32 s = 0; s < kMaxPlayers; ++s) {
            const PlayerComponent* me = w.player(s);
            if (!active_[s] || !me || !me->alive || me->team == q->team || q->team == kTeamNone) continue;
            const f32 d = grim::length(q->pm.origin - me->pm.origin);
            if (d <= range) report_sound(w, s, static_cast<u32>(src), d);
        }
    }
}

// A bot hit by an enemy knows where the hit came from (the damage indicator a player sees).
void BotDirector::hit_by(const GameWorld& w, const GameEvent& ev) {
    const i32 victim = w.player_slot(ev.entity);
    const i32 attacker = w.player_slot(ev.other);
    if (victim < 0 || attacker < 0 || !active_[victim]) return;
    const PlayerComponent* me = w.player(static_cast<u32>(victim));
    const PlayerComponent* q = w.player(static_cast<u32>(attacker));
    if (!me || !q || !me->alive || !q->alive || me->team == q->team) return;
    sight_[victim].hit_tick = w.tick();
    report_sound(w, static_cast<u32>(victim), static_cast<u32>(attacker), grim::length(q->pm.origin - me->pm.origin));
}

// Bot `slot` heard enemy `src` at distance `d`: its alert and its team's knowledge.
void BotDirector::report_sound(const GameWorld& w, u32 slot, u32 src, f32 d) {
    const PlayerComponent* me = w.player(slot);
    const PlayerComponent* q = w.player(src);
    grim::Rng rng = grim::rng_stream(w.rng_seed(), w.tick(), static_cast<u64>(src) * 32u + slot);
    const f32 err = d * kHearError;
    const f32 ex = rng.range_f32(-err, err);  // one draw per statement (argument order)
    const f32 ey = rng.range_f32(-err, err);
    const Vec3 off(ex, ey, 0.0f);
    BotAlert& a = sight_[slot].alert;
    // A nearer sound wins over one heard in the same tick (a cast and a step of different enemies).
    if (a.tick != w.tick() || d < a.distance) {
        a.pos = bot_eye(*q) + off;
        a.tick = w.tick();
        a.slot = static_cast<i8>(src);
        a.distance = d;
    }
    EnemyInfo& e = know_[me->team].enemy[src];
    if (e.tick == w.tick()) return;  // seen, or heard by a teammate, this tick
    e.pos = bot_feet(*q) + off;
    e.tick = w.tick();
    e.seen = false;
}

// Wardens rotate on information (bots.md 4): to a site where the team knows of enemies (two, or on
// a large map one seen), where the seed's carrier was seen, where an enemy was seen at a choke on
// its way, or where a plant has started. On a map whose sites lie further apart than the MVP
// map's (bot_rotation_scale) the radius and the memory grow and one sighting is enough, so the
// reinforcements leave in time; on the MVP map the old rule (two enemies within 1,000 u) stands.
void BotDirector::update_rotation(const GameWorld& w) {
    TeamPlan& p = plans_[kTeamWardens];
    if (!ann_.ready() || w.sunder().phase != MatchPhase::Live) return;
    const TeamKnowledge& k = know_[kTeamWardens];
    const f32 scale = bot_rotation_scale(rotate_seconds_);
    const f32 radius = kRotateRadius * scale;
    const u32 memory = static_cast<u32>(static_cast<f32>(kRotateMemory) * scale);
    const i32 carrier = [&]() {
        for (u32 o = 0; o < kMaxPlayers; ++o) {
            const PlayerComponent* q = w.player(o);
            if (q && q->alive && bot_carries_seed(w, *q)) return static_cast<i32>(o);
        }
        return -1;
    }();
    const BotSite* best = planting_site(w, ann_);
    const char* why = best ? "a plant has started" : "";
    u32 best_count = 0;
    for (u32 i = 0; i < ann_.site_count() && !best; ++i) {
        const BotSite& site = ann_.site_at(i);
        u32 near = 0;
        u32 seen = 0;
        bool carrier_seen = false;
        bool choke_contact = false;
        for (u32 o = 0; o < kMaxPlayers; ++o) {
            const PlayerComponent* q = w.player(o);
            const EnemyInfo& e = k.enemy[o];
            if (!q || !q->alive || q->team != kTeamCovenant || e.tick == 0 || w.tick() - e.tick > memory) continue;
            // Each enemy counts for its nearest site only: one between the sites must not flip the rotation.
            if (&ann_.nearest_site(e.pos) != &site) continue;
            const f32 d = grim::length2d(e.pos - site.center);
            if (d < radius) {
                ++near;
                seen += e.seen ? 1u : 0u;
                carrier_seen = carrier_seen || (e.seen && static_cast<i32>(o) == carrier);
            }
            for (u32 c = 0; c < ann_.choke_count() && e.seen && scale >= kEarlyScale; ++c) {
                const BotPoint& choke = ann_.choke(c);
                choke_contact = choke_contact || (grim::length(choke.pos - e.pos) < kChokeContact &&
                                                  &ann_.nearest_site(choke.pos) == &site);
            }
        }
        const bool by_count = near >= bot_rotation_need(scale, false) || seen >= bot_rotation_need(scale, true);
        if (!by_count && !carrier_seen && !choke_contact) continue;
        if (near + (carrier_seen ? 4u : 0u) + (choke_contact ? 2u : 0u) <= best_count) continue;
        best_count = near + (carrier_seen ? 4u : 0u) + (choke_contact ? 2u : 0u);
        best = &site;
        why = carrier_seen ? "the seed carrier seen" : (choke_contact ? "contact at a choke" : "enemies there");
    }
    if (best && p.rotate_to != best->letter) {
        p.rotate_to = best->letter;
        grim::log_info("bots: wardens rotate to %c (%s)", best->letter, why);
    }
}

// Wardens after a plant: one bot Seals, the one closest to the Rift. It keeps the job while it lives
// (no flip-flopping as bots move); when it dies, the closest of the others takes over (bots.md 5).
// Only bots are chosen: a human Warden Seals on their own, and the bots cover them while they do.
void BotDirector::update_sealer(const GameWorld& w) {
    TeamPlan& p = plans_[kTeamWardens];
    const SunderState& s = w.sunder();
    const EntityCore* rift = s.phase == MatchPhase::RiftPlanted ? w.entity(s.seed) : nullptr;
    if (!rift) {
        p.sealer = -1;
        return;
    }
    const PlayerComponent* current = p.sealer >= 0 ? w.player(static_cast<u32>(p.sealer)) : nullptr;
    if (current && current->alive && current->team == kTeamWardens && active_[p.sealer]) return;
    p.sealer = -1;
    f32 best = 0.0f;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* q = w.player(slot);
        if (!active_[slot] || !q || !q->alive || q->team != kTeamWardens) continue;
        const f32 d = grim::length(rift->origin - q->pm.origin);
        if (p.sealer >= 0 && d >= best) continue;
        p.sealer = static_cast<i8>(slot);
        best = d;
    }
}

// After a plant (bots.md 5): the Wardens gather at their retake points and go in together once
// every living Warden (or three) is gathered, or after a wait that grows with the map's rotation
// time (rotators come from the other site).
void BotDirector::update_retake(const GameWorld& w) {
    TeamPlan& p = plans_[kTeamWardens];
    const SunderState& s = w.sunder();
    const EntityCore* rift = s.phase == MatchPhase::RiftPlanted ? w.entity(s.seed) : nullptr;
    if (!rift || !ann_.ready()) {
        p.retake_go = false;
        return;
    }
    if (p.retake_go) return;
    const BotSite& site = ann_.nearest_site(rift->origin);
    f32 reach = grim::length(site.warden_entry - rift->origin);
    for (u32 i = 0; i < site.retake_count; ++i)
        reach = grim::max(reach, grim::length(site.retake[i].pos - rift->origin));
    reach += kRetakeReach;
    u32 alive = 0;
    u32 gathered = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* q = w.player(slot);
        if (!q || !q->alive || q->team != kTeamWardens) continue;
        ++alive;
        gathered += grim::length(q->pm.origin - rift->origin) <= reach ? 1u : 0u;
    }
    const f32 since = w.rules().sunder.rift_timer - static_cast<f32>(s.rift_end_tick - w.tick()) * grim::kTickSecondsF;
    const f32 wait = kRetakeWaitBase + rotate_seconds_ * kRetakeWaitPerRotate;
    if (alive == 0 || gathered >= grim::min(alive, 3u) || since >= wait) {
        p.retake_go = true;
        grim::log_info("bots: wardens retake together (%u of %u gathered, %.1f s after the plant)", gathered, alive,
                       static_cast<double>(since));
    }
}

void BotDirector::update(const GameWorld& w) {
    if (!game_rules_sunder(w.rules())) return;
    record_round(w);
    make_plans(w);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!active_[slot]) continue;
        if ((w.tick() + slot) % kSightTicks == 0) update_sight(w, slot);
    }
    hear(w);
    for (u8 team : {static_cast<u8>(kTeamCovenant), static_cast<u8>(kTeamWardens)}) {
        for (u32 o = 0; o < kMaxPlayers; ++o) {
            bool vis = false;
            for (u32 s = 0; s < kMaxPlayers && !vis; ++s) {
                const PlayerComponent* me = w.player(s);
                vis = active_[s] && me && me->team == team && sight_[s].visible[o];
            }
            know_[team].enemy[o].visible = vis;
        }
    }
    update_rotation(w);
    update_sealer(w);
    update_retake(w);
    monitor(w);
}

// Logs what the headless matches fail on (tools/ci/bot_matches.py): no bot
// moved for 30 s of a round, gold outside the economy's range, a bot buying
// what it cannot afford; and who won each round by skill level.
void BotDirector::monitor(const GameWorld& w) {
    const SunderState& s = w.sunder();
    // Only a round both sides are still alive in must see motion (after a
    // plant with every Warden down, the Covenant just waits for the eruption).
    bool alive[kTeamCount] = {};
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && p->alive && p->team < kTeamCount) alive[p->team] = true;
    }
    const bool live = (s.phase == MatchPhase::Live || s.phase == MatchPhase::RiftPlanted) && alive[kTeamCovenant] &&
                      alive[kTeamWardens];
    if (!live) last_motion_tick_ = w.tick();
    if (w.tick() % 64 == 0) {
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = w.player(slot);
            if (!p || !active_[slot]) continue;
            if (p->alive && grim::length(p->pm.origin - sample_pos_[slot]) > 16.0f) last_motion_tick_ = w.tick();
            sample_pos_[slot] = p->pm.origin;
            if (p->gold > w.rules().sunder.max_money && !gold_reported_[slot]) {
                gold_reported_[slot] = true;
                grim::log_warn("bots: anomaly: %s has %u gold (cap %u)", p->name.c_str(), p->gold,
                               w.rules().sunder.max_money);
            }
        }
    }
    if (live && w.tick() - last_motion_tick_ > 64u * 30u && still_reported_round_ != s.round_number) {
        still_reported_round_ = s.round_number;
        grim::log_warn("bots: anomaly: no bot moved for 30 s in round %u", s.round_number);
    }
    for (const GameEvent& ev : w.events()) {
        if (ev.type != GameEventType::Mode || ev.flags != static_cast<u8>(ModeEventKind::BuyRefused)) continue;
        const i32 slot = w.player_slot(ev.entity);
        if (slot < 0 || !active_[slot] || ev.iparam != static_cast<i32>(BuyRefusal::NoGold)) continue;
        grim::log_warn("bots: anomaly: %s tried to buy %s without the gold",
                       w.player(static_cast<u32>(slot))->name.c_str(),
                       w.items().at(ev.id ? ev.id - 1 : 0).name.c_str());
    }
    if (s.phase == MatchPhase::RoundEnd && reported_round_end_ != s.round_number && s.winner != kTeamNone) {
        reported_round_end_ = s.round_number;
        u32 by_skill[static_cast<u32>(BotDifficulty::Count)] = {};
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = w.player(slot);
            if (p && active_[slot] && p->team == s.winner) ++by_skill[static_cast<u32>(bots_[slot].difficulty())];
        }
        grim::log_info("bots: round %u won by %s: %u easy, %u normal, %u hard bot(s)", s.round_number,
                       team_name(s.winner), by_skill[0], by_skill[1], by_skill[2]);
    }
}

BotOutput BotDirector::think(const GameWorld& world, u32 slot) {
    const PlayerComponent* p = world.player(slot);
    if (!active_[slot] || !p || !defs_) return BotOutput{};
    const u8 team = p->team < kTeamCount ? p->team : 0;
    const SpellWorld* sw = sv_spell_world(world);
    const BotContext ctx{world,        ann_,        *defs_,       sw ? &sw->spells : nullptr,
                         plans_[team], know_[team], sight_[slot], yield_[slot]};
    const BotOutput out = bots_[slot].think(ctx, slot);
    // A bot stuck behind a teammate bot asks it to step aside for a second.
    if (out.blocked_by >= 0 && active_[out.blocked_by]) {
        yield_[out.blocked_by] = BotYield{world.tick() + kYieldTicks, p->pm.origin};
    }
    // A throw it starts: teammates leave that spot to it while it is under way and lands.
    if (out.claim != UtilityKind::None) {
        const u32 k = static_cast<u32>(out.claim);
        plans_[team].claim_at[k] = out.claim_at;
        plans_[team].claim_until[k] = world.tick() + BotThrower::kThrowGiveUpTicks + kClaimFlightTicks;
    }
    return out;
}

}  // namespace game
