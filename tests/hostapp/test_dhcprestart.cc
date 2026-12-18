// Host test of T328 S13's last step (review finding 1 of rel035): Use DHCP back on, after DHCP off, starts the DHCP client again.
// Built from the host's lwIP core (host-app/software/lwip: dhcp.c, netif.c, udp.c, ... with the board's lwipopts.h; lwipstub/ holds the two
// arch headers a 64-bit host build needs) and dhcp_start_if_stopped() of host-app/software/io/network/network_interface.h, the call that
// NetworkInterface::effectuate_settings makes when Use DHCP is on and the link is up.
// Covered: what lwIP's dhcp_start and dhcp_stop leave behind, and that the helper starts a stopped or a missing client and leaves a running
// one alone. Not covered: effectuate_settings' own branches (link up, the interface added, Use DHCP read from the store): its .cc casts
// string literals to int in net_config[], which a 64-bit compile refuses; that part stays the board step of S13.
#include "network_interface.h"
extern "C" {
#include "lwip/init.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"
}
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int sent;   // frames lwIP handed to the driver: a start with the link up sends a DHCP DISCOVER
static err_t link_out(struct netif *, struct pbuf *) { sent++; return ERR_OK; }
static err_t if_init(struct netif *n)
{
    static const u8_t mac[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x01 };
    n->linkoutput = link_out;
    n->output = etharp_output;
    n->mtu = 1500;
    n->hwaddr_len = 6;
    memcpy(n->hwaddr, mac, 6);
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    return ERR_OK;
}
extern "C" u32_t sys_now(void) { return 0; }
extern "C" sys_prot_t sys_arch_protect(void) { return 0; }
extern "C" void sys_arch_unprotect(sys_prot_t) { }
extern "C" void sys_init(void) { }
extern "C" err_t tcpip_try_callback(tcpip_callback_fn, void *) { return ERR_MEM; }   // only the loopback and the empty pool call it; neither happens here

static void up(struct netif *n)
{
    ip4_addr_t z;
    ip4_addr_set_zero(&z);
    memset(n, 0, sizeof(*n));
    netif_add(n, &z, &z, &z, NULL, if_init, ethernet_input);
    netif_set_up(n);
    netif_set_link_up(n);
}

int main()
{
    lwip_init();
    struct netif nif;
    up(&nif);

    // the start with Use DHCP on: link_up() calls dhcp_start, lwIP allocates the client and sends DISCOVER
    dhcp_start(&nif);
    struct dhcp *d = netif_dhcp_data(&nif);
    CHECK(d != NULL);
    CHECK(d && d->state == DHCP_STATE_SELECTING);
    int s0 = sent;
    CHECK(s0 >= 1);

    // saving the page with DHCP still on: the running client is left alone (no restart, no second DISCOVER)
    CHECK(!dhcp_start_if_stopped(&nif));
    CHECK(sent == s0);
    CHECK(netif_dhcp_data(&nif) == d && d->state == DHCP_STATE_SELECTING);

    // Use DHCP off: effectuate_settings calls dhcp_stop and sets the static address. lwIP keeps the struct with the client OFF, so the old test
    // "!netif_dhcp_data()" took the stopped client for a running one
    dhcp_stop(&nif);
    CHECK(netif_dhcp_data(&nif) == d);
    CHECK(d->state == DHCP_STATE_OFF);
    ip4_addr_t ip, mask, gw;
    IP4_ADDR(&ip, 192, 0, 2, 64); IP4_ADDR(&mask, 255, 255, 255, 0); IP4_ADDR(&gw, 192, 0, 2, 1);   // RFC 5737 TEST-NET-1
    netif_set_addr(&nif, &ip, &mask, &gw);
    int s1 = sent;

    // Use DHCP on again: the client starts, DISCOVER goes out
    CHECK(dhcp_start_if_stopped(&nif));
    CHECK(netif_dhcp_data(&nif) != NULL && netif_dhcp_data(&nif)->state == DHCP_STATE_SELECTING);
    CHECK(sent > s1);

    // an interface whose client lwIP never allocated (Use DHCP off since the start, then on): it starts too
    struct netif nif2;
    up(&nif2);
    CHECK(netif_dhcp_data(&nif2) == NULL);
    CHECK(dhcp_start_if_stopped(&nif2));
    CHECK(netif_dhcp_data(&nif2) != NULL && netif_dhcp_data(&nif2)->state == DHCP_STATE_SELECTING);

    if (!fails) {
        printf("PASS T328 S13: Use DHCP on after off starts the stopped client (lwIP keeps its struct OFF); a running client is left alone; a missing one starts\n");
    }
    printf("test_dhcprestart: %d failed\n", fails);
    return fails ? 1 : 0;
}
