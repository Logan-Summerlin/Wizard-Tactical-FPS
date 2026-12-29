// Spell definitions: every key of the shipped items.gdf that the casts use, the built-in copy, hostile input, the
// deterministic falloff and the surface penetration table.
#include <doctest.h>

#include <cmath>
#include <memory>
#include <set>
#include <string>

#include "engine/core/entity_schema.h"
#include "game/shared/builtin_defs.h"
#include "game/shared/items.h"
#include "game/shared/spell_cast.h"
#include "game/shared/spell_defs.h"
#include "test_support.h"
#include "unit/core/core_test_util.h"

using namespace game;
using doctest::Approx;

namespace {

struct Tables {
    ItemTable items;
    SpellTable spells;
    bool load(const std::string& text) {
        return items.load_gdf(text, "items.gdf").ok() && spells.load_gdf(text, "items.gdf", items).ok();
    }
    const ItemSpellDef& def(const char* item) const {
        const i32 id = items.find_id(item);
        REQUIRE(id >= 0);
        const ItemSpellDef* d = spells.item(static_cast<u32>(id));
        REQUIRE(d);
        return *d;
    }
};

std::unique_ptr<Tables> shipped() {
    auto t = std::make_unique<Tables>();
    REQUIRE(t->load(grim_test::read_source_text("content/defs/items.gdf")));
    return t;
}

}  // namespace

TEST_CASE("spell defs: items.gdf loads without warnings; the keys of the plain casts") {
    const auto t = shipped();
    CHECK(t->spells.warnings() == 0);
    CHECK(t->spells.drift_count() == 3);
    CHECK(t->spells.item_count() >= 20);
    CHECK(t->spells.item(static_cast<u32>(t->items.find_id("ward"))) == nullptr);  // equipment has no spells

    const ItemSpellDef& fireball = t->def("fireball_staff");
    CHECK(fireball.school == SpellSchool::Fire);
    CHECK(fireball.damage_type == DamageType::Fire);
    CHECK(fireball.resource.type == ResourceType::Charges);
    CHECK(fireball.resource.charges == 4);
    CHECK(fireball.resource.reserve == 12);
    CHECK(fireball.resource.recharge_time == Approx(2.8f));
    const CastDef& f = fireball.cast[0];
    CHECK(f.delivery == CastDelivery::Projectile);
    CHECK_FALSE(f.automatic);
    CHECK_FALSE(f.hit_groups);
    CHECK(f.speed == Approx(1650.0f));
    CHECK(f.gravity == 0.0f);
    CHECK(f.radius == Approx(8.0f));
    CHECK(f.lifetime == Approx(6.0f));
    CHECK(f.damage == Approx(32.5f));
    REQUIRE(f.splash.enabled);
    CHECK(f.splash.radius == Approx(160.0f));
    CHECK(f.splash.damage == Approx(27.5f));
    CHECK(f.splash.self_damage_scale == Approx(0.45f));
    CHECK(f.splash.knockback == Approx(300.0f));
    CHECK(f.splash.self_knockback == Approx(400.0f));
    CHECK(f.breaks == kMaterialWood);
    REQUIRE(f.on_hit_count == 1);
    CHECK(f.on_hit[0].kind == OnHitKind::Status);
    CHECK(f.on_hit[0].status == kStatusBurn);
    CHECK(f.on_hit[0].seconds == Approx(3.0f));
    CHECK(f.cast_fx.name.view() == "fire_cast");
    CHECK(f.impact_fx.name.view() == "explosion_fire");
    CHECK(f.decal.name.view() == "scorch");
    CHECK(f.projectile_fx.sprite.name.view() == "fireball");
    CHECK(f.projectile_fx.trail.name.view() == "ember");
    CHECK(f.loop_sound.name.view() == "spells/fireball_loop");
    CHECK(f.impact_sound.name.view() == "spells/fireball_explode");
    CHECK(f.cast_sound.name.view() == "spells/fireball_cast");
    CHECK(f.cast_sound.audible == Approx(2400.0f));
    CHECK(f.dlight.enabled);
    CHECK(f.dlight.radius == Approx(220.0f));
    CHECK(fireball.cast[1].gravity == Approx(0.7f));  // the Cinder Bomb

    const CastDef& s = t->def("stormcaller_staff").cast[0];
    CHECK(s.delivery == CastDelivery::Hitscan);
    CHECK(s.hit_groups);
    CHECK(s.falloff_base == Approx(0.98f));
    CHECK(s.falloff_range == Approx(500.0f));
    CHECK(s.penetration == 2);
    CHECK(s.range == Approx(8192.0f));
    CHECK(s.first_cast_idle == Approx(0.2f));
    REQUIRE(s.on_hit_count == 3);
    CHECK(s.on_hit[0].status == kStatusShock);
    CHECK(s.on_hit[1].kind == OnHitKind::Decal);
    CHECK(s.on_hit[2].kind == OnHitKind::Fx);
    CHECK(s.on_hit[2].name.view() == "bolt_impact");
    CHECK(s.electrify.enabled);
    CHECK(s.electrify.radius == Approx(96.0f));
    CHECK(s.tracer.beam.name.view() == "storm_bolt");
    CHECK(s.tracer.segments == 12);
    CHECK(s.cast_sound.far_layer.view() == "spells/storm_cast_far");
    const DriftPattern* drift = t->spells.drift(s.drift);  // its numbers: spread_drift.golden
    REQUIRE(drift);
    CHECK(drift->name.view() == "drift/storm_arc_v1");

    const ItemSpellDef& dagger = t->def("dagger");
    CHECK(dagger.resource.type == ResourceType::None);
    CHECK(dagger.cast[0].delivery == CastDelivery::Melee);
    CHECK(dagger.cast[0].backstab_damage == Approx(45.0f));
    CHECK_FALSE(t->def("hex_wand").cast[1].defined);
    const CastDef& gale = t->def("gale_staff").cast[0];
    CHECK(gale.delivery == CastDelivery::Cone);
    CHECK(gale.pellets == 9);
    CHECK(gale.knockback == Approx(320.0f));
}

