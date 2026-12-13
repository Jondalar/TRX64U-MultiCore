// T305: the board's power cycle and power off, two operations of the base that every core has: the rows Power cycle and Power off of F8 System and their
// two hotkeys call them (menutree.cc FixedDef, hotkeys.cc). Each writes the mounted media back first (media_writeback, WB_WHY_POWER: a medium that cannot be
// written back keeps the board on, the reason is the answer) and then sends the ESP32 control module its command, without waiting for an answer (the power
// goes): reboot 0x13 for the power cycle, power off 0x0F. The commands are the ones of the board service (svc_board.h esp32_rpc, hw.cc hw_esp32_rpc).
// Pure: the request goes through the function the board attaches (run.cc); a build that attached none answers OPE_UNSUPPORTED.
#ifndef COREAPP_POWER_H
#define COREAPP_POWER_H

#include <stdint.h>
#include "ops.h"

#define POWER_OP_CYCLE "board.power_cycle"
#define POWER_OP_OFF "board.power_off"
#define POWER_ESP_REBOOT 0x13            // rpc_calls.h CMD_MACHINE_REBOOT
#define POWER_ESP_OFF 0x0F               // rpc_calls.h CMD_MACHINE_OFF

// hw_esp32_rpc's shape: 0 sent (timeout_ms 0: no answer is waited for), below 0 not sent
typedef int (*PowerRpc)(uint8_t cmd, const uint8_t *args, int nargs, uint8_t *reply, int maxreply, int timeout_ms);
void power_attach(PowerRpc rpc);
void power_register(OpRegistry &r);

#endif
