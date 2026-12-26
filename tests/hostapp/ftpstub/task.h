#pragma once
#include "FreeRTOS.h"
static inline TickType_t xTaskGetTickCount(void) { return 0; }
void vTaskDelay(TickType_t ms);            // test_ftpresume.cc: time runs 50 times faster there
static inline void vTaskDelete(void *) { }
static inline BaseType_t xTaskCreate(void (*)(void *), const char *, int, void *, int, TaskHandle_t *) { return 1; }
