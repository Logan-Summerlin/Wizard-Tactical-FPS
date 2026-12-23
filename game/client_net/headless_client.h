// HeadlessClient: a NetClient driven by an input generator, without render or audio (network tests, load tests).
// Several run in one process; each owns its NetClient but borrows its transport.
#pragma once

#include "game/client_net/cl_input.h"
#include "game/client_net/cl_net.h"

namespace game {

enum class HeadlessBehavior : u8 { Idle, Random, Route, Scripted };

struct HeadlessConfig {
    NetClientConfig net;
    HeadlessBehavior behavior = HeadlessBehavior::Random;
    u64 seed = 1;
    grim::FixedString<32> route_name;  // "" = pick by route_index
    i32 route_index = -1;              // -1 = seed % route count
    const RouteSet* routes = nullptr;  // nullptr = load maps/<map>.route.gdf through the VFS
};

class HeadlessClient {
public:
    HeadlessClient() = default;
    ~HeadlessClient() = default;
    HeadlessClient(const HeadlessClient&) = delete;
    HeadlessClient& operator=(const HeadlessClient&) = delete;

    grim::Status init(const HeadlessConfig& config);
    grim::Status connect(grim::Transport& transport, const grim::NetAddress& address) {
        return client_.connect(transport, address);
    }
    void disconnect(const char* reason = "bot leaving") { client_.disconnect(reason); }
    void update(f64 now);

    NetClient& client() { return client_; }
    const NetClient& client() const { return client_; }
    HeadlessBehavior behavior() const { return active_behavior_; }
    ScriptedInput& script() { return scripted_; }
    const RouteInput& route_input() const { return route_; }

private:
    void choose_input();

    HeadlessConfig config_;
    NetClient client_;
    RandomInput random_;
    RouteInput route_;
    ScriptedInput scripted_;
    RouteSet routes_;
    CmdSource* input_ = nullptr;
    HeadlessBehavior active_behavior_ = HeadlessBehavior::Idle;
    u16 gamestate_seen_ = 0;
};

}  // namespace game
