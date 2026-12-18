// host/app/lib/https.h - HTTPS for the registry client (T239.4.2 P1, P2, P9)
#ifndef HTTPS_H
#define HTTPS_H
#include <stdint.h>
#include <stddef.h>
enum { HTTPS_RANDOM_OK = 0, HTTPS_RANDOM_ABSENT, HTTPS_RANDOM_FAILED, HTTPS_RANDOM_START };   // why random is false (review D6)
struct HttpsGate {
    bool network, clock, tls, random;   // each true when it is there and works (T239.4.2 S25, T328 D20)
    int random_fault;                   // HTTPS_RANDOM_*: OK when random; ABSENT: the host gateware has no generator (update the host); FAILED: a health test
                                        // failed (restart); START: the DRBG or PSA did not start on its bytes
    char why[96];                       // what is missing and what to do, empty when all four are true
};
bool https_gate(HttpsGate *g);          // fills g; asks NTP once when the clock is not valid (S5); true when all four are there
typedef int (*https_sink)(void *ctx, const uint8_t *data, size_t n);   // 0 goes on, anything else stops the transfer
int https_get(const char *url, https_sink sink, void *ctx, char *why, int whylen);   // the HTTP status of the last answer, or -1 with why; follows up to 5 redirects, checks every host's certificate
#endif
