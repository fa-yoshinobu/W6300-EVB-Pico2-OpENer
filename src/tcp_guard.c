#include <errno.h>
#if __has_include(<poll.h>)
#include <poll.h>
#else
#include <sys/poll.h> // ESP-IDF
#endif
#include <stdbool.h>
#include "generic_networkhandler.h"
#include "encap.h"
#include "tcp_guard.h"

// A normal message arrives in one piece. The wait delays I/O, so it stays below
// the shortest I/O timeout (4 x 10 ms).
enum { WAIT_MS = 20, REGISTER_MS = 10000 };

_Static_assert(TCP_GUARD_MAX_CLIENTS < OPENER_NUMBER_OF_SUPPORTED_SESSIONS,
               "OpENer needs a free session timer for every client");

static struct {
    int fd;
    MilliSeconds last_message;
    bool used, aborted;
} clients[TCP_GUARD_MAX_CLIENTS]; // Used only by the OpENer thread.

static int find(int fd) {
    for (int i = 0; i < TCP_GUARD_MAX_CLIENTS; ++i) {
        if (clients[i].used && clients[i].fd == fd) return i;
    }
    return -1;
}

// A normal close keeps the connection in memory until the client closes too, and
// a bad client may never do that. A reset frees it at once.
static void reset_on_close(int fd) {
    const struct linger now = {.l_onoff = 1, .l_linger = 0};
    (void)setsockopt(fd, SOL_SOCKET, SO_LINGER, &now, sizeof now);
}

static void give_up(int fd) {
    const int client = find(fd);
    if (client >= 0) clients[client].aborted = true;
    reset_on_close(fd);
}

int tcp_guard_accept(int listener, struct sockaddr *address, socklen_t *length) {
    const int fd = accept(listener, address, length);
    if (fd < 0) return fd;
    for (int i = 0; i < TCP_GUARD_MAX_CLIENTS; ++i) {
        if (clients[i].used) continue;
        clients[i].fd = fd;
        clients[i].last_message = GetMilliSeconds();
        clients[i].used = true;
        clients[i].aborted = false;
        return fd;
    }
    reset_on_close(fd);
    CloseSocketPlatform(fd);
    errno = ECONNABORTED;
    return -1;
}

// True when fd is ready before the wait that began at start ends.
static bool wait_for(int fd, short events, MilliSeconds start) {
    const MilliSeconds elapsed = GetMilliSeconds() - start;
    struct pollfd p = {.fd = fd, .events = events};
    return elapsed < WAIT_MS && poll(&p, 1, WAIT_MS - elapsed) > 0;
}

// Returns length bytes, or 0 to make OpENer close the connection.
ssize_t tcp_guard_recv(int fd, void *data, size_t length, int flags) {
    const MilliSeconds start = GetMilliSeconds();
    size_t done = 0;
    while (done < length) {
        const ssize_t count = recv(fd, (char *)data + done, length - done, flags | MSG_DONTWAIT);
        if (count > 0) done += count;
        else if (count == 0) return 0;
        else if (errno != EAGAIN && errno != EWOULDBLOCK) return -1;
        else if (!wait_for(fd, POLLIN, start)) {
            give_up(fd);
            return 0;
        }
    }
    const int client = find(fd);
    if (client >= 0) clients[client].last_message = GetMilliSeconds();
    return done;
}

ssize_t tcp_guard_send(int fd, const void *data, size_t length, int flags) {
    const MilliSeconds start = GetMilliSeconds();
    size_t done = 0;
    while (done < length) {
        const ssize_t count = send(fd, (const char *)data + done, length - done, flags | MSG_DONTWAIT);
        if (count > 0) {
            done += count;
            continue;
        }
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOBUFS || errno == ENOMEM) &&
            wait_for(fd, POLLOUT, start)) continue;
        // Part of a reply may be lost, so the connection cannot be used again.
        give_up(fd);
        break;
    }
    return done;
}

bool tcp_guard_aborted(int fd) {
    const int client = find(fd);
    return client >= 0 && clients[client].aborted;
}

void tcp_guard_closed(int fd) {
    const int client = find(fd);
    if (client >= 0) clients[client].used = false;
}

void tcp_guard_poll(void) {
    const MilliSeconds now = GetMilliSeconds();
    for (int i = 0; i < TCP_GUARD_MAX_CLIENTS; ++i) {
        if (!clients[i].used) continue;
        const int fd = clients[i].fd;
        // OpENer itself times out clients that have registered a session.
        const bool registered = SocketTimerArrayGetSocketTimer(g_timestamps, OPENER_NUMBER_OF_SUPPORTED_SESSIONS, fd);
        if (!clients[i].aborted && (registered || now - clients[i].last_message < REGISTER_MS)) continue;
        give_up(fd);
        CloseTcpSocket(fd);
        RemoveSession(fd);
    }
}
