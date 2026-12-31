#include <errno.h>
#include <string.h>
#include <sys_malloc.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/ethernet_mgmt.h>

#include <zephyr/net/net_if.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/reboot.h>
#include "generic_networkhandler.h"
#include "cipethernetlink.h"
#include "ciptcpipinterface.h"
#include "cipconnectionobject.h"
#include "eip_status.h"
#include "io_hal.h"
#include "tcp_guard.h"

LOG_MODULE_REGISTER(adapter, LOG_LEVEL_INF);
static const struct device *const ethernet = DEVICE_DT_GET(DT_NODELABEL(ethernet));

void application_online(bool connected);

static int configure_mac(struct net_if *iface, uint8_t mac[6], uint32_t *serial) {
    uint8_t id[16];
    const ssize_t n = hwinfo_get_device_id(id, sizeof id);
    if (n <= 0) return -EIO;

    // Stable, locally administered unicast address derived from the full board ID.
    uint64_t hash = UINT64_C(14695981039346656037);
    for (ssize_t i = 0; i < n; ++i) {
        hash ^= id[i];
        hash *= UINT64_C(1099511628211);
    }
    for (size_t i = 0; i < 6; ++i) mac[i] = hash >> (i * 8);
    mac[0] = (mac[0] & 0xfc) | 0x02;
    *serial = hash >> 16;

    if (net_if_is_admin_up(iface)) {
        int rc = net_if_down(iface);
        if (rc < 0) return rc;
    }
    struct ethernet_req_params params = {0};
    memcpy(params.mac_address.addr, mac, 6);
    int rc = net_mgmt(NET_REQUEST_ETHERNET_SET_MAC_ADDRESS, iface, &params, sizeof params);
    if (rc < 0) return rc;
    rc = net_if_up(iface);
    if (rc < 0) return rc;

    // Let the Zephyr stack decide which multicast destinations to accept.
    const struct ethernet_api *api = ethernet->api;
    const struct ethernet_config config = {.promisc_mode = true};
    return api->set_config(ethernet, iface, ETHERNET_CONFIG_TYPE_PROMISC_MODE, &config);
}

static int configure_ipv4(struct net_if *iface) {
#ifdef CONFIG_ADAPTER_DHCP
    net_dhcpv4_start(iface);
#else
    struct net_in_addr addr, mask, gw;
    if (net_addr_pton(AF_INET, CONFIG_ADAPTER_ADDRESS, &addr) < 0 ||
        net_addr_pton(AF_INET, CONFIG_ADAPTER_MASK, &mask) < 0 ||
        net_addr_pton(AF_INET, CONFIG_ADAPTER_GATEWAY, &gw) < 0) return -EINVAL;
    if (!net_if_ipv4_addr_add(iface, &addr, NET_ADDR_MANUAL, 0) ||
        !net_if_ipv4_set_netmask_by_addr(iface, &addr, &mask)) return -EIO;
    net_if_ipv4_set_gw(iface, &gw);
#endif
    return 0;
}

static void multicast_probe(void) {
    int fd = zsock_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        LOG_ERR("Probe socket: %d", errno);
        return;
    }
    struct sockaddr_in bind_addr = {.sin_family = AF_INET, .sin_port = htons(2223)};
    struct ip_mreq membership = {0};
    net_addr_pton(AF_INET, "239.192.0.42", &membership.imr_multiaddr);
    if (zsock_bind(fd, (struct sockaddr *)&bind_addr, sizeof bind_addr) < 0 ||
        zsock_setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof membership) < 0) {
        LOG_ERR("Probe bind/join: %d", errno);
        zsock_close(fd);
        return;
    }
    LOG_INF("Multicast probe listening on 239.192.0.42:2223");
    for (;;) {
        uint8_t bytes[128];
        int count = zsock_recv(fd, bytes, sizeof bytes, 0);
        if (count < 0) {
            LOG_ERR("Probe receive: %d", errno);
            break;
        }
        LOG_INF("Probe received %d bytes", count);
        LOG_HEXDUMP_INF(bytes, count, "Probe");
    }
    zsock_close(fd);
}

