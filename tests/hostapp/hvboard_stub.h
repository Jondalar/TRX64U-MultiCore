// T395: run_hostcfg.sh compiles hostvideo_board.cc for its [Video] store; the registers and RTOS calls of the rest of the file are never run.
#pragma once
#include "u64.h"
#include "videomode.h"
#define VID_IO_BASE      0x1000
#define U64_HDMI_REG     cfgstub_u64_io[0x18]
#define U64_HDMI_ENABLE  cfgstub_u64_io[0x19]
#define U64_HDMI_HPD_CURRENT 1
typedef uint32_t TickType_t;
#define pdMS_TO_TICKS(ms) (ms)
#define portTICK_PERIOD_MS 1
static inline TickType_t xTaskGetTickCount(void) { return 0; }
static inline void vTaskDelay(TickType_t) {}
