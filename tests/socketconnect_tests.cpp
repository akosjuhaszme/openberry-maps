#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "tls/socketconnect.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

namespace {

double now()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// A listening (or only bound) socket on a free local port.
int localSocket(char *port, bool listening)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(bind(fd, reinterpret_cast<struct sockaddr *>(&a), sizeof a) == 0);
    socklen_t len = sizeof a;
    getsockname(fd, reinterpret_cast<struct sockaddr *>(&a), &len);
    sprintf(port, "%d", ntohs(a.sin_port));
    if (listening) REQUIRE(listen(fd, 0) == 0);
    return fd;
}

struct Stopper { double at; };
bool stopLater(void *arg) { return now() > static_cast<Stopper *>(arg)->at; }

} // namespace

TEST_CASE("connects and gives back a blocking socket")
{
    char port[16];
    const int server = localSocket(port, true);
    SocketConnect::Error error = SocketConnect::Failed;
    const int fd = SocketConnect::open("127.0.0.1", port, 2000, 0, 0, &error);
    REQUIRE(fd >= 0);
    CHECK(error == SocketConnect::Ok);
    CHECK((fcntl(fd, F_GETFL, 0) & O_NONBLOCK) == 0);
    close(fd);
    close(server);
}

TEST_CASE("a refused connection fails at once")
{
    char port[16];
    const int bound = localSocket(port, false);
    SocketConnect::Error error = SocketConnect::Ok;
    const double start = now();
    CHECK(SocketConnect::open("127.0.0.1", port, 5000, 0, 0, &error) == -1);
    CHECK(error == SocketConnect::Failed);
    CHECK(now() - start < 1.0);
    close(bound);
}

TEST_CASE("a server that does not answer: time limit and stop")
{
    // With its queue full a listening socket ignores new connections.
    char port[16];
    const int server = localSocket(port, true);
    int fill[8];
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    socklen_t len = sizeof a;
    getsockname(server, reinterpret_cast<struct sockaddr *>(&a), &len);
    for (int i = 0; i < 8; ++i) {
        fill[i] = socket(AF_INET, SOCK_STREAM, 0);
        fcntl(fill[i], F_SETFL, O_NONBLOCK);
        connect(fill[i], reinterpret_cast<struct sockaddr *>(&a), sizeof a);
    }
    usleep(100000);

    SocketConnect::Error error = SocketConnect::Ok;
    double start = now();
    CHECK(SocketConnect::open("127.0.0.1", port, 1000, 0, 0, &error) == -1);
    CHECK(error == SocketConnect::TimedOut);
    CHECK(now() - start > 0.8);
    CHECK(now() - start < 2.0);

    Stopper stopper = { now() + 0.3 };
    start = now();
    CHECK(SocketConnect::open("127.0.0.1", port, 10000, stopLater, &stopper, &error) == -1);
    CHECK(error == SocketConnect::Stopped);
    CHECK(now() - start < 1.0);

    for (int i = 0; i < 8; ++i) close(fill[i]);
    close(server);
}
