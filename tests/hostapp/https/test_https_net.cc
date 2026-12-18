// T239.4.2 S1, S2, S3 on the Mac (tests/hostapp/run_https_net.sh starts it): apps/registry/src/https.cc and host/app/lib/https_board.cc unchanged, the board's lwIP socket
// calls on the Mac's sockets (stub.cc), the clock the Mac's, the generator fake_trng.cc. Only the roots built into https_roots.h are trusted.
//   S1, S2: a registry index asset of trx64-mc/registry: github.com answers with a redirect to the asset host; both handshakes are checked against the
//           built-in roots; the bytes equal the copy curl fetched. Also a TLS 1.2 handshake with the hosts (mbedTLS directly, the configuration and roots
//           of the build): the suites GitHub negotiates when TLS 1.3 is not offered; and each host with only the self-signed root of its chain (review D9).
//   D2:     a GitHub URL that redirects off the download hosts (a source archive: codeload.github.com) is refused at the redirect, nothing to the sink.
//   S3:     a local openssl s_server with a self-signed certificate for github.com (the name pointed at 127.0.0.1; TLS 1.3, and TLS 1.2 only): refused,
//           the result named, nothing to the sink.
//   D13:    a release asset from a byte on (https_get_from): github.com redirects to the asset host, which answers 206 from that byte; the bytes equal curl's
//           copy of the same range.
//   test_https_net INDEX_URL REFERENCE_FILE ARCHIVE_URL PORT_TLS13 PORT_TLS12 ASSET_URL FROM RANGE_REFERENCE_FILE
#define MBEDTLS_ALLOW_PRIVATE_ACCESS    // D11: the refused session's ticket is changed in place
#include "https.h"
#include "https_port.h"
#include "https_roots.h"
#include "stub_ctl.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/time.h>
#include <sys/resource.h>

static int fails;
#define CHECK(c, what) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); fails++; } } while (0)

struct Mem {
    std::string data;
    int calls = 0;
};
static int mem_sink(void *ctx, const uint8_t *d, size_t n)
{
    Mem *m = (Mem *)ctx;
    m->data.append((const char *)d, n);
    m->calls++;
    return 0;
}

