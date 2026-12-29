// T239.4.2 S5, S7, S25: apps/registry/src/https.cc (the app registry.u2a, D9) and the host's port https_board.cc, compiled unchanged on the Mac against the fakes of stub.cc
// (FreeRTOS ticks, the RTC, lwIP's SNTP client, the network) and fake_trng.cc (the generator with its health flag). Also the UTC calendar mbedTLS
// checks a certificate's dates with (mbedtls_platform_gmtime_r) against the Mac's gmtime_r. Run by tests/hostapp/run_https.sh.
// The cases share the process on purpose, in this order: the DRBG is seeded once per start of the host, as on the board.
#define MBEDTLS_ALLOW_PRIVATE_ACCESS    // D11: a TLS 1.3 client session made by hand, as a NewSessionTicket leaves it
#include "https.h"
#include "https_port.h"
#include "https_roots.h"
#include "stub_ctl.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/ssl.h"
#include "mbedtls/sha256.h"
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <string>

static int fails;
#define CHECK(c, what) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); fails++; } } while (0)

// The port logs with printf (b_log); stdout goes to a file, so a case can read what it logged (and shows it on stderr, where the PASS lines go).
static char logpath[256];
static long logmark;
static std::string log_since_mark(void)
{
    fflush(stdout);
    FILE *f = fopen(logpath, "r");
    std::string s;
    if (f) {
        fseek(f, logmark, SEEK_SET);
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
        fclose(f);
    }
    fprintf(stderr, "%s", s.c_str());
    logmark += (long)s.size();
    return s;
}
static int count(const std::string &s, const char *what)
{
    int n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1)) n++;
    return n;
}

static int sink_calls;
static int sink(void *, const uint8_t *, size_t) { sink_calls++; return 0; }

static const int64_t NOW = 1797552000;      // 2026-12-18 00:00 UTC

static void test_gmtime(void)
{
    static const int64_t fixed[] = { 0, -1, 86399, 951782400, 951868800, 1577836800, 1709164800, 2147483647, 2147483648LL, 4102444800LL, 4107542400LL,
                                     -2208988800LL, 253402300799LL, NOW };
    int bad = 0, n = 0;
    srandom(239);
    for (int i = 0; i < 20000 + (int)(sizeof(fixed) / sizeof(fixed[0])); i++) {
        int64_t t = i < (int)(sizeof(fixed) / sizeof(fixed[0])) ? fixed[i] : (int64_t)random() * 4 - 4000000000LL;   // 1843 .. 2115
        time_t tt = (time_t)t;
        struct tm a, b;
        mbedtls_time_t mt = (mbedtls_time_t)t;
        if (!gmtime_r(&tt, &a) || !mbedtls_platform_gmtime_r(&mt, &b)) { bad++; continue; }
        n++;
        if (a.tm_year != b.tm_year || a.tm_mon != b.tm_mon || a.tm_mday != b.tm_mday || a.tm_hour != b.tm_hour || a.tm_min != b.tm_min ||
            a.tm_sec != b.tm_sec || a.tm_wday != b.tm_wday || a.tm_yday != b.tm_yday) {
            if (bad++ < 5) fprintf(stderr, "gmtime differs at %lld\n", (long long)t);
        }
    }
    CHECK(bad == 0, "mbedtls_platform_gmtime_r equals gmtime_r");
    fprintf(stderr, "PASS gmtime: %d instants from 1843 to 2115 and the edges (1970, 2000-02-29, 2038, 2100, 9999), the same date as the Mac's gmtime_r\n", n);
}