TEST_CASE("spell defs: the keys of channels, chains, auras, ricochets, barriers and leaps") {
    const auto t = shipped();
    CHECK(t->def("hellfire_censer").resource.type == ResourceType::PerCharge);
    const CastDef& stream = t->def("hellfire_censer").cast[0];
    CHECK(stream.delivery == CastDelivery::Stream);
    CHECK(stream.channel);
    CHECK(stream.automatic);
    CHECK(spell_stream_damage(stream, 0.0f) == Approx(6.0f));
    CHECK(spell_stream_damage(stream, 210.0f) == Approx(4.8f));
    CHECK(spell_stream_damage(stream, 420.0f) == Approx(3.6f));
    const CastDef& beam = t->def("chain_lightning_tome").cast[0];
    CHECK(beam.delivery == CastDelivery::Beam);
    CHECK(beam.chain.count == 1);
    CHECK(beam.chain.radius == Approx(220.0f));
    CHECK(t->def("stormcaller_staff").cast[0].chain.damage_mult == Approx(0.4f));
    const CastDef& ball = t->def("stormcaller_staff").cast[1];
    CHECK(ball.pass_through);
    CHECK(ball.aura.enabled);
    CHECK(ball.aura.interval == Approx(0.25f));
    CHECK(t->def("prism_wand").cast[0].bounces == 2);
    CHECK(t->def("prism_wand").cast[0].bounce_mult == Approx(0.8f));
    const CastDef& wall = t->def("frostshard_staff").cast[1];
    CHECK(wall.delivery == CastDelivery::Barrier);
    CHECK(wall.charges_used == 5);
    CHECK(wall.barrier.width == 192.0f);
    CHECK(wall.barrier.health == 250.0f);
    CHECK(wall.barrier.weak_school == SpellSchool::Fire);
    CHECK(wall.barrier.weak_mult == 2.0f);
    CHECK_FALSE(wall.barrier.walkable);
    CHECK(t->def("stone_bulwark").cast[0].barrier.walkable);
    const CastDef& leap = t->def("gale_staff").cast[1];
    CHECK(leap.delivery == CastDelivery::Leap);
    CHECK(leap.self_impulse == 500.0f);
}