int main(void) {
    uint8_t mac[6];
    uint32_t serial;
    io_init();
    io_set_status(MS_BOOT, NS_OFFLINE);

    struct net_if *iface = device_is_ready(ethernet) ? net_if_lookup_by_dev(ethernet) : NULL;
    if (!iface) {
        LOG_ERR("W6300 interface unavailable");
        goto fail;
    }
    int rc = configure_mac(iface, mac, &serial);
    if (!rc) rc = configure_ipv4(iface);
    if (rc) {
        LOG_ERR("Ethernet configuration failed: %d", rc);
        goto fail;
    }

    struct net_in_addr ip;
    for (;;) {
        struct net_in_addr *addr = net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);
        if (addr && net_if_is_carrier_ok(iface)) {
            ip = *addr;
            break;
        }
        k_sleep(K_MSEC(100));
    }
    char ip_text[NET_IPV4_ADDR_LEN];
    net_addr_ntop(AF_INET, &ip, ip_text, sizeof ip_text);
    LOG_INF("IPv4 ready at %s", ip_text);
    if (IS_ENABLED(CONFIG_ADAPTER_NETWORK_ONLY)) {
        multicast_probe();
        return 0;
    }

    struct net_in_addr mask = net_if_ipv4_get_netmask_by_addr(iface, &ip);
    struct net_in_addr gateway = net_if_ipv4_get_gw(iface);
    DoublyLinkedListInitialize(&connection_list, CipConnectionObjectListArrayAllocator,
                               CipConnectionObjectListArrayFree);
    SetDeviceSerialNumber(serial);
    if (CipStackInit((uint16_t)sys_rand32_get()) != kEipStatusOk) goto fail;
    CipEthernetLinkSetMac(mac);
    g_tcpip.config_control = IS_ENABLED(CONFIG_ADAPTER_DHCP) ? kTcpipCfgCtrlDhcp : kTcpipCfgCtrlStaticIp;
    g_tcpip.interface_configuration.ip_address = ip.s_addr;
    g_tcpip.interface_configuration.network_mask = mask.s_addr;
    g_tcpip.interface_configuration.gateway = gateway.s_addr;
    CipTcpIpCalculateMulticastIp(&g_tcpip);
    if (NetworkHandlerInitialize() != kEipStatusOk) goto fail;
    LOG_INF("OpENer ready");
    int64_t report_at = k_uptime_get() + 60000;
    bool online = true;
    application_online(online);

    for (;;) {
        if (NetworkHandlerProcessCyclic() != kEipStatusOk) {
            LOG_ERR("OpENer stopped, restarting");
            io_set_status(MS_ERROR, NS_OFFLINE);
            k_sleep(K_SECONDS(2));
            sys_reboot(SYS_REBOOT_COLD);
        }
        tcp_guard_poll();
        eip_status_update();
        int64_t now = k_uptime_get();
        if (now >= report_at) {
            struct sys_memory_stats stats;
            if (malloc_runtime_stats_get(&stats) == 0) {
                LOG_INF("libc heap free=%zu used=%zu peak=%zu",
                        stats.free_bytes, stats.allocated_bytes, stats.max_allocated_bytes);
            }
            report_at = now + 60000;
        }
        struct net_in_addr *addr = net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);
        bool connected = addr && net_if_is_carrier_ok(iface);
        if (connected) {
            struct net_in_addr next_mask = net_if_ipv4_get_netmask_by_addr(iface, addr);
            if (addr->s_addr != ip.s_addr || next_mask.s_addr != mask.s_addr ||
                net_if_ipv4_get_gw(iface).s_addr != gateway.s_addr) {
                LOG_INF("IPv4 configuration changed, restarting");
                k_sleep(K_MSEC(100));
                sys_reboot(SYS_REBOOT_COLD);
            }
        }
        if (connected != online) {
            online = connected;
            application_online(online);
        }
    }

fail:
    io_set_status(MS_ERROR, NS_OFFLINE);
    return 1;
}