// S7: the health flag is set before anything was seeded: the gate says random = false, no handshake starts, nothing is written, nothing seeded.
static void test_s7_flag_before_seed(void)
{
    stub_net = true; stub_real_clock = false; stub_utc = NOW; trng_fake_health = false;
    HttpsGate g;
    bool all = https_gate(&g);
    CHECK(!all && !g.random && g.network && g.clock && g.tls, "the gate: network, clock and TLS there, the random generator not");
    CHECK(strstr(g.why, "random generator") != 0, "why names the random generator");
    char why[160];
    int c0 = stub_connects;
    int r = https_get("https://github.com/trx64-mc/registry/releases/download/index/index-t50.json", sink, 0, why, sizeof(why));
    std::string log = log_since_mark();
    CHECK(r == -1 && strstr(why, "random generator") && strstr(why, "no TLS handshake"), "https_get refuses: no TLS handshake");
    CHECK(stub_connects == c0, "no connection was opened");
    CHECK(sink_calls == 0, "nothing reached the sink (nothing written)");
    CHECK(trng_fake_bytes == 0 && count(log, "seeded from TRNG") == 0, "the DRBG is not seeded from a generator whose health test failed");
    fprintf(stderr, "PASS S7 (flag set): gate random=false \"%s\"; https_get -1 \"%s\"; 0 connections, 0 bytes to the sink\n", g.why, why);
}

// S25: what is missing is named; with the network down NTP is not asked (it cannot answer).
static void test_s25_missing(void)
{
    stub_net = false; stub_utc = 0; trng_fake_health = false;
    int inits = stub_sntp_inits;
    HttpsGate g;
    bool all = https_gate(&g);
    log_since_mark();
    CHECK(!all && !g.network && !g.clock && g.tls && !g.random, "network, clock and random generator missing, TLS there");
    CHECK(!strcmp(g.why, "Missing: network, clock, random generator. Connect the network, then try again"), g.why);
    CHECK(stub_sntp_inits == inits, "no NTP request without a network");
    fprintf(stderr, "PASS S25 (three missing): \"%s\"\n", g.why);
    stub_net = true;
}

static void test_s25_network(void)       // after the seed (the gate seeds when the generator answers)
{
    stub_utc = NOW;
    trng_fake_health = true;
    stub_net = false;
    HttpsGate g;
    bool all = https_gate(&g);
    log_since_mark();
    CHECK(!all && !g.network && g.clock && g.tls && g.random, "only the network missing");
    CHECK(!strcmp(g.why, "No network: connect the cable or Wi-Fi, then try again"), g.why);
    fprintf(stderr, "PASS S25 (network): \"%s\"\n", g.why);
    stub_net = true;
}

// Review D5: PSA does not start on the first two tries: the gate says random = false (did not start), https_get tries again and refuses too (before the
// fix the second seed() found the DRBG seeded and went on), nothing is logged as seeded; the next gate seeds (test_s7_seed below).
static void test_d5_psa(void)
{
    const int f0 = fails;
    stub_net = true; stub_utc = NOW; trng_fake_health = true;
    stub_psa_fails = 2;
    HttpsGate g;
    bool all = https_gate(&g);
    char why[160];
    int c0 = stub_connects;
    int r = https_get("https://github.com/", sink, 0, why, sizeof(why));
    std::string log = log_since_mark();
    CHECK(!all && !g.random && g.random_fault == HTTPS_RANDOM_START, "the gate: random false, PSA did not start");
    CHECK(!strcmp(g.why, "The random generator did not start TLS; restart the board"), g.why);
    CHECK(r == -1 && strstr(why, "PSA crypto does not start") && stub_connects == c0 && sink_calls == 0, "https_get tries the seed again and refuses: no connection");
    CHECK(stub_psa_fails == 0 && count(log, "PSA crypto does not start") == 2 && count(log, "seeded from TRNG") == 0, "two tries, both logged, none seeded");
    if (fails == f0) fprintf(stderr, "PASS D5 (review): PSA fails twice: gate random=false \"%s\"; https_get tries again, -1 \"%s\", 0 connections; not logged as seeded\n", g.why, why);
}

