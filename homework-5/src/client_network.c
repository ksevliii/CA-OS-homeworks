#include "network.h"
#include <sys/random.h>

int clientFrame(Transport *transport, int *kind, const unsigned char **data,
                size_t *size, int milliseconds)
{
  Network *network = transport->network;
  NetPeer *peer = &network->peers[0];
  double now = monotonic();
  if (transport->meta.count && now >= network->nextPing)
  {
    if (now - peer->lastSeen > 6)
      return -1;
    sendFrame(network, peer, PING, NULL, 0);
    network->nextPing = now + 0.5;
  }
  struct pollfd descriptor = {.fd = network->listener, .events = POLLIN};
  int result = poll(&descriptor, 1, milliseconds);
  if (result < 0)
    return errno == EINTR ? 0 : -1;
  if (descriptor.revents & (POLLERR | POLLNVAL))
    return -1;
  if (!(descriptor.revents & POLLIN))
    return 0;
  NetPeer source = {0};
  result = readFrame(network, &source, kind, size);
  if (result <= 0)
    return result;
  if (source.token != peer->token)
    return 0;
  peer->lastSeen = monotonic();
  *data = network->input.data;
  if (*kind == PONG || (*kind == WELCOME && transport->meta.count))
    return 0;
  if (*kind == SNAPSHOT && transport->meta.count)
  {
    uint32_t revision = ntohl(network->input.header[2]);
    if (revision <= network->snapshotRevision)
      return 0;
    network->snapshotRevision = revision;
  }
  return 1;
}

int connectClient(Transport *transport, int actor, int role)
{
  struct sockaddr_in address;
  if (!endpoint(transport->address, transport->port, &address) || !networkInit(transport))
    return 0;
  Network *network = transport->network;
  NetPeer *peer = &network->peers[0];
  peer->address = address;
  network->listener = socket(AF_INET, SOCK_DGRAM, 0);
  if (network->listener < 0 || !socketOptions(network->listener) ||
      connect(network->listener, (struct sockaddr *)&address, sizeof(address)) < 0 ||
      getrandom(&peer->token, sizeof(peer->token), 0) != sizeof(peer->token))
    return 0;
  if (!peer->token)
    peer->token = 1;
  Message registration = {.action = HELLO, .ship = actor, .volume = role};
  unsigned char bytes[MESSAGE_SIZE];
  encodeMessage(&registration, bytes);
  double retryAt = 0;
  double deadline = monotonic() + 5;
  while (!interrupted && monotonic() < deadline)
  {
    int kind;
    size_t size;
    const unsigned char *data;
    if (monotonic() >= retryAt)
    {
      sendFrame(network, peer, REGISTER, bytes, sizeof(bytes));
      retryAt = monotonic() + 0.3;
    }
    int result = clientFrame(transport, &kind, &data, &size, 50);
    if (result < 0)
      return 0;
    if (result == 1)
    {
      if (kind == COMMAND || kind == SNAPSHOT)
        continue;
      Message welcome;
      if (kind != WELCOME || !decodeMessage(&welcome, data, size) ||
          welcome.ship != actor || actor >= welcome.duration || welcome.duration < 1 || welcome.duration > ACTORS ||
          (actor >= 0 && welcome.volume != role))
        return 0;
      transport->actor = actor;
      transport->role = role;
      transport->meta.count = welcome.duration;
      if (actor >= 0)
        transport->meta.role[actor] = role;
      transport->network->restored = (ActorState){.phase = welcome.warehouseData[0],
                                                  .occupant = welcome.warehouseData[1],
                                                  .lastSeq = welcome.warehouseData[2]};
      return 1;
    }
  }
  return 0;
}

int attachTransport(Transport *transport, int actor)
{
  return connectClient(transport, actor, transport->role);
}
