// Spell definitions: items.gdf loading (Fireball, Stormcaller, the Phase 1
// defaults), the built-in copy, malformed input, the deterministic falloff.
#include <doctest.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "engine/core/rng.h"
#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "test_support.h"

using namespace game;

namespace {

std::string read_file(const char* rel) {
    const std::string path = grim_test::source_path(rel);
    FILE* f = std::fopen(path.c_str(), "rb");
    REQUIRE(f);
    std::string text;
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    std::fclose(f);
    return text;
}

struct Tables {
    ItemTable items;
    SpellTable spells;
};

}  // namespace

TEST_CASE("spell defs: content/defs/items.gdf loads every cast block without warnings") {
    const std::string text = read_file("content/defs/items.gdf");
    Tables* t = new Tables;
    REQUIRE(t->items.load_gdf(text, "items.gdf").ok());
    REQUIRE(t->spells.load_gdf(text, "items.gdf", t->items).ok());
    CHECK(t->spells.warnings() == 0);
    CHECK(t->spells.drift_count() == 3);
    CHECK(t->spells.item_count() >= 20);

    const ItemSpellDef* fb = t->spells.item(static_cast<u32>(t->items.find_id("fireball_staff")));
    REQUIRE(fb);
    CHECK(fb->school == SpellSchool::Fire);
    CHECK(fb->damage_type == DamageType::Fire);
    CHECK(fb->resource.type == ResourceType::Charges);
    CHECK(fb->resource.charges == 4);
    CHECK(fb->resource.reserve == 12);
    CHECK(fb->resource.recharge_time == doctest::Approx(2.8f));
    const CastDef& f = fb->cast[0];
    CHECK(f.delivery == CastDelivery::Projectile);
    CHECK_FALSE(f.automatic);
    CHECK(f.interval == doctest::Approx(0.75f));
    CHECK(f.speed == doctest::Approx(1650.0f));
    CHECK(f.gravity == 0.0f);
    CHECK(f.radius == doctest::Approx(8.0f));
    CHECK(f.lifetime == doctest::Approx(6.0f));
    CHECK(f.damage == doctest::Approx(32.5f));
    CHECK(f.ward_pen == doctest::Approx(0.70f));
    CHECK_FALSE(f.hit_groups);
    REQUIRE(f.splash.enabled);
    CHECK(f.splash.radius == doctest::Approx(160.0f));
    CHECK(f.splash.damage == doctest::Approx(27.5f));
    CHECK(f.splash.self_damage_scale == doctest::Approx(0.45f));
    CHECK(f.splash.knockback == doctest::Approx(300.0f));
    CHECK(f.splash.self_knockback == doctest::Approx(400.0f));
    CHECK(f.breaks == kMaterialWood);
    REQUIRE(f.on_hit_count == 1);
    CHECK(f.on_hit[0].kind == OnHitKind::Status);
    CHECK(f.on_hit[0].status == kStatusBurn);
    CHECK(f.on_hit[0].seconds == doctest::Approx(3.0f));
    CHECK(f.cast_fx.name.view() == "fire_cast");
    CHECK(f.impact_fx.name.view() == "explosion_fire");
    CHECK(f.decal.name.view() == "scorch");
    CHECK(f.projectile_fx.sprite.name.view() == "fireball");
    CHECK(f.projectile_fx.trail.name.view() == "ember");
    CHECK(f.loop_sound.name.view() == "spells/fireball_loop");
    CHECK(f.impact_sound.name.view() == "spells/fireball_explode");
    CHECK(f.cast_sound.name.view() == "spells/fireball_cast");
    CHECK(f.cast_sound.audible == doctest::Approx(2400.0f));
    CHECK(f.dlight.enabled);
    CHECK(f.dlight.radius == doctest::Approx(220.0f));
    // The alt is the Cinder Bomb (arsenal-v2 3.2), not a charged Greater Fireball (D-35).
    REQUIRE(fb->cast[1].defined);
    CHECK(fb->cast[1].delivery == CastDelivery::Projectile);
    CHECK(fb->cast[1].charge_time == 0.0f);
    CHECK(fb->cast[1].gravity == doctest::Approx(0.7f));
    CHECK(fb->cast[1].splash.radius == doctest::Approx(140.0f));

    const ItemSpellDef* st = t->spells.item(static_cast<u32>(t->items.find_id("stormcaller_staff")));
    REQUIRE(st);
    CHECK(st->damage_type == DamageType::Storm);
    CHECK(st->resource.charges == 10);
    CHECK(st->resource.reserve == 30);
    CHECK(st->resource.recharge_time == doctest::Approx(2.5f));
    const CastDef& s = st->cast[0];
    CHECK(s.delivery == CastDelivery::Hitscan);
    CHECK_FALSE(s.automatic);
    CHECK(s.interval == doctest::Approx(0.5f));
    CHECK(s.damage == doctest::Approx(56.0f));
    CHECK(s.falloff_base == doctest::Approx(0.98f));
    CHECK(s.falloff_range == doctest::Approx(500.0f));
    CHECK(s.headshot_mult == doctest::Approx(4.0f));
    CHECK(s.hit_groups);
    CHECK(s.ward_pen == doctest::Approx(0.775f));
    CHECK(s.penetration == 2);
    CHECK(s.range == doctest::Approx(8192.0f));
    CHECK(s.spread.deg[0] == doctest::Approx(0.30f));
    CHECK(s.spread.deg[1] == doctest::Approx(0.20f));
    CHECK(s.spread.deg[2] == doctest::Approx(1.10f));
    CHECK(s.spread.deg[3] == doctest::Approx(6.0f));
    CHECK(s.spread.deg[4] == doctest::Approx(14.0f));
    CHECK(s.has_first_cast);
    CHECK(s.first_cast_idle == doctest::Approx(0.2f));
    CHECK(s.first_cast_spread == 0.0f);
    const DriftPattern* dp = t->spells.drift(s.drift);
    REQUIRE(dp);
    CHECK(dp->name.view() == "drift/storm_arc_v1");
    CHECK(dp->count == 20);
    CHECK(dp->view_punch == doctest::Approx(0.5f));
    CHECK(dp->up[1] == doctest::Approx(0.35f));
    CHECK(dp->right[19] == doctest::Approx(-0.60f));
    REQUIRE(s.on_hit_count == 3);
    CHECK(s.on_hit[0].status == kStatusShock);
    CHECK(s.on_hit[0].seconds == doctest::Approx(0.10f));
    CHECK(s.on_hit[1].kind == OnHitKind::Decal);
    CHECK(s.on_hit[2].kind == OnHitKind::Fx);
    CHECK(s.on_hit[2].name.view() == "bolt_impact");
    CHECK(s.electrify.enabled);
    CHECK(s.electrify.radius == doctest::Approx(96.0f));
    CHECK(s.tracer.beam.name.view() == "storm_bolt");
    CHECK(s.tracer.segments == 12);
    CHECK(s.cast_sound.far_layer.view() == "spells/storm_cast_far");

    // Phase 1 defaults: the dagger is melee with a backstab, the Hex Wand has one cast.
    const ItemSpellDef* dagger = t->spells.item(static_cast<u32>(t->items.find_id("dagger")));
    REQUIRE(dagger);
    CHECK(dagger->resource.type == ResourceType::None);
    CHECK(dagger->cast[0].delivery == CastDelivery::Melee);
    CHECK(dagger->cast[0].backstab_damage == doctest::Approx(45.0f));
    const ItemSpellDef* hex = t->spells.item(static_cast<u32>(t->items.find_id("hex_wand")));
    REQUIRE(hex);
    CHECK(hex->cast[0].interval == doctest::Approx(0.375f));
    CHECK_FALSE(hex->cast[1].defined);
    // Per-charge refill and cones are data too.
    const ItemSpellDef* censer = t->spells.item(static_cast<u32>(t->items.find_id("hellfire_censer")));
    REQUIRE(censer);
    CHECK(censer->resource.type == ResourceType::PerCharge);
    CHECK(censer->cast[0].delivery == CastDelivery::Stream);
    CHECK(censer->cast[0].channel);
    const ItemSpellDef* gale = t->spells.item(static_cast<u32>(t->items.find_id("gale_staff")));
    REQUIRE(gale);
    CHECK(gale->cast[0].delivery == CastDelivery::Cone);
    CHECK(gale->cast[0].pellets == 9);
    CHECK(gale->cast[0].knockback == doctest::Approx(320.0f));
    // Equipment has no spells.
    CHECK(t->spells.item(static_cast<u32>(t->items.find_id("ward"))) == nullptr);
    delete t;
}