static double now_s(void)
{
    struct timeval tv;
    gettimeofday(&tv, 0);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

static std::string slurp(const char *path)
{
    std::string s;
    FILE *f = fopen(path, "rb");
    if (!f) return s;
    char b[8192];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

// The log of the port goes to stdout; the runner keeps it (https_net_log.txt) and greps the handshake lines.

static void s1_s2(const char *url, const char *ref, const char *archive)
{
    HttpsGate g;
    bool all = https_gate(&g);
    CHECK(all, g.why);
    Mem m;
    char why[200];
    double t0 = now_s();
    int st = https_get(url, mem_sink, &m, why, sizeof(why));
    double t1 = now_s();
    std::string want = slurp(ref);
    CHECK(st == 200, why);
    CHECK(!want.empty() && m.data == want, "the bytes equal curl's copy");
    CHECK(m.data.size() > 2 && (m.data[0] == '{' || m.data[0] == '['), "a JSON document");
    fprintf(stderr, "PASS S1+S2: %s -> HTTP %d, %zu bytes in %d pieces, equal to curl's copy, %.2f s on the Mac\n", url, st, m.data.size(), m.calls, t1 - t0);
    Mem a;
    st = https_get(archive, mem_sink, &a, why, sizeof(why));
    CHECK(st == -1 && !strcmp(why, "Not fetched: codeload.github.com is not one of the GitHub hosts the registry downloads from") && a.calls == 0, why);
    fprintf(stderr, "PASS D2 (review): %s -> -1 \"%s\", 0 bytes to the sink\n", archive, why);
}

// T239.4.2 D11: the second connection to a host resumes with the session the first one kept, also after a restart (the sessions go through their file
// image); a session the server does not take (its ticket changed) is a full handshake and the transfer goes on. The handshake times are in the log
// ("https: <host>: handshake <n> ms (full|resumed)"); run_https_net.sh prints them.
static double g_wall_ms, g_cpu_ms;                                // the last get(): its wall time and the process's CPU time in it (the crypto on the Mac)
static double cpu_ms(void)
{
    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    return ru.ru_utime.tv_sec * 1e3 + ru.ru_utime.tv_usec / 1e3 + ru.ru_stime.tv_sec * 1e3 + ru.ru_stime.tv_usec / 1e3;
}
static int get(const char *url, Mem *m, char *why, int whylen)
{
    const double w0 = now_s(), c0 = cpu_ms();
    const int st = https_get(url, mem_sink, m, why, whylen);
    g_wall_ms = (now_s() - w0) * 1e3;
    g_cpu_ms = cpu_ms() - c0;
    return st;
}
static int count_kept(void)
{
    static uint8_t img[HTTPS_SESSIONS_IMAGE];
    int n = https_sessions_image(img, sizeof(img));
    return n < 12 ? -1 : img[8] | img[9] << 8;
}
static std::string image(void)
{
    static uint8_t img[HTTPS_SESSIONS_IMAGE];
    int n = https_sessions_image(img, sizeof(img));
    return n > 0 ? std::string((const char *)img, (size_t)n) : std::string();
}
// Every kept session's ticket with one byte changed (the server cannot open it), the image made whole again (its SHA-256)
static std::string spoil(const std::string &in)
{
    std::string out = in.substr(0, 12);
    const uint8_t *p = (const uint8_t *)in.data();
    size_t at = 12, end = in.size() - 32;
    while (at < end) {
        size_t hl = p[at], len = p[at + 1 + hl + 12] | p[at + 1 + hl + 13] << 8;
        size_t head = 1 + hl + 14;
        mbedtls_ssl_session s;
        mbedtls_ssl_session_init(&s);
        CHECK(mbedtls_ssl_session_load(&s, p + at + head, len) == 0, "the kept session loads");
        CHECK(s.ticket && s.ticket_len > 8, "it has a ticket");
        if (s.ticket && s.ticket_len > 8) s.ticket[s.ticket_len / 2] ^= 0x5a;
        uint8_t blob[2048];
        size_t bl = 0;
        CHECK(mbedtls_ssl_session_save(&s, blob, sizeof(blob), &bl) == 0, "saved again");
        mbedtls_ssl_session_free(&s);
        std::string rec((const char *)p + at, head);
        rec[1 + hl + 12] = (char)(bl & 0xff);
        rec[1 + hl + 13] = (char)(bl >> 8);
        out += rec + std::string((const char *)blob, bl);
        at += head + len;
    }
    uint8_t sum[32];
    mbedtls_sha256((const uint8_t *)out.data(), out.size(), sum, 0);
    return out + std::string((const char *)sum, 32);
}
static void d11(const char *index, const char *ref)
{
    const char *page = "https://github.com/robots.txt";
    char why[200];
    std::string want = slurp(ref);
    Mem a, b, c, d;
    https_sessions_take((const uint8_t *)"", 0);                  // none kept
    int st = get(index, &a, why, sizeof(why));
    const double w1 = g_wall_ms, c1 = g_cpu_ms;
    CHECK(st == 200 && a.data == want && !https_last_resumed(), "the first read of the index: full handshakes");
    CHECK(count_kept() == 2, "the sessions of github.com and of the asset host are kept");
    std::string img = image();
    printf("test: the session image is %zu bytes\n", img.size());
    CHECK(https_sessions_take((const uint8_t *)img.data(), img.size()) == 2, "a restart: both sessions come back from the image");
    st = get(index, &b, why, sizeof(why));
    const bool asset = https_last_resumed();
    const double w2 = g_wall_ms, c2 = g_cpu_ms;
    CHECK(st == 200 && b.data == want && asset, "after the restart the asset host resumes");
    fprintf(stderr, "D11 times (native, the Mac): the first read of the index (github.com full, the asset host full) %.0f ms, CPU %.1f ms; the second (github.com full, "
            "the asset host resumed) %.0f ms, CPU %.1f ms\n", w1, c1, w2, c2);
    fprintf(stderr, "%s D11 resumed: after a restart (the sessions taken from their image of %zu bytes) the second connection to release-assets.githubusercontent.com "
            "resumes (mbedTLS's handshake went from EncryptedExtensions to Finished: no certificate); the index equal to curl's copy\n", asset ? "PASS" : "FAIL", img.size());
    st = get(page, &c, why, sizeof(why));
    fprintf(stderr, "%s D11 github.com: HTTP %d, %s (github.com sends two TLS 1.3 tickets and took none in every run on 2026-12-18, as with openssl s_client -sess_in: "
            "a full handshake, no error)\n", st == 200 ? "PASS" : "FAIL", st, https_last_resumed() ? "resumed" : "not resumed: the server did not take its ticket");
    CHECK(st == 200, why);
    std::string bad = spoil(image());
    CHECK(https_sessions_take((const uint8_t *)bad.data(), bad.size()) == 2, "the spoiled sessions load (only the server can tell)");
    st = get(index, &d, why, sizeof(why));
    const bool full = !https_last_resumed();
    CHECK(st == 200 && d.data == want && full, "a session the server does not take: a full handshake, the transfer goes on");
    fprintf(stderr, "%s D11 refused: a kept ticket with one byte changed is not taken by the asset host: a full handshake, HTTP %d, the index whole, no error\n",
            st == 200 && d.data == want && full ? "PASS" : "FAIL", st);
}

// TLS 1.2 with the configuration and the roots of the build, without https.cc (which offers 1.3, and GitHub takes 1.3).
static int bio_send(void *c, const unsigned char *b, size_t n) { int r = https_port()->send(*(int *)c, b, n); return r > 0 ? r : MBEDTLS_ERR_NET_SEND_FAILED; }
static int bio_recv(void *c, unsigned char *b, size_t n, uint32_t t)
{
    int r = https_port()->recv(*(int *)c, b, n, t ? (int)t : 20000);
    return r >= 0 ? r : r == -2 ? MBEDTLS_ERR_SSL_TIMEOUT : MBEDTLS_ERR_NET_RECV_FAILED;
}
// only: the name of the one built-in root to trust (review D9), or 0 for all of them.
static void tls12(const char *host, const char *only = 0)
{
    static mbedtls_entropy_context ent;
    static mbedtls_ctr_drbg_context drbg;
    static bool once;
    if (!once) {
        once = true;
        mbedtls_entropy_init(&ent);
        mbedtls_ctr_drbg_init(&drbg);
        CHECK(mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, 0, 0) == 0, "seed");
    }
    mbedtls_x509_crt roots;
    mbedtls_x509_crt_init(&roots);
    int nroots = 0;
    for (size_t i = 0; i < sizeof(https_roots) / sizeof(https_roots[0]); i++) {
        if (!only || !strcmp(only, https_roots[i].name)) {
            CHECK(mbedtls_x509_crt_parse_der(&roots, https_roots[i].der, https_roots[i].len) == 0, "root");
            nroots++;
        }
    }
    CHECK(nroots > 0, "a root of that name");
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&conf, &roots, 0);
    mbedtls_ssl_conf_min_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    char why[80] = "";
    int h = https_port()->connect(host, 443, why, sizeof(why));
    CHECK(h >= 0, why);
    mbedtls_ssl_setup(&ssl, &conf);
    mbedtls_ssl_set_hostname(&ssl, host);
    mbedtls_ssl_set_bio(&ssl, &h, bio_send, 0, bio_recv);
    int r;
    do {
        r = mbedtls_ssl_handshake(&ssl);
    } while (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE);
    CHECK(r == 0 && mbedtls_ssl_get_verify_result(&ssl) == 0, host);
    if (r == 0 && only) {
        fprintf(stderr, "PASS D9 (review): %s: %s %s, the chain checked against only %s (self-signed)\n", host, mbedtls_ssl_get_version(&ssl),
                mbedtls_ssl_get_ciphersuite(&ssl), only);
        mbedtls_ssl_close_notify(&ssl);
    } else if (r == 0) {
        fprintf(stderr, "PASS TLS 1.2: %s: %s %s, the chain checked against the built-in roots\n", host, mbedtls_ssl_get_version(&ssl), mbedtls_ssl_get_ciphersuite(&ssl));
        mbedtls_ssl_close_notify(&ssl);
    } else {
        fprintf(stderr, "FAIL TLS 1.2: %s: -0x%04x, verify flags 0x%x\n", host, (unsigned)-r, mbedtls_ssl_get_verify_result(&ssl));
    }
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_x509_crt_free(&roots);
    https_port()->close(h);
}

