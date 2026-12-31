// Character voice lines: voices.gdf, the triggers, pacing, playback and captions (see cl_voice.h).
#include "game/client/cl_voice.h"

#include <cmath>

#include "engine/audio/audio.h"
#include "engine/core/cvar.h"
#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/font.h"
#include "game/client/cl_local.h"
#include "game/client/cl_roster.h"
#include "game/client/cl_team_colors.h"
#include "game/shared/effect_events.h"

namespace game {
namespace {

using grim::Vec3;

grim::Cvar cl_voice("cl_voice", "1", grim::CVAR_ARCHIVE, "Characters speak their voice lines", 0.0f, 1.0f);
grim::Cvar cl_captions("cl_captions", "1", grim::CVAR_ARCHIVE, "Captions of the voice lines on the HUD", 0.0f, 1.0f);
grim::Cvar snd_voicevolume("snd_voicevolume", "1", grim::CVAR_ARCHIVE, "Volume of the characters' voice lines (0..1)",
                           0.0f, 1.0f);

constexpr const char* kVoicesFile = "defs/voices.gdf";
constexpr const char* kRosterPrefix = "characters/";
// Every voice line plays on this channel of the speaker's entity: a new line replaces hers.
constexpr grim::i32 kVoiceChannel = 7;
// A team line of a team-mate the client does not see (out of the frame): heard as over a
// distance, without a position.
constexpr f32 kUnseenTeamVolume = 0.5f;
constexpr grim::f64 kHeardSeconds = 1.0;  // how long an event tells where an unseen player is
constexpr u32 kPlayerFieldAlive = 7;      // cl_player_field: name\team\flags\kills\deaths\assists\mvps\alive

struct LineInfo {
    const char* name;
    bool team_only;
    bool priority;
};
// The one table of the line ids (voices.gdf's header, in its order).
constexpr LineInfo kLines[kVoiceLineCount] = {
    {"round_start", true, false}, {"kill", false, false},   {"kill_streak", false, false},
    {"hurt", false, false},       {"death", false, true},   {"low_health", true, false},
    {"plant", true, true},        {"seal", true, true},     {"utility", true, false},
    {"big_spell", false, false},  {"healed", true, false},  {"ally_down", true, false},
    {"last_alive", true, true},   {"spotted", true, false}, {"victory", true, false},
    {"defeat", true, false},
};

struct VoiceState {
    VoiceTable table;
    bool loaded = false;
    VoiceSpeaker speakers[kMaxPlayers];
    u8 round_kills[kMaxPlayers] = {};
    CaptionList captions;
    // The own player's low-health line.
    f64 last_enemy_damage = -1e9;
    bool low_health_said = false;
    // State triggers.
    u8 alive_count[kTeamCount] = {};
    bool spotted_prev = false;
    MatchPhase phase = MatchPhase::Warmup;
    // Where the events of the last moment heard each player: an enemy behind a wall is not in the frame, but her voice
    // comes from somewhere.
    struct Heard {
        Vec3 at;
        f64 time = -1.0;
    } heard[kMaxPlayers];
};

VoiceState& vs() {
    static VoiceState s;
    return s;
}

const VoiceTable& voice_table() {
    VoiceState& s = vs();
    if (s.loaded) return s.table;
    s.loaded = true;
    if (grim::fs_initialized() && grim::fs_exists(kVoicesFile)) {
        grim::Result<grim::Blob> text = grim::fs_read_text(kVoicesFile, grim::MemTag::Temp);
        if (text && s.table.parse(text->text(), kVoicesFile).ok()) return s.table;
    }
    grim::log_warn("client: %s is missing or unreadable; the characters stay silent", kVoicesFile);
    return s.table;
}

// The roster name of the player in `slot` ("cinder_witch"; "" without a roster).
std::string_view character_of(u8 team, u32 slot) {
    std::string_view model = roster_model(team, slot);
    if (!grim::str_starts_with(model, kRosterPrefix)) return {};
    model.remove_prefix(std::string_view(kRosterPrefix).size());
    return model;
}

bool is_own_slot(const ClientFrame& f, u32 slot) { return f.has_player && f.player.slot == slot; }

// Where the player in `slot` is, when the frame shows her or an event has just told.
bool player_position(const ClientFrame& f, u32 slot, Vec3* out) {
    if (is_own_slot(f, slot)) {
        *out = f.player_origin;
        return true;
    }
    for (const EntityState& es : f.entities) {
        if (es.number == slot + 1u && es.type == static_cast<u8>(EntityType::Player)) {
            *out = es.origin;
            return true;
        }
    }
    const VoiceState::Heard& heard = vs().heard[slot];
    if (heard.time < 0.0 || f.server_time < heard.time || f.server_time - heard.time > kHeardSeconds) return false;
    *out = heard.at;
    return true;
}

bool slot_alive(const ClientFrame& f, u32 slot) {
    if (is_own_slot(f, slot)) return f.player.alive != 0;
    for (const EntityState& es : f.entities) {
        if (es.number == slot + 1u && es.type == static_cast<u8>(EntityType::Player))
            return !(es.effect_bits & kEfDead);
    }
    return f.cs && cl_player_field_u32(*f.cs, slot, kPlayerFieldAlive) != 0;
}

bool slot_in_team(const ClientFrame& f, u32 slot, u8 team) {
    return f.cs && !cl_player_name(*f.cs, slot).empty() && cl_player_team(*f.cs, slot) == team;
}

Vec3 listener_position(const ClientFrame& f) { return f.spectated ? f.spectate_origin : f.player_origin; }

f32 line_seconds(const grim::SoundDef* def) {
    const grim::SoundInfo* info = def ? grim::sound_info(def->sound) : nullptr;
    if (!info || info->frames == 0 || grim::audio_config().sample_rate == 0) return 1.0f;
    return static_cast<f32>(info->frames) / static_cast<f32>(grim::audio_config().sample_rate);
}

void play_line(const ClientFrame& f, u32 slot, const grim::SoundDef* def, grim::SoundDefId id, bool seen, Vec3 at) {
    if (!def || !grim::audio_initialized()) return;
    grim::PlayParams p = is_own_slot(f, slot) || !seen ? grim::PlayParams::ui() : grim::PlayParams::at(at);
    p.volume = snd_voicevolume.f() * (seen || is_own_slot(f, slot) ? 1.0f : kUnseenTeamVolume);
    p.entity = slot + 1u;
    p.channel = kVoiceChannel;
    grim::sound_play(id, p);
}

// The player in `slot` says `line`, if the listener hears it and her pacing allows it.
void say(const ClientFrame& f, u32 slot, VoiceLine line) {
    VoiceState& s = vs();
    if (!cl_voice.b() || !f.cs || slot >= kMaxPlayers) return;
    const u8 team = cl_player_team(*f.cs, slot);
    const VoiceSet* set = voice_table().find(character_of(team, slot));
    if (!set || set->line(line).sound.empty()) return;
    const VoiceSet::Line& l = set->line(line);
    const grim::SoundDefId id = grim::audio_initialized() ? grim::sound_def_find(l.sound.view()) : grim::SoundDefId();
    const grim::SoundDef* def = grim::sound_def_get(id);
    Vec3 at;
    const bool seen = player_position(f, slot, &at);
    const bool own = is_own_slot(f, slot);
    const f32 distance = own ? 0.0f : (seen ? grim::length(at - listener_position(f)) : 1e9f);
    const u8 listener = f.has_player ? f.player.team : static_cast<u8>(kTeamNone);
    if (!voice_heard(line, team, listener, distance, def ? def->audible : 1400.0f)) return;
    const f32 seconds = line_seconds(def);
    if (!voice_pacing_allow(s.speakers[slot], line, f.server_time, seconds)) return;
    // A line for everyone is positional: from a speaker the client does not see, nothing to hear.
    if (own || seen || voice_line_team_only(line)) play_line(f, slot, def, id, seen, at);
    if (cl_captions.b() && !l.text.empty()) {
        s.captions.push(set->display_name.view(), l.text.view(), team_ui_color(team), caption_seconds(seconds));
    }
}

// A living player of `team` to speak for it: the own player when she is in it and alive, else
// the living team-mate `seed` picks; -1 when none lives.
grim::i32 team_speaker(const ClientFrame& f, u8 team, u32 seed) {
    if (f.has_player && f.player.team == team && f.player.alive) return static_cast<grim::i32>(f.player.slot);
    u32 living[kMaxPlayers];
    u32 n = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (slot_in_team(f, slot, team) && slot_alive(f, slot)) living[n++] = slot;
    }
    return n ? static_cast<grim::i32>(living[seed % n]) : -1;
}

// The nearest living player of `team` (not `except`) within `range` of `at`; -1 when none.
grim::i32 nearest_teammate(const ClientFrame& f, u8 team, Vec3 at, f32 range, u32 except) {
    grim::i32 best = -1;
    f32 best_d = range;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        Vec3 pos;
        if (slot == except || !slot_in_team(f, slot, team) || !slot_alive(f, slot) || !player_position(f, slot, &pos)) {
            continue;
        }
        const f32 d = grim::length(pos - at);
        if (d <= best_d) {
            best_d = d;
            best = static_cast<grim::i32>(slot);
        }
    }
    return best;
}

