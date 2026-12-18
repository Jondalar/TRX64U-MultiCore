// apps/registry/src/https.cc - HTTPS for the registry client (T239.4.2 P1, P2, P3, P9): mbedTLS 3.6 (vendor/mbedtls) over the TCP of https_port.h.
// TLS 1.2 and 1.3, the chain checked against the roots of https_roots.h only (T239.4 D4); the CTR_DRBG seeded from the true random generator
// of the host gateware only (trng.h, T239 D7); the gate of S25 with NTP once (T239.4 D5). No board header here: https_board.cc is the board's port.
#include "https.h"
#include "https_port.h"
#include "https_roots.h"
#include "trng.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"        // the MBEDTLS_ERR_NET_ codes a transport returns (mbedTLS's own sockets are not built)
#include "mbedtls/platform_time.h"
#include "mbedtls/platform_util.h"
#include "psa/crypto.h"

#define HTTPS_URL_MAX 3072              // a GitHub release download redirects to a URL of about 1,400 characters (measured 2026-12-18)
#define HTTPS_LINE_MAX 4096             // one header line; a longer one is skipped, unless it is the Location
#define HTTPS_RX 2048                   // what one mbedtls_ssl_read asks for
#define HTTPS_REDIRECTS 5
#define HTTPS_TIMEOUT_MS 20000          // one read of the handshake or the answer; also the window of HTTPS_PROGRESS below
#define HTTPS_PROGRESS 4096             // review D3: at least this many bytes in every HTTPS_TIMEOUT_MS, or the transfer is stopped (a peer that sends a byte
                                        // every 19 s passes every single read)
#define HTTPS_HEAD_MS 60000             // review D3: the handshake and the answer's head (status, header lines, 1xx answers) within this from the connection

// ---- the time mbedTLS checks a certificate against (MBEDTLS_PLATFORM_TIME_ALT, _MS_TIME_ALT, _GMTIME_R_ALT) ---------------------------------------------

static mbedtls_time_t port_time(mbedtls_time_t *t)
{
    mbedtls_time_t now = (mbedtls_time_t)https_port()->utc_seconds();
    if (t) {
        *t = now;
    }
    return now;
}

extern "C" mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)https_port()->ms_now();
}

// UTC from the seconds since 1970, without the C library's time zone (days to civil date: the proleptic Gregorian calendar, eras of 400 years).
extern "C" struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *tt, struct tm *o)
{
    static const int before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int64_t t = (int64_t)*tt;
    int64_t days = t / 86400, rem = t % 86400;
    if (rem < 0) {
        rem += 86400;
        days--;
    }
    memset(o, 0, sizeof(*o));
    o->tm_hour = (int)(rem / 3600);
    o->tm_min = (int)(rem % 3600 / 60);
    o->tm_sec = (int)(rem % 60);
    int64_t wd = (days + 4) % 7;                                   // 1970-01-01 was a Thursday
    o->tm_wday = (int)(wd < 0 ? wd + 7 : wd);
    int64_t z = days + 719468;                                     // days since 0000-03-01
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t doe = z - era * 146097;                                // 0 .. 146096
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);         // from March 1st
    int64_t mp = (5 * doy + 2) / 153;
    int mday = (int)(doy - (153 * mp + 2) / 5 + 1);
    int mon = (int)(mp < 10 ? mp + 2 : mp - 10);                   // 0 = January
    int64_t year = yoe + era * 400 + (mon <= 1 ? 1 : 0);
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    o->tm_year = (int)(year - 1900);
    o->tm_mon = mon;
    o->tm_mday = mday;
    o->tm_yday = before[mon] + mday - 1 + (leap && mon > 1 ? 1 : 0);
    return o;
}

// ---- the random generator (MBEDTLS_ENTROPY_HARDWARE_ALT, MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG) ------------------------------------------------------------

// The only entropy source of the build (MBEDTLS_NO_PLATFORM_ENTROPY): the generator of the host gateware. A failed health test fails the poll.
extern "C" int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    (void)data;
    *olen = 0;
    if (!trng_ok() || trng_read(output, len) != (int)len) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    *olen = len;
    return 0;
}

