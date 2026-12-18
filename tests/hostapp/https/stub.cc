// T239.4.2 Mac test (tests/hostapp/https): the board below https_board.cc - FreeRTOS ticks, NetworkInterface, the Network settings, lwIP's
// sockets (the Mac's own), the core lock, lwIP's SNTP client and the RTC (fakes the test steers, stub_ctl.h).
#include "stub_ctl.h"
#include "FreeRTOS.h"
#include "task.h"
#include "network_interface.h"
#include "network_config.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/tcpip.h"
extern "C" {
#include "lwip/apps/sntp.h"
}
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

bool stub_net = true, stub_real_clock = false, stub_sntp_running = false, stub_sntp_unlocked_call = false;
int64_t stub_utc = 0, stub_ntp_time = 0, stub_ticks = 0;
int stub_ntp_answer_ms = -1, stub_sntp_inits = 0, stub_sntp_stops = 0, stub_connects = 0;
std::vector<std::string> stub_sntp_servers;
static int64_t ntp_due = -1;            // the tick at which the fake answer comes
static int tcpip_depth;

void stub_critical(int in) { (void)in; }
TickType_t xTaskGetTickCount(void) { return (TickType_t)stub_ticks; }
void vTaskDelay(TickType_t ticks)
{
    stub_ticks += ticks ? ticks : 1;
    if (ntp_due >= 0 && stub_ticks >= ntp_due && stub_sntp_running) {
        stub_utc = stub_ntp_time;             // SNTP_SET_SYSTEM_TIME -> rtc.set_time_utc()
        stub_real_clock = false;
        ntp_due = -1;
    }
}

NetworkInterface *NetworkInterface::DoWeHaveLink(void)
{
    static char one;
    return stub_net ? (NetworkInterface *)&one : 0;
}

static ConfigStore store;
NetworkConfig networkConfig = { &store };

int lwip_socket(int d, int t, int p) { return socket(d, t, p); }
int lwip_connect(int s, const struct sockaddr *a, socklen_t n) { stub_connects++; return connect(s, a, n); }
ssize_t lwip_send(int s, const void *d, size_t n, int f) { return send(s, d, n, f); }
ssize_t lwip_recv(int s, void *m, size_t n, int f) { return recv(s, m, n, f); }
int lwip_setsockopt(int s, int l, int o, const void *v, socklen_t n) { return setsockopt(s, l, o, v, n); }
int lwip_close(int s) { return close(s); }

// lwIP's reentrant lookup, made of getaddrinfo (the Mac has no gethostbyname_r): one IPv4 address in buf.
int lwip_gethostbyname_r(const char *name, struct hostent *ret, char *buf, size_t buflen, struct hostent **result, int *h_errnop)
{
    struct addrinfo hints, *ai = 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    *result = 0;
    if (getaddrinfo(name, 0, &hints, &ai) != 0 || !ai || buflen < sizeof(struct in_addr) + 2 * sizeof(char *)) {
        if (ai) freeaddrinfo(ai);
        *h_errnop = HOST_NOT_FOUND;
        return -1;
    }
    char **list = (char **)buf;
    struct in_addr *addr = (struct in_addr *)(buf + 2 * sizeof(char *));
    *addr = ((struct sockaddr_in *)ai->ai_addr)->sin_addr;
    list[0] = (char *)addr;
    list[1] = 0;
    freeaddrinfo(ai);
    memset(ret, 0, sizeof(*ret));
    ret->h_addrtype = AF_INET;
    ret->h_length = sizeof(struct in_addr);
    ret->h_addr_list = list;
    *result = ret;
    return 0;
}

void stub_tcpip_lock(int in) { tcpip_depth += in ? 1 : -1; }

extern "C" {
void sntp_setoperatingmode(u8_t m) { (void)m; if (!tcpip_depth) stub_sntp_unlocked_call = true; }
void sntp_setservername(u8_t idx, const char *s) { if (!tcpip_depth) stub_sntp_unlocked_call = true; stub_sntp_servers.push_back(std::to_string(idx) + "=" + (s ? s : "")); }
u8_t sntp_enabled(void) { if (!tcpip_depth) stub_sntp_unlocked_call = true; return stub_sntp_running; }
void sntp_init(void)
{
    if (!tcpip_depth) stub_sntp_unlocked_call = true;
    stub_sntp_inits++;
    stub_sntp_running = true;
    ntp_due = stub_ntp_answer_ms < 0 ? -1 : stub_ticks + stub_ntp_answer_ms * configTICK_RATE_HZ / 1000;
}
void sntp_stop(void) { if (!tcpip_depth) stub_sntp_unlocked_call = true; stub_sntp_stops++; stub_sntp_running = false; ntp_due = -1; }
}

// When NTP is on, its client already runs: the test arms the answer it will give without a new sntp_init.
void stub_sntp_answer_running(void)
{
    ntp_due = stub_ntp_answer_ms < 0 ? -1 : stub_ticks + stub_ntp_answer_ms * configTICK_RATE_HZ / 1000;
}

// rtc_dummy.cc: valid from 2020; the time handed out is local, as localtime_r makes it.
static int64_t utc_now(void) { return stub_real_clock ? (int64_t)time(0) : stub_utc; }
extern "C" bool rtc_time_valid(void) { return utc_now() >= 1577836800; }
extern "C" void get_current_time(int &wd, int &year, int &month, int &day, int &hour, int &min, int &sec)
{
    time_t t = (time_t)utc_now();
    struct tm tm;
    localtime_r(&t, &tm);
    wd = tm.tm_wday;
    year = tm.tm_year + 1900;
    month = tm.tm_mon + 1;
    day = tm.tm_mday;
    hour = tm.tm_hour;
    min = tm.tm_min;
    sec = tm.tm_sec;
}
