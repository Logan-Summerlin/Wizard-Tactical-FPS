// Voice lines and captions (game/client/cl_voice.h): voices.gdf's loader, who hears a line, the pacing rules and the
// captions' timing.
#include "game/client/cl_voice.h"

#include <string>

#include "doctest.h"

#include "game/client/cl_roster.h"
#include "game/shared/game_types.h"
#include "test_support.h"

using namespace game;
using doctest::Approx;

TEST_CASE("voice: the shipped voices.gdf has every line for each of the roster's characters") {
    VoiceTable t;
    REQUIRE(t.parse(grim_test::read_source_text("content/defs/voices.gdf"), "voices.gdf").ok());
    CHECK(t.count() == 2 * kRosterPerTeam);
    for (u32 i = 0; i < 2 * kRosterPerTeam; ++i) {
        const std::string model =
            roster_model_at(i < kRosterPerTeam ? kTeamCovenant : kTeamWardens, i % kRosterPerTeam);
        const std::string character = model.substr(model.find('/') + 1);
        INFO(character);
        const VoiceSet* set = t.find(character);
        REQUIRE(set != nullptr);
        CHECK(!set->display_name.empty());
        for (u32 l = 0; l < kVoiceLineCount; ++l) {
            const VoiceLine id = static_cast<VoiceLine>(l);
            const std::string sound(set->line(id).sound.view());
            const std::string prefix = "voice/" + character + "/";
            VoiceLine named = VoiceLine::Count;
            REQUIRE(sound.starts_with(prefix));
            CHECK((voice_line_from_name(sound.substr(prefix.size()), &named) && named == id));
            CHECK(set->line(id).text.empty() == (id == VoiceLine::Hurt || id == VoiceLine::Death));
        }
    }
}

TEST_CASE("voice: a malformed voice or line is skipped, the rest still loads") {
    VoiceTable t;
    REQUIRE(t.parse(R"(
        voice a {
            display_name "A"
            line kill { sound "voice/a/kill"  text "Got one." }
            line shout { sound "voice/a/shout"  text "?" }
            line hurt { text "" }
        }
        voice { }
    )",
                    "test")
                .ok());
    REQUIRE((t.count() == 1 && t.find("a") != nullptr));
    CHECK(t.find("a")->line(VoiceLine::Kill).sound.view() == "voice/a/kill");
    CHECK(t.find("a")->line(VoiceLine::Hurt).sound.empty());
    CHECK_FALSE(t.parse("voice a {", "broken").ok());
}

TEST_CASE("voice: team callouts reach the team anywhere, other lines also enemies nearby") {
    constexpr f32 kRadius = 1400.0f;
    CHECK((voice_line_team_only(VoiceLine::Plant) && voice_line_team_only(VoiceLine::Spotted)));
    CHECK_FALSE((voice_line_team_only(VoiceLine::Kill) || voice_line_team_only(VoiceLine::Hurt)));
    CHECK(voice_heard(VoiceLine::Plant, kTeamCovenant, kTeamCovenant, 1e6f, kRadius));
    CHECK_FALSE(voice_heard(VoiceLine::Plant, kTeamCovenant, kTeamWardens, 10.0f, kRadius));
    CHECK(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamCovenant, 1000.0f, kRadius));
    CHECK_FALSE(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamCovenant, 2000.0f, kRadius));
    CHECK(voice_heard(VoiceLine::Kill, kTeamWardens, kTeamWardens, 2000.0f, kRadius));
}

TEST_CASE("voice: pacing: one line at a time, cooldowns, priority lines, hurt and spotted") {
    struct Request {
        VoiceLine line;
        f64 time;
        f32 seconds;
        bool allowed;
    };
    const auto check = [](std::initializer_list<Request> requests) {
        VoiceSpeaker speaker;
        for (const Request& r : requests) {
            CAPTURE(r.time);
            CHECK(voice_pacing_allow(speaker, r.line, r.time, r.seconds) == r.allowed);
        }
    };
    CHECK((voice_line_priority(VoiceLine::Death) && voice_line_priority(VoiceLine::Seal)));
    CHECK_FALSE(voice_line_priority(VoiceLine::Kill));
    check({{VoiceLine::Kill, 10.0, 1.0f, true},
           {VoiceLine::BigSpell, 11.0, 1.0f, false},  // within the cooldown
           {VoiceLine::BigSpell, 10.0 + kVoiceCooldownSeconds, 1.0f, true},
           {VoiceLine::Plant, 13.0, 2.0f, true},  // priority: no cooldown
           {VoiceLine::Utility, 14.0, 1.0f, false},
           {VoiceLine::LastAlive, 14.5, 1.0f, true},  // priority replaces priority
           {VoiceLine::Utility, 15.2, 1.0f, false},
           {VoiceLine::Utility, 17.1, 1.0f, true}});
    // Hurt never interrupts a line and repeats at most every 0.6 s; death always plays.
    check({{VoiceLine::Hurt, 1.0, 0.3f, true},
           {VoiceLine::Hurt, 1.4, 0.3f, false},
           {VoiceLine::Hurt, 1.0 + kVoiceHurtSeconds, 0.3f, true},
           {VoiceLine::Kill, 2.0, 1.5f, true},
           {VoiceLine::Hurt, 3.0, 0.3f, false},
           {VoiceLine::Death, 3.1, 1.0f, true},
           {VoiceLine::Hurt, 3.5, 0.3f, false}});
    check({{VoiceLine::Spotted, 0.0, 1.0f, true},
           {VoiceLine::Spotted, 3.0, 1.0f, false},
           {VoiceLine::Kill, 3.0, 1.0f, true},  // other lines after the cooldown
           {VoiceLine::Spotted, 6.0, 1.0f, false},
           {VoiceLine::Spotted, kVoiceSpottedSeconds + 0.1, 1.0f, true}});
}

TEST_CASE("voice: captions last the line plus reading time, stack and expire") {
    CHECK(caption_seconds(0.2f) == Approx(2.5f));
    CHECK(caption_seconds(2.0f) == Approx(3.5f));
    CHECK(caption_seconds(30.0f) == Approx(6.0f));
    CaptionList list;
    for (u32 i = 0; i <= kMaxCaptions; ++i) {
        list.push("Cinder Witch", "line " + std::to_string(i), grim::rgba8(240, 80, 88), 2.5f + static_cast<f32>(i));
    }
    CHECK((list.count == kMaxCaptions && list.items[0].text.view() == "line 1"));  // the oldest went
    list.advance(3.6f);
    CHECK((list.count == kMaxCaptions - 1 && list.items[0].text.view() == "line 2"));
    list.advance(10.0f);
    CHECK(list.count == 0);
}
