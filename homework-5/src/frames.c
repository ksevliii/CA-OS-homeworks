#include "network.h"

void encodeMessage(const Message *message, unsigned char *bytes)
{
  int values[14] = {message->seq, message->action, message->ship,
                    message->volume, message->duration, message->delay};
  for (int index = 0; index < 8; ++index)
    values[6 + index] = message->warehouseData[index];
  for (int index = 0; index < 14; ++index)
  {
    uint32_t value = htonl((uint32_t)values[index]);
    memcpy(bytes + index * 4, &value, 4);
  }
}

int decodeMessage(Message *message, const unsigned char *bytes, size_t size)
{
  if (size != MESSAGE_SIZE)
    return 0;
  int values[14];
  for (int index = 0; index < 14; ++index)
  {
    uint32_t value;
    memcpy(&value, bytes + index * 4, 4);
    value = ntohl(value);
    if (value > INT_MAX && value != UINT32_MAX)
      return 0;
    values[index] = value == UINT32_MAX ? -1 : (int)value;
  }
  *message = (Message){.seq = values[0], .action = values[1], .ship = values[2], .volume = values[3], .duration = values[4], .delay = values[5]};
  for (int index = 0; index < 8; ++index)
    message->warehouseData[index] = values[6 + index];
  return 1;
}

int sendFrame(Network *network, const NetPeer *peer, int kind, const void *data, size_t size)
{
  SOFT_ASSERT(network && peer && size <= FRAME_SIZE, "Invalid datagram", 0);
  Packet packet;
  packet.header[0] = htonl((uint32_t)kind);
  packet.header[1] = htonl(peer->token);
  packet.header[2] = htonl(network->snapshotRevision);
  if (size)
    memcpy(packet.data, data, size);
  size_t length = sizeof(packet.header) + size;
  ssize_t sent = sendto(network->listener, &packet, length, 0,
                        (const struct sockaddr *)&peer->address, sizeof(peer->address));
  return sent == (ssize_t)length;
}

int readFrame(Network *network, NetPeer *source, int *kind, size_t *size)
{
  Packet *packet = &network->input;
  socklen_t addressSize = sizeof(source->address);
  ssize_t count = recvfrom(network->listener, packet, sizeof(*packet), MSG_TRUNC,
                           (struct sockaddr *)&source->address, &addressSize);
  if (count < 0)
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK ? 0 : -1;
  if ((size_t)count < sizeof(packet->header) || (size_t)count > sizeof(*packet))
    return 0;
  *kind = (int)ntohl(packet->header[0]);
  source->token = ntohl(packet->header[1]);
  *size = (size_t)count - sizeof(packet->header);
  return source->token && *kind >= REGISTER && *kind <= LEAVE;
}