static void s3(int port, const char *what)
{
    char url[64], why[200];
    snprintf(url, sizeof(url), "https://github.com:%d/", port);
    stub_dns["github.com"] = "127.0.0.1";                         // the name of a download host, the local server behind it (review D2)
    Mem m;
    int st = https_get(url, mem_sink, &m, why, sizeof(why));
    stub_dns.clear();
    CHECK(st == -1, "refused");
    CHECK(strstr(why, "The certificate of github.com is refused: it does not chain to a root built into the host") != 0, why);
    CHECK(m.calls == 0 && m.data.empty(), "nothing reached the sink");
    fprintf(stderr, "PASS S3 (%s): %s -> -1 \"%s\", 0 bytes to the sink\n", what, url, why);
}

// T239.4.2 D13: the rest of a release asset from byte `from` on, as the client resumes a download that broke off: every request of the chain asks
// bytes=<from>-; the asset host answers 206 with the Content-Range from that byte; the bytes equal curl's copy of the same range.
static void d13(const char *url, int64_t from, const char *ref)
{
    Mem m;
    char why[200] = "";
    int64_t start = -2;
    const int st = https_get_from(url, from, &start, mem_sink, &m, why, sizeof(why));
    const std::string want = slurp(ref);
    CHECK(st == 206, why[0] ? why : "HTTP 206");
    CHECK(start == from, "the Content-Range begins at the byte asked");
    CHECK(!want.empty() && m.data == want, "the bytes equal curl's copy of the range");
    fprintf(stderr, "%s D13 range: %s from byte %lld -> HTTP %d, Content-Range from byte %lld, %zu bytes, %s curl's copy (curl -r %lld-, %zu bytes)\n",
            st == 206 && start == from && m.data == want ? "PASS" : "FAIL", url, (long long)from, st, (long long)start, m.data.size(),
            m.data == want ? "equal to" : "NOT equal to", (long long)from, want.size());
}

int main(int argc, char **argv)
{
    if (argc != 9) {
        fprintf(stderr, "usage: test_https_net INDEX_URL REFERENCE_FILE ARCHIVE_URL PORT_TLS13 PORT_TLS12 ASSET_URL FROM RANGE_REFERENCE_FILE\n");
        return 2;
    }
    setvbuf(stdout, 0, _IOLBF, 0);
    stub_net = true;
    stub_real_clock = true;
    trng_fake_health = true;
    s1_s2(argv[1], argv[2], argv[3]);
    d11(argv[1], argv[2]);
    tls12("github.com");
    tls12("release-assets.githubusercontent.com");
    tls12("github.com", "Sectigo Public Server Authentication Root E46");
    tls12("release-assets.githubusercontent.com", "ISRG Root YR");
    tls12("objects.githubusercontent.com", "ISRG Root YR");
    s3(atoi(argv[4]), "self-signed, TLS 1.3");
    s3(atoi(argv[5]), "self-signed, TLS 1.2 only");
    d13(argv[6], strtoll(argv[7], 0, 10), argv[8]);
    fprintf(stderr, fails ? "test_https_net: %d FAILED\n" : "test_https_net: all passed\n", fails);
    return fails ? 1 : 0;
}