bool player_entity(u32 entity) { return entity >= 1 && entity <= kMaxPlayers; }

void kill_event(const ClientFrame& f, const GameEvent& e) {
    VoiceState& s = vs();
    const u32 victim = e.entity.index();
    const u32 killer = e.other.index();
    if (!player_entity(victim) || !f.cs) return;
    const u8 victim_team = cl_player_team(*f.cs, victim - 1u);
    say(f, victim - 1u, VoiceLine::Death);
    if (player_entity(killer) && killer != victim && cl_player_team(*f.cs, killer - 1u) != victim_team) {
        u8& kills = s.round_kills[killer - 1u];
        kills = static_cast<u8>(kills < 255 ? kills + 1 : kills);
        say(f, killer - 1u, kills > 1 ? VoiceLine::KillStreak : VoiceLine::Kill);
    }
    if (e.position == Vec3()) return;  // out of sight and earshot: the server keeps the place to itself
    const grim::i32 near = nearest_teammate(f, victim_team, e.position, kVoiceAllyDownRange, victim - 1u);
    if (near >= 0) say(f, static_cast<u32>(near), VoiceLine::AllyDown);
}

void damage_event(const ClientFrame& f, const GameEvent& e) {
    const u32 victim = e.entity.index();
    if (!player_entity(victim) || ((e.iparam >> 8) & kDmgEvKilled) || !f.cs) return;
    const u32 attacker = e.other.index();
    if (is_own_slot(f, victim - 1u) && player_entity(attacker) &&
        cl_player_team(*f.cs, attacker - 1u) != f.player.team) {
        vs().last_enemy_damage = f.server_time;
    }
    say(f, victim - 1u, VoiceLine::Hurt);
}

