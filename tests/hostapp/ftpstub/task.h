#pragma once
#include "FreeRTOS.h"
static inline TickType_t xTaskGetTickCount(void) { return 0; }
static inline void vTaskDelay(TickType_t) { }
static inline void vTaskDelete(void *) { }
static inline BaseType_t xTaskCreate(void (*)(void *), const char *, int, void *, int, TaskHandle_t *) { return 1; }
