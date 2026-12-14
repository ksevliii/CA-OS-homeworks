#ifndef NETWORK_H
#define NETWORK_H

/** @file network.h
 * @brief UDP datagrams and participant registration.
 */

#include "process.h"
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>

#define OBSERVERS 16                     /**< Maximum simultaneous observers; may reconnect freely. */
#define CONNECTIONS (ACTORS + OBSERVERS) /**< Maximum registered endpoints. */
#define FRAME_SIZE 16384                 /**< Maximum text snapshot or packet buffer size. */
#define MESSAGE_SIZE 56                  /**< Fourteen explicitly encoded 32-bit integers. */
/** @brief UDP frame kinds; no compiler-dependent C structs cross the network. */
enum
{
  REGISTER = 1,
  WELCOME,
  COMMAND,
  RESPONSE,
  SNAPSHOT,
  FINISH,
  REJECT,
  PING,
  PONG,
  LEAVE
};
/** @brief UDP address and registration of one client. */
typedef struct
{
  struct sockaddr_in address; /**< Source address and port. */
  uint32_t token;             /**< Random client launch identifier, zero for an empty slot. */
  double lastSeen;            /**< Last contact in monotonic seconds. */
  int confirmed;              /**< First ping confirms that WELCOME arrived. */
  int actor, observer;        /**< Worker index or observer flag. */
} NetPeer;

/** @brief One datagram, including its type, launch identifier and display revision. */
typedef struct
{
  uint32_t header[3];             /**< Network byte order. */
  unsigned char data[FRAME_SIZE]; /**< Payload without padding. */
} Packet;
/** @brief One actor's server-owned command and last committed local state. */
typedef struct
{
  int peer, pending, ready;  /**< Connection and request/reply availability. */
  double retryAt;            /**< Next command retry time. */
  Message command, response; /**< Saved command survives client disconnection. */
  ActorState state;          /**< State restored when the same actor reconnects. */
} NetActor;
/** @brief Process-local server/client state; allocated on the heap. */
struct Network
{
  int listener, failed, closing; /**< Endpoint status flags. */
  Packet input;                  /**< Shared receive buffer for one event loop. */
  double nextPing;               /**< Next client activity notification. */
  Engine *engine;                /**< Dispatcher context used while waiting for registration. */
  uint32_t snapshotRevision;     /**< Revision of the cached integrated view. */
  int snapshotLength;            /**< Cached display for observers joining late. */
  char snapshot[FRAME_SIZE];     /**< Latest integrated model view. */
  NetPeer peers[CONNECTIONS];    /**< Registered addresses; clients use slot zero only. */
  NetActor actors[ACTORS];       /**< Pending work and committed participant states. */
  ActorState restored;           /**< State received by a reconnecting worker. */
};
/** @brief Allocate UDP state and initialize empty participant slots. */
int networkInit(Transport *transport);

/** @brief Set nonblocking mode and close-on-exec. */
int socketOptions(int descriptor);

/** @brief Validate a numeric IPv4 address and a nonzero UDP port. */
int endpoint(const char *address, int port, struct sockaddr_in *socketAddress);

/** @brief Encode named Message fields as exactly MESSAGE_SIZE bytes. */
void encodeMessage(const Message *message, unsigned char *bytes);

/** @brief Decode a complete fixed-size wire message, rejecting oversized ints. */
int decodeMessage(Message *message, const unsigned char *bytes, size_t size);

/** @brief Send exactly one datagram to a registered address. */
int sendFrame(Network *network, const NetPeer *peer, int kind, const void *data, size_t size);

/** @brief Receive a datagram and report its source. Ignore malformed packets. */
int readFrame(Network *network, NetPeer *source, int *kind, size_t *size);

/** @brief Forget a client address while retaining pending work. */
void disconnectPeer(Transport *transport, int index);

/** @brief Poll and service bounded UDP reads/writes without blocking on a peer. */
int networkPump(Transport *transport, int milliseconds);

/** @brief Validate and handle one server-side frame. */
int handleFrame(Transport *transport, int peer, int kind, const unsigned char *data, size_t size);

/** @brief Send or retry a saved command for a connected actor. */
void sendPending(Transport *transport, int actor);

/** @brief Return true only while every required worker is connected. */
int allConnected(Transport *transport);

/** @brief Format and broadcast the latest state; slow observers skip updates. */
void publishState(Engine *engine, const char *status);

/** @brief Connect a role or observer and wait at most five seconds for welcome. */
int connectClient(Transport *transport, int actor, int role);

/** @brief Read one complete frame and expose the payload to a client caller. */
int clientFrame(Transport *transport, int *kind, const unsigned char **data, size_t *size, int milliseconds);

/** @brief Run the independent integrated display client. */
int observerMain(int argc, char **argv);

/** @brief Parse endpoint CLI values and install termination signal handlers. */
int clientArguments(int argc, char **argv, Transport *transport, int hasActor);

#endif