TEST_CASE("spell defs: the keys of the thrown utilities; later utilities are not executable") {
    const auto t = shipped();
    const CastDef& fog = t->def("fog_scroll").cast[0];
    CHECK(fog.delivery == CastDelivery::Thrown);
    CHECK(fog.speed == 750.0f);
    CHECK(fog.gravity == 0.55f);
    CHECK(fog.thrown.fuse == FuseKind::Rest);
    CHECK(fog.thrown.strength[0] == 1.0f);
    CHECK(fog.thrown.strength[1] == 0.65f);
    CHECK(fog.thrown.strength[2] == 0.4f);
    CHECK(fog.thrown.extinguishes == kFieldTagFire);
    CHECK(fog.thrown.field.enabled);
    CHECK(fog.thrown.field.blocks_vision);
    CHECK(fog.thrown.field.tag == kFieldTagFog);
    CHECK(fog.thrown.field.radius == 144.0f);
    CHECK(fog.thrown.field.duration == 18.0f);
    const CastDef& sun = t->def("sunburst_rune").cast[0];
    CHECK(sun.thrown.fuse == FuseKind::Timer);
    CHECK(sun.thrown.fuse_time == 1.6f);
    CHECK(sun.thrown.blind.enabled);
    CHECK(sun.thrown.blind.max_duration == 4.5f);
    CHECK_FALSE(sun.thrown.field.enabled);
    const CastDef& fire = t->def("dragonfire_flask").cast[0];
    CHECK(fire.thrown.fuse == FuseKind::Impact);
    CHECK(fire.thrown.airburst == 2.0f);
    CHECK(fire.thrown.field.tag == kFieldTagFire);
    CHECK(fire.thrown.field.dps == 35.0f);
    CHECK(fire.thrown.field.touch_status == kStatusBurn);
    CHECK(fire.thrown.field.touch_seconds == 3.0f);
    const CastDef& thunder = t->def("thunder_rune").cast[0];
    CHECK(thunder.splash.radius == 350.0f);
    CHECK(thunder.splash.damage == 98.0f);
    CHECK(thunder.thrown.parts_fog == 3.0f);
    const CastDef& rime = t->def("rime_rune").cast[0];
    CHECK(rime.thrown.field.slow);
    CHECK(rime.thrown.field.no_jump);
    CHECK(rime.thrown.field.tag == kFieldTagFrost);
    CHECK(t->def("sanctuary_rune").cast[0].thrown.field.heal == 10.0f);
    CHECK(t->def("sanctuary_rune").cast[0].thrown.field.tag == kFieldTagHoly);
    const CastDef& glyph = t->def("snare_glyph").cast[0];
    CHECK(glyph.lifetime == 75.0f);
    CHECK(glyph.thrown.fuse == FuseKind::Proximity);
    CHECK(glyph.thrown.arm_time == 1.5f);
    CHECK(glyph.thrown.trigger_radius == 96.0f);
    REQUIRE(glyph.thrown.on_blast_count == 2);
    CHECK(glyph.thrown.on_blast_status[0] == kStatusRime);
    CHECK(glyph.thrown.on_blast_status[1] == kStatusGrounded);
    CHECK(glyph.thrown.on_blast_seconds[1] == 2.5f);
    const CastDef& bell = t->def("grave_bell").cast[0];
    CHECK(bell.thrown.summon.enabled);
    CHECK(bell.thrown.summon.minion.view() == "skeleton");
    CHECK(bell.thrown.summon.count == 2);
    CHECK(bell.thrown.summon.lifetime == 20.0f);
    CHECK(bell.thrown.summon.advance == 1500.0f);
    CHECK(cast_executable(bell));
    CHECK(t->def("scrying_eye").cast[0].delivery == CastDelivery::Thrown);
    CHECK_FALSE(cast_executable(t->def("scrying_eye").cast[0]));
}