static mbedtls_entropy_context g_entropy;
static mbedtls_ctr_drbg_context g_drbg;
static bool g_seeded;                    // the DRBG is seeded and PSA started: set only when both are done (review D5)
static int g_random_fault;               // HTTPS_RANDOM_*: why the last seed() did not give a generator

// PSA (the TLS 1.3 key exchange) draws from the same DRBG as the TLS layer.
extern "C" psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t *context, uint8_t *output, size_t output_size,
                                                        size_t *output_length)
{
    (void)context;
    *output_length = 0;
    if (!g_seeded || mbedtls_ctr_drbg_random(&g_drbg, output, output_size) != 0) {
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    }
    *output_length = output_size;
    return PSA_SUCCESS;
}

// ---- small helpers -----------------------------------------------------------------------------------------------------------------------------------------

static void say(char *why, int whylen, const char *fmt, const char *a = "", const char *b = "")
{
    if (why && whylen > 0) {
        snprintf(why, whylen, fmt, a, b);
    }
}

static void logf_(const char *fmt, const char *a = "", const char *b = "", const char *c = "")
{
    char line[200];
    snprintf(line, sizeof(line), fmt, a, b, c);
    https_port()->log(line);
}

// ---- the client: roots, configuration, seed --------------------------------------------------------------------------------------------------------------

static mbedtls_x509_crt g_roots;
static mbedtls_ssl_config g_conf;
static int g_init;                       // 0 not tried, 1 ready, -1 failed (the roots are in the image: a failure stays)
static char g_init_why[80];
static const uint16_t g_groups[] = { MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_NONE };

