// Sprite and effect definitions (engine/render/sprite.h, fx_defs.h): the content's sprites.gdf and fx.gdf parse without
// warnings and define every name the gameplay definitions use; frame selection and UVs; the parsers' rules.
#include "engine/render/fx_defs.h"

#include <doctest.h>

#include <set>
#include <string>

#include "engine/core/string_util.h"
#include "engine/render/sprite.h"
#include "test_support.h"

using namespace grim;
using doctest::Approx;

namespace {

void load_content_sprites() {
    u32 warnings = 99;
    const std::string text = grim_test::read_source_text("content/sprites/sprites.gdf");
    REQUIRE(sprite_defs_parse(text, "sprites.gdf", false, &warnings).ok());
    CHECK(warnings == 0);
}

void load_content_fx() {
    load_content_sprites();
    u32 warnings = 99;
    REQUIRE(fx_defs_parse(grim_test::read_source_text("content/defs/fx.gdf"), "fx.gdf", &warnings).ok());
    CHECK(warnings == 0);
}

const FxDef& def(const char* name) {
    INFO(name);
    const FxDef* d = fx_def(fx_find(name));
    REQUIRE(d != nullptr);
    return *d;
}

const FxComponentDef& component(const FxDef& d, u32 i) { return *fx_component(d.first_component + i); }

// The effect and sprite names a gameplay definition file refers to.
void collect_references(const char* file, std::set<std::string>* effects, std::set<std::string>* sprites) {
    const std::string text = grim_test::read_source_text(file);
    Tokenizer tokens(text, TokenizerConfig{});
    std::string words[3];  // the last three tokens before `t`
    for (Token t; tokens.next(&t);) {
        const std::string name(t.text);
        const bool is_name = !t.quoted && !t.punctuation && name != "none";
        const std::string& key = words[2];
        if (is_name && (key == "sprite" || key == "decal")) sprites->insert(name);
        if (is_name && (key == "cast_fx" || key == "impact_fx" || key == "fx" || key == "trail")) effects->insert(name);
        if (is_name && key == "beam" && words[1] == "{" && words[0] == "tracer") effects->insert(name);
        words[0] = words[1];
        words[1] = words[2];
        words[2] = name;
    }
}

}  // namespace

TEST_CASE("sprites: content table and lookup") {
    load_content_sprites();
    CHECK(sprite_def_count() >= 13);
    const SpriteId id = sprite_find("fireball");
    const SpriteDef* d = sprite_def(id);
    REQUIRE(d != nullptr);
    CHECK((d->frames == 8 && d->columns == 8 && d->rows == 1 && d->frame_width == 64 && d->loop));
    CHECK(d->render == SpriteRender::Additive);
    CHECK(sprite_find("FIREBALL") == id);
    CHECK(sprite_find("no_such_sprite") == kSpriteNone);
    CHECK(sprite_def(kSpriteNone) == nullptr);
    CHECK(sprite_def(sprite_find("glow_soft"))->render == SpriteRender::Glow);

    // SpriteByName follows the table: found, gone after a clear, found again after a load.
    SpriteByName by_name{"fireball"};
    CHECK(by_name.get() == id);
    sprite_defs_clear();
    CHECK(by_name.get() == kSpriteNone);
    load_content_sprites();
    CHECK(by_name.get() == id);
}

TEST_CASE("sprites: frame selection") {
    SpriteDef loop;
    loop.frames = 8;
    loop.fps = 10.0f;
    loop.loop = true;
    SpriteDef once = loop;
    once.loop = false;
    SpriteDef still = loop;
    still.fps = 0.0f;
    struct Case {
        f32 time;
        u32 loop_frame, once_frame;
    };
    for (const Case& c : {Case{0.0f, 0, 0}, Case{0.05f, 0, 0}, Case{0.15f, 1, 1}, Case{0.79f, 7, 7}, Case{0.81f, 0, 7},
                          Case{1.25f, 4, 7}, Case{-1.0f, 0, 0}, Case{std::nanf(""), 0, 0}}) {
        CAPTURE(c.time);
        CHECK(sprite_frame_at(loop, c.time) == c.loop_frame);
        CHECK(sprite_frame_at(once, c.time) == c.once_frame);
        CHECK(sprite_frame_at(still, c.time) == 0);
    }
    CHECK(sprite_frame_at(once, 1.0e12f) == 7);  // no overflow
    CHECK(sprite_duration(loop) == 0.0f);        // loops have no end
    CHECK(sprite_duration(once) == Approx(0.8f));
    CHECK(sprite_duration(still) == 0.0f);
}

TEST_CASE("sprites: frame UVs keep half a texel from the neighbours") {
    SpriteDef sheet;
    sheet.frames = 16;
    sheet.columns = sheet.rows = 4;
    sheet.frame_width = sheet.frame_height = 64;
    struct Case {
        u32 frame;
        f32 u, v;
    };
    constexpr f32 kHalfTexel = 0.5f / 256.0f;
    for (const Case& c : {Case{0, 0.0f, 0.0f}, Case{6, 0.5f, 0.25f}, Case{99, 0.75f, 0.75f}}) {  // 99: the last frame
        Vec2 a, b;
        sprite_frame_uv(sheet, c.frame, &a, &b);
        CHECK(a.x == Approx(c.u + kHalfTexel));
        CHECK(a.y == Approx(c.v + kHalfTexel));
        CHECK(b.x == Approx(c.u + 0.25f - kHalfTexel));
        CHECK(b.y == Approx(c.v + 0.25f - kHalfTexel));
    }
}

