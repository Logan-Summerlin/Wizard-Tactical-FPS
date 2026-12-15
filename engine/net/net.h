// engine/net umbrella header (docs/design/net.md).
//
//   net_types.h          NetAddress, PeerId, NetChannel, NetEvent, NetPeerStats, NetClock
//   transport.h          Transport interface (module seam, ADR-0008)
//   loopback_transport.h LoopbackHub, LoopbackTransport (in-process)
//   enet_transport.h     EnetTransport (UDP, prototype)
//   fake_net.h           FakeNetConditions decorator (net_fakelag/loss/jitter)
//   connection.h         NetConnection: handshake, sequencing, acks, keepalive, timeout
//   net_stats.h          NetStats (rtt, jitter, loss, rates, choke)
//   clock_sync.h         ClockSync: server clock estimate, command tick, interpolation time
#pragma once

#include "engine/net/clock_sync.h"
#include "engine/net/connection.h"
#include "engine/net/enet_transport.h"
#include "engine/net/fake_net.h"
#include "engine/net/loopback_transport.h"
#include "engine/net/net_stats.h"
#include "engine/net/net_types.h"
#include "engine/net/transport.h"
