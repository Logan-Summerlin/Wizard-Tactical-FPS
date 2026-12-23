// Client netcode cvars (game/client_net). Registered when the module is linked; NetClient reads them every frame when
// NetClientConfig::use_cvars.
#pragma once

#include "game/client_net/cl_net.h"

namespace game {

// Copies the cl_* cvars into `config` (name, clock and maps are kept).
void cl_net_config_from_cvars(NetClientConfig& config);

// Forces the cvars into the link (static libraries drop unreferenced objects).
void cl_net_link();

}  // namespace game
