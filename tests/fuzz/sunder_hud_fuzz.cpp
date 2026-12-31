// Fuzz target: the Sunder mode config strings a client decodes from the server: the HUD string (game/shared/sunder.h,
// kCsModeState) and the buy menu (game/shared/buy_menu.h, kCsBuyMenu with kCsItems). Input: a form byte (0x40: buy menu;
// 0x80: bytes for a state to write and decode), then the text (buy menu: one string per line) or the bytes.
#include "game/shared/buy_menu.h"
#include "game/shared/config_strings.h"
#include "game/shared/items.h"
#include "game/shared/sunder.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

// Big-endian words, zeros past the end (the corpus depends on this layout).
struct Bytes {
    std::string_view data;
    u8 byte() {
        const u8 v = data.empty() ? u8{0} : static_cast<u8>(data[0]);
        data.remove_prefix(data.empty() ? 0 : 1);
        return v;
    }
    u8 below(u32 n) { return static_cast<u8>(byte() % n); }
    u32 word() {
        u32 v = 0;
        for (int k = 0; k < 4; ++k) v = (v << 8) | byte();
        return v;
    }
};

void check_hud(const SunderHud& h) {
    check(h.phase < MatchPhase::Count && h.result < RoundEndReason::Count);
    check(h.winner < kTeamCount && h.match_winner < kTeamCount);
    for (const u8 who : {h.planter, h.sealer}) check(who <= kMaxPlayers || who == kHudSomeone);
    check(h.rift_site == 0 || h.rift_site == 'A' || h.rift_site == 'B');
    for (const u8 l : h.loss_level) check(l < kLossBonusLevels);
    for (const u32 t : {0u, 1u, h.seal_start_tick, h.seal_start_tick + 1000u, 0xFFFFFFFFu}) {
        check(sunder_hud_seal_progress(h, t) <= h.seal_total);
    }
}

void decode_hud(std::string_view text) {
    SunderHud h;
    h.round_number = 4242;
    const bool ok = sunder_hud_decode(text, &h);
    if (ok) {
        check_hud(h);
    } else {
        check(h.round_number == 4242);  // untouched
    }
    // In the words of a team: the same round, and nothing about the other side's channel.
    for (u8 team = 0; team < kTeamCount; ++team) {
        grim::FixedString<kConfigStringLength> said;
        const bool told = sunder_hud_for_team(text, team, said);
        check(!told || ok);
        SunderHud t;
        if (!told) continue;
        check(sunder_hud_decode(said.view(), &t) && t.phase == h.phase && t.round_number == h.round_number);
        check(team == kTeamCovenant || ((t.planter == 0 || t.planter == kHudSomeone) && t.plant_start_tick == 0));
        check(team == kTeamWardens || ((t.sealer == 0 || t.sealer == kHudSomeone) && t.seal_rate == 0));
    }
}

void round_trip_hud(Bytes in) {
    SunderState s;
    s.phase = static_cast<MatchPhase>(in.below(static_cast<u32>(MatchPhase::Count)));
    s.result = static_cast<RoundEndReason>(in.below(static_cast<u32>(RoundEndReason::Count)));
    s.winner = in.below(kTeamCount);
    s.overtime_index = in.byte();
    s.round_number = static_cast<u16>(in.word());
    for (u8& v : s.score) v = in.byte();
    for (u8& v : s.loss_level) v = in.below(kLossBonusLevels);
    s.planter = in.below(kMaxPlayers + 1);
    s.sealer = in.below(kMaxPlayers + 1);
    s.rift_site = "\0AB"[in.below(3)];
    for (u32* v : {&s.phase_end_tick, &s.live_end_tick, &s.rift_end_tick, &s.plant_start_tick, &s.seal_start_tick,
                   &s.seal_progress_base, &s.seal_rate}) {
        *v = in.word();
    }
    SunderRules r;
    r.max_rounds = 2u + 2u * in.below(40);
    char text[kConfigStringLength];
    if (!sunder_hud_encode(s, r, kTeamNone, text, sizeof(text))) return;
    SunderHud h;
    check(sunder_hud_decode(text, &h));
    check_hud(h);
    check(h.phase == s.phase && h.result == s.result && h.winner == s.winner);
    check(h.overtime_index == s.overtime_index && h.round_number == s.round_number);
    for (u8 t = kTeamCovenant; t <= kTeamWardens; ++t) {  // the string carries the two sides
        check(h.score[t] == s.score[t] && h.loss_level[t] == s.loss_level[t]);
    }
    check(h.planter == s.planter && h.sealer == s.sealer && h.rift_site == s.rift_site);
    check(h.phase_end_tick == s.phase_end_tick && h.live_end_tick == s.live_end_tick);
    check(h.rift_end_tick == s.rift_end_tick && h.seal_start_tick == s.seal_start_tick);
    check(h.seal_progress_base == s.seal_progress_base && h.seal_rate == s.seal_rate);
    check(h.max_rounds == r.max_rounds);
}