void cast_event(const ClientFrame& f, const GameEvent& e) {
    const u32 caster = e.entity.index();
    if ((e.flags & kSpellEvKindMask) != kSpellEvCast || !player_entity(caster)) return;
    const bool utility =
        e.id2 && f.items && e.id2 - 1u < f.items->count() && f.items->at(e.id2 - 1u).slot == ItemSlot::Utility;
    if (utility) {
        say(f, caster - 1u, VoiceLine::Utility);
    } else if (e.flags & kSpellEvAltFlag) {
        say(f, caster - 1u, VoiceLine::BigSpell);
    }
}

void mode_event(const ClientFrame& f, const GameEvent& e) {
    const u32 ent = e.entity.index();
    const u32 seed = f.server_tick;
    switch (static_cast<ModeEventKind>(e.flags)) {
        case ModeEventKind::PlantStart:
            if (player_entity(ent)) say(f, ent - 1u, VoiceLine::Plant);
            break;
        case ModeEventKind::Planted: {
            const grim::i32 warden = team_speaker(f, kTeamWardens, seed);  // "they have planted"
            if (warden >= 0) say(f, static_cast<u32>(warden), VoiceLine::Plant);
            break;
        }
        case ModeEventKind::SealStart: {
            if (player_entity(ent)) say(f, ent - 1u, VoiceLine::Seal);
            const grim::i32 covenant = team_speaker(f, kTeamCovenant, seed);  // "they are sealing"
            if (covenant >= 0) say(f, static_cast<u32>(covenant), VoiceLine::Seal);
            break;
        }
        default: break;
    }
}

