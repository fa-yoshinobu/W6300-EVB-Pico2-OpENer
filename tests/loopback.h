#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

// Confine the broadcast and I/O listeners to loopback too.
static inline int local_bind(SOCKET s, const struct sockaddr *addr, int len) {
    struct sockaddr_in a = *(const struct sockaddr_in *)addr;
    if (a.sin_addr.s_addr == INADDR_ANY)
        a.sin_addr.s_addr = inet_addr(ntohs(a.sin_port) == 44818 ? "127.0.0.3" : "127.0.0.2");
    return bind(s, (const struct sockaddr *)&a, sizeof a);
}
#define bind local_bind
#include <stdio.h>
static inline int log_send(SOCKET s, const char *data, int n, int flags, const struct sockaddr *addr, int len) {
    const struct sockaddr_in *a = (const void *)addr;
    static int count;
    if (count++ < 2) fprintf(stderr,"UDP %s %d %d\n",inet_ntoa(a->sin_addr),ntohs(a->sin_port),n);
    return sendto(s,data,n,flags,addr,len);
}
#define sendto log_send