// Playtest of 2026-12-17 (open-decisions.md D-35): no full auto, no charged casts; every wand but the
// snipers casts 2 to 5 times as fast as the Void Lance. The channels (the Censer's stream, the
// Tome's arc) are the one exception to "no full auto" (D-39); alternate spells are slower utility
// casts and only need to cast once per press.
TEST_CASE("spell defs: the MVP arsenal is semi-automatic, uncharged and inside the fire rate band") {
    const std::string text = read_file("content/defs/items.gdf");
    Tables* t = new Tables;
    REQUIRE(t->items.load_gdf(text, "items.gdf").ok());
    REQUIRE(t->spells.load_gdf(text, "items.gdf", t->items).ok());
    const ItemSpellDef* lance = t->spells.item(static_cast<u32>(t->items.find_id("void_lance")));
    REQUIRE(lance);
    const f32 lance_interval = lance->cast[0].interval;
    CHECK(lance_interval == doctest::Approx(1.5f));
    f32 fastest = lance_interval, slowest = 0.0f;
    for (const char* name :
         {"hex_wand", "warden_wand", "thunder_rod", "frostshard_staff", "hellfire_censer", "gale_staff",
          "hunters_longbow", "fireball_staff", "stormcaller_staff", "arcane_lancet", "void_lance"}) {
        INFO(name);
        const ItemSpellDef* d = t->spells.item(static_cast<u32>(t->items.find_id(name)));
        REQUIRE(d);
        for (u32 k = 0; k < 2; ++k) {
            const CastDef& c = d->cast[k];
            if (!c.defined || c.zoom.count > 0) continue;  // the zoom action is not a cast
            CHECK(c.automatic == c.channel);
            CHECK(c.charge_time == 0.0f);
            CHECK(c.draw.time == 0.0f);
            CHECK(c.burst <= 1);
            if (k == 1 || c.channel) continue;
            const std::string_view item(name);
            if (item == "void_lance" || item == "hunters_longbow") continue;  // the snipers
            CHECK(c.interval >= lance_interval / 5.0f - 0.001f);
            CHECK(c.interval <= lance_interval / 2.0f + 0.001f);
            fastest = c.interval < fastest ? c.interval : fastest;
            slowest = c.interval > slowest ? c.interval : slowest;
        }
    }
    // A spectrum: the band is used from end to end.
    CHECK(fastest == doctest::Approx(lance_interval / 5.0f));
    CHECK(slowest == doctest::Approx(lance_interval / 2.0f));
    delete t;
}

