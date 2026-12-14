// Internal: process-wide intrusive lists of live transports and initialised
// connections, printed by the `net_status` console command (net_status.cpp).
// Membership changes are mutex-protected so transports may live on worker
// threads (e.g. headless clients in Spike C); net_status itself reads their
// statistics without synchronisation and is meant for the main thread.
#pragma once

namespace grim {

class Transport;
class NetConnection;

struct NetRegistry {
    static void add(Transport* transport);
    static void remove(Transport* transport);
    static void add(NetConnection* connection);
    static void remove(NetConnection* connection);
};

}  // namespace grim
