# Render reference changelog

Appended by `tools/ci/render_check.py --update --reason ...`; newest last. See README.md for the update policy.

## 2026-12-14: profile llvmpipe, 47 case(s)

- Reason: initial references (QA-1)
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: hall_trilinear, hall_nearest, hall_bilinear, hall_aniso16, hall_perspective, hall_perspective_720, hall_fog, depth_brushes, depth_closeup, depth_model_offset, nearclip_wall, nearclip_corner, light_shadow, light_colour, light_lightmap_only, light_luxels, light_style_on, light_style_off, light_dlight, sky_front, sky_back, sky_up, trans_water_above, trans_water_opaque, trans_water_below, trans_grate, vis_room_a, vis_hall, ship_gb_box_spawn, ship_gb_box_overview, ship_lab_water, ship_lab_corridor, ship_ash_spawn, ship_ash_hall, ship_ash_court, mv_props, mv_skinned, mv_team, mv_explosion, mv_fireball, mv_beam, mv_particles, mv_decals, mv_viewmodel, mv_hud, mv_console, hud_rspeeds

## 2026-12-15: profile llvmpipe, 1 case(s)

- Reason: game client replaces the map viewer: the model/effects renderer is initialised, so r_speeds 1 shows its models/fx counter panel and the texture totals include the effect atlases
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: hud_rspeeds

## 2026-12-16: profile llvmpipe, 5 case(s)

- Reason: MVP M7: new references for the shipped map ashford_keep (spawn banners, both sites, the timed portcullis) and the faction models
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: ship_keep_spawn, ship_keep_hall, ship_keep_court, ship_keep_gate, mv_factions

## 2026-12-18: profile llvmpipe, 1 case(s)

- Reason: Playtest 2026-12-17: the faction models wear mage outfits (Covenant: hooded robe and long cloak; Wardens: pointed hat, mantle and cape)
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: mv_factions

## 2026-12-18: profile llvmpipe, 2 case(s)

- Reason: New cases for the character roster and the per-item viewmodels: two roster characters in their team colours (mv_roster) and the Fireball Staff viewmodel in its recharge clip (mv_viewmodel_item)
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: mv_roster, mv_viewmodel_item

## 2026-12-19: profile llvmpipe, 1 case(s)

- Reason: Golden-Update: cover the online Join screen and edit controls
- Renderer: GL | llvmpipe (LLVM 19.1.7, 256 bits) | 4.5 (Core Profile) Mesa 25.0.7-2+deb13u1
- Cases: online_join

## 2026-12-21: profile llvmpipe, 3 case(s)

- Reason: team colours are crimson and sky blue with a character light floor and a rim light (D-40), and the roster characters are remodelled in the two team schemes (PREALPHA_PLAN 5): mv_team, mv_factions and mv_roster show the intended new look
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: mv_team, mv_factions, mv_roster

## 2026-12-23: profile llvmpipe, 6 case(s)

- Reason: Playtest 2026-12-23: every character and first-person model wears gloves (new hand meshes and glove textures; viewmodel atlases 512 px)
- Renderer: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8-0ubuntu0.24.04.5
- Cases: mv_skinned, mv_team, mv_factions, mv_viewmodel, mv_roster, mv_viewmodel_item