static bool client_init(void)            // under the port's lock
{
    if (g_init) {
        return g_init > 0;
    }
    g_init = -1;
    mbedtls_platform_set_time(port_time);
    mbedtls_x509_crt_init(&g_roots);
    for (size_t i = 0; i < sizeof(https_roots) / sizeof(https_roots[0]); i++) {
        int r = mbedtls_x509_crt_parse_der_nocopy(&g_roots, https_roots[i].der, https_roots[i].len);
        if (r != 0) {
            snprintf(g_init_why, sizeof(g_init_why), "No TLS: the built-in root %s does not parse (-0x%04x)", https_roots[i].name, (unsigned)-r);
            https_port()->log(g_init_why);
            return false;
        }
    }
    mbedtls_ssl_config_init(&g_conf);
    int r = mbedtls_ssl_config_defaults(&g_conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (r != 0) {
        snprintf(g_init_why, sizeof(g_init_why), "No TLS: the client does not configure (-0x%04x)", (unsigned)-r);
        https_port()->log(g_init_why);
        return false;
    }
    mbedtls_ssl_conf_authmode(&g_conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&g_conf, &g_roots, NULL);
    mbedtls_ssl_conf_min_tls_version(&g_conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&g_conf, MBEDTLS_SSL_VERSION_TLS1_3);
    mbedtls_ssl_conf_groups(&g_conf, g_groups);
    mbedtls_ssl_conf_rng(&g_conf, mbedtls_ctr_drbg_random, &g_drbg);
    mbedtls_ssl_conf_read_timeout(&g_conf, HTTPS_TIMEOUT_MS);
    g_init = 1;
    g_init_why[0] = 0;
    return true;
}

// The DRBG, seeded once from the generator before the first handshake (S7); PSA comes up with it, and only when both are up is the client seeded: a PSA
// that does not start leaves nothing behind, and the next call tries again (review D5). A gateware without the generator (its ID does not answer: a host
// older than this app) is told from a failed health test (review D6). Under the port's lock.
static bool seed(char *why, int whylen)
{
    if (!trng_ok()) {
        g_random_fault = trng_present() ? HTTPS_RANDOM_FAILED : HTTPS_RANDOM_ABSENT;
        say(why, whylen, g_random_fault == HTTPS_RANDOM_ABSENT ? "This host's gateware has no random generator: update the host" :
                                                                  "The random generator failed its health test: no TLS handshake");
        return false;
    }
    if (g_seeded) {
        g_random_fault = HTTPS_RANDOM_OK;
        return true;
    }
    static const char pers[] = "TRX64 host https";
    mbedtls_entropy_init(&g_entropy);
    mbedtls_ctr_drbg_init(&g_drbg);
    int r = mbedtls_ctr_drbg_seed(&g_drbg, mbedtls_entropy_func, &g_entropy, (const unsigned char *)pers, sizeof(pers) - 1);
    if (r != 0) {
        mbedtls_ctr_drbg_free(&g_drbg);
        mbedtls_entropy_free(&g_entropy);
        char line[96];
        snprintf(line, sizeof(line), "https: the random generator did not seed the DRBG (-0x%04x)", (unsigned)-r);
        https_port()->log(line);
        g_random_fault = HTTPS_RANDOM_START;
        say(why, whylen, "The random generator gives no bytes: no TLS handshake");
        return false;
    }
    g_seeded = true;                                              // PSA's random (mbedtls_psa_external_get_random) draws from the DRBG while it starts
    psa_status_t ps = psa_crypto_init();
    if (ps != PSA_SUCCESS) {
        g_seeded = false;
        mbedtls_ctr_drbg_free(&g_drbg);
        mbedtls_entropy_free(&g_entropy);
        char line[64];
        snprintf(line, sizeof(line), "https: PSA crypto does not start (%d)", (int)ps);
        https_port()->log(line);
        g_random_fault = HTTPS_RANDOM_START;
        say(why, whylen, "No TLS: PSA crypto does not start");
        return false;
    }
    https_port()->log("https: DRBG seeded from TRNG");
    g_random_fault = HTTPS_RANDOM_OK;
    return true;
}

// ---- the gate (S25, T328 D20) ------------------------------------------------------------------------------------------------------------------------------

bool https_gate(HttpsGate *g)
{
    const HttpsPort *p = https_port();
    memset(g, 0, sizeof(*g));
    g->network = p->net_up();
    g->clock = p->clock_valid();
    if (!g->clock && g->network) {                                // T239.4 D5: once, also when NTP is off in the settings
        p->log("https: the clock is not set: asking NTP once");
        g->clock = p->ntp_once();
        p->log(g->clock ? "https: NTP answered, the clock is set" : "https: NTP gave no answer: no time");
    }
    if (p->try_lock()) {
        g->tls = client_init();
        g->random = seed(0, 0);
        p->unlock();
    } else {                                                      // a transfer runs: it made the client and the seed
        g->tls = g_init > 0;
        g->random = trng_ok() && g_seeded;
        if (!g->random) {
            g_random_fault = trng_ok() ? HTTPS_RANDOM_START : trng_present() ? HTTPS_RANDOM_FAILED : HTTPS_RANDOM_ABSENT;
        }
    }
    g->random_fault = g->random ? HTTPS_RANDOM_OK : g_random_fault;
    if (g->network && g->clock && g->tls && g->random) {
        return true;
    }
    static const char *const what[4] = { "network", "time", "TLS", "random generator" };
    const char *const todo[4] = {                                 // not static: the last one follows the fault of this call
        "No network: connect the cable or Wi-Fi, then try again",
        "No time: NTP gave no answer; check the network, then try again",
        "No TLS: the root certificates did not load; update the host",
        g->random_fault == HTTPS_RANDOM_ABSENT ? "No random generator in this host's gateware; update the host" :
        g->random_fault == HTTPS_RANDOM_START  ? "The random generator did not start TLS; restart the board" :
                                                 "The random generator failed its health test; restart the board",
    };
    const bool ok[4] = { g->network, g->clock, g->tls, g->random };
    int n = 0, first = -1;
    char list[64] = "";
    for (int i = 0; i < 4; i++) {
        if (!ok[i]) {
            if (first < 0) {
                first = i;
            }
            snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%s", n ? ", " : "", what[i]);
            n++;
        }
    }
    if (n == 1) {
        snprintf(g->why, sizeof(g->why), "%s", first == 2 && g_init_why[0] ? g_init_why : todo[first]);
    } else {
        snprintf(g->why, sizeof(g->why), "Missing: %s. %s", list, first == 0 ? "Connect the network, then try again" : "Try again");
    }
    return false;
}

// ---- URLs ----------------------------------------------------------------------------------------------------------------------------------------------

// T239.4 D3: the board downloads only from GitHub (review D2). The registry's index and an entry's file are GitHub release assets: github.com answers and
// redirects to its asset host. Measured 2026-12-18 for one asset of each of the 11 repositories the official index-t50.json names: github.com 302 to
// release-assets.githubusercontent.com; objects.githubusercontent.com is GitHub's other asset host (the same certificate chain). The client reads nothing
// else (no API, no raw files). Every URL, the first and each redirect, names one of these, or it is not fetched.
static const char *const g_hosts[] = { "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com" };

static bool host_allowed(const char *host)
{
    for (size_t i = 0; i < sizeof(g_hosts) / sizeof(g_hosts[0]); i++) {
        if (!strcasecmp(host, g_hosts[i])) {
            return true;
        }
    }
    return false;
}

struct Url {
    char host[256];
    int port;
    const char *path;                    // into the URL: from the first '/' or '?' after the host; "" when the URL has none (the request asks for "/")
    int path_len;                        // without a fragment
};

static bool parse_url(const char *u, Url *o, char *why, int whylen)
{
    if (strncmp(u, "https://", 8) != 0) {
        say(why, whylen, "Only https:// URLs are fetched");
        return false;
    }
    const char *a = u + 8, *e = a;
    while (*e && *e != '/' && *e != '?' && *e != '#') {
        e++;
    }
    const char *colon = 0;
    for (const char *c = a; c < e; c++) {
        if (*c == '@' || *c == '[') {
            say(why, whylen, "The URL names a user or an IPv6 host: not fetched");
            return false;
        }
        if (*c == ':') {
            colon = c;
        }
    }
    const char *he = colon ? colon : e;
    if (he == a || he - a >= (int)sizeof(o->host)) {
        say(why, whylen, "The URL has no host");
        return false;
    }
    for (const char *c = a; c < he; c++) {
        bool okc = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '.' || *c == '-';
        if (!okc) {
            say(why, whylen, "The URL's host name has a character a host name cannot have");
            return false;
        }
    }
    memcpy(o->host, a, he - a);
    o->host[he - a] = 0;
    o->port = 443;
    if (colon) {
        long port = 0;
        const char *c = colon + 1;
        if (c == e) {
            say(why, whylen, "The URL's port is empty");
            return false;
        }
        for (; c < e; c++) {
            if (*c < '0' || *c > '9' || (port = port * 10 + (*c - '0')) > 65535) {
                say(why, whylen, "The URL's port is not a number from 1 to 65535");
                return false;
            }
        }
        if (port < 1) {
            say(why, whylen, "The URL's port is not a number from 1 to 65535");
            return false;
        }
        o->port = (int)port;
    }
    o->path = e;
    const char *f = strchr(e, '#');
    o->path_len = f ? (int)(f - e) : (int)strlen(e);
    return true;
}

// The next URL of a redirect (RFC 9110 15.4: an absolute https URL, or a path on the same host). Into `out` of HTTPS_URL_MAX.
// The board's snprintf (small_printf.cc) returns what it wrote, not what it would have written, and knows no "%.*s" and no "%lld": lengths are
// checked before a string is put together, and numbers are made by dec().
static bool follow(const Url &cur, const char *loc, char *out, char *why, int whylen)
{
    char port[8] = "";
    if (cur.port != 443) {
        snprintf(port, sizeof(port), ":%d", cur.port);
    }
    const char *pre;
    if (!strncmp(loc, "https://", 8)) {
        pre = "";
    } else if (loc[0] == '/' && loc[1] == '/') {
        pre = "https:";
    } else if (loc[0] == '/') {
        pre = "https://";
    } else {
        say(why, whylen, !strncmp(loc, "http:", 5) ? "A redirect to a plain http:// URL is refused" : "A redirect to a relative URL is not followed");
        return false;
    }
    bool same_host = loc[0] == '/' && loc[1] != '/';
    size_t need = strlen(pre) + (same_host ? strlen(cur.host) + strlen(port) : 0) + strlen(loc);
    if (need >= HTTPS_URL_MAX) {
        say(why, whylen, "The redirect URL is too long");
        return false;
    }
    snprintf(out, HTTPS_URL_MAX, "%s%s%s%s", pre, same_host ? cur.host : "", same_host ? port : "", loc);
    return true;
}

static void dec(char *out, int64_t v)        // v >= 0, into at least 21 bytes
{
    char t[24];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v > 0 && n < 23);
    for (int i = 0; i < n; i++) {
        out[i] = t[n - 1 - i];
    }
    out[n] = 0;
}

