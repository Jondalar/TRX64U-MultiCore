// The Microbee's modem: a Hayes modem on the RS232 port whose line is a TCP / telnet connection. The core's serial end (mbee_modem.v: autobaud
// receiver, transmitter, FIFOs) hands the bytes over; this file runs the AT commands, the result codes, online mode with the "+++" escape and
// the connection. Ported from the MEGA65 version's firmware (CORE/m2m-rom/modem.asm, MicroBee for MEGA65, GPL-3.0) for this project (TREX).
// Commands (after AT, upper or lower case, several per line): E0/E1 echo, Q0/Q1 quiet, V0/V1 numeric/text results, X0-X4 (X0: CONNECT without
// speed), Z and &F defaults, H hang up, O back online, I0-I2 info, Sn=v / Sn? registers (S2 escape char, S3 CR, S4 LF, S5 BS, S12 guard time in
// 1/50 s), D dial (T / P ignored): ATDT host[:port] (port 23 when not given) or ATDT LOOP (everything sent comes back). A/ repeats the last line.
// &K4 XON/XOFF: Ctrl-S / Ctrl-Q from the Microbee stop and restart the data to it while online. Accepted and ignored: B C L M N P T W Y, &x, \x, %x.
#ifndef COREAPP_MBEE_MODEM_H
#define COREAPP_MBEE_MODEM_H

#include "ctx.h"

void mbm_enable(CoreCtx *c, bool on);   // the setting: the core's serial end is switched by the caller (KBD b3)
void mbm_poll(CoreCtx *c);              // the service: every few ms

#endif
