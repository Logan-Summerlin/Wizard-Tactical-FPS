// HeadlessClient (see headless_client.h).
#include "game/client_net/headless_client.h"

#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"

namespace game {

const char* headless_behavior_name(HeadlessBehavior behavior) {
    switch (behavior) {
        case HeadlessBehavior::Idle: return "idle";
        case HeadlessBehavior::Random: return "random";
        case HeadlessBehavior::Route: return "route";
        case HeadlessBehavior::Scripted: return "scripted";
    }
    return "?";
}

grim::Status HeadlessClient::init(const HeadlessConfig& config) {
    config_ = config;
    random_.reset(config.seed);
    GRIM_TRY(client_.init(config.net));
    input_ = nullptr;
    active_behavior_ = HeadlessBehavior::Idle;
    gamestate_seen_ = 0;
    return {};
}

void HeadlessClient::choose_input() {
    active_behavior_ = config_.behavior;
    switch (config_.behavior) {
        case HeadlessBehavior::Idle: input_ = nullptr; return;
        case HeadlessBehavior::Random: input_ = &random_; return;
        case HeadlessBehavior::Scripted: input_ = &scripted_; return;
        case HeadlessBehavior::Route: break;
    }
    // Routes of the current map.
    const RouteSet* set = config_.routes;
    if (!set) {
        routes_.clear();
        char path[128];
        const std::string_view map = client_.gamestate().map_name.view();
        grim::str_format(path, sizeof(path), "maps/%.*s.route.gdf", static_cast<int>(map.size()), map.data());
        if (grim::fs_exists(path)) {
            grim::Result<grim::Blob> text = grim::fs_read_text(path, grim::MemTag::Temp);
            if (text) {
                if (grim::Status st = routes_.parse(text->text(), path); !st) {
                    grim::log_warn("bot %s: %s", config_.net.name.c_str(), st.error().message);
                    routes_.clear();
                }
            }
        }
        set = &routes_;
    }
    const Route* route = nullptr;
    if (set->count() > 0) {
        const u32 index = config_.route_index >= 0 ? static_cast<u32>(config_.route_index) % set->count()
                                                    : static_cast<u32>(config_.seed % set->count());
        route = config_.route_name.empty() ? &set->at(index) : set->find(config_.route_name.view());
    }
    if (route && route_.set_route(*route, config_.seed)) {
        input_ = &route_;
        return;
    }
    input_ = &random_;
    active_behavior_ = HeadlessBehavior::Random;
}

void HeadlessClient::update(f64 now) {
    if (client_.gamestate().gamestate_id != gamestate_seen_ && client_.state() != NetClientState::Disconnected &&
        client_.state() != NetClientState::Connecting) {
        gamestate_seen_ = client_.gamestate().gamestate_id;
        choose_input();
    }
    client_.update(now, input_);
}

}  // namespace game