// ---- one exchange: connect, handshake, request, answer ------------------------------------------------------------------------------------------------

struct Conn {
    int h;                               // the port's connection
    mbedtls_ssl_context ssl;
    uint8_t rx[HTTPS_RX];
    int rpos, rlen;
    bool eof, clean;                     // the peer closed; clean: with a close_notify
    int err;                             // the mbedTLS error that ended the reading, 0 for none
    char line[HTTPS_LINE_MAX];
    char loc[HTTPS_URL_MAX];             // the Location of the answer
    char url[HTTPS_URL_MAX];             // the URL of this exchange
    char next[HTTPS_URL_MAX];            // the URL a redirect leads to (here, not on the caller's stack)
    bool head;                           // review D3: the handshake and the answer's head, due by head_due
    int64_t head_due;                    // ms_now() by which the head must be in
    int64_t mark_ms, mark_bytes, bytes;  // the window of HTTPS_PROGRESS: since mark_ms, bytes - mark_bytes have come
};

// Review D3: the time limits of one exchange, from the port's ms_now(): the head within HTTPS_HEAD_MS of the connection, and in every phase at least
// HTTPS_PROGRESS bytes in each HTTPS_TIMEOUT_MS. A read waits at most until the nearer of the two; past it the read ends as a timeout.
static int bio_recv(void *ctx, unsigned char *buf, size_t len, uint32_t timeout)
{
    Conn *c = (Conn *)ctx;
    const int64_t now = https_port()->ms_now();
    if (c->bytes - c->mark_bytes >= HTTPS_PROGRESS) {
        c->mark_ms = now;
        c->mark_bytes = c->bytes;
    }
    int64_t left = c->mark_ms + HTTPS_TIMEOUT_MS - now;
    if (c->head && c->head_due - now < left) {
        left = c->head_due - now;
    }
    if (left <= 0) {
        return MBEDTLS_ERR_SSL_TIMEOUT;
    }
    int wait = timeout ? (int)timeout : HTTPS_TIMEOUT_MS;
    if (wait > left) {
        wait = (int)left;
    }
    int n = https_port()->recv(c->h, buf, len, wait);
    if (n > 0) {
        c->bytes += n;
    }
    return n >= 0 ? n : n == -2 ? MBEDTLS_ERR_SSL_TIMEOUT : MBEDTLS_ERR_NET_RECV_FAILED;
}

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    Conn *c = (Conn *)ctx;
    int n = https_port()->send(c->h, buf, len);
    return n > 0 ? n : MBEDTLS_ERR_NET_SEND_FAILED;
}

