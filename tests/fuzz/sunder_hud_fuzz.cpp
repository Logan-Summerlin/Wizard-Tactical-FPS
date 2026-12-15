// Fuzz target: the Sunder HUD config string (game/shared/sunder.h,
// kCsModeState), which a client decodes from the server's config strings.
//
// Input, two forms by the first byte:
//   bit 7 clear  the rest is the config string text for sunder_hud_decode;
//   bit 7 set    the rest fills a SunderState (bytes picked into valid
//                values), which is encoded and decoded back.
// Checks: a decoded HUD has every enum and slot in range, a site of 0, 'A'
// or 'B', a loss level below kLossBonusLevels, and a Seal progress that never
// exceeds the Seal total at any tick; a failed decode leaves the output
// untouched; an encoded state decodes to the same phase, round, scores,
// timers and channels.
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "game/shared/config_strings.h"
#include "game/shared/sunder.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using game::SunderHud;
using game::SunderState;

void check(bool ok) {
    if (!ok) std::abort();
}

struct Bytes {
    const uint8_t* p;
    size_t n;
    size_t i = 0;
    grim::u8 u8() { return i < n ? p[i++] : 0; }
    grim::u32 u32() {
        grim::u32 v = 0;
        for (int k = 0; k < 4; ++k) v = (v << 8) | u8();
        return v;
    }
};

void check_hud(const SunderHud& h) {
    check(h.phase < game::MatchPhase::Count);
    check(h.result < game::RoundEndReason::Count);
    check(h.winner < game::kTeamCount && h.match_winner < game::kTeamCount);
    check(h.planter <= game::kMaxPlayers && h.sealer <= game::kMaxPlayers);
    check(h.rift_site == 0 || h.rift_site == 'A' || h.rift_site == 'B');
    for (grim::u8 l : h.loss_level) check(l < game::kLossBonusLevels);
    for (grim::u32 t : {0u, 1u, h.seal_start_tick, h.seal_start_tick + 1000u, 0xFFFFFFFFu}) {
        check(game::sunder_hud_seal_progress(h, t) <= h.seal_total);
    }
}

void decode_text(std::string_view text) {
    SunderHud h;
    h.round_number = 4242;
    if (!game::sunder_hud_decode(text, &h)) {
        check(h.round_number == 4242);  // untouched
        return;
    }
    check_hud(h);
}

void round_trip(Bytes& b) {
    SunderState s;
    s.phase = static_cast<game::MatchPhase>(b.u8() % static_cast<grim::u8>(game::MatchPhase::Count));
    s.result = static_cast<game::RoundEndReason>(b.u8() % static_cast<grim::u8>(game::RoundEndReason::Count));
    s.winner = static_cast<grim::u8>(b.u8() % game::kTeamCount);
    s.overtime_index = b.u8();
    s.round_number = static_cast<grim::u16>(b.u32());
    for (grim::u8& v : s.score) v = b.u8();
    for (grim::u8& v : s.loss_level) v = static_cast<grim::u8>(b.u8() % game::kLossBonusLevels);
    s.planter = static_cast<grim::u8>(b.u8() % (game::kMaxPlayers + 1));
    s.sealer = static_cast<grim::u8>(b.u8() % (game::kMaxPlayers + 1));
    s.rift_site = "\0AB"[b.u8() % 3];
    s.phase_end_tick = b.u32();
    s.live_end_tick = b.u32();
    s.rift_end_tick = b.u32();
    s.plant_start_tick = b.u32();
    s.seal_start_tick = b.u32();
    s.seal_progress_base = b.u32();
    s.seal_rate = b.u32();
    game::SunderRules r;
    r.max_rounds = 2u + 2u * (b.u8() % 40u);
    char text[game::kConfigStringLength];
    if (!game::sunder_hud_encode(s, r, game::kTeamNone, text, sizeof(text))) return;
    SunderHud h;
    check(game::sunder_hud_decode(text, &h));
    check_hud(h);
    check(h.phase == s.phase && h.result == s.result && h.winner == s.winner);
    check(h.overtime_index == s.overtime_index && h.round_number == s.round_number);
    for (grim::u8 t = game::kTeamCovenant; t <= game::kTeamWardens; ++t) {  // the string carries the two sides
        check(h.score[t] == s.score[t] && h.loss_level[t] == s.loss_level[t]);
    }
    check(h.planter == s.planter && h.sealer == s.sealer && h.rift_site == s.rift_site);
    check(h.phase_end_tick == s.phase_end_tick && h.live_end_tick == s.live_end_tick);
    check(h.rift_end_tick == s.rift_end_tick && h.seal_start_tick == s.seal_start_tick);
    check(h.seal_progress_base == s.seal_progress_base && h.seal_rate == s.seal_rate);
    check(h.max_rounds == r.max_rounds);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/) {
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 4096) return 0;
    if (data[0] & 0x80) {
        Bytes b{data + 1, size - 1};
        round_trip(b);
        return 0;
    }
    decode_text(std::string_view(reinterpret_cast<const char*>(data + 1), size - 1));
    return 0;
}
