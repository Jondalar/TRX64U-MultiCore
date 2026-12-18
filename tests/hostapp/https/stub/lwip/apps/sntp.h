// T239.4.2 Mac test: lwIP's SNTP client as https_board.cc drives it (a fake in stub.cc).
#pragma once
#include <stdint.h>
typedef uint8_t u8_t;
#define SNTP_OPMODE_POLL 0
void sntp_setoperatingmode(u8_t operating_mode);
void sntp_init(void);
void sntp_stop(void);
u8_t sntp_enabled(void);
void sntp_setservername(u8_t idx, const char *server);
