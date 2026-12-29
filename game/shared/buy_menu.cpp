// The buy menu config strings (see buy_menu.h).
#include "game/shared/buy_menu.h"

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "game/shared/items.h"

namespace game {

namespace {

bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

// The next space-separated token of `text` from `*pos` (empty at the end).
std::string_view next_token(std::string_view text, usize* pos) {
    usize i = *pos;
    while (i < text.size() && text[i] == ' ') ++i;
    const usize start = i;
    while (i < text.size() && text[i] != ' ') ++i;
    *pos = i;
    return text.substr(start, i - start);
}

bool decode_category(std::string_view text, const ConfigStrings& cs, BuyMenuCategory* out) {
    usize pos = 0;
    const std::string_view name = next_token(text, &pos);
    if (name.empty() || name.size() > BuyMenuName::capacity()) return false;
    for (char c : name) {
        if (!name_char(c)) return false;
    }
    BuyMenuCategory cat;
    cat.name.assign(name);
    for (std::string_view tok = next_token(text, &pos); !tok.empty(); tok = next_token(text, &pos)) {
        u32 id = 0;
        if (cat.count >= kBuyMenuItems || !grim::parse_u32(tok, &id) || id == 0 || id >= kCsMaxItems) return false;
        const std::string_view item = cs.get(kCsItems + id);
        if (item.empty() || item.size() > BuyMenuName::capacity()) return false;
        cat.items[cat.count++].assign(item);
    }
    *out = cat;
    return true;
}

}  // namespace

void buy_menu_write(const BuyMenu* menu, const ItemTable& items, ConfigStrings& cs) {
    for (u32 c = 0; c < kCsMaxBuyMenu; ++c) {
        if (!menu || c >= menu->count) {
            cs.set(kCsBuyMenu + c, "");
            continue;
        }
        const BuyMenuCategory& cat = menu->categories[c];
        grim::FixedString<kConfigStringLength> text(cat.name.view());
        for (u32 i = 0; i < cat.count; ++i) {
            const i32 id = items.find_id(cat.items[i].view());
            if (id < 0 || static_cast<u32>(id) + 1 >= kCsMaxItems) {
                grim::log_warn("buy menu %s: no item '%s'", cat.name.c_str(), cat.items[i].c_str());
                continue;
            }
            text.append_format(" %d", id + 1);
        }
        cs.set(kCsBuyMenu + c, text.view());
    }
}

bool buy_menu_decode(const ConfigStrings& cs, BuyMenu* out) {
    BuyMenu menu;
    for (u32 c = 0; c < kCsMaxBuyMenu; ++c) {
        const std::string_view text = cs.get(kCsBuyMenu + c);
        if (text.empty()) break;
        if (!decode_category(text, cs, &menu.categories[menu.count])) return false;
        ++menu.count;
    }
    *out = menu;
    return true;
}

}  // namespace game