// More decrypted bytes into rx; false at the end (eof) or on an error (err).
static bool fill(Conn *c)
{
    if (c->eof || c->err) {
        return false;
    }
    for (;;) {
        int r = mbedtls_ssl_read(&c->ssl, c->rx, sizeof(c->rx));
        if (r > 0) {
            c->rpos = 0;
            c->rlen = r;
            return true;
        }
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE || r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
            continue;
        }
        if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
            c->eof = true;
            c->clean = r != 0;
            return false;
        }
        c->err = r;
        return false;
    }
}

// One line of the answer without its CR LF; a longer line than the buffer is cut (*cut) and the rest of it read away. False at the end.
static bool read_line(Conn *c, bool *cut)
{
    int n = 0;
    *cut = false;
    for (;;) {
        if (c->rpos >= c->rlen && !fill(c)) {
            return false;
        }
        char ch = (char)c->rx[c->rpos++];
        if (ch == '\n') {
            if (n > 0 && c->line[n - 1] == '\r') {
                n--;
            }
            c->line[n] = 0;
            return true;
        }
        if (n < (int)sizeof(c->line) - 1) {
            c->line[n++] = ch;
        } else {
            *cut = true;
        }
    }
}

static bool header_is(const char *line, const char *name, const char **value)
{
    size_t k = strlen(name);
    if (strncasecmp(line, name, k) != 0 || line[k] != ':') {
        return false;
    }
    const char *v = line + k + 1;
    while (*v == ' ' || *v == '\t') {
        v++;
    }
    *value = v;
    return true;
}

