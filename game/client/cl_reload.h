// Live reload with -dev: a definition or sound file that changed in base/ (tools/build_content.py --watch puts it there)
// is read again while the game runs. Textures reload on their own (engine/render/texture.cpp); rules and items have the
// command reload_defs.
#pragma once

namespace game {

void reload_init();
void reload_shutdown();

}  // namespace game