// The round's phases from the mode state (the round's Mode events name no entity and position, so
// the server does not send them to every client): live -> round_start, the end -> victory / defeat.
void round_check(const ClientFrame& f) {
    VoiceState& s = vs();
    SunderHud hud;
    if (!cl_frame_sunder_hud(f, &hud)) return;
    const MatchPhase was = s.phase;
    s.phase = hud.phase;
    if (hud.phase == was) return;
    const u32 seed = hud.round_number;
    if (hud.phase == MatchPhase::FreezeTime) {
        for (u8& k : s.round_kills) k = 0;
    } else if (hud.phase == MatchPhase::Live && was == MatchPhase::FreezeTime) {
        for (u8 team = kTeamCovenant; team <= kTeamWardens; ++team) {
            const grim::i32 slot = team_speaker(f, team, seed);
            if (slot >= 0) say(f, static_cast<u32>(slot), VoiceLine::RoundStart);
        }
    } else if (hud.phase == MatchPhase::RoundEnd && hud.winner != kTeamNone) {
        for (u8 team = kTeamCovenant; team <= kTeamWardens; ++team) {
            grim::i32 slot = team_speaker(f, team, seed);
            if (slot < 0 && f.has_player && f.player.team == team) slot = static_cast<grim::i32>(f.player.slot);
            if (slot >= 0) say(f, static_cast<u32>(slot), hud.winner == team ? VoiceLine::Victory : VoiceLine::Defeat);
        }
    }
}

// The own player: under kVoiceLowHealth and out of the fight -> low_health, once per life.
void low_health_check(const ClientFrame& f) {
    VoiceState& s = vs();
    if (!f.has_player || !f.player.alive) {
        s.low_health_said = false;
        return;
    }
    if (s.low_health_said || static_cast<f32>(f.player.health) >= kVoiceLowHealth) return;
    if (f.server_time - s.last_enemy_damage < static_cast<f64>(kVoiceLowHealthQuiet)) return;
    s.low_health_said = true;
    say(f, f.player.slot, VoiceLine::LowHealth);
}

// A team down to one living player during a live round -> that player's last_alive.
void last_alive_check(const ClientFrame& f) {
    VoiceState& s = vs();
    SunderHud hud;
    const bool live =
        cl_frame_sunder_hud(f, &hud) && (hud.phase == MatchPhase::Live || hud.phase == MatchPhase::RiftPlanted);
    for (u8 team = kTeamCovenant; team <= kTeamWardens; ++team) {
        u8 alive = 0;
        u32 last = 0;
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            if (slot_in_team(f, slot, team) && slot_alive(f, slot)) {
                ++alive;
                last = slot;
            }
        }
        if (live && alive == 1 && s.alive_count[team] > 1) say(f, last, VoiceLine::LastAlive);
        s.alive_count[team] = alive;
    }
}

// The radar spots an enemy while the team saw none: the team-mate nearest to her calls it.
void spotted_check(const ClientFrame& f) {
    VoiceState& s = vs();
    if (!f.has_player || f.player.team == kTeamNone) return;
    const u16 bit = mode_bit_spotted_by(f.player.team);
    const EntityState* enemy = nullptr;
    for (const EntityState& es : f.entities) {
        if (es.type == static_cast<u8>(EntityType::Player) && es.team != f.player.team && (es.mode_bits & bit) &&
            !(es.effect_bits & kEfDead)) {
            enemy = &es;
            break;
        }
    }
    if (enemy && !s.spotted_prev) {
        const grim::i32 slot = nearest_teammate(f, f.player.team, enemy->origin, 1e9f, kMaxPlayers);
        if (slot >= 0) say(f, static_cast<u32>(slot), VoiceLine::Spotted);
    }
    s.spotted_prev = enemy != nullptr;
}

}  // namespace