static const char *verify_text(uint32_t f)
{
    if (f & MBEDTLS_X509_BADCERT_NOT_TRUSTED) {
        return "it does not chain to a root built into the host";
    }
    if (f & MBEDTLS_X509_BADCERT_EXPIRED) {
        return "it has expired";
    }
    if (f & MBEDTLS_X509_BADCERT_FUTURE) {
        return "it is not valid yet (is the clock right?)";
    }
    if (f & MBEDTLS_X509_BADCERT_CN_MISMATCH) {
        return "it is issued for another name";
    }
    if (f & (MBEDTLS_X509_BADCERT_BAD_MD | MBEDTLS_X509_BADCERT_BAD_PK | MBEDTLS_X509_BADCERT_BAD_KEY)) {
        return "it uses an algorithm or key the host does not accept";
    }
    if (f & (MBEDTLS_X509_BADCERT_KEY_USAGE | MBEDTLS_X509_BADCERT_EXT_KEY_USAGE | MBEDTLS_X509_BADCERT_NS_CERT_TYPE)) {
        return "it is not meant for a server";
    }
    return "its check failed";
}

// Moves the body to the sink: n bytes, or until the end (n < 0). 0 = all of it, -1 = the connection ended early or an error, -2 = the sink stopped.
static int body_bytes(Conn *c, int64_t n, https_sink sink, void *ctx, int64_t *moved)
{
    while (n != 0) {
        if (c->rpos >= c->rlen && !fill(c)) {
            return n < 0 && c->eof && c->clean ? 0 : -1;
        }
        int64_t k = c->rlen - c->rpos;
        if (n > 0 && k > n) {
            k = n;
        }
        if (sink && sink(ctx, c->rx + c->rpos, (size_t)k) != 0) {
            return -2;
        }
        c->rpos += (int)k;
        *moved += k;
        if (n > 0) {
            n -= k;
        }
    }
    return 0;
}

static int64_t parse_hex(const char *s, bool *ok)
{
    int64_t v = 0;
    int digits = 0;
    for (; *s && *s != ';' && *s != ' ' && *s != '\t'; s++, digits++) {
        int d = (*s >= '0' && *s <= '9') ? *s - '0' : (*s >= 'a' && *s <= 'f') ? *s - 'a' + 10 : (*s >= 'A' && *s <= 'F') ? *s - 'A' + 10 : -1;
        if (d < 0 || digits >= 15) {
            *ok = false;
            return 0;
        }
        v = v * 16 + d;
    }
    *ok = digits > 0;
    return v;
}