TEST_CASE("spell defs: the built-in definitions equal content/defs/items.gdf") {
    const std::string text = read_file("content/defs/items.gdf");
    Tables* content = new Tables;
    REQUIRE(content->items.load_gdf(text, "items.gdf").ok());
    REQUIRE(content->spells.load_gdf(text, "items.gdf", content->items).ok());
    SpellTable* builtin = new SpellTable;
    builtin->load_builtin(content->items);
    CHECK(builtin->warnings() == 0);
    for (const char* name : {"dagger", "hex_wand", "warden_wand", "fireball_staff", "stormcaller_staff"}) {
        INFO(name);
        const i32 id = content->items.find_id(name);
        REQUIRE(id >= 0);
        CHECK(builtin->item_hash(static_cast<u32>(id)) != 0);
        CHECK(builtin->item_hash(static_cast<u32>(id)) == content->spells.item_hash(static_cast<u32>(id)));
    }
    // With the built-in item table too (ids differ, values do not).
    ItemTable bi;
    bi.load_builtin();
    SpellTable* b2 = new SpellTable;
    b2->load_builtin(bi);
    CHECK(b2->item_count() == 5);
    CHECK(b2->item_hash(static_cast<u32>(bi.find_id("stormcaller_staff"))) ==
          content->spells.item_hash(static_cast<u32>(content->items.find_id("stormcaller_staff"))));
    delete b2;
    delete builtin;
    delete content;
}

