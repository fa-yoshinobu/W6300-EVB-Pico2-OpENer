// Windows loopback integration fixture. Never used by the firmware.
#include "generic_networkhandler.h"
#include "cipethernetlink.h"
#include "ciptcpipinterface.h"
#include "cipconnectionobject.h"
#include "io_platform.h"
#include "io_hal.h"

void application_online(bool connected);
void platform_init(void) {}
void platform_lock(void) {}
void platform_unlock(void) {}
int64_t platform_time_us(void) { return (int64_t)GetTickCount64() * 1000; }
bool platform_temperature(float *c) { *c = 25; return true; }
void platform_output(const uint8_t *bytes) {}
void platform_status(const char *ms, const char *ns) { printf("%s %s\n", ms, ns); }
void *CipCalloc(size_t n, size_t size) { return calloc(n, size); }
void CipFree(void *p) { free(p); }

int main(void) {
    setbuf(stdout, NULL);
    io_init();
    DoublyLinkedListInitialize(&connection_list, CipConnectionObjectListArrayAllocator,
                               CipConnectionObjectListArrayFree);
    SetDeviceSerialNumber(1);
    if (CipStackInit(123) != kEipStatusOk) return 1;
    g_tcpip.interface_configuration.ip_address = inet_addr("127.0.0.2");
    g_tcpip.interface_configuration.network_mask = inet_addr("255.0.0.0");
    CipTcpIpCalculateMulticastIp(&g_tcpip);
    if (NetworkHandlerInitialize() != kEipStatusOk) return 2;
    application_online(true);
    while (NetworkHandlerProcessCyclic() == kEipStatusOk) {}
    return 3;
}