// One GET on an open TLS connection. The status, or -1 with why; a redirect leaves its Location in c->loc.
static int exchange(Conn *c, const Url &u, https_sink sink, void *ctx, char *why, int whylen)
{
    char port[8] = "";
    if (u.port != 443) {
        snprintf(port, sizeof(port), ":%d", u.port);
    }
    static const char tail[] = "\r\nUser-Agent: TRX64-host\r\nAccept: */*\r\nConnection: close\r\n\r\n";
    const char *slash = u.path_len && u.path[0] == '/' ? "" : "/";
    size_t need = 4 + strlen(slash) + u.path_len + 17 + strlen(u.host) + strlen(port) + sizeof(tail) - 1;   // "GET " ... " HTTP/1.1\r\nHost: " ...
    if (need >= sizeof(c->line)) {
        say(why, whylen, "The request for %s is too long", u.host);
        return -1;
    }
    char *w = c->line;
    memcpy(w, "GET ", 4);
    w += 4;
    memcpy(w, slash, strlen(slash));
    w += strlen(slash);
    memcpy(w, u.path, u.path_len);
    w += u.path_len;
    snprintf(w, sizeof(c->line) - (w - c->line), " HTTP/1.1\r\nHost: %s%s%s", u.host, port, tail);
    int n = (int)strlen(c->line);
    for (int off = 0; off < n;) {
        int r = mbedtls_ssl_write(&c->ssl, (const unsigned char *)c->line + off, n - off);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
            continue;
        }
        if (r <= 0) {
            say(why, whylen, "The request to %s was not sent", u.host);
            return -1;
        }
        off += r;
    }
    bool cut;
    int status;
    do {                                                          // a 1xx answer is followed by the real one
        if (!read_line(c, &cut) || cut || strncmp(c->line, "HTTP/1.", 7) != 0 || strlen(c->line) < 12) {
            say(why, whylen, c->err == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not answer in time" : "%s gave no HTTP answer", u.host);
            return -1;
        }
        status = atoi(c->line + 9);
        int64_t clen = -1;
        bool chunked = false;
        c->loc[0] = 0;
        for (;;) {
            if (!read_line(c, &cut)) {
                say(why, whylen, c->err == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not send its answer in time" : "The answer of %s ended in its header", u.host);
                return -1;
            }
            if (!c->line[0]) {
                break;
            }
            const char *v;
            if (header_is(c->line, "Location", &v)) {
                if (cut || strlen(v) >= sizeof(c->loc)) {
                    say(why, whylen, "The redirect URL of %s is too long", u.host);
                    return -1;
                }
                snprintf(c->loc, sizeof(c->loc), "%s", v);
            } else if (!cut && header_is(c->line, "Content-Length", &v)) {
                clen = strtoll(v, 0, 10);
            } else if (!cut && header_is(c->line, "Transfer-Encoding", &v)) {
                chunked = strstr(v, "chunked") != 0;
            }
        }
        if (status >= 100 && status < 200) {
            continue;
        }
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (!c->loc[0]) {
                say(why, whylen, "%s redirects without a Location", u.host);
                return -1;
            }
            return status;
        }
        if (status < 200 || status > 299) {
            char code[8];
            snprintf(code, sizeof(code), "%d", status);
            say(why, whylen, "%s answered HTTP %s", u.host, code);
            return status;                                        // the body of an error is not the file: it does not reach the sink
        }
        c->head = false;                                          // the body: only the window of HTTPS_PROGRESS from here
        int64_t moved = 0;
        int r = 0;
        if (chunked) {
            for (;;) {
                bool okh;
                if (!read_line(c, &cut) || cut) {
                    r = -1;
                    break;
                }
                int64_t k = parse_hex(c->line, &okh);
                if (!okh) {
                    r = -1;
                    break;
                }
                if (k == 0) {
                    while (read_line(c, &cut) && c->line[0]) {        // the trailer
                    }
                    break;
                }
                if ((r = body_bytes(c, k, sink, ctx, &moved)) != 0 || !read_line(c, &cut) || c->line[0]) {
                    r = r ? r : -1;
                    break;
                }
            }
        } else {
            r = body_bytes(c, clen, sink, ctx, &moved);
        }
        char got[24], all[24];
        dec(got, moved);
        dec(all, clen < 0 ? 0 : clen);
        if (r == -2) {
            say(why, whylen, "The receiver stopped the transfer from %s after %s bytes", u.host, got);
            return -1;
        }
        if (r != 0) {
            char st[64];                                            // what ended the body, for the log (the text below names no code)
            snprintf(st, sizeof(st), "mbedTLS %d, peer closed %d, close_notify %d", c->err, (int)c->eof, (int)c->clean);
            logf_("https: the body from %s ended after %s bytes: %s", u.host, got, st);
            const char *how = c->err == MBEDTLS_ERR_SSL_TIMEOUT ? "The transfer from %s was too slow and is stopped after %s" : "The transfer from %s broke off after %s";
            if (clen >= 0) {
                char sz[56];
                snprintf(sz, sizeof(sz), "%s of %s bytes", got, all);
                say(why, whylen, how, u.host, sz);
            } else {
                char sz[32];
                snprintf(sz, sizeof(sz), "%s bytes", got);
                say(why, whylen, how, u.host, sz);
            }
            return -1;
        }
        logf_("https: %s bytes from %s", got, u.host);
        return status;
    } while (true);
}

