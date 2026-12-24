#ifndef SDMGR_TASK_H
#define SDMGR_TASK_H
#include "FreeRTOS.h"
extern uint32_t sdmgr_tick;                                   // the test's clock, 5 ms a tick
static inline uint32_t xTaskGetTickCount(void) { return sdmgr_tick; }
static inline void vTaskDelay(uint32_t t) { sdmgr_tick += t; }
static inline void xTaskCreate(TaskFunction_t, const char *, int, void *, int, TaskHandle_t *) {}
static inline void vTaskDelete(TaskHandle_t) {}
#endif
