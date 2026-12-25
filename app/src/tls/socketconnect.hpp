#ifndef SOCKETCONNECT_HPP_
#define SOCKETCONNECT_HPP_

// TCP connect with a time limit. mbedtls_net_connect() waits for the system's own limit,
// over a minute, and cannot be interrupted: with a weak signal that kept a tile worker, a
// cancelled request or the closing app waiting. No Qt or mbedTLS, so it is host-testable.
namespace SocketConnect
{
enum Error { Ok, UnknownHost, Failed, TimedOut, Stopped };

// Returns a connected, blocking socket, or -1 with *error set. `stop` (may be 0) is asked
// a few times a second whether to give up. The limit is for all addresses together;
// the name lookup before it is the system's and has its own.
int open(const char *host, const char *port, int timeoutMs,
         bool (*stop)(void *), void *stopArg, Error *error);

const char *errorText(Error error);
}

#endif /* SOCKETCONNECT_HPP_ */
