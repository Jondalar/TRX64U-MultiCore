// T331 P1 (#447, S2) on the Mac (tests/hostapp/run_https.sh starts it): apps/registry/src/https.cc with the roots of the test (the self-signed certificate of
// keepalive_server.py), the board's port on the Mac's sockets (stub.cc). github.com is the server's port A, release-assets.githubusercontent.com its port B.
//   K1: the index and two downloads of one visit: one handshake per host, the second download none
//   K2: a server that closed the kept connection since: the request goes on a new one, no error
//   K3: an answer with "Connection: close": the next request connects anew
//   K4: a chunked body and a 404 with a body are read to their end: the connection serves the next request
//   K5: a cancel in the body ends the connection (the next request is a clean one); https_close_all ends them all
//   K6: D13: a range request on a kept connection
//   test_https_keepalive PORT_A PORT_B
#include <signal.h>
#include "https.h"
#include "https_port.h"
#include "stub_ctl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

static int fails;
#define CHECK(c, what) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); fails++; } } while (0)

static std::string g_body;
static int sink(void *, const uint8_t *d, size_t n) { g_body.append((const char *)d, n); return 0; }
static bool g_cancel;
static int watch_fn(void *, int what, const char *, int64_t) { return g_cancel && what == HTTPS_W_BODY ? 1 : 0; }

