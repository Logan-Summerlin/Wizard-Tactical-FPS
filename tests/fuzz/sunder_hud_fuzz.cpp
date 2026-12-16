// Fuzz target: the Sunder mode config strings a client decodes from the
// server: the HUD string (game/shared/sunder.h, kCsModeState) and the buy
// menu (game/shared/buy_menu.h, kCsBuyMenu).
//
// Input, four forms by the first byte:
//   bit 7 clear, bit 6 clear  the rest is the config string text for sunder_hud_decode;
//   bit 7 set,   bit 6 clear  the rest fills a SunderState (bytes picked into valid
//                             values), which is encoded and decoded back;
//   bit 7 clear, bit 6 set    the rest is lines: the first kCsMaxBuyMenu fill the
//                             kCsBuyMenu strings, the next ones the kCsItems names
//                             (1, 2, ...), for buy_menu_decode;
//   bit 7 set,   bit 6 set    the rest picks a BuyMenu (built-in item names and
//                             unknown ones), which is written and decoded back.
// Checks: a decoded HUD has every enum and slot in range, a site of 0, 'A'
// or 'B', a loss level below kLossBonusLevels, and a Seal progress that never
// exceeds the Seal total at any tick; a failed decode leaves the output
// untouched; an encoded state decodes to the same phase, round, scores,
// timers and channels. A decoded buy menu has at most kBuyMenuCategories
// categories of at most kBuyMenuItems non-empty entries, each one a kCsItems
// name; a written menu decodes to itself without the unknown items.
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "game/shared/buy_menu.h"
#include "game/shared/config_strings.h"
#include "game/shared/items.h"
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

// ---- Buy menu (kCsBuyMenu) ------------------------------------------------------------------------

bool is_item_name(const game::ConfigStrings& cs, std::string_view name) {
    for (grim::u32 i = 1; i < game::kCsMaxItems; ++i) {
        if (cs.get(game::kCsItems + i) == name) return true;
    }
    return false;
}

void decode_buy_menu(std::string_view text) {
    game::ConfigStrings cs;
    grim::u32 line = 0;
    while (!text.empty()) {
        const grim::usize nl = text.find('\n');
        const std::string_view part = text.substr(0, nl);
        if (line < game::kCsMaxBuyMenu) {
            cs.set(game::kCsBuyMenu + line, part);
        } else if (line - game::kCsMaxBuyMenu + 1 < game::kCsMaxItems) {
            cs.set(game::kCsItems + line - game::kCsMaxBuyMenu + 1, part);
        }
        ++line;
        text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    }
    game::BuyMenu m;
    m.count = 4242;
    if (!game::buy_menu_decode(cs, &m)) {
        check(m.count == 4242);  // untouched
        return;
    }
    check(m.count <= game::kBuyMenuCategories);
    for (grim::u32 c = 0; c < m.count; ++c) {
        const game::BuyMenuCategory& cat = m.categories[c];
        check(!cat.name.empty() && cat.count <= game::kBuyMenuItems);
        for (grim::u32 i = 0; i < cat.count; ++i) check(!cat.items[i].empty() && is_item_name(cs, cat.items[i]));
    }
}

void round_trip_buy_menu(Bytes& b) {
    static game::ItemTable table;
    static const game::ItemTable* items = [] {
        table.load_builtin();
        return &table;
    }();
    game::ConfigStrings cs;
    for (grim::u32 i = 0; i < items->count(); ++i) cs.set(game::kCsItems + i + 1, items->at(i).name.view());
    game::BuyMenu menu;
    game::BuyMenu expected;
    menu.count = 1u + b.u8() % game::kBuyMenuCategories;
    expected.count = menu.count;
    for (grim::u32 c = 0; c < menu.count; ++c) {
        game::BuyMenuCategory& cat = menu.categories[c];
        game::BuyMenuCategory& want = expected.categories[c];
        cat.name.assign("cat");
        cat.name.append_format("%u", b.u8());
        want.name = cat.name;
        cat.count = b.u8() % (game::kBuyMenuItems + 1);
        for (grim::u32 i = 0; i < cat.count; ++i) {
            const grim::u32 pick = b.u8() % (items->count() + 1);
            cat.items[i].assign(pick < items->count() ? items->at(pick).name.view() : std::string_view("no_such_item"));
            if (pick < items->count()) want.items[want.count++] = cat.items[i];
        }
    }
    game::buy_menu_write(&menu, *items, cs);
    game::BuyMenu got;
    check(game::buy_menu_decode(cs, &got));
    check(got.count == expected.count);
    for (grim::u32 c = 0; c < got.count; ++c) {
        check(got.categories[c].name.view() == expected.categories[c].name.view());
        check(got.categories[c].count == expected.categories[c].count);
        for (grim::u32 i = 0; i < got.categories[c].count; ++i) {
            check(got.categories[c].items[i].view() == expected.categories[c].items[i].view());
        }
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/) {
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 4096) return 0;
    if (data[0] & 0x40) {
        Bytes b{data + 1, size - 1};
        if (data[0] & 0x80) {
            round_trip_buy_menu(b);
        } else {
            decode_buy_menu(std::string_view(reinterpret_cast<const char*>(data + 1), size - 1));
        }
        return 0;
    }
    if (data[0] & 0x80) {
        Bytes b{data + 1, size - 1};
        round_trip(b);
        return 0;
    }
    decode_text(std::string_view(reinterpret_cast<const char*>(data + 1), size - 1));
    return 0;
}