TEST_CASE("spell defs: malformed input warns, clamps and never fails except on syntax errors") {
    ItemTable items;
    items.load_builtin();
    SpellTable* t = new SpellTable;
    // Syntax error: the load fails and the table is empty.
    CHECK_FALSE(t->load_gdf("item fireball_staff { primary_cast { delivery projectile ", "bad.gdf", items).ok());
    CHECK(t->item_count() == 0);
    CHECK_FALSE(t->load_gdf("item x { [ ] ] }", "bad.gdf", items).ok());

    const char* text = R"(
item stormcaller_staff {
    colour          blue                      // unknown item key
    resource { type mana   charges -5   reserve 99999999   recharge_time abc }
    primary_cast {
        delivery        hitscan
        interval        0                     // below the minimum: clamped
        damage          1e30                  // clamped to 10000
        ward_pen        1.5                   // clamped to 1
        falloff         0.9 per 250           // the plan's form
        spread          { stand -3  crouch nan  sprint 4 }
        first_cast      { idle_time 0.4  spread x  wobble 2 }
        drift           "drift/missing"
        on_hit          [ status frozen 2  decal   fx ]
        breaks          [ wood unobtanium ]
        spellbinding    7                      // unknown cast key
    }
    alt_cast {
        interval        0.5                   // no delivery: the cast is ignored
    }
}
item fireball_staff {
    primary_cast {
        delivery        teleport              // unknown delivery
    }
}
item not_in_table {
    primary_cast { delivery hitscan }
}
gizmo foo { }
drift "drift/odd" {
    pattern         [ 0 0  1 ]
    flavour         3
}
)";
    REQUIRE(t->load_gdf(text, "malformed.gdf", items).ok());
    CHECK(t->warnings() >= 15);
    const ItemSpellDef* s = t->item(static_cast<u32>(items.find_id("stormcaller_staff")));
    REQUIRE(s);
    CHECK(s->resource.type == ResourceType::Charges);
    CHECK(s->resource.charges == 1);  // -5 clamped to 0, then at least 1
    CHECK(s->resource.reserve == 10000);
    CHECK(s->resource.recharge_time == doctest::Approx(2.0f));
    const CastDef& c = s->cast[0];
    CHECK(c.delivery == CastDelivery::Hitscan);
    CHECK(c.interval == doctest::Approx(1.0f / 64.0f));
    CHECK(c.damage == doctest::Approx(10000.0f));
    CHECK(c.ward_pen == doctest::Approx(1.0f));
    CHECK(c.falloff_base == doctest::Approx(0.9f));
    CHECK(c.falloff_range == doctest::Approx(250.0f));
    CHECK(c.spread.deg[0] == 0.0f);
    CHECK(c.spread.deg[1] == 0.0f);
    CHECK(c.drift == -1);
    CHECK(c.on_hit_count == 0);
    CHECK(c.breaks == kMaterialWood);
    CHECK_FALSE(s->cast[1].defined);
    CHECK(t->item(static_cast<u32>(items.find_id("fireball_staff"))) == nullptr);  // no valid cast
    const DriftPattern* odd = t->drift(t->find_drift("drift/odd"));
    REQUIRE(odd);
    CHECK(odd->count == 1);

    // Hostile input: random token soup never crashes and never produces out-of-range numbers.
    static const char* const kTokens[] = {"item",
                                          "stormcaller_staff",
                                          "fireball_staff",
                                          "{",
                                          "}",
                                          "[",
                                          "]",
                                          "primary_cast",
                                          "delivery",
                                          "hitscan",
                                          "projectile",
                                          "damage",
                                          "-1e38",
                                          "nan",
                                          "inf",
                                          "\"x\"",
                                          "spread",
                                          "stand",
                                          "splash",
                                          "radius",
                                          "on_hit",
                                          "status",
                                          "burn",
                                          "\n",
                                          "drift",
                                          "pattern",
                                          "0.5",
                                          "resource",
                                          "type",
                                          "charges",
                                          "per_charge",
                                          "interval"};
    grim::Rng rng(1234);
    for (int round = 0; round < 300; ++round) {
        std::string soup;
        const u32 n = 1 + rng.next_below(200);
        for (u32 i = 0; i < n; ++i) {
            soup += kTokens[rng.next_below(static_cast<u32>(sizeof(kTokens) / sizeof(kTokens[0])))];
            soup += ' ';
        }
        SpellTable* fuzz = new SpellTable;
        const grim::Status st = fuzz->load_gdf(soup, "fuzz.gdf", items);
        if (st) {
            for (u32 id = 0; id < items.count(); ++id) {
                const ItemSpellDef* d = fuzz->item(id);
                if (!d) continue;
                for (const CastDef& cd : d->cast) {
                    CHECK(std::isfinite(cd.damage));
                    CHECK(cd.interval > 0.0f);
                    CHECK(cd.ward_pen >= 0.0f);
                    CHECK(cd.ward_pen <= 1.0f);
                }
            }
        }
        delete fuzz;
    }
    delete t;
}