bool voice_line_from_name(std::string_view name, VoiceLine* out) {
    for (u32 i = 0; i < kVoiceLineCount; ++i) {
        if (name == kLines[i].name) {
            *out = static_cast<VoiceLine>(i);
            return true;
        }
    }
    return false;
}

bool voice_line_team_only(VoiceLine line) {
    return line < VoiceLine::Count && kLines[static_cast<u32>(line)].team_only;
}
bool voice_line_priority(VoiceLine line) { return line < VoiceLine::Count && kLines[static_cast<u32>(line)].priority; }

grim::Status VoiceTable::parse(std::string_view text, const char* source_name) {
    count_ = 0;
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key != "voice" || n.value_count() != 1 || !n.has_block) {
            grim::log_warn("%s:%u: expected 'voice <character> { ... }'; skipped", source_name, n.line);
            continue;
        }
        if (count_ == kMaxVoiceSets) break;
        VoiceSet& set = sets_[count_++];
        set = VoiceSet{};
        set.character.assign(n.value(0));
        set.display_name.assign(n.get_str("display_name", n.value(0)));
        for (const grim::GdfNode& c : n.children()) {
            if (c.key != "line") continue;
            VoiceLine id = VoiceLine::Count;
            if (!voice_line_from_name(c.value(0), &id) || !c.has("sound")) {
                grim::log_warn("%s:%u: unknown line id '%.*s' or no sound; skipped", source_name, c.line,
                               static_cast<int>(c.value(0).size()), c.value(0).data());
                continue;
            }
            set.lines[static_cast<u32>(id)].sound.assign(c.get_str("sound"));
            set.lines[static_cast<u32>(id)].text.assign(c.get_str("text"));
        }
        for (u32 i = 0; i < kVoiceLineCount; ++i) {
            if (set.lines[i].sound.empty()) {
                grim::log_warn("%s:%u: voice %s has no line %s", source_name, n.line, set.character.c_str(),
                               kLines[i].name);
            }
        }
    }
    return grim::Status::success();
}

const VoiceSet* VoiceTable::find(std::string_view character) const {
    for (u32 i = 0; i < count_; ++i) {
        if (sets_[i].character.view() == character) return &sets_[i];
    }
    return nullptr;
}

bool voice_pacing_allow(VoiceSpeaker& speaker, VoiceLine line, f64 now, f32 seconds) {
    const f64 end = now + static_cast<f64>(seconds);
    if (line == VoiceLine::Death) {
        speaker.busy_until = speaker.priority_until = end;
        return true;
    }
    if (line == VoiceLine::Hurt) {
        if (now < speaker.busy_until || now - speaker.last_hurt < static_cast<f64>(kVoiceHurtSeconds)) return false;
        speaker.last_hurt = now;
        speaker.busy_until = end;
        return true;
    }
    if (voice_line_priority(line)) {
        speaker.busy_until = speaker.priority_until = end;
        speaker.last_line = now;
        return true;
    }
    if (now < speaker.priority_until || now - speaker.last_line < static_cast<f64>(kVoiceCooldownSeconds)) return false;
    if (line == VoiceLine::Spotted) {
        if (now - speaker.last_spotted < static_cast<f64>(kVoiceSpottedSeconds)) return false;
        speaker.last_spotted = now;
    }
    speaker.last_line = now;
    speaker.busy_until = end;
    return true;
}

bool voice_heard(VoiceLine line, u8 speaker_team, u8 listener_team, f32 distance, f32 audible) {
    if (voice_line_team_only(line)) return speaker_team == listener_team;
    return speaker_team == listener_team || distance <= audible;
}

void CaptionList::push(std::string_view speaker, std::string_view text, grim::Rgba8 color, f32 seconds) {
    if (count == kMaxCaptions) {
        for (u32 i = 1; i < kMaxCaptions; ++i) items[i - 1] = items[i];
        --count;
    }
    Caption& c = items[count++];
    c.speaker.assign(speaker);
    c.text.assign(text);
    c.color = color;
    c.time_left = seconds;
}

