// modelview scene: models, the viewmodel, effects, the optional map, the
// free-fly camera, console commands and the stress bench (see main.cpp for
// the command list).
#pragma once

#include "engine/core/types.h"
#include "engine/platform/platform.h"
#include "engine/render/view.h"

namespace mv {

// Loads maps/<name>.gbsp (BspMap + CollisionWorld + world renderer) when
// `map_name` is non-null; places the camera at the map's player start.
bool scene_init(const char* map_name);
void scene_shutdown();

// Input (only called while the console is closed).
void scene_handle_event(const grim::Event& e);
// Advances the camera, animations, projectiles and effect loops by dt and
// records this frame's models and effects. Call after render_begin_frame.
void scene_frame(grim::f32 dt, grim::f64 now);

// Builds the stress scene of -bench: 32 skinned characters, ~4000 particles
// and 20 beams around the camera.
void scene_setup_stress();
// Prints renderer statistics of the last frame (bench summary).
void scene_print_stats();

const grim::RenderView& scene_view();

}  // namespace mv