// S7: the generator answers: the gate seeds the DRBG before any handshake and logs it once.
static void test_s7_seed(void)
{
    stub_net = true; stub_utc = NOW; trng_fake_health = true;
    long b0 = trng_fake_bytes;
    HttpsGate g;
    bool all = https_gate(&g);
    std::string log = log_since_mark();
    CHECK(all && g.network && g.clock && g.tls && g.random && !g.why[0], "all four there, why empty");
    CHECK(count(log, "https: DRBG seeded from TRNG") == 1, "the log says seeded from TRNG");
    CHECK(trng_fake_bytes > b0, "the seed came from trng_read");
    long seeded_with = trng_fake_bytes - b0;
    all = https_gate(&g);
    log = log_since_mark();
    CHECK(all && count(log, "seeded from TRNG") == 0, "seeded once, not at every gate");
    fprintf(stderr, "PASS S7 (seed): \"https: DRBG seeded from TRNG\" once, %ld bytes of the generator, the second gate does not seed again\n", seeded_with);
}

// S5: NTP off in the settings, the clock not valid: the gate asks NTP once - lwIP's client started with the three servers of the settings,
// under the core lock, and stopped again; with the answer the clock is valid.
static void test_s5_ntp_off_answers(void)
{
    stub_net = true; stub_utc = 0; stub_sntp_running = false; stub_ntp_answer_ms = 3000; stub_ntp_time = NOW;
    stub_sntp_servers.clear();
    int inits = stub_sntp_inits, stops = stub_sntp_stops;
    HttpsGate g;
    bool all = https_gate(&g);
    std::string log = log_since_mark();
    CHECK(all && g.clock && !g.why[0], "the clock is valid after the answer");
    CHECK(stub_sntp_inits == inits + 1 && stub_sntp_stops == stops + 1, "the client was started once and stopped again (NTP stays off)");
    CHECK(stub_sntp_servers.size() == 3 && stub_sntp_servers[0] == "0=pool.ntp.org" && stub_sntp_servers[1] == "1=europe.pool.ntp.org" &&
          stub_sntp_servers[2] == "2=time.nist.gov", "the three servers of the Network settings");
    CHECK(!stub_sntp_unlocked_call, "every SNTP call under LOCK_TCPIP_CORE");
    CHECK(!stub_sntp_running, "the client does not keep running");
    CHECK(count(log, "asking NTP once") == 1 && count(log, "NTP answered") == 1, "the log says it");
    fprintf(stderr, "PASS S5 (NTP off, answer): 1 sntp_init with %s %s %s, 1 sntp_stop, clock valid\n", stub_sntp_servers[0].c_str(), stub_sntp_servers[1].c_str(),
           stub_sntp_servers[2].c_str());
}

static void test_s5_ntp_off_silent(void)
{
    stub_net = true; stub_utc = 0; stub_sntp_running = false; stub_ntp_answer_ms = -1;
    int inits = stub_sntp_inits, stops = stub_sntp_stops;
    int64_t t0 = stub_ticks;
    HttpsGate g;
    bool all = https_gate(&g);
    std::string log = log_since_mark();
    CHECK(!all && !g.clock && g.network && g.tls && g.random, "only the time missing");
    CHECK(!strcmp(g.why, "No time: NTP gave no answer; check the network, then try again"), g.why);
    CHECK(stub_sntp_inits == inits + 1 && stub_sntp_stops == stops + 1, "asked once, stopped again");
    CHECK((stub_ticks - t0) * 1000 / 200 >= 25000, "waited the 25 s of NTP_WAIT_MS");
    CHECK(count(log, "NTP gave no answer: no time") == 1, "the log says no time");
    char why[160];
    int c0 = stub_connects;
    int r = https_get("https://github.com/", sink, 0, why, sizeof(why));
    log_since_mark();
    CHECK(r == -1 && strstr(why, "No time") && stub_connects == c0 && sink_calls == 0, "https_get without a valid clock: no connection, nothing written");
    fprintf(stderr, "PASS S5 (NTP off, no answer): \"%s\", waited %lld ms; https_get -1 \"%s\", 0 connections\n", g.why, (long long)((stub_ticks - t0) * 1000 / 200), why);
}

