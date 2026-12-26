// Host-test stand-in for the sockets of lwIP (T367): the types and calls ftpd.cc uses; the calls are the fakes of test_ftpresume.cc.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/time.h>
typedef uint32_t socklen_t;
struct sockaddr { uint8_t sa_len; uint8_t sa_family; char sa_data[14]; };
struct in_addr { uint32_t s_addr; };
struct sockaddr_in { uint8_t sin_len; uint8_t sin_family; uint16_t sin_port; struct in_addr sin_addr; char sin_zero[8]; };
typedef struct { uint32_t addr; } ip_addr_t;
#define IP4_ADDR(p, a, b, c, d) ((p)->addr = (uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define AF_INET 2
#define SOCK_STREAM 1
#define INADDR_ANY 0
#define SOL_SOCKET 1
#define SO_RCVTIMEO 2
#define SO_SNDTIMEO 3
#define SO_REUSEADDR 4
#define SO_KEEPALIVE 5
#define MSG_PEEK 1
#define htons(x) ((uint16_t)(x))
extern "C" {
int socket(int, int, int);
int bind(int, const struct sockaddr *, socklen_t);
int listen(int, int);
int accept(int, struct sockaddr *, socklen_t *);
int connect(int, const struct sockaddr *, socklen_t);
ssize_t send(int, const void *, size_t, int);
ssize_t recv(int, void *, size_t, int);
int setsockopt(int, int, int, const void *, socklen_t);
int getsockname(int, struct sockaddr *, socklen_t *);
int shutdown(int, int);
int closesocket(int);
}
