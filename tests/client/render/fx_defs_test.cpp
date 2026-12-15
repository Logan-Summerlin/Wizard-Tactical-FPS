// Sprite and effect definitions: content/sprites/sprites.gdf and
// content/defs/fx.gdf parse without warnings, every effect name used by
// items.gdf and surfaces.gdf resolves, sprite frame selection and UVs, and
// the fx.gdf parser's rules (defaults, validation, last match wins). CPU only.
#include <doctest.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "engine/render/fx_defs.h"
#include "engine/render/sprite.h"
#include "test_support.h"

using namespace grim;

namespace {

std::string read_text(const char* rel) {
    std::ifstream f(grim_test::source_path(rel), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

// Whitespace tokens with // comments removed.
std::vector<std::string> tokens(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            while (i < text.size() && text[i] != '\n') ++i;
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool is_identifier(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return !(s[0] >= '0' && s[0] <= '9');
}

// Effect names referenced by a gameplay definition file:
//   cast_fx <fx>, impact_fx <fx>, fx <fx> (on_hit lists),
//   tracer { beam <fx> ... }, projectile_fx { ... trail <fx> }.
std::set<std::string> referenced_effects(const std::string& text) {
    const std::vector<std::string> t = tokens(text);
    std::set<std::string> out;
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        const std::string& k = t[i];
        const std::string& v = t[i + 1];
        if (!is_identifier(v) || v == "none") continue;
        if (k == "cast_fx" || k == "impact_fx" || k == "fx") out.insert(v);
        if (k == "beam" && i >= 2 && t[i - 1] == "{" && t[i - 2] == "tracer") out.insert(v);
        if (k == "trail") out.insert(v);  // "trail { ... }" (sniper linger) is skipped by is_identifier
    }
    return out;
}

// Sprite names referenced: sprite <name>, decal <name>.
std::set<std::string> referenced_sprites(const std::string& text) {
    const std::vector<std::string> t = tokens(text);
    std::set<std::string> out;
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        if ((t[i] == "sprite" || t[i] == "decal") && is_identifier(t[i + 1]) && t[i + 1] != "none")
            out.insert(t[i + 1]);
    }
    return out;
}

void load_content_sprites() {
    const std::string text = read_text("content/sprites/sprites.gdf");
    REQUIRE_FALSE(text.empty());
    u32 warnings = 99;
    const Status st = sprite_defs_parse(text, "sprites.gdf", false, &warnings);
    REQUIRE(st.ok());
    CHECK(warnings == 0);
}

void load_content_fx() {
    load_content_sprites();
    const std::string text = read_text("content/defs/fx.gdf");
    REQUIRE_FALSE(text.empty());
    u32 warnings = 99;
    const Status st = fx_defs_parse(text, "fx.gdf", &warnings);
    REQUIRE(st.ok());
    CHECK(warnings == 0);
}

bool approx(f32 a, f32 b, f32 eps = 1e-5f) { return std::fabs(a - b) <= eps; }

}  // namespace

TEST_CASE("sprites.gdf parses and resolves names") {
    load_content_sprites();
    CHECK(sprite_def_count() >= 13);
    const SpriteId fireball = sprite_find("fireball");
    REQUIRE(fireball != kSpriteNone);
    const SpriteDef* d = sprite_def(fireball);
    REQUIRE(d != nullptr);
    CHECK(d->frames == 8);
    CHECK(d->columns == 8);
    CHECK(d->rows == 1);
    CHECK(d->frame_width == 64);
    CHECK(d->loop);
    CHECK(d->render == SpriteRender::Additive);
    CHECK_FALSE(d->texture_handle.valid());  // load_textures = false
    CHECK(sprite_find("FIREBALL") == fireball);
    CHECK(sprite_find("no_such_sprite") == kSpriteNone);
    CHECK(sprite_def(kSpriteNone) == nullptr);
    const SpriteDef* glow = sprite_def(sprite_find("glow_soft"));
    REQUIRE(glow != nullptr);
    CHECK(glow->render == SpriteRender::Glow);
}

TEST_CASE("sprite frame selection") {
    SpriteDef loop;
    loop.frames = 8;
    loop.fps = 10.0f;
    loop.loop = true;
    CHECK(sprite_frame_at(loop, 0.0f) == 0);
    CHECK(sprite_frame_at(loop, 0.05f) == 0);
    CHECK(sprite_frame_at(loop, 0.15f) == 1);
    CHECK(sprite_frame_at(loop, 0.79f) == 7);
    CHECK(sprite_frame_at(loop, 0.81f) == 0);  // wraps
    CHECK(sprite_frame_at(loop, 1.25f) == 4);
    CHECK(sprite_frame_at(loop, -1.0f) == 0);
    CHECK(sprite_frame_at(loop, std::nanf("")) == 0);
    CHECK(sprite_duration(loop) == 0.0f);  // loops have no end

    SpriteDef once = loop;
    once.loop = false;
    CHECK(sprite_frame_at(once, 0.35f) == 3);
    CHECK(sprite_frame_at(once, 0.95f) == 7);  // holds the last frame
    CHECK(sprite_frame_at(once, 100.0f) == 7);
    CHECK(sprite_frame_at(once, 1.0e12f) == 7);  // no overflow
    CHECK(approx(sprite_duration(once), 0.8f));

    SpriteDef still = loop;
    still.fps = 0.0f;
    CHECK(sprite_frame_at(still, 3.0f) == 0);
    CHECK(sprite_duration(still) == 0.0f);

    SpriteDef single;
    single.frames = 1;
    single.fps = 30.0f;
    CHECK(sprite_frame_at(single, 3.0f) == 0);
}

TEST_CASE("sprite frame UVs") {
    SpriteDef sheet;
    sheet.frames = 16;
    sheet.columns = 4;
    sheet.rows = 4;
    sheet.frame_width = 64;
    sheet.frame_height = 64;
    Vec2 a, b;
    sprite_frame_uv(sheet, 0, &a, &b);
    const f32 half_texel = 0.5f / 256.0f;
    CHECK(approx(a.x, half_texel));
    CHECK(approx(a.y, half_texel));
    CHECK(approx(b.x, 0.25f - half_texel));
    CHECK(approx(b.y, 0.25f - half_texel));
    sprite_frame_uv(sheet, 6, &a, &b);  // column 2, row 1
    CHECK(approx(a.x, 0.5f + half_texel));
    CHECK(approx(a.y, 0.25f + half_texel));
    CHECK(approx(b.x, 0.75f - half_texel));
    CHECK(approx(b.y, 0.5f - half_texel));
    sprite_frame_uv(sheet, 99, &a, &b);  // clamped to the last frame
    CHECK(approx(a.x, 0.75f + half_texel));
    CHECK(approx(a.y, 0.75f + half_texel));
}

TEST_CASE("SpriteByName follows the sprite table: unknown, found after a load, gone after a clear") {
    sprite_defs_clear();
    SpriteByName fallback{"good"};
    CHECK(fallback.get() == kSpriteNone);
    REQUIRE(sprite_defs_parse("sprite other {\n texture \"sprites/o\"\n}\nsprite good {\n texture \"sprites/a\"\n}\n",
                              "test.gdf", false)
                .ok());
    CHECK(fallback.get() == sprite_find("good"));
    CHECK(fallback.get() != kSpriteNone);
    sprite_defs_clear();
    CHECK(fallback.get() == kSpriteNone);
}

TEST_CASE("sprite definition parser validation") {
    u32 warnings = 0;
    const char* text =
        "sprite good {\n texture \"sprites/a\"\n frames 4\n columns 2\n rows 2\n frame_size 32 16\n fps 8\n"
        " loop false\n render alpha\n orientation axial\n usage beam\n}\n"
        "sprite bad_render {\n texture \"sprites/b\"\n render sparkly\n}\n";
    REQUIRE(sprite_defs_parse(text, "test.gdf", false, &warnings).ok());
    CHECK(warnings >= 1);
    const SpriteDef* g = sprite_def(sprite_find("good"));
    REQUIRE(g != nullptr);
    CHECK(g->frames == 4);
    CHECK(g->frame_width == 32);
    CHECK(g->frame_height == 16);
    CHECK(g->render == SpriteRender::Alpha);
    CHECK(g->orientation == SpriteOrientation::Axial);
    CHECK(g->usage == SpriteUsage::Beam);
    CHECK(approx(sprite_duration(*g), 0.5f));
    // Restore the content table for the other tests in this binary.
    load_content_sprites();
}

TEST_CASE("fx.gdf parses without warnings and covers every referenced effect") {
    load_content_fx();
    CHECK(fx_def_count() >= 30);

    // Every effect name used by the gameplay definitions resolves.
    std::set<std::string> names = referenced_effects(read_text("content/defs/items.gdf"));
    const std::set<std::string> surf = referenced_effects(read_text("content/defs/surfaces.gdf"));
    names.insert(surf.begin(), surf.end());
    CHECK(names.size() >= 20);
    for (const std::string& n : names) {
        INFO("effect referenced by items.gdf/surfaces.gdf: " << n);
        CHECK(fx_find(n) != kFxNone);
    }
    // The documented kit names (PROJECT_PLAN 10.3 / 15.5) are all present.
    for (const char* n :
         {"fire_cast",       "fireball",       "ember",        "explosion_fire", "scorch",        "storm_cast",
          "storm_bolt",      "bolt_impact",    "hex_cast",     "arcane_cast",    "hex_bolt",      "arcane_bolt",
          "chain_lightning", "void_trail",     "void_impact",  "frost_impact",   "censer_flames", "gale_blast",
          "pixel",           "impact_generic", "impact_stone", "impact_wood",    "impact_metal",  "impact_dirt",
          "impact_plaster",  "impact_glass",   "impact_water", "dust_land",      "footstep_dust", "spawn_flash"}) {
        INFO(n);
        CHECK(fx_find(n) != kFxNone);
    }
    // Every sprite name used by the gameplay definitions exists.
    std::set<std::string> sprites = referenced_sprites(read_text("content/defs/items.gdf"));
    const std::set<std::string> ss = referenced_sprites(read_text("content/defs/surfaces.gdf"));
    sprites.insert(ss.begin(), ss.end());
    for (const std::string& n : sprites) {
        INFO("sprite referenced by items.gdf/surfaces.gdf: " << n);
        CHECK(sprite_find(n) != kSpriteNone);
    }
    // Every component of every effect is valid.
    for (u32 i = 0; i < fx_def_count(); ++i) {
        const FxDef* d = fx_def(static_cast<FxId>(i));
        REQUIRE(d != nullptr);
        INFO(d->name);
        CHECK(d->component_count > 0);
        CHECK(d->component_count <= kMaxFxComponentsPerEffect);
        for (u32 c = 0; c < d->component_count; ++c) {
            const FxComponentDef* comp = fx_component(d->first_component + c);
            REQUIRE(comp != nullptr);
            if (comp->type == FxComponentType::Sprite || comp->type == FxComponentType::Decal) {
                CHECK(comp->sprite != kSpriteNone);
            }
        }
    }
}

TEST_CASE("fx.gdf authored kits") {
    load_content_fx();
    // Gameplay flags: the projectile, its explosion and the bolt are gameplay
    // (never thinned by r_particle_density); the cast flares are cosmetic.
    const FxDef* fireball = fx_def(fx_find("fireball"));
    REQUIRE(fireball != nullptr);
    CHECK(fireball->gameplay);
    CHECK(fireball->persistent);  // follows the projectile until fx_stop
    const FxDef* expl = fx_def(fx_find("explosion_fire"));
    REQUIRE(expl != nullptr);
    CHECK(expl->gameplay);
    CHECK_FALSE(expl->persistent);
    CHECK(expl->duration > 0.3f);
    bool has_decal = false, has_dlight = false, has_shake = false, has_glow = false;
    for (u32 c = 0; c < expl->component_count; ++c) {
        const FxComponentDef* comp = fx_component(expl->first_component + c);
        has_decal |= comp->type == FxComponentType::Decal;
        has_dlight |= comp->type == FxComponentType::DLight;
        has_shake |= comp->type == FxComponentType::Shake;
        has_glow |= comp->type == FxComponentType::Glow;
        if (comp->type == FxComponentType::DLight) CHECK(comp->light_radius > 200.0f);
    }
    CHECK(has_decal);
    CHECK(has_dlight);
    CHECK(has_shake);
    CHECK(has_glow);
    const FxDef* bolt = fx_def(fx_find("storm_bolt"));
    REQUIRE(bolt != nullptr);
    CHECK(bolt->gameplay);
    u32 beams = 0, gameplay_beams = 0;
    for (u32 c = 0; c < bolt->component_count; ++c) {
        const FxComponentDef* comp = fx_component(bolt->first_component + c);
        if (comp->type != FxComponentType::Beam) continue;
        ++beams;
        CHECK(comp->noise_rate == doctest::Approx(20.0f));  // 20 Hz re-randomisation (6.7)
        // The gameplay beam keeps the 2 px readability floor; the cosmetic
        // inner core may be thinner.
        if (comp->gameplay) {
            CHECK(comp->min_pixels >= 2.0f);
            ++gameplay_beams;
        }
    }
    CHECK(beams >= 1);
    CHECK(gameplay_beams >= 1);
    const FxDef* cast = fx_def(fx_find("fire_cast"));
    REQUIRE(cast != nullptr);
    CHECK_FALSE(cast->gameplay);
    CHECK_FALSE(cast->persistent);
    // Placeholders are flagged.
    const FxDef* hex = fx_def(fx_find("hex_cast"));
    REQUIRE(hex != nullptr);
    CHECK(hex->placeholder);
}

TEST_CASE("fx parser defaults, validation and last match wins") {
    load_content_sprites();
    const char* text =
        "effect one {\n"
        "    gameplay true\n"
        "    sprite { sprite fireball }\n"
        "    particles { sprite spark  count 10  cosmetic true }\n"
        "    particles { pixel true  rate 30 }\n"
        "    dlight { color 1 0.5 0.25  radius 200 100  intensity 2  flags [ viewmodel no_world ] }\n"
        "    sound \"weapons/boom\"\n"
        "}\n"
        "effect broken {\n"
        "    sprite { sprite no_such_sprite }\n"
        "    dlight { color 1 1 1 }\n"
        "    particles { sprite spark }\n"
        "    wobble { }\n"
        "}\n"
        "effect one {\n"
        "    glow { size 10 }\n"
        "}\n"
        "thing x { }\n";
    u32 warnings = 0;
    REQUIRE(fx_defs_parse(text, "test_fx.gdf", &warnings).ok());
    // unknown sprite + ignored sprite component, dlight without radius,
    // particles without count/rate, unknown key, empty effect, unknown statement.
    CHECK(warnings >= 6);
    CHECK(fx_def_count() == 3);
    // The second "one" wins.
    const FxId one = fx_find("one");
    REQUIRE(one != kFxNone);
    CHECK(one == 2);
    const FxDef* second = fx_def(one);
    REQUIRE(second->component_count == 1);
    CHECK(fx_component(second->first_component)->type == FxComponentType::Glow);
    CHECK_FALSE(second->gameplay);

    // The first "one": defaults and propagation of the gameplay flag.
    const FxDef* first = fx_def(0);
    REQUIRE(first != nullptr);
    CHECK(first->gameplay);
    REQUIRE(first->component_count == 5);
    const FxComponentDef* spr = fx_component(first->first_component + 0);
    CHECK(spr->type == FxComponentType::Sprite);
    CHECK(spr->gameplay);
    CHECK(spr->sprite == sprite_find("fireball"));
    const FxComponentDef* cosmetic = fx_component(first->first_component + 1);
    CHECK(cosmetic->type == FxComponentType::Particles);
    CHECK(cosmetic->count == 10);
    CHECK(cosmetic->cosmetic);
    CHECK_FALSE(cosmetic->gameplay);  // opted out of the gameplay flag
    const FxComponentDef* pix = fx_component(first->first_component + 2);
    CHECK(pix->pixel);
    CHECK(pix->rate == doctest::Approx(30.0f));
    CHECK(pix->gameplay);
    const FxComponentDef* dl = fx_component(first->first_component + 3);
    CHECK(dl->type == FxComponentType::DLight);
    CHECK(dl->light_radius == doctest::Approx(200.0f));
    CHECK(dl->light_radius_end == doctest::Approx(100.0f));
    CHECK(dl->intensity == doctest::Approx(2.0f));
    CHECK(dl->color.y == doctest::Approx(0.5f));
    const FxComponentDef* snd = fx_component(first->first_component + 4);
    CHECK(snd->type == FxComponentType::Sound);
    CHECK(std::string(snd->sound) == "weapons/boom");
    // A looping sprite, a continuous emitter (rate) or a light without a
    // duration make the effect persistent (alive until fx_stop).
    CHECK(first->persistent);

    const FxDef* broken = fx_def(fx_find("broken"));
    REQUIRE(broken != nullptr);
    CHECK(broken->component_count == 0);
    CHECK(fx_find("no_such_effect") == kFxNone);
    CHECK(fx_def(kFxNone) == nullptr);
    CHECK(std::string(fx_component_type_name(FxComponentType::Beam)) == "beam");
}
