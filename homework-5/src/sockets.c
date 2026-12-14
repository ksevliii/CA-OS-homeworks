#include "network.h"


void transportInit(Transport *transport, const char *address, int port)
{
  memset(transport, 0, sizeof(*transport));
  transport->actor = -1;
  transport->role = -1;
  transport->port = port;
  snprintf(transport->address, sizeof(transport->address), "%s", address);
}

int endpoint(const char *address, int port, struct sockaddr_in *socketAddress)
{
  *socketAddress = (struct sockaddr_in){.sin_family = AF_INET};
  if (port < 1 || port > 65535 || inet_pton(AF_INET, address, &socketAddress->sin_addr) != 1)
    return 0;
  socketAddress->sin_port = htons((uint16_t)port);
  return 1;
}

int socketOptions(int descriptor)
{
  int flags = fcntl(descriptor, F_GETFL, 0);
  return flags >= 0 && fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == 0 &&
         fcntl(descriptor, F_SETFD, FD_CLOEXEC) == 0;
}

int networkInit(Transport *transport)
{
  transport->network = calloc(1, sizeof(Network));
  SOFT_ASSERT(transport->network != NULL, "Cannot allocate UDP buffers", 0);
  Network *network = transport->network;
  network->listener = -1;
  for (int index = 0; index < CONNECTIONS; ++index)
    network->peers[index].actor = -1;
  for (int index = 0; index < ACTORS; ++index)
  {
    network->actors[index].peer = -1;
    network->actors[index].state.occupant = -1;
  }
  return 1;
}

int createTransport(Transport *transport)
{
  struct sockaddr_in address;
  if (!endpoint(transport->address, transport->port, &address) || !networkInit(transport))
    return 0;
  transport->owner = 1;
  int descriptor = socket(AF_INET, SOCK_DGRAM, 0);
  transport->network->listener = descriptor;
  return descriptor >= 0 && socketOptions(descriptor) &&
         bind(descriptor, (struct sockaddr *)&address, sizeof(address)) == 0;
}

void closeTransport(Transport *transport)
{
  if (!transport || !transport->network)
    return;
  Network *network = transport->network;
  if (network->listener >= 0)
  {
    if (!transport->owner && network->peers[0].token)
      sendFrame(network, &network->peers[0], LEAVE, NULL, 0);
    close(network->listener);
  }
  free(network);
  transport->network = NULL;
}

void disconnectPeer(Transport *transport, int index)
{
  NetPeer *peer = &transport->network->peers[index];
  if (!peer->token)
    return;
  if (transport->network->closing)
  {
    peer->token = 0;
    return;
  }
  if (peer->actor >= 0)
  {
    NetActor *actor = &transport->network->actors[peer->actor];
    actor->peer = -1;
    actor->retryAt = 0;
    fprintf(stdout, "Worker %d disconnected; saved work retained\n", peer->actor);
  }
  else if (peer->observer)
    fprintf(stdout, "Observer disconnected\n");
  memset(peer, 0, sizeof(*peer));
  peer->actor = -1;
}
