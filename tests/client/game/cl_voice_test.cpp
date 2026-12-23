// Voice lines and captions (game/client/cl_voice.h): voices.gdf's loader (the shipped file and malformed input), the
// line table, the pacing rules (one line at a time, the cooldown, the priority lines, hurt), who hears a line
// (team-only callouts) and the captions' timing.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "doctest.h"

#include "game/client/cl_roster.h"
#include "game/client/cl_voice.h"
#include "game/shared/game_types.h"

namespace {

using namespace game;

std::string read_file(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("voice: the shipped voices.gdf has all sixteen lines for each of the ten roster characters") {
    const std::string text = read_file("content/defs/voices.gdf");
    REQUIRE(!text.empty());
    VoiceTable t;
    REQUIRE(t.parse(text, "voices.gdf").ok());
    CHECK(t.count() == 2 * kRosterPerTeam);
    for (u8 team : {static_cast<u8>(kTeamCovenant), static_cast<u8>(kTeamWardens)}) {
        for (u32 i = 0; i < kRosterPerTeam; ++i) {
            std::string character = roster_model_at(team, i);
            character = character.substr(character.find('/') + 1);
            INFO(character);
            const VoiceSet* set = t.find(character);
            REQUIRE(set != nullptr);
            CHECK(!set->display_name.empty());
            for (u32 l = 0; l < kVoiceLineCount; ++l) {
                const VoiceLine id = static_cast<VoiceLine>(l);
                CHECK(set->line(id).sound.view() == "voice/" + character + "/" + voice_line_name(id));
                const bool silent = id == VoiceLine::Hurt || id == VoiceLine::Death;
                CHECK(set->line(id).text.empty() == silent);
            }
        }
    }
    const VoiceSet* witch = t.find("cinder_witch");
    REQUIRE(witch != nullptr);
    CHECK(witch->display_name.view() == "Cinder Witch");
    CHECK(witch->line(VoiceLine::Kill).text.view() == "Toasted. Next!");
}

TEST_CASE("voice: a malformed voice or line is skipped, the rest still loads") {
    VoiceTable t;
    REQUIRE(t.parse("voice a {\n"
                    "    display_name \"A\"\n"
                    "    line kill { sound \"voice/a/kill\"  text \"Got one.\" }\n"
                    "    line shout { sound \"voice/a/shout\"  text \"?\" }\n"  // unknown id
                    "    line hurt { text \"\" }\n"                             // no sound
                    "}\n"
                    "voice { }\n",
                    "test")
                .ok());
    CHECK(t.count() == 1);
    const VoiceSet* a = t.find("a");
    REQUIRE(a != nullptr);
    CHECK(a->line(VoiceLine::Kill).sound.view() == "voice/a/kill");
    CHECK(a->line(VoiceLine::Hurt).sound.empty());
    CHECK(t.find("b") == nullptr);
    CHECK_FALSE(t.parse("voice a {", "broken").ok());
}

TEST_CASE("voice: the line ids, who hears them and which always play") {
    VoiceLine id = VoiceLine::Count;
    REQUIRE(voice_line_from_name("kill_streak", &id));
    CHECK(id == VoiceLine::KillStreak);
    CHECK_FALSE(voice_line_from_name("shout", &id));
    CHECK(std::string(voice_line_name(VoiceLine::LastAlive)) == "last_alive");
    CHECK(voice_line_team_only(VoiceLine::Plant));
    CHECK(voice_line_team_only(VoiceLine::Spotted));
    CHECK_FALSE(voice_line_team_only(VoiceLine::Kill));
    CHECK_FALSE(voice_line_team_only(VoiceLine::Hurt));
    CHECK(voice_line_priority(VoiceLine::Death));
    CHECK(voice_line_priority(VoiceLine::Seal));
    CHECK_FALSE(voice_line_priority(VoiceLine::Kill));
    // Team lines: the team, wherever she is; never the enemy.
    CHECK(voice_heard(VoiceLine::Plant, kTeamCovenant, kTeamCovenant, 1e6f, 1400.0f));
    CHECK_FALSE(voice_heard(VoiceLine::Plant, kTeamCovenant, kTeamWardens, 10.0f, 1400.0f));
    // Lines for everyone: the team always, the enemy within the audible radius.
    CHECK(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamCovenant, 1000.0f, 1400.0f));
    CHECK_FALSE(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamCovenant, 2000.0f, 1400.0f));
    CHECK(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamWardens, 2000.0f, 1400.0f));
}

