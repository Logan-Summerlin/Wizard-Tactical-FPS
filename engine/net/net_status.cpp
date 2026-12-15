// Registry of live transports/connections and the `net_status` command.
#include <mutex>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/net/connection.h"
#include "engine/net/net_registry.h"
#include "engine/net/transport.h"

namespace grim {

namespace {

struct RegistryState {
    std::mutex mutex;
    Transport* transports = nullptr;
    Transport* transports_tail = nullptr;
    NetConnection* connections = nullptr;
    NetConnection* connections_tail = nullptr;
};

// Function-local static: safe for transports created during static init.
RegistryState& registry() {
    static RegistryState state;
    return state;
}

}  // namespace

// ---------------------------------------------------------------------------
// NetRegistry (intrusive, registration order)
// ---------------------------------------------------------------------------

void NetRegistry::add(Transport* t) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    t->prev_registered_ = r.transports_tail;
    t->next_registered_ = nullptr;
    if (r.transports_tail) {
        r.transports_tail->next_registered_ = t;
    } else {
        r.transports = t;
    }
    r.transports_tail = t;
}

void NetRegistry::remove(Transport* t) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (t->prev_registered_) {
        t->prev_registered_->next_registered_ = t->next_registered_;
    } else if (r.transports == t) {
        r.transports = t->next_registered_;
    }
    if (t->next_registered_) {
        t->next_registered_->prev_registered_ = t->prev_registered_;
    } else if (r.transports_tail == t) {
        r.transports_tail = t->prev_registered_;
    }
    t->next_registered_ = t->prev_registered_ = nullptr;
}

void NetRegistry::add(NetConnection* c) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    c->prev_registered_ = r.connections_tail;
    c->next_registered_ = nullptr;
    if (r.connections_tail) {
        r.connections_tail->next_registered_ = c;
    } else {
        r.connections = c;
    }
    r.connections_tail = c;
}

void NetRegistry::remove(NetConnection* c) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (c->prev_registered_) {
        c->prev_registered_->next_registered_ = c->next_registered_;
    } else if (r.connections == c) {
        r.connections = c->next_registered_;
    }
    if (c->next_registered_) {
        c->next_registered_->prev_registered_ = c->prev_registered_;
    } else if (r.connections_tail == c) {
        r.connections_tail = c->prev_registered_;
    }
    c->next_registered_ = c->prev_registered_ = nullptr;
}

void net_for_each_transport(void (*fn)(Transport& transport, void* user), void* user) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (Transport* t = r.transports; t; t = t->next_registered()) fn(*t, user);
}

void net_for_each_connection(void (*fn)(NetConnection& connection, void* user), void* user) {
    RegistryState& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (NetConnection* c = r.connections; c; c = c->next_registered()) fn(*c, user);
}

// ---------------------------------------------------------------------------
// Transport base
// ---------------------------------------------------------------------------

namespace net_detail {

void register_transport(Transport* transport) { NetRegistry::add(transport); }

void unregister_transport(Transport* transport) { NetRegistry::remove(transport); }

void describe_transport(const Transport& t, char* out, usize cap) {
    const NetAddress local = t.local_address();
    str_format(out, cap, "%s %s %s, %u peers", t.name(),
               t.is_server() ? "server" : (t.is_active() ? "client" : "idle"), local.to_string().c_str(),
               t.peers(nullptr, 0));
}

}  // namespace net_detail

// ---------------------------------------------------------------------------
// net_status
// ---------------------------------------------------------------------------

namespace {

void print_transport(Transport& t, void* user) {
    u32* count = static_cast<u32*>(user);
    ++*count;
    char line[256];
    t.describe(line, sizeof(line));
    log_info("transport %u: %s", *count, line);

    PeerId ids[64];
    const u32 n = t.peers(ids, GRIM_ARRAY_COUNT(ids));
    const u32 shown = n < GRIM_ARRAY_COUNT(ids) ? n : static_cast<u32>(GRIM_ARRAY_COUNT(ids));
    for (u32 i = 0; i < shown; ++i) {
        NetAddress address;
        NetPeerStats s;
        t.peer_address(ids[i], &address);
        if (!t.peer_stats(ids[i], &s)) continue;
        log_info("  peer %08x %-21s rtt %5.1f ms (var %4.1f) loss %4.1f%%  in %llu B / %llu msg  out %llu B / %llu msg",
                 ids[i], address.to_string().c_str(), static_cast<f64>(s.rtt_ms), static_cast<f64>(s.rtt_variance_ms),
                 static_cast<f64>(s.packet_loss) * 100.0, static_cast<unsigned long long>(s.bytes_in),
                 static_cast<unsigned long long>(s.packets_in), static_cast<unsigned long long>(s.bytes_out),
                 static_cast<unsigned long long>(s.packets_out));
    }
    if (n > shown) log_info("  ... %u more peers", n - shown);
}

void print_connection(NetConnection& c, void* user) {
    u32* count = static_cast<u32*>(user);
    ++*count;
    const NetStats& s = c.stats();
    const char* name = c.is_client() ? c.welcome().server_info.c_str() : c.hello().client_name.c_str();
    log_info("connection %u: %s %s '%s' %s [%s] peer %08x", *count, c.is_client() ? "client ->" : "server <-",
             c.transport() ? c.transport()->name() : "-", name, c.address().to_string().c_str(),
             net_connection_state_name(c.state()), c.peer());
    log_info("  rtt %.1f ms  jitter %.1f ms  loss out %.1f%% in %.1f%%  choke %.1f%%  stale %u  malformed %u",
             static_cast<f64>(s.rtt_ms), static_cast<f64>(s.jitter_ms), static_cast<f64>(s.loss_out_pct),
             static_cast<f64>(s.loss_in_pct), static_cast<f64>(s.choke_pct), s.stale_dropped, s.malformed);
    log_info("  in %.2f KB/s %.0f pk/s  out %.2f KB/s %.0f pk/s  total in %llu B out %llu B  seq out %u in %u",
             static_cast<f64>(s.bytes_in_per_sec) / 1024.0, static_cast<f64>(s.packets_in_per_sec),
             static_cast<f64>(s.bytes_out_per_sec) / 1024.0, static_cast<f64>(s.packets_out_per_sec),
             static_cast<unsigned long long>(s.total_bytes_in), static_cast<unsigned long long>(s.total_bytes_out),
             static_cast<unsigned>(c.next_sequence()), static_cast<unsigned>(c.remote_sequence()));
}

void cmd_net_status(const CmdArgs& args) {
    GRIM_UNUSED(args);
    u32 transports = 0;
    net_for_each_transport(print_transport, &transports);
    if (transports == 0) log_info("net_status: no transports");
    u32 connections = 0;
    net_for_each_connection(print_connection, &connections);
    log_info("net_status: %u transport%s, %u connection%s", transports, transports == 1 ? "" : "s", connections,
             connections == 1 ? "" : "s");
}

ConCommand net_status_cmd("net_status", cmd_net_status,
                          "Prints every network transport, its peers and every connection's statistics");

}  // namespace

}  // namespace grim