// No full auto, no charged casts; every wand but the snipers casts 2 to 5 times as fast as the Void Lance.
TEST_CASE("spell defs: the MVP arsenal is semi-automatic, uncharged and inside the fire rate band") {
    const auto t = shipped();
    const f32 lance_interval = t->def("void_lance").cast[0].interval;
    f32 fastest = lance_interval, slowest = 0.0f;
    for (const char* name :
         {"hex_wand", "warden_wand", "thunder_rod", "frostshard_staff", "hellfire_censer", "gale_staff",
          "hunters_longbow", "fireball_staff", "stormcaller_staff", "arcane_lancet", "void_lance"}) {
        INFO(std::string(name));
        for (u32 k = 0; k < 2; ++k) {
            const CastDef& c = t->def(name).cast[k];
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
    CHECK(fastest == Approx(lance_interval / 5.0f));
    CHECK(slowest == Approx(lance_interval / 2.0f));
}

TEST_CASE("built-in definitions: the texts are the shipped files, and the tables without content load from them") {
    // Equal after every build: a difference means that the build did not generate them again (cmake/EmbedDefs.cmake).
    CHECK(builtin_items_gdf() == grim_test::read_source_text("content/defs/items.gdf"));
    CHECK(builtin_archetypes_gdf() == grim_test::read_source_text("content/defs/archetypes.gdf"));
    CHECK(builtin_bots_gdf() == grim_test::read_source_text("content/defs/bots.gdf"));
    CHECK(builtin_surfaces_gdf() == grim_test::read_source_text("content/defs/surfaces.gdf"));

    const auto content = shipped();
    ItemTable items;
    items.load_builtin();
    CHECK(items.count() == 5);
    const auto spells = std::make_unique<SpellTable>();
    spells->load_builtin(items);
    CHECK(spells->warnings() == 0);
    CHECK(spells->item_count() == 5);  // the casts of the items in the table, not of the whole file
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemDef& d = items.at(i);
        INFO(std::string(d.name.view()));
        const ItemDef* const from = content->items.find(d.name.view());
        REQUIRE(from);
        CHECK((d.slot == from->slot && d.sides == from->sides && d.move_speed == from->move_speed));
        CHECK((d.cost == 0 && d.viewmodel.empty()));
        CHECK(spells->item_hash(i) == content->spells.item_hash(from->id));
    }
}

TEST_CASE("spell defs: the hash follows every setting, and an unused one changes nothing") {
    ItemTable items;
    items.load_builtin();
    const u32 id = static_cast<u32>(items.find_id("hex_wand"));
    const auto hash_with = [&](const std::string& extra) {
        const auto t = std::make_unique<SpellTable>();
        REQUIRE(t->load_gdf("item hex_wand {\n primary_cast {\n delivery thrown\n speed 500\n" + extra + "\n}\n}\n",
                            "hash.gdf", items)
                    .ok());
        CHECK(t->warnings() == 0);
        return t->item_hash(id);
    };
    const u64 plain = hash_with("");
    CHECK(hash_with("bounce 0.45") == plain);  // the default, written out
    std::set<u64> seen = {plain};
    for (const char* extra : {"damage 5",
                              "self_impulse 300",
                              "bounce 0.5",
                              "arm_time 1",
                              "stick true",
                              "splash { radius 100 }",
                              "splash { radius 100 damage 5 }",
                              "field { radius 100 duration 5 }",
                              "field { radius 100 duration 5 heal 5 }",
                              "barrier { width 100 }",
                              "throw { long 0.9 }",
                              "throw { short 0.9 }",
                              "blind { range 100 }",
                              "on_blast [ status rime 2 ]",
                              "on_blast [ status rime 3 ]",
                              "on_hit [ status burn 2 ]",
                              "draw_time 1",
                              "summon { minion skeleton count 1 }",
                              "spread { stand 1 }",
                              "spread { run 1 }",
                              "falloff 0.9"}) {
        INFO(extra);
        CHECK(seen.insert(hash_with(extra)).second);
    }
    CHECK(hash_with("cast_fx hex_cast") == plain);  // presentation
}

TEST_CASE("spell defs: the loader knows every key of the schema's cast blocks") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    REQUIRE(schema.parse(grim_test::read_source_text("content/defs/defschema.gdf"), "defschema.gdf").ok());
    ItemTable items;
    items.load_builtin();
    u32 keys = 0;
    for (const grim::SchemaClass& c : schema.classes()) {
        const std::string name(c.name);
        const bool cast = name == "Cast";
        if (!cast && !name.starts_with("Cast__") && name != "item__resource") continue;
        const std::string block = cast ? "" : name.substr(name.find("__") + 2);
        schema.for_each_field(c, [&](const grim::SchemaField& f) {
            const std::string key(f.name);
            std::string cast_text =
                cast ? key + " 1\n" : (name == "item__resource" ? "" : block + " {\n" + key + " 1\n}\n");
            const std::string text = "item hex_wand {\n" +
                                     (name == "item__resource" ? "resource {\n" + key + " 1\n}\n" : std::string()) +
                                     "primary_cast {\ndelivery hitscan\n" + cast_text + "}\n}\n";
            const grim_test::LogCapture log;
            const auto t = std::make_unique<SpellTable>();
            REQUIRE(t->load_gdf(text, "keys.gdf", items).ok());
            CHECK_MESSAGE(!log.contains("unknown key"), name << "." << key);
            ++keys;
        });
    }
    CHECK(keys > 130);
}

