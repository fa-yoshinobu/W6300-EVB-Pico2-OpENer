/* Keeps one bad TCP client from stopping OpENer.
 *
 * OpENer runs in a single thread and blocks in recv and send, so a client that
 * sends part of a message or never reads the replies also stops the I/O data.
 * It also asserts when more clients connect than it has session timers.
 * CMakeLists.txt includes this file in generic_networkhandler.c only, so the
 * submodule stays unmodified.
 */
#pragma once
#include <stdbool.h>
#include <sys/types.h>
#include <sys/socket.h>

// Leaves sockets for the listeners, the I/O connections and DHCP. Must stay below
// OPENER_NUMBER_OF_SUPPORTED_SESSIONS.
enum { TCP_GUARD_MAX_CLIENTS = 12 };

int tcp_guard_accept(int listener, struct sockaddr *address, socklen_t *length);
ssize_t tcp_guard_recv(int fd, void *data, size_t length, int flags);
ssize_t tcp_guard_send(int fd, const void *data, size_t length, int flags);

bool tcp_guard_aborted(int fd); // True when the connection must be reset, not shut down.
void tcp_guard_closed(int fd);  // From CloseSocketPlatform, for any socket.
void tcp_guard_poll(void);      // From the OpENer loop. Closes clients that gave up.

#ifdef TCP_GUARD_WRAP
#undef accept
#undef recv
#undef send
#define accept(fd, address, length) tcp_guard_accept(fd, address, length)
#define recv(fd, data, length, flags) tcp_guard_recv(fd, data, length, flags)
#define send(fd, data, length, flags) tcp_guard_send(fd, data, length, flags)
#endif
