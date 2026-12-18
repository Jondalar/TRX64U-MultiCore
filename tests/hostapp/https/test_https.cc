// T239.4.2 S5, S7, S25: apps/registry/src/https.cc (the app registry.u2a, D9) and the host's port https_board.cc, compiled unchanged on the Mac against the fakes of stub.cc
// (FreeRTOS ticks, the RTC, lwIP's SNTP client, the network) and fake_trng.cc (the generator with its health flag). Also the UTC calendar mbedTLS
// checks a certificate's dates with (mbedtls_platform_gmtime_r) against the Mac's gmtime_r. Run by tests/hostapp/run_https.sh.
// The cases share the process on purpose, in this order: the DRBG is seeded once per start of the host, as on the board.
#include "https.h"
#include "stub_ctl.h"
#include "mbedtls/platform_util.h"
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
    CHECK(!all && !g.network && !g.clock && g.tls && !g.random, "network, time and random generator missing, TLS there");
    CHECK(!strcmp(g.why, "Missing: network, time, random generator. Connect the network, then try again"), g.why);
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

int main(void)
{
    snprintf(logpath, sizeof(logpath), "%s/https_unit_log.txt", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    if (!freopen(logpath, "w", stdout)) return 2;
    setvbuf(stdout, 0, _IOLBF, 0);
    test_gmtime();
    test_s7_flag_before_seed();
    test_s25_missing();
    test_s7_seed();
    test_s25_network();
    test_s5_ntp_off_answers();
    test_s5_ntp_off_silent();
    test_s5_ntp_on();
    test_s7_flag_after_seed();
    test_refusals();
    fprintf(stderr, fails ? "test_https: %d FAILED\n" : "test_https: all passed\n", fails);
    return fails ? 1 : 0;
}