TEST_CASE("spell defs: malformed input warns, clamps and never fails except on syntax errors") {
    ItemTable items;
    items.load_builtin();
    const auto t = std::make_unique<SpellTable>();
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
        falloff         0.9 per 250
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
    CHECK(s->resource.recharge_time == Approx(2.0f));
    const CastDef& c = s->cast[0];
    CHECK(c.delivery == CastDelivery::Hitscan);
    CHECK(c.interval == Approx(1.0f / 64.0f));
    CHECK(c.damage == Approx(10000.0f));
    CHECK(c.ward_pen == Approx(1.0f));
    CHECK(c.falloff_base == Approx(0.9f));
    CHECK(c.falloff_range == Approx(250.0f));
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
}

TEST_CASE("spell defs: bad values of channel, chain, bounce and aura keys warn, clamp or drop the key") {
    ItemTable items;
    items.load_builtin();
    SpellTable spells;
    const char* gdf = R"GDF(
item hex_wand {
    primary_cast {
        delivery    hitscan
        channel     maybe
        chain       { count 99  radius 220  damage_mult 2  jumps 3 }
    }
}
item warden_wand {
    primary_cast {
        delivery    projectile
        speed       1000
        bounces     40
        bounce_mult 1.5
        aura        { radius 150  damage 8  interval 0  colour 1 }
        tick_rate   500
    }
}
item stormcaller_staff {
    primary_cast {
        delivery    hitscan
        channel     true
        aura        { radius 150  damage 8 }
    }
}
)GDF";
    REQUIRE(spells.load_gdf(gdf, "bad.gdf", items).ok());
    // channel maybe, chain count, damage_mult, jumps; bounces, bounce_mult, aura interval, colour,
    // tick_rate; a channelled hitscan, an aura on a hitscan.
    CHECK(spells.warnings() == 11);
    const CastDef& hex = spells.item(static_cast<u32>(items.find_id("hex_wand")))->cast[0];
    CHECK_FALSE(hex.channel);
    CHECK(hex.chain.count == 8);
    CHECK(hex.chain.damage_mult == 1.0f);
    const CastDef& ward = spells.item(static_cast<u32>(items.find_id("warden_wand")))->cast[0];
    CHECK(ward.bounces == 16);
    CHECK(ward.bounce_mult == 1.0f);
    CHECK(ward.aura.interval == Approx(0.015625f));
    CHECK(ward.interval == Approx(1.0f / 64.0f));
    const CastDef& storm = spells.item(static_cast<u32>(items.find_id("stormcaller_staff")))->cast[0];
    CHECK_FALSE(storm.channel);
    CHECK_FALSE(storm.aura.enabled);
    // They are in the simulation hash.
    SpellTable plain;
    REQUIRE(plain.load_gdf("item warden_wand { primary_cast { delivery projectile  speed 1000 } }", "plain.gdf", items)
                .ok());
    CHECK(plain.item_hash(static_cast<u32>(items.find_id("warden_wand"))) !=
          spells.item_hash(static_cast<u32>(items.find_id("warden_wand"))));
}

