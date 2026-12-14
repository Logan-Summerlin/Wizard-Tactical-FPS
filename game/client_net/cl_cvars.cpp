// Client netcode cvars (see cl_cvars.h).
#include "game/client_net/cl_cvars.h"

#include "engine/core/cvar.h"

namespace game {

namespace {

grim::Cvar cl_interp_ratio("cl_interp_ratio", "2", grim::CVAR_ARCHIVE,
                           "Interpolation delay of remote entities in snapshots", 1.0f, 3.0f);
grim::Cvar cl_smooth_time("cl_smooth_time", "0.1", grim::CVAR_ARCHIVE,
                          "Seconds over which prediction corrections are smoothed (0 = snap)", 0.0f, 1.0f);
grim::Cvar cl_showerror("cl_showerror", "0", grim::CVAR_NONE,
                        "Log prediction errors (1) and the first differing field (2)", 0.0f, 2.0f);
grim::Cvar cl_predict("cl_predict", "1", grim::CVAR_ARCHIVE, "Predict the local player", 0.0f, 1.0f);
grim::Cvar cl_cmd_margin("cl_cmd_margin", "1", grim::CVAR_ARCHIVE,
                         "Target minimum depth of the server's command buffer in ticks (command lead)", 0.0f, 8.0f);
grim::Cvar cl_snapshotrate("cl_snapshotrate", "64", grim::CVAR_ARCHIVE | grim::CVAR_USERINFO,
                           "Snapshots per second requested from the server", 1.0f, 128.0f);
grim::Cvar rate("rate", "96000", grim::CVAR_ARCHIVE | grim::CVAR_USERINFO,
                "Maximum downstream bytes per second the server may send", static_cast<f32>(kMinRate),
                static_cast<f32>(kMaxRate));

}  // namespace

void cl_net_config_from_cvars(NetClientConfig& config) {
    config.interp_ticks = static_cast<u8>(cl_interp_ratio.i());
    config.smooth_time = cl_smooth_time.f();
    config.show_error = static_cast<u32>(cl_showerror.i());
    config.predict = cl_predict.b();
    config.cmd_margin_ticks = cl_cmd_margin.f();
    config.snapshot_rate = static_cast<u8>(cl_snapshotrate.i() > 255 ? 255 : cl_snapshotrate.i());
    config.rate = static_cast<u32>(rate.i());
}

void cl_net_link() {}

}  // namespace game
