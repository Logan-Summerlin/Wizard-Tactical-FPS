// Character voice lines and captions (PREALPHA_PLAN §5 "Voices"; docs/design/client.md 4.5).
// content/defs/voices.gdf is the specification: its header lists the sixteen line ids, when each
// plays, who hears it (team callouts vs lines heard by everyone in range) and the pacing.
//
//   * The loader (VoiceTable) reads `voice <character> { display_name side direction line ... }`
//     (typed schema: classes `voice` and `voice__line` at the end of defschema.gdf).
//   * A player's character, and so her voice, follows from her slot (cl_roster.h).
//   * Triggers (cl_voice.cpp) come from events and state the client already has: the round going
//     live, kills (a second kill in the round is kill_streak), damage, deaths, the own player's
//     health, plant and Seal, utility and alternate casts, a team-mate's death nearby, the last
//     living team-mate, the radar's spotting and the round's end. `healed` has no event yet.
//   * Pacing (voice_pacing_allow): one line per speaker at a time on the speaker's voice
//     channel; at most one non-pain line per kVoiceCooldownSeconds except the priority lines
//     (plant, seal, last_alive, death), which always play; hurt at most every
//     kVoiceHurtSeconds and never over another line; spotted at most every kVoiceSpottedSeconds.
//   * Team lines are heard by the speaker's team only; the others by everyone in range. Own
//     lines are 2D. Captions show "<Character>: <text>" for the lines the player hears: the own
//     team always, enemies only within the line's audible radius.
//
// Cvars (archived): cl_voice, cl_captions, snd_voicevolume.
#pragma once

#include <string_view>

#include "engine/core/fixed_string.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/draw2d.h"

namespace game {

using grim::f32;
using grim::f64;
using grim::u32;
using grim::u8;

struct ClientFrame;
struct GameEvent;

// The sixteen line ids, in voices.gdf order.
enum class VoiceLine : u8 {
    RoundStart = 0,
    Kill,
    KillStreak,
    Hurt,
    Death,
    LowHealth,
    Plant,
    Seal,
    Utility,
    BigSpell,
    Healed,
    AllyDown,
    LastAlive,
    Spotted,
    Victory,
    Defeat,
    Count
};
inline constexpr u32 kVoiceLineCount = static_cast<u32>(VoiceLine::Count);

const char* voice_line_name(VoiceLine line);  // "round_start" ...
bool voice_line_from_name(std::string_view name, VoiceLine* out);
// Team callouts are heard by the speaker's team only (voices.gdf "heard by").
bool voice_line_team_only(VoiceLine line);
// Plant, seal, last_alive and death always play.
bool voice_line_priority(VoiceLine line);

inline constexpr f32 kVoiceCooldownSeconds = 2.5f;  // between two non-pain lines of one speaker
inline constexpr f32 kVoiceHurtSeconds = 0.6f;      // between two hurt sounds
inline constexpr f32 kVoiceSpottedSeconds = 8.0f;   // between two spotted callouts
inline constexpr f32 kVoiceLowHealth = 30.0f;       // low_health below this health ...
inline constexpr f32 kVoiceLowHealthQuiet = 2.0f;   // ... and no enemy damage for this long
inline constexpr f32 kVoiceAllyDownRange = 1200.0f;

inline constexpr u32 kMaxVoiceSets = 16;

struct VoiceSet {
    grim::FixedString<32> character;  // roster name: "cinder_witch"
    grim::FixedString<48> display_name;
    struct Line {
        grim::FixedString<64> sound;  // sounds.gdf name ("" when the file lacks the line)
        grim::FixedString<96> text;   // caption ("" for hurt and death)
    } lines[kVoiceLineCount];
    const Line& line(VoiceLine id) const { return lines[static_cast<u32>(id)]; }
};

class VoiceTable {
public:
    // Parses voices.gdf. A malformed voice or line, an unknown id or a missing line is reported
    // and skipped (the rest still works); fails only when the text does not parse.
    grim::Status parse(std::string_view text, const char* source_name);
    void clear() { count_ = 0; }
    u32 count() const { return count_; }
    const VoiceSet* find(std::string_view character) const;

private:
    VoiceSet sets_[kMaxVoiceSets];
    u32 count_ = 0;
};

// One speaker's pacing.
struct VoiceSpeaker {
    f64 busy_until = -1e9;      // her line on the channel ends
    f64 priority_until = -1e9;  // a priority line plays until then (nothing but death replaces it)
    f64 last_line = -1e9;       // the last non-pain line started
    f64 last_hurt = -1e9;
    f64 last_spotted = -1e9;
};
// Whether `line` (`seconds` long) may start for `speaker` at `now`; records it when it may.
bool voice_pacing_allow(VoiceSpeaker& speaker, VoiceLine line, f64 now, f32 seconds);
// Whether a listener of `listener_team` hears (and sees the caption of) a line of a speaker of
// `speaker_team` at `distance`: team lines the team only, wherever she is; other lines
// everyone within `audible`.
bool voice_heard(VoiceLine line, u8 speaker_team, u8 listener_team, f32 distance, f32 audible);

// Captions on the HUD.
inline constexpr u32 kMaxCaptions = 4;
struct Caption {
    grim::FixedString<48> speaker;
    grim::FixedString<96> text;
    grim::Rgba8 color;
    f32 time_left = 0.0f;
};
struct CaptionList {
    Caption items[kMaxCaptions];  // oldest first
    u32 count = 0;
    // Adds a caption (the oldest goes when the list is full).
    void push(std::string_view speaker, std::string_view text, grim::Rgba8 color, f32 seconds);
    // Counts the captions down and drops the expired ones.
    void advance(f32 dt);
};
// How long a caption of a `sound_seconds` line stays: the line plus reading time, 2.5..6 s.
f32 caption_seconds(f32 sound_seconds);

// The voice triggers of one event (cl_view.cpp calls it for every event of the frame).
void voice_event(const ClientFrame& frame, const GameEvent& e);
// Once per frame: the state triggers (low health, last alive, spotting) and the captions' clock.
void voice_frame(const ClientFrame& frame, f32 dt);
// True while voice lines are on and loaded: the own hurt sound is the character's (cl_view.cpp
// plays player/hurt otherwise).
bool voice_replaces_hurt();
// Draws the captions on the HUD canvas (`cw` x `ch`), above the bottom row of the HUD.
void voice_captions_draw(f32 cw, f32 ch);
// Forgets speakers and captions (map change).
void voice_reset();
void voice_shutdown();

}  // namespace game
