// registry.u2a (T239.4.2 D9): the C library calls of regclient.cc, https.cc, fileops.cc and mbedTLS that app/sdk/libc.c does not have. The heap is the base's
// api->mem: the host's FreeRTOS heap, on the app's account, so what the app still holds when the screen closes goes back with its image (host/app/lib/regload.cc).
// The formatting is the host's own (RegHost::vsnprintf, small_printf.cc): the texts read the same as when the client was part of the host application.
#include "regapp.h"
#include "libapi.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

namespace {
const SvcMem *s_mem;
int (*s_vsnprintf)(char *, size_t, const char *, va_list);

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int digit(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99; }
}  // namespace

extern "C" {

void regapp_libc(const LibApi *api, const RegHost *host)
{
    s_mem = api->mem;
    s_vsnprintf = host->vsnprintf;
}

void *malloc(size_t n) { return s_mem->malloc((uint32_t)n); }
void free(void *p) { if (p) s_mem->free(p); }
void *realloc(void *p, size_t n) { return s_mem->realloc(p, (uint32_t)n); }

void *calloc(size_t n, size_t k)
{
    if (k && n > 0xFFFFFFFFu / k) {
        return 0;
    }
    uint8_t *p = (uint8_t *)s_mem->malloc((uint32_t)(n * k));
    for (size_t i = 0; p && i < n * k; i++) {
        p[i] = 0;
    }
    return p;
}

int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap) { return s_vsnprintf(buf, n, fmt, ap); }

int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = s_vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int strcasecmp(const char *a, const char *b)
{
    while (*a && lower((unsigned char)*a) == lower((unsigned char)*b)) {
        a++;
        b++;
    }
    return lower((unsigned char)*a) - lower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int d = lower((unsigned char)*a) - lower((unsigned char)*b);
        if (d || !*a) {
            return d;
        }
    }
    return 0;
}

char *strstr(const char *h, const char *n)
{
    if (!*n) {
        return (char *)h;
    }
    for (; *h; h++) {
        const char *a = h, *b = n;
        while (*a && *a == *b) {
            a++;
            b++;
        }
        if (!*b) {
            return (char *)h;
        }
    }
    return 0;
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *)s;
    for (; n; n--, p++) {
        if (*p == (unsigned char)c) {
            return (void *)p;
        }
    }
    return 0;
}

// base 0 takes 0x for 16 and 0 for 8, as the C library does; no overflow clamp (the callers read sizes, ports and IDCODEs)
unsigned long long strtoull(const char *s, char **end, int base)
{
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
        p++;
    }
    bool neg = false;
    if (*p == '+' || *p == '-') {
        neg = *p++ == '-';
    }
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit((unsigned char)p[2]) < 16) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = p[0] == '0' ? 8 : 10;
    }
    unsigned long long v = 0;
    const char *first = p;
    for (int d; (d = digit((unsigned char)*p)) < base; p++) {
        v = v * base + d;
    }
    if (end) {
        *end = (char *)(p == first ? s : p);
    }
    return neg ? 0ull - v : v;
}

long long strtoll(const char *s, char **end, int base) { return (long long)strtoull(s, end, base); }
unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)strtoull(s, end, base); }
long strtol(const char *s, char **end, int base) { return (long)strtoull(s, end, base); }
int atoi(const char *s) { return (int)strtoull(s, 0, 10); }

// mbedTLS's platform.c starts with time() as its clock until https.cc sets port_time (mbedtls_platform_set_time): the same clock, the host's
long long time(long long *t)
{
    long long now = https_port()->utc_seconds();
    if (t) {
        *t = now;
    }
    return now;
}

// What libgcc gives the host's link and an app's link does not (rv32im has no bit manipulation): byte swaps of the hashes and GCM, the bit counts of bignum.
uint32_t __bswapsi2(uint32_t x) { return (x >> 24) | ((x >> 8) & 0xFF00u) | ((x << 8) & 0xFF0000u) | (x << 24); }
uint64_t __bswapdi2(uint64_t x) { return ((uint64_t)__bswapsi2((uint32_t)x) << 32) | __bswapsi2((uint32_t)(x >> 32)); }

int __clzsi2(uint32_t x)
{
    int n = 0;
    for (uint32_t m = 0x80000000u; m && !(x & m); m >>= 1) {
        n++;
    }
    return n;
}

int __ctzsi2(uint32_t x)
{
    int n = 0;
    for (uint32_t m = 1; m && !(x & m); m <<= 1) {
        n++;
    }
    return n;
}

}  // extern "C"