// Connect, handshake (the certificate checked against the roots and the host name), exchange, close.
static int fetch_one(Conn *c, https_sink sink, void *ctx, char *why, int whylen)
{
    const HttpsPort *p = https_port();
    Url u;
    if (!parse_url(c->url, &u, why, whylen)) {
        return -1;
    }
    if (!host_allowed(u.host)) {
        say(why, whylen, "Not fetched: %s is not one of the GitHub hosts the registry downloads from", u.host);
        return -1;
    }
    char cwhy[80] = "";
    c->h = p->connect(u.host, u.port, cwhy, sizeof(cwhy));
    if (c->h < 0) {
        say(why, whylen, "No connection to %s: %s", u.host, cwhy[0] ? cwhy : "refused");
        return -1;
    }
    c->rpos = c->rlen = 0;
    c->eof = c->clean = false;
    c->err = 0;
    c->head = true;
    c->mark_ms = p->ms_now();
    c->head_due = c->mark_ms + HTTPS_HEAD_MS;
    c->mark_bytes = c->bytes = 0;
    mbedtls_ssl_init(&c->ssl);
    int status = -1, r = mbedtls_ssl_setup(&c->ssl, &g_conf);
    if (r == 0) {
        r = mbedtls_ssl_set_hostname(&c->ssl, u.host);
    }
    if (r != 0) {
        char code[12];
        snprintf(code, sizeof(code), "-0x%04x", (unsigned)-r);
        say(why, whylen, "No TLS session for %s (%s)", u.host, code);
    } else {
        mbedtls_ssl_set_bio(&c->ssl, c, bio_send, 0, bio_recv);
        do {
            r = mbedtls_ssl_handshake(&c->ssl);
        } while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
        if (r != 0) {
            uint32_t f = mbedtls_ssl_get_verify_result(&c->ssl);
            if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && f != 0 && f != (uint32_t)-1) {
                say(why, whylen, "The certificate of %s is refused: %s", u.host, verify_text(f));
            } else {
                char code[12];
                snprintf(code, sizeof(code), "-0x%04x", (unsigned)-r);
                say(why, whylen, r == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not answer the TLS handshake in time" : "The TLS handshake with %s failed (%s)", u.host, code);
            }
            logf_("https: %s: %s", u.host, why && whylen > 0 ? why : "handshake failed");
        } else {
            logf_("https: %s: %s %s, the chain checked against the built-in roots", u.host, mbedtls_ssl_get_version(&c->ssl), mbedtls_ssl_get_ciphersuite(&c->ssl));
            status = exchange(c, u, sink, ctx, why, whylen);
            mbedtls_ssl_close_notify(&c->ssl);
        }
    }
    mbedtls_ssl_free(&c->ssl);
    p->close(c->h);
    c->h = -1;
    return status;
}

static int get_locked(const char *url, https_sink sink, void *ctx, char *why, int whylen)
{
    const HttpsPort *p = https_port();
    if (!client_init()) {
        say(why, whylen, "%s", g_init_why);
        return -1;
    }
    if (!p->clock_valid()) {
        say(why, whylen, "No time: the clock is not set, so no certificate can be checked");
        return -1;
    }
    if (!seed(why, whylen)) {                                     // S7: with the health flag set no handshake starts
        return -1;
    }
    if (strlen(url) >= HTTPS_URL_MAX) {
        say(why, whylen, "The URL is too long");
        return -1;
    }
    Conn *c = (Conn *)calloc(1, sizeof(Conn));
    if (!c) {
        say(why, whylen, "No memory for the HTTPS connection");
        return -1;
    }
    c->h = -1;
    snprintf(c->url, sizeof(c->url), "%s", url);
    int status = -1;
    for (int hop = 0;; hop++) {
        status = fetch_one(c, sink, ctx, why, whylen);
        bool redirect = status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
        if (!redirect) {
            break;
        }
        if (hop == HTTPS_REDIRECTS) {
            say(why, whylen, "More than 5 redirects");
            status = -1;
            break;
        }
        Url u, nu;
        parse_url(c->url, &u, 0, 0);
        if (!follow(u, c->loc, c->next, why, whylen) || !parse_url(c->next, &nu, why, whylen)) {
            status = -1;
            break;
        }
        char code[8];
        snprintf(code, sizeof(code), "%d", status);
        logf_("https: %s redirects (%s) to %s", u.host, code, nu.host);
        memcpy(c->url, c->next, sizeof(c->url));
    }
    free(c);
    return status;
}

int https_get(const char *url, https_sink sink, void *ctx, char *why, int whylen)
{
    if (why && whylen > 0) {
        why[0] = 0;
    }
    if (!url || strncmp(url, "https://", 8) != 0) {
        say(why, whylen, "Only https:// URLs are fetched");
        return -1;
    }
    const HttpsPort *p = https_port();
    if (!p->try_lock()) {
        say(why, whylen, "Another HTTPS transfer is running");
        return -1;
    }
    int r = get_locked(url, sink, ctx, why, whylen);
    p->unlock();
    return r;
}
