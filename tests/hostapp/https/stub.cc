// T239.4.2 Mac test (tests/hostapp/https): the board below https_board.cc - FreeRTOS ticks, NetworkInterface, the Network settings, lwIP's
// sockets (the Mac's own), the core lock, lwIP's SNTP client and the RTC (fakes the test steers, stub_ctl.h).
#include "stub_ctl.h"
#include <sys/time.h>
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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <map>

bool stub_net = true, stub_real_clock = false, stub_sntp_running = false, stub_sntp_unlocked_call = false;
int64_t stub_utc = 0, stub_ntp_time = 0, stub_ticks = 0;
int stub_ntp_answer_ms = -1, stub_sntp_inits = 0, stub_sntp_stops = 0, stub_connects = 0;
std::vector<std::string> stub_sntp_servers;
std::map<std::string, std::string> stub_dns;
bool stub_connect_hang = false;
int64_t stub_select_ms = -1;
bool stub_peer = false;
std::string stub_peer_data;
int stub_peer_chunk = 0, stub_peer_gap_ms = 0, stub_psa_fails = 0;
static int64_t peer_next;               // the tick the next chunk of the scripted peer comes at
static size_t peer_pos, peer_avail;     // bytes of stub_peer_data read, and arrived but not read
static int rcv_ms = 20000;              // the SO_RCVTIMEO last set
static int64_t ntp_due = -1;            // the tick at which the fake answer comes
static int tcpip_depth;

void stub_critical(int in) { (void)in; }
// with the Mac's clock (the network test) the ticks are the Mac's too, so the log's handshake times are measured (T239.4.2 D11)
TickType_t xTaskGetTickCount(void)
{
    if (stub_real_clock && stub_net) {
        static int64_t base_us = -1;
        struct timeval tv;
        gettimeofday(&tv, 0);
        const int64_t us = (int64_t)tv.tv_sec * 1000000 + tv.tv_usec;
        if (base_us < 0) {
            base_us = us;
        }
        return (TickType_t)((us - base_us) / (1000000 / configTICK_RATE_HZ));   // since the first call: a 32-bit tick count does not wrap in a test
    }
    return (TickType_t)stub_ticks;
}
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

static int64_t ms_ticks(int64_t ms) { return ms * configTICK_RATE_HZ / 1000; }

int lwip_socket(int d, int t, int p) { return socket(d, t, p); }
// stub_connect_hang: no answer to the SYN. Blocking, the call takes as long as lwIP's SYN retries (75 s on the fake clock) and fails; without blocking,
// EINPROGRESS and lwip_select waits its timeout. stub_peer: no connection at all, the scripted peer below answers.
int lwip_connect(int s, const struct sockaddr *a, socklen_t n)
{
    stub_connects++;
    if (stub_peer) {
        peer_next = stub_ticks + ms_ticks(stub_peer_gap_ms);
        peer_pos = peer_avail = 0;
        return 0;
    }
    if (stub_connect_hang) {
        if (fcntl(s, F_GETFL, 0) & O_NONBLOCK) {
            errno = EINPROGRESS;
            return -1;
        }
        stub_ticks += ms_ticks(75000);
        errno = ETIMEDOUT;
        return -1;
    }
    return connect(s, a, n);
}
int lwip_select(int m, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
    stub_select_ms = tv ? (int64_t)tv->tv_sec * 1000 + tv->tv_usec / 1000 : -1;
    if (stub_connect_hang) {
        stub_ticks += ms_ticks(stub_select_ms);
        return 0;
    }
    return select(m, r, w, e, tv);
}
int lwip_fcntl(int s, int cmd, int val) { return fcntl(s, cmd, val); }
int lwip_getsockopt(int s, int l, int o, void *v, socklen_t *n) { return getsockopt(s, l, o, v, n); }
ssize_t lwip_send(int s, const void *d, size_t n, int f) { return stub_peer ? (ssize_t)n : send(s, d, n, f); }
// The scripted peer: stub_peer_data comes in chunks of stub_peer_chunk bytes, one every stub_peer_gap_ms on the fake clock, the first that long after the
// connection; then nothing. A read waits at most its SO_RCVTIMEO and moves the clock as far as it waited.
ssize_t lwip_recv(int s, void *m, size_t n, int f)
{
    if (!stub_peer) return recv(s, m, n, f);
    if (!peer_avail) {
        const int64_t due = stub_ticks + ms_ticks(rcv_ms);
        if (peer_pos >= stub_peer_data.size() || peer_next > due) {
            stub_ticks = due;
            errno = EAGAIN;
            return -1;
        }
        stub_ticks = peer_next;
        peer_avail = stub_peer_data.size() - peer_pos < (size_t)stub_peer_chunk ? stub_peer_data.size() - peer_pos : (size_t)stub_peer_chunk;
        peer_next = stub_ticks + ms_ticks(stub_peer_gap_ms);
    }
    const size_t k = n < peer_avail ? n : peer_avail;
    memcpy(m, stub_peer_data.data() + peer_pos, k);
    peer_pos += k;
    peer_avail -= k;
    return (ssize_t)k;
}
int lwip_setsockopt(int s, int l, int o, const void *v, socklen_t n)
{
    if (l == SOL_SOCKET && o == SO_RCVTIMEO && n == sizeof(struct timeval)) {
        const struct timeval *tv = (const struct timeval *)v;
        rcv_ms = (int)(tv->tv_sec * 1000 + tv->tv_usec / 1000);
    }
    return setsockopt(s, l, o, v, n);
}
int lwip_close(int s) { return close(s); }

// review D5: psa_crypto_init of mbedTLS (renamed psa_crypto_init_real by build.sh in https_tls_psa_crypto.c) fails stub_psa_fails more times.
extern "C" int32_t psa_crypto_init_real(void);
extern "C" int32_t psa_crypto_init(void)
{
    if (stub_psa_fails > 0) {
        stub_psa_fails--;
        return -148;                     // PSA_ERROR_INSUFFICIENT_ENTROPY
    }
    return psa_crypto_init_real();
}

// lwIP's reentrant lookup, made of getaddrinfo (the Mac has no gethostbyname_r): one IPv4 address in buf.
int lwip_gethostbyname_r(const char *name, struct hostent *ret, char *buf, size_t buflen, struct hostent **result, int *h_errnop)
{
    struct addrinfo hints, *ai = 0;
    memset(&hints, 0, sizeof(hints));
    if (stub_dns.count(name)) name = stub_dns[name].c_str();   // a name the test points elsewhere (an address, no lookup)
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
