// apps/registry/src/https.cc - HTTPS for the registry client (T239.4.2 P1, P2, P3, P9): mbedTLS 3.6 (vendor/mbedtls) over the TCP of https_port.h.
// TLS 1.2 and 1.3, the chain checked against the roots of https_roots.h only (T239.4 D4); the CTR_DRBG seeded from the true random generator
// of the host gateware only (trng.h, T239 D7); the gate of S25 with NTP once (T239.4 D5). No board header here: https_board.cc is the board's port.
#define MBEDTLS_ALLOW_PRIVATE_ACCESS    // T239.4.2 D11: a kept session's ticket lifetime and reception time, the handshake's state (resumed or not)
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
#include "mbedtls/sha256.h"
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

static void dec(char *out, int64_t v);

// ---- T239.4.2 D10: the watch of the screen --------------------------------------------------------------------------------------------------------------

static https_watch_fn g_watch;
static void *g_watch_ctx;
static bool g_stopped;                   // the watch said stop: the transfer that runs ends as "Cancelled"

void https_watch(https_watch_fn fn, void *ctx)
{
    g_watch = fn;
    g_watch_ctx = ctx;
}

static bool watch(int what, const char *host, int64_t n)
{
    if (g_watch && g_watch(g_watch_ctx, what, host, n) != 0) {
        g_stopped = true;
    }
    return g_stopped;
}

// ---- T239.4.2 D11: the TLS sessions, one per host name --------------------------------------------------------------------------------------------------

#define HTTPS_SESSION_BYTES 1200         // one session as mbedtls_ssl_session_save writes it (GitHub's TLS 1.3 ticket and its secret: measured in run_https_net.sh)
#define HTTPS_SESSION_MAGIC "TRXTLSS1"

struct Kept {
    char host[64];                       // "" for a free slot
    int64_t utc;                         // the wall-clock second the ticket came
    uint32_t life;                       // the lifetime the server gave it, seconds (at most 7 days: mbedTLS refuses a longer one)
    uint16_t len;
    uint8_t blob[HTTPS_SESSION_BYTES];   // mbedtls_ssl_session_save
};
static Kept g_kept[HTTPS_SESSIONS_MAX];
static bool g_kept_changed;
static bool g_resumed;

static int64_t kept_limit(const Kept &k)
{
    const int64_t week = (int64_t)HTTPS_SESSION_DAYS * 86400;
    return k.life < week ? (int64_t)k.life : week;
}

// Still good at `now`: not older than 7 days, not past the server's lifetime, not from the future (a clock set back).
static bool kept_fresh(const Kept &k, int64_t now)
{
    return k.host[0] && now >= k.utc && now - k.utc < kept_limit(k);
}

// The clock is set when the port says so and reads 2026 or later (before the NTP step it reads 1970). A session is never deleted for an age that cannot be judged yet.
static bool clock_set(void)
{
    const HttpsPort *p = https_port();
    return p->clock_valid() && p->utc_seconds() >= 1767225600;   // 2026-01-01 00:00:00 UTC
}

static bool kept_ok(const Kept &k, int64_t now)
{
    return clock_set() ? kept_fresh(k, now) : k.host[0] != 0;
}

static int kept_find(const char *host)
{
    for (int i = 0; i < HTTPS_SESSIONS_MAX; i++) {
        if (g_kept[i].host[0] && !strcasecmp(g_kept[i].host, host)) {
            return i;
        }
    }
    return -1;
}

static void kept_drop(int i, const char *why)
{
    logf_("https: the kept TLS session of %s is deleted unused: %s", g_kept[i].host, why);
    memset(&g_kept[i], 0, sizeof(g_kept[i]));
    g_kept_changed = true;
}

bool https_sessions_changed(void) { return g_kept_changed; }
bool https_last_resumed(void) { return g_resumed; }