TEST_CASE("spell defs: an action drops the keys of other deliveries") {
    ItemTable items;
    items.load_builtin();
    SpellTable spells;
    const char* gdf = R"GDF(
item hex_wand {
    primary_cast { delivery projectile  speed 1000 }
    alt_cast {
        action      zoom
        zoom_levels [ 2.0 ]
        channel     true
        fuse        proximity
        chain       { count 2  radius 220 }
        bounces     2
    }
}
)GDF";
    REQUIRE(spells.load_gdf(gdf, "action.gdf", items).ok());
    CHECK(spells.warnings() == 4);
    const CastDef& zoom = spells.item(static_cast<u32>(items.find_id("hex_wand")))->cast[1];
    CHECK(zoom.delivery == CastDelivery::Action);
    CHECK(zoom.zoom.count == 1);
    CHECK_FALSE(zoom.channel);
    CHECK(zoom.chain.count == 0);
    CHECK(zoom.bounces == 0);
    CHECK(zoom.thrown.trigger_radius > 0.0f);
}

TEST_CASE("spell defs: deterministic falloff matches pow") {
    CHECK(spell_falloff(0.98f, 0.0f, 500.0f) == 1.0f);
    CHECK(spell_falloff(1.0f, 4000.0f, 500.0f) == 1.0f);
    CHECK(spell_falloff(0.98f, 500.0f, 500.0f) == Approx(0.98f).epsilon(1e-6));
    for (f32 base : {0.5f, 0.8f, 0.85f, 0.88f, 0.98f, 0.999f}) {
        for (u32 k = 0; k * 97u <= 8192u; ++k) {
            const f32 d = static_cast<f32>(k * 97u);
            const f32 expect = static_cast<f32>(std::pow(static_cast<double>(base), static_cast<double>(d) / 500.0));
            CHECK(spell_falloff(base, d, 500.0f) == Approx(expect).epsilon(1e-6));
        }
    }
}

TEST_CASE("spell defs: surface penetration table") {
    PenetrationTable p;
    p.load_builtin();
    CHECK(p.at(0) == 4.0f);
    CHECK(p.at(1) == 4.0f);  // stone
    CHECK(p.at(2) == 1.0f);  // wood
    CHECK(p.at(3) == 2.0f);  // metal
    CHECK(p.at(200) == 4.0f);
    const std::string text = grim_test::read_source_text("content/defs/surfaces.gdf");
    REQUIRE(p.load_gdf(text, "surfaces.gdf").ok());
    CHECK(p.at(1) == 4.0f);
    CHECK(p.at(2) == 1.0f);
    CHECK(p.at(3) == 2.0f);
}
