// Archetypes in the game client (MVP M8; docs/design/archetypes.md, client.md 9):
// the signature slot of the HUD (the key, the name, the charges), the Marked
// warning with a tether toward where the curse came from, the feedback of the
// signature events (refunded, Soul Siphon, a refused pick; cl_view plays the
// dry-fire click of a refused cast), and the player's own
// pick (cl_archetype), sent as the `archetype` command when the player first
// appears in a match with archetypes on.
#include <cmath>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/string_util.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/shared/effect_events.h"
#include "game/shared/status.h"

namespace game {

grim::Cvar cl_archetype("cl_archetype", "auto", grim::CVAR_ARCHIVE,
                        "Your archetype when archetypes are on: auto, wizard or warlock (sent as `archetype`)");

namespace {

using grim::rgba8;
using grim::Rgba8;

constexpr f32 kMessageSeconds = 2.5f;

struct ArchetypeHudState {
    Vec3 marked_from;          // where the Hex Mark on us was cast (the tether)
    f32 heal_time = 0.0f;      // Soul Siphon "+15" fades
    f32 heal_amount = 0.0f;
    const ConfigStrings* sent_cs = nullptr;  // the gamestate the pick was sent for
    u32 sent_serial = 0;
};

ArchetypeHudState& as() {
    static ArchetypeHudState s;
    return s;
}

Rgba8 school_color(SpellSchool school) {
    switch (school) {
        case SpellSchool::Arcane: return rgba8(190, 130, 255);
        case SpellSchool::Death: return rgba8(150, 230, 100);
        default: return rgba8(230, 220, 190);
    }
}

// The key bound to the signature, for the HUD ("Q").
void signature_key(char* out, usize capacity) {
    grim::Key key{};
    const char* name = binds_find("+spell", &key, 1) > 0 ? grim::key_name(key) : nullptr;
    grim::str_format(out, capacity, "%s", name && *name ? name : "?");
    for (char* c = out; *c; ++c) {
        if (*c >= 'a' && *c <= 'z') *c = static_cast<char>(*c - 'a' + 'A');
    }
}

}  // namespace

bool cl_archetype_state(const ConfigStrings& cs, u32 slot, u8* archetype, u8* charges) {
    const std::string_view text = cs.get(kCsArchetypes);
    if (slot >= kMaxPlayers || text.size() < (slot + 1u) * 2u) return false;
    const char a = text[slot * 2];
    const char c = text[slot * 2 + 1];
    if (a < '0' || a > '9' || c < '0' || c > '9') return false;
    *archetype = static_cast<u8>(a - '0');
    *charges = static_cast<u8>(c - '0');
    return true;
}

void archetype_frame(const ClientFrame& frame) {
    ArchetypeHudState& s = as();
    if (!frame.cs || !frame.has_player || frame.cs->get(kCsArchetypes).empty()) return;
    // Once per gamestate: the server applies it when picks are open (warmup, the countdown...).
    if (s.sent_cs == frame.cs && s.sent_serial != 0) return;
    const std::string_view want = cl_archetype.view();
    s.sent_cs = frame.cs;
    s.sent_serial = 1;
    char line[64];
    grim::str_format(line, sizeof(line), "archetype %.*s\n", static_cast<int>(want.size()), want.data());
    grim::cbuf_add_text(line);
}

void hud_archetype_event(const ClientFrame& frame, const GameEvent& e) {
    const bool own = frame.own_entity != 0 && e.entity.index() == frame.own_entity;
    if (!own) return;
    const u32 kind = e.flags & kSpellEvKindMask;
    if (kind == kSpellEvStatus && e.id == kStatusMarked && e.id2 == 0) {
        as().marked_from = e.normal;
        hud_center_message("You are Marked!", kMessageSeconds);
        return;
    }
    if (kind != kSpellEvSignature) return;
    switch (e.iparam) {
        case kSignatureEvRefund: hud_center_message("Hex Mark refunded", kMessageSeconds); break;
        case kSignatureEvPickRefused:
            hud_center_message("Archetype not available (team limit, or not now)", kMessageSeconds);
            break;
        case kSignatureEvHeal:
            as().heal_time = 1.5f;
            as().heal_amount = e.fparam;
            break;
        default: break;
    }
}

void hud_archetype_draw(const ClientFrame& frame, f32 cw, f32 ch, f32 dt) {
    ArchetypeHudState& s = as();
    s.heal_time = grim::max(0.0f, s.heal_time - dt);
    if (!frame.cs || !frame.has_player) return;
    const PlayerState& p = frame.player;
    u8 archetype = 0;
    u8 charges = 0;
    if (!cl_archetype_state(*frame.cs, p.slot, &archetype, &charges) || archetype == 0) return;
    const ArchetypeTable& t = cl_archetypes();
    const ArchetypeDef* a = t.from_player(archetype);
    const SignatureDef* sig = a ? t.signature_of(static_cast<i32>(archetype - 1u)) : nullptr;
    if (!a || !sig) return;
    // The signature slot, bottom centre-left: "[Q] Arcane Barrier" and a pip per charge.
    char key[16];
    signature_key(key, sizeof(key));
    char text[96];
    grim::str_format(text, sizeof(text), "[%s] %s", key, sig->display_name.c_str());
    const Rgba8 color = charges > 0 && p.alive ? school_color(sig->school) : rgba8(120, 120, 120);
    const f32 x = 190.0f;
    const f32 y = ch - 28.0f;
    hud_text(hud_font_ui(), x, y - 4.0f, a->display_name.view(), rgba8(200, 190, 170));
    hud_text(hud_font_ui(), x, y + 8.0f, text, color);
    for (u32 i = 0; i < charges && i < 4; ++i) hud_bar(x + static_cast<f32>(i) * 8.0f, y + 20.0f, 6.0f, 4.0f, 1.0f, color);
    if (s.heal_time > 0.0f) {
        grim::str_format(text, sizeof(text), "+%.0f", static_cast<f64>(s.heal_amount));
        hud_text(hud_font_big(), 24.0f, y - 22.0f, text,
                 grim::with_alpha(rgba8(140, 255, 120), static_cast<u8>(255.0f * grim::min(1.0f, s.heal_time))));
    }
    // Holding the Barrier's key: the hint (the ghost is drawn in the world).
    if (sig->delivery == SignatureDelivery::Barrier && charges > 0 && p.alive && cl_button_down(kClSpell)) {
        hud_text_center(hud_font_ui(), cw * 0.5f, ch * 0.5f + 30.0f, "release to raise the Barrier",
                        school_color(sig->school));
    }
    // Marked: a warning and an arrow toward where the bolt came from.
    if (p.alive && status_active(p.status_end_tick, kStatusMarked, frame.server_tick)) {
        const f32 left = static_cast<f32>(p.status_end_tick[kStatusMarked] - frame.server_tick) * grim::kTickSecondsF;
        grim::str_format(text, sizeof(text), "MARKED %.1f", static_cast<f64>(left));
        hud_text_center(hud_font_big(), cw * 0.5f, 52.0f, text, rgba8(150, 255, 110));
        const Vec3 to = s.marked_from - frame.player_origin;
        const f32 yaw = grim::det_atan2(to.y, to.x) * grim::kRadToDeg - frame.view_angles.yaw;
        const f32 r = grim::deg_to_rad(yaw);
        const f32 cx = cw * 0.5f;
        const f32 cy = ch * 0.5f;
        // 0 degrees = straight ahead = up on the screen; positive yaw turns left.
        const f32 ax = cx - std::sin(r) * 60.0f;
        const f32 ay = cy - std::cos(r) * 60.0f;
        hud_bar(ax - 3.0f, ay - 3.0f, 6.0f, 6.0f, 1.0f, rgba8(150, 255, 110));
    }
}

}  // namespace game