void CaptionList::advance(f32 dt) {
    u32 kept = 0;
    for (u32 i = 0; i < count; ++i) {
        items[i].time_left -= dt;
        if (items[i].time_left > 0.0f) items[kept++] = items[i];
    }
    count = kept;
}

f32 caption_seconds(f32 sound_seconds) { return grim::clamp(sound_seconds + 1.5f, 2.5f, 6.0f); }

void voice_event(const ClientFrame& frame, const GameEvent& e) {
    if (player_entity(e.entity.index()) && e.position != Vec3()) {
        vs().heard[e.entity.index() - 1u] = {e.position, frame.server_time};
    }
    switch (e.type) {
        case GameEventType::Kill: kill_event(frame, e); break;
        case GameEventType::DamageTaken: damage_event(frame, e); break;
        case GameEventType::Spell:
            // HEALED: a heal field's first heal of the own player (kSpellEvHeal).
            if ((e.flags & kSpellEvKindMask) == kSpellEvHeal) {
                if (frame.has_player && e.entity.index() == frame.player.slot + 1u)
                    say(frame, frame.player.slot, VoiceLine::Healed);
                break;
            }
            cast_event(frame, e);
            break;
        case GameEventType::Mode: mode_event(frame, e); break;
        default: break;
    }
}

void voice_frame(const ClientFrame& frame, f32 dt) {
    vs().captions.advance(dt);
    round_check(frame);
    low_health_check(frame);
    last_alive_check(frame);
    spotted_check(frame);
}

bool voice_replaces_hurt() { return cl_voice.b() && voice_table().count() > 0; }

void voice_captions_draw(f32 cw, f32 ch) {
    const CaptionList& list = vs().captions;
    if (!cl_captions.b() || list.count == 0) return;
    const grim::FontHandle font = hud_font_ui();
    constexpr f32 kScale = 0.75f;
    // The stack ends above the Sunder HUD's hint and spectating lines and the item list's top.
    constexpr f32 kCaptionBottom = 88.0f;
    const f32 line = grim::font_line_height(font, kScale) + 2.0f;
    // Above the Sunder HUD's bottom row (vitals, item slots) and below the crosshair.
    f32 y = ch - kCaptionBottom - line * static_cast<f32>(list.count);
    for (u32 i = 0; i < list.count; ++i, y += line) {
        const Caption& c = list.items[i];
        char name[64];
        grim::str_format(name, sizeof(name), "%s: ", c.speaker.c_str());
        const f32 w_name = grim::font_text_width(font, name, kScale, 0);
        const f32 w = w_name + grim::font_text_width(font, c.text.view(), kScale, 0);
        const f32 x = std::floor((cw - w) * 0.5f);
        const grim::u8 alpha = static_cast<grim::u8>(grim::clamp(c.time_left * 2.0f, 0.0f, 1.0f) * 255.0f);
        grim::draw2d_rect(x - 4.0f, y - 1.0f, w + 8.0f, line,
                          grim::rgba8(8, 8, 12, static_cast<grim::u8>(alpha * 0.6f)));
        hud_text(font, x, y, name, grim::with_alpha(c.color, alpha), kScale);
        hud_text(font, x + w_name, y, c.text.view(), grim::rgba8(235, 235, 235, alpha), kScale);
    }
}

void voice_reset() {
    VoiceState& s = vs();
    for (VoiceSpeaker& sp : s.speakers) sp = VoiceSpeaker{};
    for (u8& k : s.round_kills) k = 0;
    for (VoiceState::Heard& h : s.heard) h = VoiceState::Heard{};
    s.captions = CaptionList{};
    s.last_enemy_damage = -1e9;
    s.low_health_said = false;
    for (u8& a : s.alive_count) a = 0;
    s.spotted_prev = false;
    s.phase = MatchPhase::Warmup;
}

void voice_shutdown() {
    VoiceState& s = vs();
    voice_reset();
    s.table.clear();
    s.loaded = false;
}

}  // namespace game
