// T239.4.2 S1, S2, S3 on the Mac (tests/hostapp/run_https_net.sh starts it): apps/registry/src/https.cc and host/app/lib/https_board.cc unchanged, the board's lwIP socket
// calls on the Mac's sockets (stub.cc), the clock the Mac's, the generator fake_trng.cc. Only the roots built into https_roots.h are trusted.
//   S1, S2: a registry index asset of trx64-mc/registry: github.com answers with a redirect to the asset host; both handshakes are checked against the
//           built-in roots; the bytes equal the copy curl fetched. Also a TLS 1.2 handshake with the hosts (mbedTLS directly, the configuration and roots
//           of the build): the suites GitHub negotiates when TLS 1.3 is not offered; and each host with only the self-signed root of its chain (review D9).
//   D2:     a GitHub URL that redirects off the download hosts (a source archive: codeload.github.com) is refused at the redirect, nothing to the sink.
//   S3:     a local openssl s_server with a self-signed certificate for github.com (the name pointed at 127.0.0.1; TLS 1.3, and TLS 1.2 only): refused,
//           the result named, nothing to the sink.
//   test_https_net INDEX_URL REFERENCE_FILE ARCHIVE_URL PORT_TLS13 PORT_TLS12
#include "https.h"
#include "https_port.h"
#include "https_roots.h"
#include "stub_ctl.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/time.h>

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

int main(int argc, char **argv)
{
    if (argc != 6) {
        fprintf(stderr, "usage: test_https_net INDEX_URL REFERENCE_FILE ARCHIVE_URL PORT_TLS13 PORT_TLS12\n");
        return 2;
    }
    setvbuf(stdout, 0, _IOLBF, 0);
    stub_net = true;
    stub_real_clock = true;
    trng_fake_health = true;
    s1_s2(argv[1], argv[2], argv[3]);
    tls12("github.com");
    tls12("release-assets.githubusercontent.com");
    tls12("github.com", "Sectigo Public Server Authentication Root E46");
    tls12("release-assets.githubusercontent.com", "ISRG Root YR");
    tls12("objects.githubusercontent.com", "ISRG Root YR");
    s3(atoi(argv[4]), "self-signed, TLS 1.3");
    s3(atoi(argv[5]), "self-signed, TLS 1.2 only");
    fprintf(stderr, fails ? "test_https_net: %d FAILED\n" : "test_https_net: all passed\n", fails);
    return fails ? 1 : 0;
}
