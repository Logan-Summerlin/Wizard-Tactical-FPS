// Item definitions for the cast step's tests of the casts no shipped item uses since the playtest of
// 2026-12-17 (docs/design/open-decisions.md D-35): a cast that repeats while the trigger is held
// (stormcaller_staff), a burst (hex_wand alt) and a charge-up (fireball_staff alt). The numbers are
// the built-in definitions from before that playtest.
#pragma once

#include <string_view>

namespace cast_test {

inline constexpr std::string_view kPrimitiveItemsGdf = R"GDF(
item dagger {
    school          martial
    move_speed      250
    primary_cast {
        delivery        melee
        interval        0.4
        range           48
        damage          12.5
        backstab_damage 45
        ward_pen        0.85
        hit_sound       "spells/bolt_impact"
    }
    alt_cast {
        delivery        melee
        interval        1.0
        range           32
        damage          32.5
        backstab_damage 90
        ward_pen        0.85
        hit_sound       "spells/bolt_impact"
    }
}

item hex_wand {
    school          death
    move_speed      240
    resource { type charges   charges 20   reserve 120   recharge_time 2.2 }
    primary_cast {
        delivery        hitscan
        interval        0.15
        automatic       false
        range           8192
        damage          14
        falloff         0.85
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.47
        penetration     1
        spread          { stand 0.45  crouch 0.35  walk 1.40  run 3.50  air 10.0 }
        first_cast      { idle_time 0.4  spread 0.20 }
        on_hit          [ decal scorch  fx bolt_impact ]
        cast_fx         hex_cast
        cast_sound      { sound "spells/hex_cast"  audible 2000 }
        dlight          { color 0.55 0.85 0.35  radius 120  time 0.05 }
        tracer          { beam hex_bolt  segments 6  noise 2 }
    }
    alt_cast {
        delivery        hitscan
        burst           3
        burst_interval  0.06
        interval        0.5
        range           8192
        damage          14
        falloff         0.85
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.47
        penetration     1
        spread          { stand 1.20  crouch 1.00  walk 2.00  run 4.50  air 12.0 }
        cast_sound      { sound "spells/hex_cast"  audible 2000 }
        tracer          { beam hex_bolt  segments 6  noise 2 }
    }
}

item warden_wand {
    school          arcane
    move_speed      240
    resource { type charges   charges 12   reserve 24   recharge_time 2.2 }
    primary_cast {
        delivery        hitscan
        interval        0.17
        automatic       false
        range           8192
        damage          17.5
        falloff         0.88
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.50
        penetration     1
        spread          { stand 0.35  crouch 0.25  walk 1.20  run 3.20  air 10.0 }
        first_cast      { idle_time 0.4  spread 0.0 }
        on_hit          [ decal scorch  fx bolt_impact ]
        cast_fx         arcane_cast
        cast_sound      { sound "spells/warden_cast"  audible 1800 }
        dlight          { color 0.70 0.55 1.0  radius 110  time 0.05 }
        tracer          { beam arcane_bolt  segments 6  noise 1 }
    }
}

item fireball_staff {
    school          fire
    move_speed      215
    resource { type charges   charges 4   reserve 12   recharge_time 2.8 }
    primary_cast {
        delivery        projectile
        interval        1.0
        automatic       false
        charges_used    1
        speed           1650
        gravity         0.0
        radius          8
        lifetime        6.0
        direct_damage   32.5
        ward_pen        0.70
        on_hit          [ status burn 3.0 ]
        splash          { radius 160  damage 27.5  falloff linear  self_damage_scale 0.45  knockback 300  self_knockback 400 }
        breaks          [ wood ]
        cast_fx         fire_cast
        cast_sound      { sound "spells/fireball_cast"  audible 2400 }
        loop_sound      "spells/fireball_loop"
        impact_sound    "spells/fireball_explode"
        projectile_fx   { sprite fireball  scale 1.0  trail ember }
        impact_fx       explosion_fire
        decal           scorch
        dlight          { color 1.0 0.55 0.2  radius 220  time 0.0 }
    }
    alt_cast {
        delivery        projectile
        charge_time     1.2
        telegraph       true
        charges_used    2
        speed           1100
        gravity         0.0
        radius          12
        lifetime        6.0
        direct_damage   32.5
        ward_pen        0.70
        on_hit          [ status burn 3.0 ]
        splash          { radius 220  damage 35  falloff linear  self_damage_scale 0.45  knockback 380  self_knockback 460 }
        breaks          [ wood ]
        cast_sound      { sound "spells/fireball_cast"  audible 3000 }
        loop_sound      "spells/fireball_loop"
        impact_sound    "spells/fireball_explode"
        projectile_fx   { sprite fireball  scale 1.6  trail ember }
        impact_fx       explosion_fire
        decal           scorch
        dlight          { color 1.0 0.5 0.15  radius 300  time 0.0 }
    }
}

item stormcaller_staff {
    school          storm
    move_speed      221
    resource { type charges   charges 30   reserve 90   recharge_time 2.5 }
    primary_cast {
        delivery        hitscan
        interval        0.100
        automatic       true
        range           8192
        damage          18
        falloff         0.98
        falloff_range   500
        headshot_mult   4.0
        ward_pen        0.775
        penetration     2
        spread          { stand 0.30  crouch 0.20  walk 1.10  run 6.0  air 14.0 }
        first_cast      { idle_time 0.4  spread 0.0 }
        drift           "drift/storm_arc_v1"
        on_hit          [ status shock 0.10  decal scorch  fx bolt_impact ]
        on_water        [ electrify radius 96 damage 7.5 ]
        cast_fx         storm_cast
        cast_sound      { sound "spells/storm_cast"  audible 2600  far_layer "spells/storm_cast_far" }
        dlight          { color 0.55 0.65 1.0  radius 180  time 0.06 }
        tracer          { beam storm_bolt  segments 12  noise 6 }
    }
}

drift "drift/storm_arc_v1" {
    view_punch      0.5
    wander          0.35
    recovery        7.0
    pattern         [ 0 0  0.35 0  0.80 0.05  1.35 0.10  1.95 0.05  2.55 -0.05  3.10 -0.20  3.55 -0.35  3.90 -0.20  4.15 0.15  4.30 0.55  4.40 0.95  4.45 1.25  4.50 1.40  4.55 1.30  4.60 0.95  4.60 0.50  4.65 0.10  4.70 -0.30  4.75 -0.60 ]
}
)GDF";

}  // namespace cast_test
