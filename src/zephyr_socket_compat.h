#pragma once

#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static inline int opener_setsockopt(int fd, int level, int option,
                                    const void *value, socklen_t length) {
    // Native Zephyr UDP accepts broadcast reception without this option.
    if (level == SOL_SOCKET && option == SO_BROADCAST) return 0;

    // OpENer's POSIX path supplies an IPv4 address; Zephyr expects ip_mreq.
    if (level == IPPROTO_IP && option == IP_MULTICAST_IF && length == sizeof(struct in_addr)) {
        struct ip_mreq request = {0};
        memcpy(&request.imr_interface, value, length);
        return setsockopt(fd, level, option, &request, sizeof request);
    }
    // Each I/O connection binds its own socket to UDP port 2222. Unlike Linux,
    // Zephyr needs SO_REUSEPORT for that.
    if (level == SOL_SOCKET && option == SO_REUSEADDR) {
        int type = 0;
        socklen_t size = sizeof type;
        if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) == 0 && type == SOCK_DGRAM &&
            setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, value, length) < 0) return -1;
    }
    return setsockopt(fd, level, option, value, length);
}

#define setsockopt opener_setsockopt
