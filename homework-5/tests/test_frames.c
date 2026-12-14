#include "test_support.h"
#include "network.h"

static int receivePacket(int descriptor, Packet *packet, struct sockaddr_in *address, int kind)
{
  struct pollfd input = {.fd = descriptor, .events = POLLIN};
  socklen_t length = sizeof(*address);
  for (int attempt = 0; attempt < 6 && poll(&input, 1, 1500) > 0; ++attempt)
  {
    ssize_t count = recvfrom(descriptor, packet, sizeof(*packet), 0,
                             (struct sockaddr *)address, &length);
    if (count < 12)
      return 0;
    if (ntohl(packet->header[0]) != PING)
      return count == 12 + MESSAGE_SIZE && ntohl(packet->header[0]) == (unsigned)kind;
  }
  return 0;
}

static int exchange(int descriptor)
{
  Packet packet;
  struct sockaddr_in address;
  if (!receivePacket(descriptor, &packet, &address, REGISTER))
    return 0;
  Message message = {.ship = 3, .volume = CRANE_ACTOR, .duration = 5};
  packet.header[0] = htonl(WELCOME);
  encodeMessage(&message, packet.data);
  if (sendto(descriptor, &packet, 12 + MESSAGE_SIZE, 0,
             (struct sockaddr *)&address, sizeof(address)) < 0)
    return 0;

  message = (Message){.seq = 7, .action = CARGO, .ship = 0, .volume = 8};
  packet.header[0] = htonl(COMMAND);
  encodeMessage(&message, packet.data);
  for (int attempt = 0; attempt < 2; ++attempt)
  {
    Packet reply;
    if (sendto(descriptor, &packet, 12 + MESSAGE_SIZE, 0,
               (struct sockaddr *)&address, sizeof(address)) < 0 ||
        !receivePacket(descriptor, &reply, &address, RESPONSE) ||
        memcmp(reply.data, packet.data, MESSAGE_SIZE))
      return 0;
  }
  packet.header[0] = htonl(FINISH);
  return sendto(descriptor, &packet, 12, 0, (struct sockaddr *)&address, sizeof(address)) == 12;
}

static int startedOnce(const char *directory)
{
  char path[180], line[200];
  snprintf(path, sizeof(path), "%s/worker_3.txt", directory);
  FILE *output = fopen(path, "r");
  if (!output)
    return 0;
  int starts = 0;
  while (fgets(line, sizeof(line), output))
    if (strstr(line, "seq=7 started"))
      ++starts;
  fclose(output);
  return starts == 1;
}

int testFrames(void)
{
  int descriptor = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in address = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t length = sizeof(address);
  if (descriptor < 0)
    return 0;
  int success = 0;
  TestRun run = {0};
  strcpy(run.directory, "/tmp/port_retry_XXXXXX");
  if (bind(descriptor, (struct sockaddr *)&address, length) == 0 &&
      getsockname(descriptor, (struct sockaddr *)&address, &length) == 0 &&
      mkdtemp(run.directory))
  {
    run.port = ntohs(address.sin_port);
    run.role[3] = CRANE_ACTOR;
    if (startWorker(&run, 3) > 0)
    {
      success = exchange(descriptor) && finishProcess(&run.workers[3], 0, 3) &&
                startedOnce(run.directory);
      stopProcess(&run.workers[3], SIGTERM);
    }
  }
  close(descriptor);
  return success;
}
