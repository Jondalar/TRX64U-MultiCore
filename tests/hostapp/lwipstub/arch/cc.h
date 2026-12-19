// The host's lwIP (host-app/software/lwip, with the board's lwipopts.h) compiled on the Mac for test_dhcprestart.cc: the board's arch/cc.h types
// u32_t as unsigned long, 64 bits here, so this one leaves the integer types to lwip/arch.h (stdint). The test puts this directory first.
#ifndef LWIPSTUB_CC_H
#define LWIPSTUB_CC_H
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_STRUCT __attribute__((__packed__))
#define PACK_STRUCT_END
#define PACK_STRUCT_FIELD(x) x
typedef unsigned sys_prot_t;
#define LWIP_PLATFORM_DIAG(x) do { printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { printf("lwIP assert: %s\n", x); abort(); } while (0)
#define LWIP_RAND() ((u32_t)rand())
#endif