static int PA, PB;
static int get(const char *path, int64_t from = 0, int64_t *start = 0)
{
    char url[128], why[200] = "";
    snprintf(url, sizeof(url), "https://github.com:%d%s", PA, path);
    g_body.clear();
    const int st = https_get_from(url, from, start, sink, 0, why, sizeof(why));
    if (st < 0) fprintf(stderr, "  %s: %d \"%s\"\n", path, st, why);
    return st;
}
static std::string pattern(int from)
{
    std::string b;
    for (int i = from; i < 20000; i++) b += (char)((i * 7 + 3) & 0xFF);
    return b;
}
static std::string counts(void) { get("/count"); return g_body; }

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: test_https_keepalive PORT_A PORT_B\n"); return 2; }
    PA = atoi(argv[1]); PB = atoi(argv[2]);
    signal(SIGPIPE, SIG_IGN);   // a write to a connection the server has reset (the close_notify after K2's close) is an error here, as on the board's lwIP, not a signal that ends the test (Linux)
    stub_net = true; stub_real_clock = true; trng_fake_health = true;
    stub_dns["github.com"] = "127.0.0.1";
    stub_dns["release-assets.githubusercontent.com"] = "127.0.0.1";
    https_watch(watch_fn, 0);
    HttpsGate g;
    CHECK(https_gate(&g), g.why);
    char dl2[64];
    snprintf(dl2, sizeof(dl2), "/dl/2");
    int h0 = https_handshakes();

    // K1
    CHECK(get("/index") == 200 && g_body == "INDEX", "index");
    CHECK(https_handshakes() == h0 + 1, "the index: one handshake (github.com)");
    CHECK(get("/dl/1") == 200 && g_body == pattern(0), "download 1 through the redirect");
    CHECK(https_handshakes() == h0 + 2, "download 1: one handshake more, the asset host (github.com kept)");
    CHECK(get(dl2) == 200 && g_body == pattern(0), "download 2 through the redirect");
    CHECK(https_handshakes() == h0 + 2, "download 2: no handshake at all");
    CHECK(counts() == "A=1 B=1", "the server accepted one connection per host");
    fprintf(stderr, "PASS K1: index, download 1, download 2 of one visit: %d handshakes (one per host), the server accepted %s\n", https_handshakes() - h0, counts().c_str());

    // K2: the server closes github.com's connection after its next answer
    h0 = https_handshakes();
    CHECK(get("/idleclose") == 200 && g_body == "IDLE", "idleclose answer");
    CHECK(get("/dl/3") == 200 && g_body == pattern(0), "the download after the server's close");
    CHECK(https_handshakes() == h0 + 1, "github.com connected anew, the asset host's connection kept");
    CHECK(counts() == "A=2 B=1", "server: A twice, B once");
    fprintf(stderr, "PASS K2: the server closed the kept connection: the download went through on a new one (%d handshake), %s\n", https_handshakes() - h0, counts().c_str());

    // K3
    h0 = https_handshakes();
    CHECK(get("/closing") == 200 && g_body == "BYE", "closing answer");
    CHECK(get("/index") == 200 && g_body == "INDEX", "index after Connection: close");
    CHECK(https_handshakes() == h0 + 1, "a new handshake after Connection: close");
    fprintf(stderr, "PASS K3: Connection: close ended the connection: the next request made %d handshake\n", https_handshakes() - h0);

    // K4
    h0 = https_handshakes();
    char url[128], why[200] = "";
    snprintf(url, sizeof(url), "https://release-assets.githubusercontent.com:%d/chunk", PB);
    g_body.clear();
    CHECK(https_get(url, sink, 0, why, sizeof(why)) == 200 && g_body == pattern(0), "chunked body");
    snprintf(url, sizeof(url), "https://release-assets.githubusercontent.com:%d/file/5", PB);
    g_body.clear();
    CHECK(https_get(url, sink, 0, why, sizeof(why)) == 200 && g_body == pattern(0), "a file after the chunked body on the same connection");
    CHECK(https_handshakes() == h0, "the chunked body was read to its end: no handshake");
    CHECK(get("/notfound") == 404, "404");
    CHECK(get("/index") == 200 && g_body == "INDEX" && https_handshakes() == h0, "after a 404 with a body the connection serves the next request");
    fprintf(stderr, "PASS K4: a chunked body and a 404 with a body were read to their end: %d handshakes for four requests\n", https_handshakes() - h0);

    // K5
    h0 = https_handshakes();
    g_cancel = true;
    CHECK(get("/dl/6") == -1, "cancelled in the body");
    g_cancel = false;
    CHECK(get("/dl/7") == 200 && g_body == pattern(0), "the request after a cancel is whole and clean");
    CHECK(https_handshakes() > h0, "the connection of a cancelled body was not used again");
    h0 = https_handshakes();
    https_close_all();
    CHECK(get("/index") == 200 && g_body == "INDEX" && https_handshakes() == h0 + 1, "after https_close_all: a new handshake");
    fprintf(stderr, "PASS K5: a cancel in the body ended the connection and the next download was whole; https_close_all closed them (next request: %d handshake)\n", https_handshakes() - h0);

    // K6
    h0 = https_handshakes();
    int64_t start = -2;
    CHECK(get("/dl/8", 5000, &start) == 206 && start == 5000 && g_body == pattern(5000), "range through the redirect");
    CHECK(get("/dl/8", 12000, &start) == 206 && start == 12000 && g_body == pattern(12000), "a second range request");
    CHECK(https_handshakes() <= h0 + 1, "the second range request made no handshake (the asset host's was new, github.com kept)");
    fprintf(stderr, "PASS K6: D13 range requests (from byte 5000 and 12000) through the redirect on kept connections: %d handshake(s)\n", https_handshakes() - h0);

    // K7 (T407 E9): the mark of a 200 comes back; with it the server answers 304 with no body, and the connection stays good
    {
        char u[128], w[200] = "", tag[96] = "x";
        snprintf(u, sizeof(u), "https://github.com:%d/marked", PA);
        g_body.clear();
        CHECK(https_get_marked(u, "", tag, sizeof(tag), sink, 0, w, sizeof(w)) == 200 && g_body == "MARKED" && !strcmp(tag, "\"m1\""), "200 with its mark");
        h0 = https_handshakes();
        g_body.clear();
        CHECK(https_get_marked(u, tag, tag, 0, sink, 0, w, sizeof(w)) == 304 && g_body.empty(), "304 to the mark, no body");
        CHECK(get("/index") == 200 && g_body == "INDEX" && https_handshakes() == h0, "the connection serves the next request");
        fprintf(stderr, "PASS K7: the mark of a 200 was read; the request with it was answered 304 without a body on the kept connection\n");
    }

    https_close_all();
    fprintf(stderr, fails ? "test_https_keepalive: %d FAILED\n" : "test_https_keepalive: all passed\n", fails);
    return fails ? 1 : 0;
}
