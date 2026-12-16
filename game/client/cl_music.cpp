// Music and the objective's map-wide layers (MVP_PLAN 4.5, M7 temporary audio):
// the menu theme while no world is loaded, the last-ten-seconds bed of a
// Sunder round (the round clock or the Rift timer under 10 s), and the plant
// and Seal chants, which every player hears wherever they are (2D loops: an
// objective sound is never culled by distance). Music streams on the music
// bus (snd_musicvolume); the chants are sound definitions (sounds.gdf).
#include "engine/audio/audio.h"
#include "engine/core/log.h"
#include "game/client/cl_local.h"

namespace game {

namespace {

constexpr const char* kMenuTheme = "music/menu_theme.wav";
constexpr const char* kLastTenBed = "music/last_ten.wav";
constexpr u32 kLastTenTicks = 10 * grim::kTickRate;
constexpr f32 kMusicFade = 1.0f;  // seconds

enum class Track : u8 { None = 0, Menu, LastTen };
enum class Chant : u8 { None = 0, Plant, Seal };

struct MusicState {
    Track track = Track::None;
    Chant chant = Chant::None;
    grim::VoiceHandle chant_voice;
};

MusicState& ms() {
    static MusicState s;
    return s;
}

void play_track(Track t) {
    MusicState& s = ms();
    if (s.track == t) return;
    s.track = t;
    if (t == Track::None) {
        grim::music_stop(kMusicFade);
        return;
    }
    const char* path = t == Track::Menu ? kMenuTheme : kLastTenBed;
    if (grim::Status st = grim::music_play(path, true); !st) {
        grim::log_warn("music: %s: %s", path, st.error().message);  // once per change of track
    }
}

void play_chant(Chant c) {
    MusicState& s = ms();
    if (s.chant == c) return;
    if (s.chant_voice.valid()) grim::sound_stop(s.chant_voice);
    s.chant_voice = {};
    s.chant = c;
    if (c == Chant::None) return;
    const grim::SoundDefId def =
        grim::sound_def_find(c == Chant::Plant ? "objective/plant_chant" : "objective/seal_chant");
    if (!def.valid()) return;
    grim::PlayParams p = grim::PlayParams::ui();
    p.loop = true;
    s.chant_voice = grim::sound_play(def, p);
}

// The round's last ten seconds: the round clock before a plant, the Rift timer after it.
bool last_ten_seconds(const SunderHud& hud, u32 tick) {
    u32 end = 0;
    if (hud.phase == MatchPhase::Live) end = hud.live_end_tick;
    if (hud.phase == MatchPhase::RiftPlanted) end = hud.rift_end_tick;
    return end > tick && end - tick <= kLastTenTicks;
}

}  // namespace

void music_update(const ClientFrame* frame) {
    if (!grim::audio_initialized()) return;
    SunderHud hud;
    const bool sunder = frame && cl_frame_sunder_hud(*frame, &hud);
    if (!frame) {
        play_track(Track::Menu);
    } else {
        play_track(sunder && last_ten_seconds(hud, frame->server_tick) ? Track::LastTen : Track::None);
    }
    Chant chant = Chant::None;
    if (sunder && hud.planter) chant = Chant::Plant;
    if (sunder && hud.sealer) chant = Chant::Seal;
    play_chant(chant);
}

void music_shutdown() {
    MusicState& s = ms();
    if (s.chant_voice.valid() && grim::audio_initialized()) grim::sound_stop(s.chant_voice);
    if (s.track != Track::None && grim::audio_initialized()) grim::music_stop(0.0f);
    s = MusicState{};
}

}  // namespace game
