#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zephyr/kernel.h>
#include "opener_api.h"
#include "networkhandler.h"
#include "opener_error.h"
#include "tcp_guard.h"

MilliSeconds GetMilliSeconds(void) { return (MilliSeconds)k_uptime_get(); }
EipStatus NetworkHandlerInitializePlatform(void) { return kEipStatusOk; }
void ShutdownSocketPlatform(int fd) {
    if (!tcp_guard_aborted(fd)) (void)shutdown(fd, SHUT_RDWR);
}
void CloseSocketPlatform(int fd) {
    tcp_guard_closed(fd);
    (void)zsock_close(fd);
}
int SetSocketToNonBlocking(int fd) { return fcntl(fd, F_SETFL, O_NONBLOCK); }

int SetQosOnSocket(int fd, CipUsint dscp) {
    uint8_t tos = dscp << 2;
    return setsockopt(fd, IPPROTO_IP, IP_TOS, &tos, sizeof tos);
}

int GetSocketErrorNumber(void) { return errno; }
char *GetErrorMessage(int code) { return strerror(code); }
void FreeErrorMessage(char *message) { (void)message; }
void *CipCalloc(size_t count, size_t size) { return calloc(count, size); }
void CipFree(void *ptr) { free(ptr); }



/* Bare-metal Arm GNU newlib can reference this CRT finalization hook.
 * The Zephyr firmware does not exit through a process CRT.
 */
#ifdef CONFIG_NEWLIB_LIBC
__attribute__((weak)) void _fini(void) {}
#endif