TEST_CASE("sprites: parser fields and warnings") {
    u32 warnings = 0;
    REQUIRE(sprite_defs_parse(R"(
        sprite good {
            texture "sprites/a"
            frames 4
            columns 2
            rows 2
            frame_size 32 16
            loop false
            render alpha
            orientation axial
            usage beam
        }
        sprite bad_render {
            texture "sprites/b"
            render sparkly
        }
    )",
                              "test.gdf", false, &warnings)
                .ok());
    CHECK(warnings >= 1);
    const SpriteDef* g = sprite_def(sprite_find("good"));
    REQUIRE(g != nullptr);
    CHECK((g->frames == 4 && g->frame_width == 32 && g->frame_height == 16 && !g->loop));
    CHECK((g->render == SpriteRender::Alpha && g->orientation == SpriteOrientation::Axial));
    CHECK(g->usage == SpriteUsage::Beam);
    load_content_sprites();
}

TEST_CASE("fx.gdf defines every effect and sprite the gameplay definitions use") {
    load_content_fx();
    std::set<std::string> effects, sprites;
    collect_references("content/defs/items.gdf", &effects, &sprites);
    collect_references("content/defs/surfaces.gdf", &effects, &sprites);
    CHECK(effects.size() >= 20);
    CHECK(sprites.size() >= 1);
    for (const std::string& n : effects) {
        INFO(n);
        CHECK(fx_find(n) != kFxNone);
    }
    for (const std::string& n : sprites) {
        INFO(n);
        CHECK(sprite_find(n) != kSpriteNone);
    }
    for (u32 i = 0; i < fx_def_count(); ++i) {
        const FxDef& d = *fx_def(static_cast<FxId>(i));
        INFO(d.name);
        CHECK((d.component_count > 0 && d.component_count <= kMaxFxComponentsPerEffect));
        for (u32 c = 0; c < d.component_count; ++c) {
            const FxComponentDef& comp = component(d, c);
            const bool needs_sprite = comp.type == FxComponentType::Sprite || comp.type == FxComponentType::Decal;
            CHECK((!needs_sprite || comp.sprite != kSpriteNone));
        }
    }
}

// Gameplay effects are never thinned by r_particle_density, and stay readable.
TEST_CASE("fx.gdf: gameplay effects are flagged and readable") {
    load_content_fx();
    CHECK((def("fireball").gameplay && def("fireball").persistent));  // follows the projectile
    CHECK((def("explosion_fire").gameplay && !def("explosion_fire").persistent));
    CHECK((!def("fire_cast").gameplay && !def("fire_cast").persistent));
    std::set<FxComponentType> types;
    for (u32 c = 0; c < def("explosion_fire").component_count; ++c)
        types.insert(component(def("explosion_fire"), c).type);
    for (const FxComponentType t :
         {FxComponentType::Decal, FxComponentType::DLight, FxComponentType::Shake, FxComponentType::Glow}) {
        CHECK(types.count(t) == 1);
    }
    const FxDef& bolt = def("storm_bolt");
    CHECK(bolt.gameplay);
    u32 gameplay_beams = 0;
    for (u32 c = 0; c < bolt.component_count; ++c) {
        const FxComponentDef& comp = component(bolt, c);
        if (comp.type != FxComponentType::Beam || !comp.gameplay) continue;
        CHECK(comp.min_pixels >= 2.0f);
        ++gameplay_beams;
    }
    CHECK(gameplay_beams >= 1);
}

TEST_CASE("fx parser: defaults, validation and last match wins") {
    load_content_sprites();
    u32 warnings = 0;
    REQUIRE(fx_defs_parse(R"(
        effect one {
            gameplay true
            sprite { sprite fireball }
            particles { sprite spark count 10 cosmetic true }
            particles { pixel true rate 30 }
            dlight { color 1 0.5 0.25 radius 200 100 intensity 2 flags [ viewmodel no_world ] }
            sound "weapons/boom"
        }
        effect broken { sprite { sprite no_such_sprite } dlight { color 1 1 1 } particles { sprite spark } wobble { } }
        effect one { glow { size 10 } }
        thing x { }
    )",
                          "test_fx.gdf", &warnings)
                .ok());
    // Unknown sprite, dlight without radius, particles without count or rate, unknown key, empty effect, unknown
    // statement.
    CHECK(warnings >= 6);
    CHECK(fx_def_count() == 3);
    CHECK(def("broken").component_count == 0);
    CHECK(fx_find("no_such_effect") == kFxNone);
    CHECK(fx_def(kFxNone) == nullptr);
    CHECK(fx_find("one") == 2);
    CHECK((def("one").component_count == 1 && !def("one").gameplay));
    CHECK(component(def("one"), 0).type == FxComponentType::Glow);

    // The replaced "one": defaults, and the gameplay flag passed on to components that do not opt out. A looping
    // sprite, an emitter with a rate or a light without a duration make it persistent.
    const FxDef& first = *fx_def(0);
    CHECK((first.gameplay && first.persistent));
    REQUIRE(first.component_count == 5);
    CHECK((component(first, 0).type == FxComponentType::Sprite && component(first, 0).gameplay));
    CHECK(component(first, 0).sprite == sprite_find("fireball"));
    CHECK((component(first, 1).type == FxComponentType::Particles && component(first, 1).count == 10));
    CHECK((component(first, 1).cosmetic && !component(first, 1).gameplay));
    CHECK((component(first, 2).pixel && component(first, 2).rate == 30.0f && component(first, 2).gameplay));
    const FxComponentDef& light = component(first, 3);
    CHECK((light.type == FxComponentType::DLight && light.color.y == 0.5f && light.intensity == 2.0f));
    CHECK((light.light_radius == 200.0f && light.light_radius_end == 100.0f));
    CHECK(component(first, 4).type == FxComponentType::Sound);
    CHECK(std::string(component(first, 4).sound) == "weapons/boom");
}