// NTP on: sntp_time.cc's client runs already: the gate waits for its answer and starts or stops nothing.
static void test_s5_ntp_on(void)
{
    stub_net = true; stub_utc = 0; stub_sntp_running = true; stub_ntp_answer_ms = 2000; stub_ntp_time = NOW;
    stub_sntp_answer_running();
    int inits = stub_sntp_inits, stops = stub_sntp_stops;
    HttpsGate g;
    bool all = https_gate(&g);
    log_since_mark();
    CHECK(all && g.clock, "the clock is valid after the running client's answer");
    CHECK(stub_sntp_inits == inits && stub_sntp_stops == stops && stub_sntp_running, "the running client is neither restarted nor stopped");
    fprintf(stderr, "PASS S5 (NTP on): the running client answered, no second sntp_init, no sntp_stop\n");
}

// S7: the flag is set after the seed: no handshake starts.
static void test_s7_flag_after_seed(void)
{
    stub_net = true; stub_utc = NOW; trng_fake_health = false;
    HttpsGate g;
    bool all = https_gate(&g);
    char why[160];
    int c0 = stub_connects;
    int r = https_get("https://github.com/", sink, 0, why, sizeof(why));
    log_since_mark();
    CHECK(!all && !g.random && strstr(g.why, "random generator"), "the gate: random generator missing");
    CHECK(r == -1 && strstr(why, "no TLS handshake") && stub_connects == c0 && sink_calls == 0, "no connection, nothing written");
    fprintf(stderr, "PASS S7 (flag set after the seed): gate \"%s\"; https_get -1 \"%s\", 0 connections\n", g.why, why);
    trng_fake_health = true;
}

// Review D6: a host gateware without the generator (its ID does not answer) is not a failed health test: the gate and https_get say "update the host".
static void test_d6_absent(void)
{
    const int f0 = fails;
    stub_net = true; stub_utc = NOW; trng_fake_health = true; trng_fake_present = false;
    HttpsGate g;
    bool all = https_gate(&g);
    char why[160];
    int c0 = stub_connects;
    int r = https_get("https://github.com/", sink, 0, why, sizeof(why));
    log_since_mark();
    CHECK(!all && !g.random && g.random_fault == HTTPS_RANDOM_ABSENT, "the gate: random false, the generator absent");
    CHECK(!strcmp(g.why, "No random generator in this host's gateware; update the host"), g.why);
    CHECK(r == -1 && strstr(why, "update the host") && !strstr(why, "health") && stub_connects == c0, "https_get: update the host, no connection");
    trng_fake_present = true;
    trng_fake_health = false;
    all = https_gate(&g);
    log_since_mark();
    CHECK(!all && g.random_fault == HTTPS_RANDOM_FAILED && strstr(g.why, "failed its health test"), "a failed test still says so");
    trng_fake_health = true;
    if (fails == f0) fprintf(stderr, "PASS D6 (review): no generator in the gateware: gate \"%s\", https_get -1 \"%s\"; a failed health test stays \"failed its health test\"\n",
            "No random generator in this host's gateware; update the host", why);
}

// Review D2 (T239.4 D3): a URL whose host is not one of GitHub's download hosts is refused before a connection (a redirect goes through the same check:
// run_https_net.sh, the archive redirect to codeload.github.com).
static void test_d2_hosts(void)
{
    const int f0 = fails;
    stub_net = true; stub_utc = NOW; trng_fake_health = true;
    static const char *const bad[] = { "https://example.com/index.json", "https://api.github.com/repos/trx64-mc/registry/releases", "https://codeload.github.com/x/y/zip/main",
                                       "https://commodore.net/downloads/", "https://downloads.commodore.net.example.com/x", "https://github.com.example.com/x", "https://evilgithub.com/x" };
    int c0 = stub_connects;
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        char why[200];
        int r = https_get(bad[i], sink, 0, why, sizeof(why));
        CHECK(r == -1 && strstr(why, "is not one of the hosts the registry downloads from"), bad[i]);
    }
    log_since_mark();
    CHECK(stub_connects == c0 && sink_calls == 0, "no connection for a host off the list");
    if (fails == f0) fprintf(stderr, "PASS D2 (review): %d URLs off GitHub's download hosts (example.com, the API, codeload, look-alikes) refused before a connection\n",
            (int)(sizeof(bad) / sizeof(bad[0])));
}

