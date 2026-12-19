// T239.4.2 Mac test (tests/hostapp/https): what https_board.cc uses of FreeRTOS. The tick runs on a fake clock that vTaskDelay moves on.
#pragma once
#include <stdint.h>
typedef uint32_t TickType_t;
#define configTICK_RATE_HZ 200
void stub_critical(int in);
#define portENTER_CRITICAL() stub_critical(1)
#define portEXIT_CRITICAL() stub_critical(0)
