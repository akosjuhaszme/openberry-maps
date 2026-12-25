#include "socketconnect.hpp"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

namespace {

const int kSliceMs = 200;
const int kSendTimeoutS = 30;   // a dead connection must not block a write for ever

// Waits until the socket is writable. false = failed, timed out or stopped.
bool waitConnected(int fd, int *leftMs, bool (*stop)(void *), void *stopArg, SocketConnect::Error *error)
{
    for (;;) {
        if (stop && stop(stopArg)) { *error = SocketConnect::Stopped; return false; }
        if (*leftMs <= 0) { *error = SocketConnect::TimedOut; return false; }
        const int slice = *leftMs < kSliceMs ? *leftMs : kSliceMs;
        fd_set w;
        FD_ZERO(&w);
        FD_SET(fd, &w);
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = slice * 1000;
        const int n = select(fd + 1, 0, &w, 0, &tv);
        if (n < 0 && errno != EINTR) { *error = SocketConnect::Failed; return false; }
        if (n > 0) {
            int err = 0;
            socklen_t len = sizeof err;
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&err), &len) == 0 && err == 0)
                return true;
            *error = SocketConnect::Failed;
            return false;
        }
        *leftMs -= slice;
    }
}

} // namespace

namespace SocketConnect
{

int open(const char *host, const char *port, int timeoutMs,
         bool (*stop)(void *), void *stopArg, Error *error)
{
    signal(SIGPIPE, SIG_IGN);   // as mbedtls_net_connect() does: a closed socket is an error, not a crash
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    struct addrinfo *list = 0;
    if (getaddrinfo(host, port, &hints, &list) != 0) {
        *error = UnknownHost;
        return -1;
    }
    int result = -1, leftMs = timeoutMs;
    *error = Failed;
    for (const struct addrinfo *a = list; a && result < 0; a = a->ai_next) {
        const int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) { *error = Failed; continue; }
        const int flags = fcntl(fd, F_GETFL, 0);
        bool ok = fd < FD_SETSIZE && flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
        if (!ok) *error = Failed;
        if (ok && connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            ok = errno == EINPROGRESS;
            if (!ok) *error = Failed;
            // Leave half of the time for the next address (IPv6 without a route, for example).
            int share = a->ai_next ? leftMs / 2 : leftMs;
            const int before = share;
            if (ok) ok = waitConnected(fd, &share, stop, stopArg, error);
            leftMs -= before - share;
        }
        if (ok && fcntl(fd, F_SETFL, flags) != 0) { ok = false; *error = Failed; }
        if (!ok) {
            close(fd);
            if (*error == Stopped) break;
            continue;
        }
        struct timeval tv;
        tv.tv_sec = kSendTimeoutS;
        tv.tv_usec = 0;
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&tv), sizeof tv);
        result = fd;
        *error = Ok;
    }
    freeaddrinfo(list);
    return result;
}

const char *errorText(Error error)
{
    switch (error) {
    case UnknownHost: return "server name not found";
    case TimedOut: return "no answer from the server in time";
    case Stopped: return "stopped";
    case Failed: return "connection failed";
    default: return "";
    }
}

} // namespace SocketConnect