static int64_t fake_ms(void) { return stub_ticks * 1000 / 200; }

// Review D3, the board's connect: a peer that does not answer the SYN is given up after 10 s (lwip_select), not after lwIP's SYN retries; a made
// connection blocks again and has a send timeout; a refused one says so.
static void test_d3_connect(void)
{
    const int f0 = fails;
    stub_dns["github.com"] = "127.0.0.1";
    char why[80];
    stub_connect_hang = true;
    int64_t t0 = fake_ms();
    int h = https_port()->connect("github.com", 443, why, sizeof(why));
    const int64_t waited = fake_ms() - t0;
    stub_connect_hang = false;
    CHECK(h == -1 && !strcmp(why, "no answer in 10 s") && stub_select_ms == 10000 && waited == 10000, "no answer: given up after 10 s");
    int l = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t al = sizeof(a);
    CHECK(l >= 0 && bind(l, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(l, 1) == 0 && getsockname(l, (struct sockaddr *)&a, &al) == 0, "a listener");
    const int port = ntohs(a.sin_port);
    h = https_port()->connect("github.com", port, why, sizeof(why));
    struct timeval st = { 0, 0 };
    socklen_t sl = sizeof(st);
    CHECK(h >= 0 && !(fcntl(h, F_GETFL, 0) & O_NONBLOCK) && getsockopt(h, SOL_SOCKET, SO_SNDTIMEO, &st, &sl) == 0 && st.tv_sec == 20, "made: blocking, 20 s send timeout");
    if (h >= 0) https_port()->close(h);
    close(l);
    h = https_port()->connect("github.com", port, why, sizeof(why));
    CHECK(h == -1 && !strcmp(why, "the connection was refused"), why);
    stub_dns.clear();
    if (fails == f0) fprintf(stderr, "PASS D3 (review, connect): no answer to the SYN: -1 \"no answer in 10 s\" after %lld ms (select 10 s); made: blocking again, send timeout %ld s; "
            "a closed port: \"%s\"\n", (long long)waited, (long)st.tv_sec, why);
}

// Review D3, the exchange: a peer that sends the head too slowly. The handshake's first record (16 KiB) comes 1 byte every 19 s: each read is within the
// 20 s of one read, but fewer than 4096 bytes in 20 s stop it at 20 s. Then 1 KiB every 4 s (enough bytes, the record complete only at 64 s): the head
// is due 60 s after the connection.
static void test_d3_deadlines(void)
{
    const int f0 = fails;
    stub_net = true; stub_utc = NOW; trng_fake_health = true;
    stub_dns["github.com"] = "127.0.0.1";
    stub_peer = true;
    stub_peer_data = std::string("\x16\x03\x03\x40\x00", 5) + std::string(16384, '\0');
    char why[200];
    stub_peer_chunk = 1;
    stub_peer_gap_ms = 19000;
    int64_t t0 = fake_ms();
    int r = https_get("https://github.com/x", sink, 0, why, sizeof(why));
    const int64_t slow = fake_ms() - t0;
    CHECK(r == -1 && !strcmp(why, "github.com did not answer the TLS handshake in time") && slow == 20000, "1 byte every 19 s: stopped at 20 s");
    std::string w1 = why;
    stub_peer_chunk = 1024;
    stub_peer_gap_ms = 4000;
    t0 = fake_ms();
    r = https_get("https://github.com/x", sink, 0, why, sizeof(why));
    const int64_t head = fake_ms() - t0;
    CHECK(r == -1 && !strcmp(why, "github.com did not answer the TLS handshake in time") && head == 60000, "1 KiB every 4 s: stopped at 60 s");
    log_since_mark();
    CHECK(sink_calls == 0, "nothing to the sink");
    stub_peer = false;
    stub_dns.clear();
    if (fails == f0) fprintf(stderr, "PASS D3 (review, exchange): 1 byte every 19 s: -1 \"%s\" after %lld ms of the fake clock; 1 KiB every 4 s: the head not in at %lld ms, "
            "stopped\n", w1.c_str(), (long long)slow, (long long)head);
}

// Review D9: every built-in root is a self-signed CA certificate (it verifies its own signature), the two self-signed roots of the chains included.
static void test_d9_roots(void)
{
    const int f0 = fails;
    int ok = 0;
    std::string names;
    for (size_t i = 0; i < sizeof(https_roots) / sizeof(https_roots[0]); i++) {
        mbedtls_x509_crt c;
        mbedtls_x509_crt_init(&c);
        uint32_t flags = 0;
        bool good = mbedtls_x509_crt_parse_der(&c, https_roots[i].der, https_roots[i].len) == 0 && c.MBEDTLS_PRIVATE(ca_istrue) &&
                    c.issuer_raw.len == c.subject_raw.len && !memcmp(c.issuer_raw.p, c.subject_raw.p, c.issuer_raw.len) &&
                    mbedtls_x509_crt_verify(&c, &c, 0, 0, &flags, 0, 0) == 0;
        CHECK(good, https_roots[i].name);
        ok += good;
        names += std::string(names.empty() ? "" : ", ") + https_roots[i].name;
        mbedtls_x509_crt_free(&c);
    }
    CHECK(ok == 5, "five roots");
    if (fails == f0) fprintf(stderr, "PASS D9 (review): %d built-in roots, each a self-signed CA that verifies its own signature: %s\n", ok, names.c_str());
}

// URLs that are refused before a connection.
static void test_refusals(void)
{
    stub_net = true; stub_utc = NOW; trng_fake_health = true;
    static const char *const bad[][2] = {
        { "http://github.com/x", "Only https://" },
        { "ftp://github.com/x", "Only https://" },
        { "https://user@github.com/x", "names a user" },
        { "https://[::1]/x", "IPv6" },
        { "https:///x", "no host" },
        { "https://git hub.com/x", "cannot have" },
        { "https://github.com:0/x", "port" },
        { "https://github.com:65536/x", "port" },
        { "https://github.com:/x", "port" },
    };
    int c0 = stub_connects;
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        char why[160];
        int r = https_get(bad[i][0], sink, 0, why, sizeof(why));
        CHECK(r == -1 && strstr(why, bad[i][1]), bad[i][0]);
    }
    log_since_mark();
    CHECK(stub_connects == c0 && sink_calls == 0, "no connection for a refused URL");
    fprintf(stderr, "PASS refusals: %d URLs refused before a connection (not https, user, IPv6, host, port)\n", (int)(sizeof(bad) / sizeof(bad[0])));
}

