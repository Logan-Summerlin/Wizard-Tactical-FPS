// Client netcode cvars (game/client_net). Registered when the module is
// linked; NetClient reads them every frame when NetClientConfig::use_cvars.
//
//   cl_interp_ratio  2      interpolation delay in snapshots (1..3; PROJECT_PLAN 8.6)
//   cl_smooth_time   0.1    seconds over which prediction corrections are smoothed (0 = snap)
//   cl_showerror     0      1: log prediction errors; 2: also the first differing field
//   cl_predict       1      predict the local player (0 = show the server state)
//   cl_cmd_margin    1      target minimum server command buffer depth in ticks (command lead feedback)
//   cl_snapshotrate  64     snapshots per second requested from the server
//   rate             96000  downstream bytes/s the server may send (USERINFO)
#pragma once

#include "game/client_net/cl_net.h"

namespace game {

// Copies the cl_* cvars into `config` (name, clock and maps are kept).
void cl_net_config_from_cvars(NetClientConfig& config);

// Forces the cvars into the link (static libraries drop unreferenced objects).
void cl_net_link();

}  // namespace game
