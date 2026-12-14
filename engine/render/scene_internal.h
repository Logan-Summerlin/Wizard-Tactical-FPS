// Internal hooks between the model/effects modules and scene.cpp (init,
// shutdown, map changes). Not part of the public API.
#pragma once

#include "engine/core/types.h"

namespace grim::scene_detail {

// model.cpp
bool models_init();
void models_shutdown();
void models_clear_frame_data();
// sprite.cpp (definitions are loaded by render_scene_init)
void sprites_reset_frame();
// sprite_batch.cpp is initialised through fx_batch::detail::init.
// particle.cpp
bool particles_init();
void particles_shutdown();
void particles_clear();
// beam.cpp
bool beams_init();
void beams_shutdown();
void beams_clear();
// trail.cpp
bool trails_init();
void trails_shutdown();
void trails_clear();
// decal.cpp
bool decals_init();
void decals_shutdown();
void decals_clear();
// glow.cpp
bool glows_init();
void glows_shutdown();
void glows_clear();
// shadow.cpp
bool shadows_init();
void shadows_shutdown();
// fx.cpp
bool fx_init();
void fx_shutdown();
void fx_clear();

}  // namespace grim::scene_detail
