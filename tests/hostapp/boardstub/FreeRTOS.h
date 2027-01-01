// test_boardenv.cc: the RTOS and the ITU registers that regclient_board.cc reads
#pragma once
#include <stdint.h>
#define portTICK_PERIOD_MS 5
unsigned int xTaskGetTickCount(void);