// ---- T239.4.2 D11: the kept TLS sessions, their file image and their age (no network: the server's half is run_https_net.sh) ------------------------------

// The bytes mbedtls_ssl_session_save gives for a TLS 1.3 client session after a NewSessionTicket of `life` seconds; `mark` makes the ticket and the secret unique.
static std::string session_blob(uint32_t life, uint8_t mark)
{
    mbedtls_ssl_session s;
    mbedtls_ssl_session_init(&s);
    s.tls_version = MBEDTLS_SSL_VERSION_TLS1_3;
    s.endpoint = MBEDTLS_SSL_IS_CLIENT;
    s.ciphersuite = MBEDTLS_TLS1_3_AES_128_GCM_SHA256;
    s.ticket_lifetime = life;
    s.ticket_age_add = 0x12345678;
    s.ticket_flags = 0x05;                                         // MBEDTLS_SSL_TLS1_3_TICKET_ALLOW_PSK_EPHEMERAL_RESUMPTION and PSK
    s.resumption_key_len = 32;
    memset(s.secret, 0xA0 ^ mark, 32);                             // 3.6 keeps the resumption key in `secret` (resumption_key is unused)
    s.ticket_len = 96;
    s.ticket = (unsigned char *)malloc(96);
    memset(s.ticket, mark, 96);
    uint8_t out[1200];
    size_t n = 0;
    int r = mbedtls_ssl_session_save(&s, out, sizeof(out), &n);
    mbedtls_ssl_session_free(&s);
    CHECK(r == 0, "a session saves");
    return std::string((const char *)out, n);
}
struct Sess {
    const char *host;
    int64_t utc;
    uint32_t life;
    std::string blob;
};
// The image as https.h describes it, made by the test (the client's own image is compared against it)
static std::string image_of(const Sess *v, int n)
{
    std::string o = "TRXTLSS1";
    const uint32_t c = (uint32_t)n;
    o.append((const char *)&c, 4);                                 // little endian on the Mac, as the image is
    for (int i = 0; i < n; i++) {
        o += (char)strlen(v[i].host);
        o += v[i].host;
        o.append((const char *)&v[i].utc, 8);
        o.append((const char *)&v[i].life, 4);
        const uint16_t l = (uint16_t)v[i].blob.size();
        o.append((const char *)&l, 2);
        o += v[i].blob;
    }
    uint8_t sum[32];
    mbedtls_sha256((const uint8_t *)o.data(), o.size(), sum, 0);
    return o + std::string((const char *)sum, 32);
}
static int take(const std::string &img) { return https_sessions_take((const uint8_t *)img.data(), img.size()); }
static std::string image_now(void)
{
    uint8_t b[HTTPS_SESSIONS_IMAGE];
    int n = https_sessions_image(b, sizeof(b));
    return n > 0 ? std::string((const char *)b, (size_t)n) : std::string();
}