uint32_t https_utc(void)
{
    const HttpsPort *p = https_port();
    return p->clock_valid() ? (uint32_t)p->utc_seconds() : 0;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// The image: "TRXTLSS1", the count (4), per session the host's length (1), the host, utc (8), life (4), len (2), the bytes; then the SHA-256 of all before it.
int https_sessions_image(uint8_t *out, size_t cap)
{
    const int64_t now = https_port()->utc_seconds();
    size_t n = 12;
    uint32_t count = 0;
    if (cap < n + 32) {
        return -1;
    }
    memcpy(out, HTTPS_SESSION_MAGIC, 8);
    for (int i = 0; i < HTTPS_SESSIONS_MAX; i++) {
        const Kept &k = g_kept[i];
        if (!k.host[0]) {
            continue;
        }
        if (!kept_ok(k, now)) {                                        // an older one is not written: deleted unused (with the clock unset none is judged)
            kept_drop(i, "older than its lifetime or 7 days");
            continue;
        }
        const size_t hl = strlen(k.host), need = 1 + hl + 8 + 4 + 2 + k.len;
        if (n + need + 32 > cap) {
            return -1;
        }
        out[n++] = (uint8_t)hl;
        memcpy(out + n, k.host, hl);
        n += hl;
        put32(out + n, (uint32_t)(uint64_t)k.utc);
        put32(out + n + 4, (uint32_t)((uint64_t)k.utc >> 32));
        put32(out + n + 8, k.life);
        out[n + 12] = (uint8_t)k.len;
        out[n + 13] = (uint8_t)(k.len >> 8);
        n += 14;
        memcpy(out + n, k.blob, k.len);
        n += k.len;
        count++;
    }
    put32(out + 8, count);
    if (mbedtls_sha256(out, n, out + n, 0) != 0) {
        return -1;
    }
    g_kept_changed = false;
    return (int)(n + 32);
}

int https_sessions_take(const uint8_t *img, size_t n)
{
    memset(g_kept, 0, sizeof(g_kept));
    g_kept_changed = false;
    uint8_t sum[32];
    if (n < 12 + 32 || memcmp(img, HTTPS_SESSION_MAGIC, 8) != 0 || mbedtls_sha256(img, n - 32, sum, 0) != 0 || memcmp(sum, img + n - 32, 32) != 0) {
        g_kept_changed = true;                                         // the file is written over at the next image
        return -1;
    }
    const uint32_t count = get32(img + 8);
    const int64_t now = https_port()->utc_seconds();
    size_t at = 12, end = n - 32;
    int kept = 0;
    for (uint32_t c = 0; c < count; c++) {
        if (at + 1 > end) {
            g_kept_changed = true;
            return -1;
        }
        const size_t hl = img[at];
        if (at + 1 + hl + 14 > end || hl == 0 || hl >= sizeof(g_kept[0].host)) {
            memset(g_kept, 0, sizeof(g_kept));
            g_kept_changed = true;
            return -1;
        }
        Kept k;
        memset(&k, 0, sizeof(k));
        memcpy(k.host, img + at + 1, hl);
        at += 1 + hl;
        k.utc = (int64_t)((uint64_t)get32(img + at) | (uint64_t)get32(img + at + 4) << 32);
        k.life = get32(img + at + 8);
        k.len = (uint16_t)(img[at + 12] | img[at + 13] << 8);
        at += 14;
        if (k.len == 0 || k.len > sizeof(k.blob) || at + k.len > end) {
            memset(g_kept, 0, sizeof(g_kept));
            g_kept_changed = true;
            return -1;
        }
        memcpy(k.blob, img + at, k.len);
        at += k.len;
        mbedtls_ssl_session s;                                         // a session of another mbedTLS build or options is refused here (its own header)
        mbedtls_ssl_session_init(&s);
        const bool loads = mbedtls_ssl_session_load(&s, k.blob, k.len) == 0;
        mbedtls_ssl_session_free(&s);
        if (!loads || !kept_ok(k, now) || kept_find(k.host) >= 0 || kept >= HTTPS_SESSIONS_MAX) {
            logf_("https: the kept TLS session of %s is deleted unused: %s", k.host, !loads ? "it does not load (another build)" : "older than its lifetime or 7 days");
            g_kept_changed = true;
            continue;
        }
        g_kept[kept++] = k;
    }
    return kept;
}

// After the handshake: a NewSessionTicket the server sent is kept as the session of this host (the last one wins). Its bytes never reach the log.
static void kept_store(mbedtls_ssl_context *ssl, const char *host)
{
    mbedtls_ssl_session s;
    mbedtls_ssl_session_init(&s);
    if (mbedtls_ssl_get_session(ssl, &s) != 0) {
        mbedtls_ssl_session_free(&s);
        return;
    }
    Kept k;
    memset(&k, 0, sizeof(k));
    size_t len = 0;
    const int r = strlen(host) < sizeof(k.host) ? mbedtls_ssl_session_save(&s, k.blob, sizeof(k.blob), &len) : -1;
    k.life = s.ticket_lifetime;
    mbedtls_ssl_session_free(&s);
    if (r != 0 || len == 0 || k.life == 0) {
        logf_("https: the TLS session of %s is not kept (%s)", host, r != 0 ? "it does not fit" : "the server gave it no lifetime");
        return;
    }
    snprintf(k.host, sizeof(k.host), "%s", host);
    k.utc = https_port()->utc_seconds();
    k.len = (uint16_t)len;
    int i = kept_find(host);
    for (int j = 0; i < 0 && j < HTTPS_SESSIONS_MAX; j++) {
        i = g_kept[j].host[0] ? -1 : j;
    }
    if (i < 0) {                                                       // full: the oldest goes
        i = 0;
        for (int j = 1; j < HTTPS_SESSIONS_MAX; j++) {
            i = g_kept[j].utc < g_kept[i].utc ? j : i;
        }
    }
    g_kept[i] = k;
    g_kept_changed = true;
    char life[24], bytes[24];
    dec(life, k.life);
    dec(bytes, (int64_t)len);
    logf_("https: %s: a TLS session is kept (the server's lifetime %s s, %s bytes)", host, life, bytes);
}

// Before the handshake: the kept session of the host, when it is still good, is offered (mbedTLS sends its ticket; the server takes it or does a full handshake).
// The ticket's age is counted on mbedTLS's millisecond clock (mbedtls_ms_time, which starts at every boot): it is set from the wall-clock second it came.
static bool kept_offer(mbedtls_ssl_context *ssl, const char *host)
{
    const int i = kept_find(host);
    if (i < 0) {
        return false;
    }
    if (!clock_set()) {
        return false;                                                  // no age to judge, no reception time to give: the session stays for a later read
    }
    const int64_t now = https_port()->utc_seconds();
    if (!kept_fresh(g_kept[i], now)) {
        kept_drop(i, "older than its lifetime or 7 days");
        return false;
    }
    mbedtls_ssl_session s;
    mbedtls_ssl_session_init(&s);
    int r = mbedtls_ssl_session_load(&s, g_kept[i].blob, g_kept[i].len);
    if (r == 0) {
        s.ticket_reception_time = mbedtls_ms_time() - (mbedtls_ms_time_t)(now - g_kept[i].utc) * 1000;
        r = mbedtls_ssl_set_session(ssl, &s);
    }
    mbedtls_ssl_session_free(&s);
    if (r != 0) {
        kept_drop(i, "it does not load");
        return false;
    }
    return true;
}

// ---- the client: roots, configuration, seed --------------------------------------------------------------------------------------------------------------

static mbedtls_x509_crt g_roots;
static mbedtls_ssl_config g_conf;
static int g_init;                       // 0 not ready (not tried, or it failed: the next call tries again, the application stays loaded), 1 ready
static char g_init_why[80];
static const uint16_t g_groups[] = { MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_NONE };

static bool client_init(void)            // under the port's lock
{
    if (g_init) {
        return true;
    }
    mbedtls_platform_set_time(port_time);
    mbedtls_x509_crt_init(&g_roots);
    for (size_t i = 0; i < sizeof(https_roots) / sizeof(https_roots[0]); i++) {
        int r = mbedtls_x509_crt_parse_der_nocopy(&g_roots, https_roots[i].der, https_roots[i].len);
        if (r != 0) {
            snprintf(g_init_why, sizeof(g_init_why), "No TLS: the built-in root %s does not parse (-0x%04x)", https_roots[i].name, (unsigned)-r);
            https_port()->log(g_init_why);
            mbedtls_x509_crt_free(&g_roots);
            return false;
        }
    }
    mbedtls_ssl_config_init(&g_conf);
    int r = mbedtls_ssl_config_defaults(&g_conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (r != 0) {
        snprintf(g_init_why, sizeof(g_init_why), "No TLS: the client does not configure (-0x%04x)", (unsigned)-r);
        https_port()->log(g_init_why);
        mbedtls_ssl_config_free(&g_conf);
        mbedtls_x509_crt_free(&g_roots);
        return false;
    }
    mbedtls_ssl_conf_authmode(&g_conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&g_conf, &g_roots, NULL);
    mbedtls_ssl_conf_min_tls_version(&g_conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&g_conf, MBEDTLS_SSL_VERSION_TLS1_3);
    mbedtls_ssl_conf_groups(&g_conf, g_groups);
    mbedtls_ssl_conf_rng(&g_conf, mbedtls_ctr_drbg_random, &g_drbg);
    mbedtls_ssl_conf_read_timeout(&g_conf, HTTPS_TIMEOUT_MS);
    mbedtls_ssl_conf_tls13_enable_signal_new_session_tickets(&g_conf, MBEDTLS_SSL_TLS1_3_SIGNAL_NEW_SESSION_TICKETS_ENABLED);   // D11: fill() keeps them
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
    static const char *const what[4] = { "network", "clock", "TLS", "random generator" };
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

// T239.4 D3: the board downloads cores only from GitHub (review D2). The registry's index and an entry's file are GitHub release assets: github.com answers and
// redirects to its asset host. Measured 2026-12-18 for one asset of each of the 11 repositories the official index-t50.json names: github.com 302 to
// release-assets.githubusercontent.com; objects.githubusercontent.com is GitHub's other asset host (the same certificate chain). The client reads nothing
// else (no API, no raw files). Every URL, the first and each redirect, names one of these, or it is not fetched.
// T374 (#508): the makers' firmware. Commodore's files lie on downloads.commodore.net, Gideon's in his GitHub repository (github.com/.../raw/... redirects to
// raw.githubusercontent.com). regclient.cc takes such an address only from the official registry's list, and the file only with the SHA-256 that list names.
static const char *const g_hosts[] = { "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com", "raw.githubusercontent.com", "downloads.commodore.net" };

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

// T331 P1 (#447): what one https_get shares over its hops - the URL chain, the answer's Location and the line buffer (one set per request, not per connection).
struct Req {
    char line[HTTPS_LINE_MAX];           // one header line
    char loc[HTTPS_URL_MAX];             // the Location of the answer
    char url[HTTPS_URL_MAX];             // the URL of this exchange
    char next[HTTPS_URL_MAX];            // the URL a redirect leads to (here, not on the caller's stack)
    int64_t from;                        // D13: every request asks "Range: bytes=<from>-" (0: no range)
    int64_t *start;                      // D13: where the body of the 2xx answer begins in the file (https_get_from), or null
    const char *mark;                    // T407 E9: every request asks "If-None-Match: <mark>" (null: none)
    char etag[128];                      // the ETag of the answer
};

// One TLS connection. T331 P1: it outlives the request (the pool below) while the server keeps it open.
struct Conn {
    int h;                               // the port's connection
    char host[256];                      // the host and port it is open to (D11: the session a NewSessionTicket gives is kept under the host)
    int port;
    Req *rq;                             // the request that uses it now
    mbedtls_ssl_context ssl;
    uint8_t rx[HTTPS_RX];
    int rpos, rlen;
    bool eof, clean;                     // the peer closed; clean: with a close_notify
    int err;                             // the mbedTLS error that ended the reading, 0 for none
    bool head;                           // review D3: the handshake and the answer's head, due by head_due
    int64_t head_due;                    // ms_now() by which the head must be in
    int64_t mark_ms, mark_bytes, bytes;  // the window of HTTPS_PROGRESS: since mark_ms, bytes - mark_bytes have come
    int uses;                            // exchanges done on it (0: new)
    bool keep;                           // the last exchange ended with its body read to the end and the server keeps the connection: it may be used again
    bool stale;                          // the last exchange got no answer at all from a connection that had been used before: the server had closed it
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
    for (;;) {                                                    // D10: in slices of 250 ms, so a cancel of the screen stops a read that waits
        if (watch(HTTPS_W_POLL, c->host, 0)) {
            return MBEDTLS_ERR_NET_RECV_FAILED;
        }
        const int slice = wait < 250 ? wait : 250;
        int n = https_port()->recv(c->h, buf, len, slice);
        if (n == -2 && wait > slice) {
            wait -= slice;
            continue;
        }
        if (n > 0) {
            c->bytes += n;
        }
        return n >= 0 ? n : n == -2 ? MBEDTLS_ERR_SSL_TIMEOUT : MBEDTLS_ERR_NET_RECV_FAILED;
    }
}

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    Conn *c = (Conn *)ctx;
    if (watch(HTTPS_W_POLL, c->host, 0)) {
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }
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
        if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {         // D11: the session of this host, kept for the next connection
            kept_store(&c->ssl, c->host);
            continue;
        }
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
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
            if (n > 0 && c->rq->line[n - 1] == '\r') {
                n--;
            }
            c->rq->line[n] = 0;
            return true;
        }
        if (n < (int)sizeof(c->rq->line) - 1) {
            c->rq->line[n++] = ch;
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

// D13: the first byte of a Content-Range ("bytes <first>-<last>/<size>"), -1 when it names none ("bytes */<size>", another unit)
static int64_t range_first(const char *v)
{
    if (strncasecmp(v, "bytes ", 6) != 0) {
        return -1;
    }
    v += 6;
    while (*v == ' ') {
        v++;
    }
    int64_t s = 0;
    int digits = 0;
    for (; *v >= '0' && *v <= '9' && digits < 18; v++, digits++) {
        s = s * 10 + (*v - '0');
    }
    return digits && *v == '-' ? s : -1;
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

// The body of an answer, n bytes (clen) or chunked, to the sink (null: read away). 0 = all of it, -1 = the connection ended early or an error, -2 = the sink stopped.
static int read_body(Conn *c, int64_t clen, bool chunked, https_sink sink, void *ctx, int64_t *moved)
{
    bool cut;
    if (!chunked) {
        return body_bytes(c, clen, sink, ctx, moved);
    }
    for (;;) {
        bool okh;
        if (!read_line(c, &cut) || cut) {
            return -1;
        }
        int64_t k = parse_hex(c->rq->line, &okh);
        if (!okh) {
            return -1;
        }
        if (k == 0) {
            while (read_line(c, &cut) && c->rq->line[0]) {        // the trailer
            }
            return 0;
        }
        int r = body_bytes(c, k, sink, ctx, moved);
        if (r != 0) {
            return r;
        }
        if (!read_line(c, &cut) || c->rq->line[0]) {
            return -1;
        }
    }
}

// T331 P1: a header value holds the token (a comma-separated list, case ignored): "Connection: close"
static bool has_token(const char *list, const char *tok)
{
    const size_t k = strlen(tok);
    for (const char *v = list; *v; v++) {
        const bool starts = v == list || v[-1] == ' ' || v[-1] == ',' || v[-1] == '\t';
        if (starts && !strncasecmp(v, tok, k) && (v[k] == 0 || v[k] == ',' || v[k] == ' ' || v[k] == ';' || v[k] == '\t')) {
            return true;
        }
    }
    return false;
}

// One GET on an open TLS connection. The status, or -1 with why; a redirect leaves its Location in c->rq->loc.
static int exchange(Conn *c, const Url &u, https_sink sink, void *ctx, char *why, int whylen)
{
    char port[8] = "";
    if (u.port != 443) {
        snprintf(port, sizeof(port), ":%d", u.port);
    }
    static const char tail[] = "\r\nUser-Agent: TRX64-host\r\nAccept: */*\r\nConnection: keep-alive\r\n\r\n";
    const char *slash = u.path_len && u.path[0] == '/' ? "" : "/";
    char range[192] = "";                                         // D13: "\r\nRange: bytes=<from>-" on every request of the chain; T407: the mark too
    if (c->rq->from > 0) {
        char f[24];
        dec(f, c->rq->from);
        snprintf(range, sizeof(range), "\r\nRange: bytes=%s-", f);
    }
    if (c->rq->mark && c->rq->mark[0]) {
        const size_t k = strlen(range);
        snprintf(range + k, sizeof(range) - k, "\r\nIf-None-Match: %s", c->rq->mark);
    }
    size_t need = 4 + strlen(slash) + u.path_len + 17 + strlen(u.host) + strlen(port) + strlen(range) + sizeof(tail) - 1;   // "GET " ... " HTTP/1.1\r\nHost: " ...
    if (need >= sizeof(c->rq->line)) {
        say(why, whylen, "The request for %s is too long", u.host);
        return -1;
    }
    char *w = c->rq->line;
    memcpy(w, "GET ", 4);
    w += 4;
    memcpy(w, slash, strlen(slash));
    w += strlen(slash);
    memcpy(w, u.path, u.path_len);
    w += u.path_len;
    snprintf(w, sizeof(c->rq->line) - (w - c->rq->line), " HTTP/1.1\r\nHost: %s%s%s%s", u.host, port, range, tail);
    int n = (int)strlen(c->rq->line);
    c->rpos = c->rlen = 0;                                        // a kept connection has nothing left over (keep says so)
    c->stale = false;
    for (int off = 0; off < n;) {
        int r = mbedtls_ssl_write(&c->ssl, (const unsigned char *)c->rq->line + off, n - off);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
            continue;
        }
        if (r <= 0) {
            c->stale = c->uses > 0;                               // T331 P1: a kept connection the server has closed since: the caller connects anew
            say(why, whylen, "The request to %s was not sent", u.host);
            return -1;
        }
        off += r;
    }
    bool cut;
    int status;
    c->keep = false;
    do {                                                          // a 1xx answer is followed by the real one
        if (!read_line(c, &cut) || cut || strncmp(c->rq->line, "HTTP/1.", 7) != 0 || strlen(c->rq->line) < 12) {
            c->stale = c->uses > 0 && !c->rlen && !g_stopped;   // T331 P1: nothing came on a kept connection: the server closed it (FIN, RST) or a box between dropped it silently (the time limit); a GET is asked again once
            say(why, whylen, c->err == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not answer in time" : "%s gave no HTTP answer", u.host);
            return -1;
        }
        status = atoi(c->rq->line + 9);
        int64_t clen = -1, first = -1;                            // first: D13, the Content-Range's first byte
        bool chunked = false, badlen = false;
        const bool http11 = !strncmp(c->rq->line, "HTTP/1.1", 8);
        bool closes = false;                                      // T331 P1: "Connection: close"
        c->rq->loc[0] = 0;
        c->rq->etag[0] = 0;
        for (;;) {
            if (!read_line(c, &cut)) {
                say(why, whylen, c->err == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not send its answer in time" : "The answer of %s ended in its header", u.host);
                return -1;
            }
            if (!c->rq->line[0]) {
                break;
            }
            const char *v;
            if (header_is(c->rq->line, "Location", &v)) {
                if (cut || strlen(v) >= sizeof(c->rq->loc)) {
                    say(why, whylen, "The redirect URL of %s is too long", u.host);
                    return -1;
                }
                snprintf(c->rq->loc, sizeof(c->rq->loc), "%s", v);
            } else if (!cut && header_is(c->rq->line, "Content-Length", &v)) {
                int64_t l = 0;                                    // T331 review: digits only; a bad or a second, different length leaves the answer unframed (the connection is not kept)
                const char *d = v;
                while (*d >= '0' && *d <= '9' && l < ((int64_t)1 << 40)) {
                    l = l * 10 + (*d++ - '0');
                }
                const bool ok = d != v && (!*d || *d == ' ' || *d == '\t') && (clen < 0 || clen == l);
                clen = ok && !badlen ? l : -1;
                badlen = badlen || !ok;
            } else if (!cut && header_is(c->rq->line, "Transfer-Encoding", &v)) {
                chunked = strstr(v, "chunked") != 0;
            } else if (!cut && header_is(c->rq->line, "ETag", &v)) {
                if (strlen(v) < sizeof(c->rq->etag)) {
                    snprintf(c->rq->etag, sizeof(c->rq->etag), "%s", v);
                }
            } else if (!cut && header_is(c->rq->line, "Content-Range", &v)) {
                first = range_first(v);
            } else if (header_is(c->rq->line, "Connection", &v)) {
                closes = closes || has_token(v, "close");
            }
        }
        if (status >= 100 && status < 200) {
            continue;
        }
        if (status == 204 || status == 205 || status == 304) {     // T331 review: these answers have no body whatever their header says
            clen = 0;
            chunked = false;
        }
        // T331 P1: the connection serves the next request only when this answer's body is read to its end (its length or its chunks) and the server did not close it
        const bool framed = http11 && !closes && !badlen && (chunked || clen >= 0);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (!c->rq->loc[0]) {
                say(why, whylen, "%s redirects without a Location", u.host);
                return -1;
            }
            int64_t dropped = 0;
            c->keep = framed && read_body(c, clen, chunked, 0, 0, &dropped) == 0 && c->rpos == c->rlen && !c->eof && !c->err;
            return status;
        }
        if (status < 200 || status > 299) {
            char code[8];
            snprintf(code, sizeof(code), "%d", status);
            say(why, whylen, "%s answered HTTP %s", u.host, code);
            int64_t dropped = 0;
            c->keep = framed && read_body(c, clen, chunked, 0, 0, &dropped) == 0 && c->rpos == c->rlen && !c->eof && !c->err;
            return status;                                        // the body of an error is not the file: it does not reach the sink
        }
        c->head = false;                                          // the body: only the window of HTTPS_PROGRESS from here
        const int64_t base = status == 206 ? first : 0;           // D13: where these bytes begin in the file; the caller takes them or not
        if (c->rq->start) {
            *c->rq->start = base;
        }
        if (status == 206) {
            char b[24];
            dec(b, base < 0 ? 0 : base);
            logf_("https: %s sends the file from byte %s%s", u.host, b, base < 0 ? " (no Content-Range)" : "");
        }
        if (watch(HTTPS_W_BODY, u.host, chunked ? -1 : clen)) {
            say(why, whylen, "Cancelled");
            return -1;
        }
        int64_t moved = 0;
        int r = read_body(c, clen, chunked, sink, ctx, &moved);
        char got[24], all[24];
        const int64_t off = base > 0 ? base : 0;                  // D13: a 206 counts the bytes of the file
        dec(got, off + moved);
        dec(all, clen < 0 ? 0 : off + clen);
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
        dec(got, moved);
        logf_("https: %s bytes from %s", got, u.host);
        c->keep = framed && c->rpos == c->rlen && !c->eof && !c->err;
        return status;
    } while (true);
}

// ---- T331 P1 (#447): the connections kept open between requests ----------------------------------------------------------------------------------------
// HTTP/1.1 keep-alive: the index, the github.com request of each download and its redirect target of one F5 visit share the TLS connection of their host, so
// the handshake (about 10.7 s to github.com in ue2emu) is paid once. At most HTTPS_KEEP connections, keyed by host and port; a third host takes the place of
// the one used longest ago. Only under the transfer lock of the port. https_close_all() closes them (F5 closes: ~RegClient).

#define HTTPS_KEEP 2
#define HTTPS_IDLE_MS 30000            // T331 review: a kept connection idle longer than this is not used again (a box between may have dropped it silently): a new one is opened
static Conn *g_pool[HTTPS_KEEP];
static uint32_t g_pool_tick;                     // the use count the order of use comes from
static uint32_t g_pool_used[HTTPS_KEEP];
static int g_handshakes;                         // TLS handshakes made (a test counts them)

// The connection leaves the pool and ends: close_notify (best effort), the TLS state, the socket, the memory.
static void conn_drop(int i)
{
    Conn *c = g_pool[i];
    if (!c) {
        return;
    }
    g_pool[i] = 0;
    if (c->h >= 0) {
        mbedtls_ssl_close_notify(&c->ssl);
        mbedtls_ssl_free(&c->ssl);
        https_port()->close(c->h);
    }
    free(c);
}

void https_close_all(void)
{
    const HttpsPort *p = https_port();
    if (!p->try_lock()) {
        return;
    }
    for (int i = 0; i < HTTPS_KEEP; i++) {
        conn_drop(i);
    }
    p->unlock();
}

int https_handshakes(void) { return g_handshakes; }

static int pool_find(const char *host, int port)
{
    for (int i = 0; i < HTTPS_KEEP; i++) {
        if (g_pool[i] && g_pool[i]->port == port && !strcmp(g_pool[i]->host, host)) {
            return i;
        }
    }
    return -1;
}

// A pool place for a new connection: an empty one, else the one used longest ago (dropped).
static int pool_place(void)
{
    int best = 0;
    for (int i = 0; i < HTTPS_KEEP; i++) {
        if (!g_pool[i]) {
            return i;
        }
        if ((int32_t)(g_pool_used[i] - g_pool_used[best]) < 0) {
            best = i;
        }
    }
    conn_drop(best);
    return best;
}

// A new connection to u in pool place `at`: the TCP connection and the TLS handshake. offer: the kept session of the host may be offered (D11).
// *again: the handshake failed with a session offered (a server that does not speak TLS 1.3 refuses a TLS 1.3 session's hello): the session is dropped and
// the caller connects once more without it. False: no connection (why says it; the place stays empty).
static bool conn_open(int at, const Url &u, bool offer, bool *again, char *why, int whylen)
{
    const HttpsPort *p = https_port();
    char cwhy[80] = "";
    const int h = p->connect(u.host, u.port, cwhy, sizeof(cwhy));
    if (h < 0) {
        say(why, whylen, "No connection to %s: %s", u.host, cwhy[0] ? cwhy : "refused");
        return false;
    }
    Conn *c = (Conn *)calloc(1, sizeof(Conn));
    if (!c) {
        p->close(h);
        say(why, whylen, "No memory for the HTTPS connection");
        return false;
    }
    c->h = h;
    snprintf(c->host, sizeof(c->host), "%s", u.host);
    c->port = u.port;
    c->head = true;
    c->mark_ms = p->ms_now();
    c->head_due = c->mark_ms + HTTPS_HEAD_MS;
    mbedtls_ssl_init(&c->ssl);
    int r = mbedtls_ssl_setup(&c->ssl, &g_conf);
    if (r == 0) {
        r = mbedtls_ssl_set_hostname(&c->ssl, u.host);
    }
    if (r != 0) {
        char code[12];
        snprintf(code, sizeof(code), "-0x%04x", (unsigned)-r);
        say(why, whylen, "No TLS session for %s (%s)", u.host, code);
    } else {
        mbedtls_ssl_set_bio(&c->ssl, c, bio_send, 0, bio_recv);
        const bool offered = offer && kept_offer(&c->ssl, u.host);   // D11
        const int64_t t0 = p->ms_now();
        bool chain = false;                                         // mbedTLS's handshake entered the server's certificate: a full handshake
        g_resumed = false;
        g_handshakes++;
        r = 0;
        while (!mbedtls_ssl_is_handshake_over(&c->ssl)) {           // mbedtls_ssl_handshake() step by step, to see the states it passes
            const int st = c->ssl.state;
            chain = chain || st == MBEDTLS_SSL_SERVER_CERTIFICATE || st == MBEDTLS_SSL_CERTIFICATE_REQUEST;
            r = mbedtls_ssl_handshake_step(&c->ssl);
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
                r = 0;
                continue;
            }
            if (r != 0) {
                break;
            }
        }
        char ms[24];
        dec(ms, p->ms_now() - t0);
        if (r != 0 && g_stopped) {
            say(why, whylen, "Cancelled");
            logf_("https: %s: the handshake is cancelled after %s ms", u.host, ms);
        } else if (r != 0) {
            uint32_t f = mbedtls_ssl_get_verify_result(&c->ssl);
            if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && f != 0 && f != (uint32_t)-1) {
                say(why, whylen, "The certificate of %s is refused: %s", u.host, verify_text(f));
            } else {
                char code[12];
                snprintf(code, sizeof(code), "-0x%04x", (unsigned)-r);
                say(why, whylen, r == MBEDTLS_ERR_SSL_TIMEOUT ? "%s did not answer the TLS handshake in time" : "The TLS handshake with %s failed (%s)", u.host, code);
            }
            logf_("https: %s: %s", u.host, why && whylen > 0 ? why : "handshake failed");
            const int k = kept_find(u.host);
            if (offered && k >= 0 && !(r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && f != 0 && f != (uint32_t)-1)) {
                kept_drop(k, "the handshake that offered it failed; once more without it");
                *again = true;
            }
        } else {
            g_resumed = offered && !chain;                          // D11: mbedTLS took the PSK path (ENCRYPTED_EXTENSIONS to SERVER_FINISHED, no certificate)
            if (g_resumed) {
                logf_("https: %s: %s %s, resumed with the kept session", u.host, mbedtls_ssl_get_version(&c->ssl), mbedtls_ssl_get_ciphersuite(&c->ssl));
            } else {
                logf_("https: %s: %s %s, the chain checked against the built-in roots", u.host, mbedtls_ssl_get_version(&c->ssl), mbedtls_ssl_get_ciphersuite(&c->ssl));
                if (offered) {
                    logf_("https: %s did not take the kept session: a full handshake", u.host);
                }
            }
            logf_("https: %s: handshake %s ms (%s)", u.host, ms, g_resumed ? "resumed" : "full");
            g_pool[at] = c;
            return true;
        }
    }
    mbedtls_ssl_free(&c->ssl);
    p->close(c->h);
    free(c);
    return false;
}

// One exchange for rq->url: on the kept connection to its host when there is one (reuse), else on a new one. *stale: the kept connection was closed by the
// server since the last request and nothing was exchanged: the caller asks once more with reuse false. After the exchange the connection stays in the pool when
// the answer says so (Conn::keep), else it ends.
static int fetch_try(Req *rq, https_sink sink, void *ctx, char *why, int whylen, bool offer, bool reuse, bool *again, bool *stale)
{
    *again = false;
    *stale = false;
    Url u;
    if (!parse_url(rq->url, &u, why, whylen)) {
        return -1;
    }
    if (!host_allowed(u.host)) {
        say(why, whylen, "Not fetched: %s is not one of the hosts the registry downloads from", u.host);
        return -1;
    }
    if (watch(HTTPS_W_CONNECT, u.host, 0)) {
        say(why, whylen, "Cancelled");
        return -1;
    }
    const HttpsPort *p = https_port();
    int at = reuse ? pool_find(u.host, u.port) : -1;
    if (at >= 0 && p->ms_now() - g_pool[at]->mark_ms > HTTPS_IDLE_MS) {
        logf_("https: %s: the kept connection was idle too long: a new one", u.host);
        at = -1;
    }
    if (at >= 0) {
        Conn *c = g_pool[at];
        c->head = true;                                             // review D3: the answer's head within HTTPS_HEAD_MS of this request
        c->mark_ms = p->ms_now();
        c->head_due = c->mark_ms + HTTPS_HEAD_MS;
        c->mark_bytes = c->bytes;
        logf_("https: %s: the connection is kept open, no new handshake", u.host);
    } else {
        at = pool_find(u.host, u.port);                             // a place the host has (a stale one, or reuse is off) is given up first
        if (at >= 0) {
            conn_drop(at);
        } else {
            at = pool_place();
        }
        if (!conn_open(at, u, offer, again, why, whylen)) {
            return -1;
        }
    }
    Conn *c = g_pool[at];
    g_pool_used[at] = ++g_pool_tick;
    c->rq = rq;
    const int status = exchange(c, u, sink, ctx, why, whylen);
    c->uses++;
    c->rq = 0;
    if (g_stopped) {
        conn_drop(at);
        say(why, whylen, "Cancelled");
        return -1;
    }
    if (status == -1 && c->stale) {
        logf_("https: %s: the kept connection was closed by the server", u.host);
        *stale = true;
        conn_drop(at);
        return -1;
    }
    if (!c->keep) {
        conn_drop(at);
    }
    return status;
}

// Connect or reuse, handshake, exchange. D11: a refused resumption is never an error the person sees; T331: nor is a kept connection the server closed.
static int fetch_one(Req *rq, https_sink sink, void *ctx, char *why, int whylen)
{
    bool again, stale;
    int st = fetch_try(rq, sink, ctx, why, whylen, true, true, &again, &stale);
    if (stale) {
        st = fetch_try(rq, sink, ctx, why, whylen, true, false, &again, &stale);
    }
    return again ? fetch_try(rq, sink, ctx, why, whylen, false, false, &again, &stale) : st;
}

static int get_locked(const char *url, int64_t from, int64_t *start, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen)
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
    Req *c = (Req *)calloc(1, sizeof(Req));
    if (!c) {
        say(why, whylen, "No memory for the HTTPS connection");
        return -1;
    }
    c->from = from;
    c->start = start;
    c->mark = mark;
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
    if (etag && status >= 200 && status <= 299 && (int)strlen(c->etag) < ecap) {
        snprintf(etag, ecap, "%s", c->etag);
    }
    free(c);
    return status;
}

int https_get(const char *url, https_sink sink, void *ctx, char *why, int whylen)
{
    return https_get_from(url, 0, 0, sink, ctx, why, whylen);
}

static int get_all(const char *url, int64_t from, int64_t *start, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen);
int https_get_from(const char *url, int64_t from, int64_t *start, https_sink sink, void *ctx, char *why, int whylen)
{
    return get_all(url, from, start, 0, 0, 0, sink, ctx, why, whylen);
}
int https_get_marked(const char *url, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen)
{
    if (etag && ecap > 0) {
        etag[0] = 0;
    }
    return get_all(url, 0, 0, mark, etag, ecap, sink, ctx, why, whylen);
}
static int get_all(const char *url, int64_t from, int64_t *start, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen)
{
    if (start) {
        *start = -1;
    }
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
    g_stopped = false;
    int r = get_locked(url, from < 0 ? 0 : from, start, mark, etag, ecap, sink, ctx, why, whylen);
    p->unlock();
    return r;
}
