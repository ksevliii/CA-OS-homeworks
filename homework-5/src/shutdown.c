#include "network.h"

void shutdownActors(Transport *transport)
{
  Network *network = transport->network;
  if (!network)
    return;
  network->closing = 1;
  double deadline = monotonic() + 1;
  double retryAt = 0;
  while (monotonic() < deadline)
  {
    double now = monotonic();
    int remaining = 0;
    for (int index = 0; index < CONNECTIONS; ++index)
    {
      NetPeer *peer = &network->peers[index];
      if (!peer->token)
        continue;
      ++remaining;
      if (now >= retryAt)
        sendFrame(network, peer, FINISH, network->snapshot,
                  peer->observer ? (size_t)network->snapshotLength : 0);
    }
    if (now >= retryAt)
      retryAt = now + 0.1;
    if (!remaining || !networkPump(transport, 20))
      break;
  }
}
