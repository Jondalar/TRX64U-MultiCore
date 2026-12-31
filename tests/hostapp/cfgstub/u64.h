// bench stand-in (T163): the restore button reads 0
#pragma once
#include <stdint.h>
#define U64_RESTORE_REG 0
// T385: the U64 I/O page as far as hostsetup_board.cc writes it (the LED bytes at +0x10); the test that links it defines the array
extern volatile uint8_t cfgstub_u64_io[0x20];
#define U64_IO_BASE (cfgstub_u64_io)