TEST_CASE("spell defs: min_draw is at most draw_time on every cast, actions too (fuzz regression)") {
    ItemTable items;
    items.load_builtin();
    auto t = std::make_unique<SpellTable>();
    REQUIRE(t->load_gdf(R"(
item stormcaller_staff {
    primary_cast { delivery hitscan  draw_time 1  min_draw 2 }
    alt_cast { action zoom  zoom_levels [ 2.0 ]  draw_time 1  min_draw 2 }
}
)",
                        "draw.gdf", items)
                .ok());
    CHECK(t->warnings() == 2);
    const ItemSpellDef* s = t->item(static_cast<u32>(items.find_id("stormcaller_staff")));
    REQUIRE(s);
    for (const CastDef& c : s->cast) {
        REQUIRE(c.defined);
        CHECK(c.draw.min_time == c.draw.time);
    }
    CHECK(s->cast[1].delivery == CastDelivery::Action);
}

TEST_CASE("spell defs: deterministic falloff matches pow and the TTK table") {
    CHECK(spell_falloff(0.98f, 0.0f, 500.0f) == 1.0f);
    CHECK(spell_falloff(1.0f, 4000.0f, 500.0f) == 1.0f);
    CHECK(spell_falloff(0.98f, 500.0f, 500.0f) == doctest::Approx(0.98f).epsilon(1e-6));
    for (f32 base : {0.5f, 0.8f, 0.85f, 0.88f, 0.98f, 0.999f}) {
        for (u32 k = 0; k * 97u <= 8192u; ++k) {
            const f32 d = static_cast<f32>(k * 97u);
            const f32 expect = static_cast<f32>(std::pow(static_cast<double>(base), static_cast<double>(d) / 500.0));
            CHECK(spell_falloff(base, d, 500.0f) == doctest::Approx(expect).epsilon(1e-6));
        }
    }
    // ttk-tables 6.1 chest raw damage column.
    const f32 table[][2] = {{250, 35.64f},  {500, 35.28f},  {1000, 34.57f},
                            {2000, 33.21f}, {3000, 31.89f}, {4000, 30.63f}};
    for (const auto& row : table)
        CHECK(36.0f * spell_falloff(0.98f, row[0], 500.0f) == doctest::Approx(row[1]).epsilon(0.0005));
}

TEST_CASE("spell defs: surface penetration table") {
    PenetrationTable p;
    p.load_builtin();
    CHECK(p.at(0) == 4.0f);
    CHECK(p.at(1) == 4.0f);  // stone
    CHECK(p.at(2) == 1.0f);  // wood
    CHECK(p.at(3) == 2.0f);  // metal
    CHECK(p.at(200) == 4.0f);
    const std::string text = read_file("content/defs/surfaces.gdf");
    REQUIRE(p.load_gdf(text, "surfaces.gdf").ok());
    CHECK(p.at(1) == 4.0f);
    CHECK(p.at(2) == 1.0f);
    CHECK(p.at(3) == 2.0f);
}