static void test_d11_sessions(void)
{
    stub_real_clock = false;
    stub_utc = 1797600000;                                         // 2026-12-18
    const int64_t now = stub_utc, day = 86400;
    Sess good[3] = { { "github.com", now - 3600, 7200, session_blob(7200, 1) },
                     { "release-assets.githubusercontent.com", now - 2 * day, 7 * day, session_blob(7 * day, 2) },
                     { "objects.githubusercontent.com", now - 10, 86400, session_blob(86400, 3) } };
    const std::string img = image_of(good, 3);
    const int got = take(img);
    const std::string back = image_now();
    const bool saved = got == 3 && back == img && !https_sessions_changed();
    CHECK(saved, "three good sessions are taken and their image is the same bytes");
    // 7 days: a lifetime of 30 days (more than TLS 1.3 allows) still ends after 7 days; the server's lifetime ends one sooner
    Sess old[4] = { { "github.com", now - 7 * day, 30 * day, session_blob(30 * day, 4) },
                    { "release-assets.githubusercontent.com", now - 7 * day + 1, 30 * day, session_blob(30 * day, 5) },
                    { "objects.githubusercontent.com", now - 7200, 7200, session_blob(7200, 6) } };
    const int left = take(image_of(old, 3));
    const std::string after = image_now();
    const bool expired = left == 1 && https_sessions_changed() == false && after.size() > 44 && after[8] == 1
                         && after.find("release-assets.githubusercontent.com") != std::string::npos && after.find("objects.") == std::string::npos;
    CHECK(left == 1, "of three, one is still good: 7 days less a second");
    CHECK(expired, "the image holds only the one that is still good");
    std::string l = log_since_mark();
    const bool logged = l.find("the kept TLS session of github.com is deleted unused: older than its lifetime or 7 days") != std::string::npos
                        && l.find("the kept TLS session of objects.githubusercontent.com is deleted unused: older than its lifetime or 7 days") != std::string::npos;
    CHECK(logged, "each one deleted unused is named in the log");
    // later the same day the last one has passed its 7 days too: the image drops it (deleted unused), the file is written anew
    take(image_of(old + 1, 1));
    stub_utc = now + 2;
    const std::string later = image_now();
    const bool later_ok = later.size() == 44 && later[8] == 0;
    CHECK(later_ok, "a session that passes its time while kept is not written");
    stub_utc = now;
    // a file that does not decode: a flipped bit, a cut, another magic, a session of another mbedTLS build (its own header): ignored, nothing kept, written anew
    std::string flip = img, cut = img.substr(0, img.size() - 1), magic = img;
    flip[20] ^= 1;
    magic[0] = 'X';
    Sess other[1] = { { "github.com", now - 60, 7200, session_blob(7200, 7) } };
    other[0].blob[2] ^= 0x40;                                       // the options word of mbedTLS's session header
    const bool refused = take(flip) == -1 && take(cut) == -1 && take(magic) == -1 && https_sessions_changed() && take(image_of(other, 1)) == 0
                         && https_sessions_changed() && image_now().size() == 44;
    CHECK(refused, "a damaged image or another build's session is ignored");
    log_since_mark();
    // the key never reaches the log: a session kept and dropped says the host and why, not its bytes
    take(img);
    std::string lg = log_since_mark();
    const bool no_key = lg.find(std::string(32, (char)(0xA0 ^ 1))) == std::string::npos && lg.find(std::string(96, (char)1)) == std::string::npos;
    CHECK(no_key, "the log holds no ticket and no resumption secret");
    // review 2 M2: before the clock is set (it reads 1970) no session is judged and none is deleted; once it is set the expired ones go
    stub_utc = 100;
    const int unset_got = take(image_of(old, 3));
    const std::string unset_img = image_now();
    const bool unset_kept = unset_got == 3 && !https_sessions_changed() && unset_img == image_of(old, 3) && log_since_mark().find("deleted unused") == std::string::npos;
    CHECK(unset_kept, "the clock unset: three sessions are taken, written back as they were, none deleted");
    stub_utc = now;
    const std::string set_img = image_now();
    const bool set_judged = set_img.size() > 44 && set_img[8] == 1 && https_sessions_changed() == false
                            && set_img.find("release-assets.githubusercontent.com") != std::string::npos && set_img.find("objects.") == std::string::npos;
    CHECK(set_judged, "the clock set: the expired ones are dropped from the next image");
    log_since_mark();
    stub_real_clock = true;
    fprintf(stderr, "%s D11 sessions: three sessions taken from their image and written back byte for byte; a session ends after 7 days (also when the server "
            "gave 30) and at the server's lifetime (7200 s), and is deleted unused: not in the next image, named in the log; a flipped bit, a cut image, "
            "another magic and a session of another mbedTLS build are ignored and written over; no ticket or secret in the log; with the clock unset (1970) none is judged or deleted, once it is set the expired ones go\n",
            saved && expired && logged && later_ok && refused && no_key && unset_kept && set_judged ? "PASS" : "FAIL");
}

int main(void)
{
    snprintf(logpath, sizeof(logpath), "%s/https_unit_log.txt", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    if (!freopen(logpath, "w", stdout)) return 2;
    setvbuf(stdout, 0, _IOLBF, 0);
    test_gmtime();
    test_s7_flag_before_seed();
    test_s25_missing();
    test_d5_psa();
    test_s7_seed();
    test_s25_network();
    test_s5_ntp_off_answers();
    test_s5_ntp_off_silent();
    test_s5_ntp_on();
    test_s7_flag_after_seed();
    test_refusals();
    test_d6_absent();
    test_d2_hosts();
    test_d3_connect();
    test_d3_deadlines();
    test_d9_roots();
    test_d11_sessions();
    fprintf(stderr, fails ? "test_https: %d FAILED\n" : "test_https: all passed\n", fails);
    return fails ? 1 : 0;
}