bool is_item_name(const ConfigStrings& cs, std::string_view name) {
    for (u32 i = 1; i < kCsMaxItems; ++i) {
        if (cs.get(kCsItems + i) == name) return true;
    }
    return false;
}

void decode_buy_menu(std::string_view text) {
    ConfigStrings cs;
    for (u32 line = 0; !text.empty(); ++line) {
        const std::string_view part = next_part(text, '\n');
        if (line < kCsMaxBuyMenu) {
            cs.set(kCsBuyMenu + line, part);
        } else if (line - kCsMaxBuyMenu + 1 < kCsMaxItems) {
            cs.set(kCsItems + line - kCsMaxBuyMenu + 1, part);
        }
    }
    BuyMenu m;
    m.count = 4242;
    if (!buy_menu_decode(cs, &m)) {
        check(m.count == 4242);  // untouched
        return;
    }
    check(m.count <= kBuyMenuCategories);
    for (u32 c = 0; c < m.count; ++c) {
        const BuyMenuCategory& cat = m.categories[c];
        check(!cat.name.empty() && cat.count <= kBuyMenuItems);
        for (u32 i = 0; i < cat.count; ++i) check(!cat.items[i].empty() && is_item_name(cs, cat.items[i]));
    }
}

// Items that do not exist are left out of the written menu.
void round_trip_buy_menu(Bytes in) {
    static ItemTable items;
    if (items.count() == 0) items.load_builtin();
    ConfigStrings cs;
    for (u32 i = 0; i < items.count(); ++i) cs.set(kCsItems + i + 1, items.at(i).name.view());
    BuyMenu menu;
    BuyMenu want;
    want.count = menu.count = 1u + in.below(kBuyMenuCategories);
    for (u32 c = 0; c < menu.count; ++c) {
        BuyMenuCategory& cat = menu.categories[c];
        cat.name.append_format("cat%u", in.byte());
        cat.count = in.below(kBuyMenuItems + 1);
        want.categories[c].name = cat.name;
        for (u32 i = 0; i < cat.count; ++i) {
            const u32 pick = in.below(items.count() + 1);
            cat.items[i].assign(pick < items.count() ? items.at(pick).name.view() : std::string_view("no_such_item"));
            if (pick < items.count()) want.categories[c].items[want.categories[c].count++] = cat.items[i];
        }
    }
    buy_menu_write(&menu, items, cs);
    BuyMenu got;
    check(buy_menu_decode(cs, &got) && got.count == want.count);
    for (u32 c = 0; c < got.count; ++c) {
        const BuyMenuCategory& a = got.categories[c];
        const BuyMenuCategory& b = want.categories[c];
        check(a.name.view() == b.name.view() && a.count == b.count);
        for (u32 i = 0; i < a.count; ++i) check(a.items[i].view() == b.items[i].view());
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 4096) return 0;
    const std::string_view rest = as_text(data + 1, size - 1);
    switch (data[0] & 0xC0) {
        case 0x00: decode_hud(rest); break;
        case 0x40: decode_buy_menu(rest); break;
        case 0x80: round_trip_hud(Bytes{rest}); break;
        default: round_trip_buy_menu(Bytes{rest}); break;
    }
    return 0;
}