TEST_CASE("voice: pacing keeps one line at a time with a cooldown; priority lines always play") {
    VoiceSpeaker s;
    CHECK(voice_pacing_allow(s, VoiceLine::Kill, 10.0, 1.0f));
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::BigSpell, 11.0, 1.0f));  // within the cooldown
    CHECK(voice_pacing_allow(s, VoiceLine::BigSpell, 10.0 + kVoiceCooldownSeconds, 1.0f));
    CHECK(voice_pacing_allow(s, VoiceLine::Plant, 13.0, 2.0f));  // priority: no cooldown
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Utility, 14.0, 1.0f));
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Utility, 15.2, 1.0f));  // plant has ended, its cooldown has not
    CHECK(voice_pacing_allow(s, VoiceLine::LastAlive, 14.5, 1.0f));      // priority replaces priority
    CHECK(voice_pacing_allow(s, VoiceLine::Utility, 17.1, 1.0f));
}

TEST_CASE("voice: hurt never interrupts a line, repeats at most every 0.6 s; death always plays") {
    VoiceSpeaker s;
    CHECK(voice_pacing_allow(s, VoiceLine::Hurt, 1.0, 0.3f));
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Hurt, 1.4, 0.3f));
    CHECK(voice_pacing_allow(s, VoiceLine::Hurt, 1.0 + kVoiceHurtSeconds, 0.3f));
    CHECK(voice_pacing_allow(s, VoiceLine::Kill, 2.0, 1.5f));
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Hurt, 3.0, 0.3f));  // the kill line still plays
    CHECK(voice_pacing_allow(s, VoiceLine::Death, 3.1, 1.0f));       // death replaces it
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Hurt, 3.5, 0.3f));
}

TEST_CASE("voice: spotted at most every 8 s per speaker") {
    VoiceSpeaker s;
    CHECK(voice_pacing_allow(s, VoiceLine::Spotted, 0.0, 1.0f));
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Spotted, 3.0, 1.0f));
    CHECK(voice_pacing_allow(s, VoiceLine::Kill, 3.0, 1.0f));  // other lines after the cooldown
    CHECK_FALSE(voice_pacing_allow(s, VoiceLine::Spotted, 6.0, 1.0f));
    CHECK(voice_pacing_allow(s, VoiceLine::Spotted, kVoiceSpottedSeconds + 0.1, 1.0f));
}

TEST_CASE("voice: captions last the line plus reading time, stack and expire") {
    CHECK(caption_seconds(1.0f) == doctest::Approx(2.5f));
    CHECK(caption_seconds(2.0f) == doctest::Approx(3.5f));
    CHECK(caption_seconds(0.2f) == doctest::Approx(2.5f));
    CHECK(caption_seconds(30.0f) == doctest::Approx(6.0f));
    CaptionList list;
    const grim::Rgba8 red = grim::rgba8(240, 80, 88);
    for (u32 i = 0; i < kMaxCaptions + 1; ++i) {
        char text[16];
        std::snprintf(text, sizeof(text), "line %u", i);
        list.push("Cinder Witch", text, red, 2.5f + static_cast<f32>(i));
    }
    CHECK(list.count == kMaxCaptions);
    CHECK(list.items[0].text.view() == "line 1");  // the oldest went
    CHECK(list.items[kMaxCaptions - 1].text.view() == "line 4");
    list.advance(3.6f);  // line 1 (3.5 s) expires
    CHECK(list.count == kMaxCaptions - 1);
    CHECK(list.items[0].text.view() == "line 2");
    list.advance(10.0f);
    CHECK(list.count == 0);
}
