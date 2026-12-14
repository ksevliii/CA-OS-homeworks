#include "network.h"

static int findPeer(Network *network, const NetPeer *source)
{
  for (int index = 0; index < CONNECTIONS; ++index)
  {
    NetPeer *peer = &network->peers[index];
    if (peer->token == source->token &&
        peer->address.sin_port == source->address.sin_port &&
        peer->address.sin_addr.s_addr == source->address.sin_addr.s_addr)
      return index;
  }
  return -1;
}

static void servicePeer(Transport *transport)
{
  Network *network = transport->network;
  NetPeer source = {.actor = -1, .lastSeen = monotonic()};
  int kind;
  size_t size;
  int result = readFrame(network, &source, &kind, &size);
  if (result <= 0)
  {
    if (result < 0)
      network->failed = 1;
    return;
  }
  int index = findPeer(network, &source);
  if (index < 0)
  {
    if (kind != REGISTER || network->closing)
      return;
    index = 0;
    while (index < CONNECTIONS && network->peers[index].token)
      ++index;
    if (index == CONNECTIONS)
    {
      sendFrame(network, &source, REJECT, NULL, 0);
      return;
    }
    network->peers[index] = source;
  }
  NetPeer *peer = &network->peers[index];
  if (kind == LEAVE && !size)
  {
    disconnectPeer(transport, index);
    return;
  }
  if (network->closing)
    return;
  if (kind == PING && !size)
  {
    peer->lastSeen = source.lastSeen;
    peer->confirmed = 1;
    sendFrame(network, peer, PONG, NULL, 0);
    if (peer->observer && network->snapshotLength &&
        ntohl(network->input.header[2]) != network->snapshotRevision)
      sendFrame(network, peer, SNAPSHOT, network->snapshot, network->snapshotLength);
    return;
  }
  if (handleFrame(transport, index, kind, network->input.data, size))
    peer->lastSeen = source.lastSeen;
  else if (peer->actor < 0 && !peer->observer)
  {
    sendFrame(network, peer, REJECT, NULL, 0);
    disconnectPeer(transport, index);
  }
}

int networkPump(Transport *transport, int milliseconds)
{
  Network *network = transport->network;
  if (!network->closing)
  {
    double now = monotonic();
    for (int index = 0; index < CONNECTIONS; ++index)
      if (network->peers[index].token && now - network->peers[index].lastSeen > 4)
        disconnectPeer(transport, index);
    for (int index = 0; index < transport->meta.count; ++index)
      sendPending(transport, index);
  }
  struct pollfd descriptor = {.fd = network->listener, .events = POLLIN};
  int result = poll(&descriptor, 1, milliseconds);
  if ((result < 0 && errno != EINTR) || (descriptor.revents & (POLLERR | POLLNVAL)))
    network->failed = 1;
  if (descriptor.revents & POLLIN)
    servicePeer(transport);
  return !network->failed;
}

int putMessage(Transport *transport, int actor, int reply, Message message)
{
  SOFT_ASSERT(transport && transport->network, "UDP endpoint is required", 0);
  SOFT_ASSERT(actor >= 0 && actor < transport->meta.count, "Invalid actor", 0);
  if (!transport->owner)
  {
    unsigned char bytes[MESSAGE_SIZE];
    encodeMessage(&message, bytes);
    return reply && sendFrame(transport->network, &transport->network->peers[0], RESPONSE, bytes, sizeof(bytes));
  }
  NetActor *slot = &transport->network->actors[actor];
  if (reply || slot->pending)
    return 0;
  slot->command = message;
  slot->pending = 1;
  slot->retryAt = 0;
  sendPending(transport, actor);
  return 1;
}

int getMessage(Transport *transport, int actor, int reply, Message *message)
{
  if (!transport->owner || !reply || actor < 0 || actor >= transport->meta.count)
    return -1;
  if (!networkPump(transport, 0))
    return -1;
  NetActor *slot = &transport->network->actors[actor];
  if (!slot->ready)
    return 0;
  *message = slot->response;
  slot->ready = slot->pending = 0;
  slot->retryAt = 0;
  return 1;
}
