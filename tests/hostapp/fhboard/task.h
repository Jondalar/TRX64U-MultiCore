// See FreeRTOS.h of this folder.
#ifndef FHBOARD_TASK_H
#define FHBOARD_TASK_H

#include "FreeRTOS.h"

extern TaskHandle_t g_bench_task;                     // the task that runs now (the bench sets it)
extern void (*g_bench_delay_hook)(void);              // vTaskDelay: what the other tasks do meanwhile
static inline TaskHandle_t xTaskGetCurrentTaskHandle(void) { return g_bench_task; }
static inline void vTaskDelay(TickType_t) { if (g_bench_delay_hook) g_bench_delay_hook(); }
static inline BaseType_t xTaskCreate(void (*)(void *), const char *, unsigned, void *, unsigned, TaskHandle_t *) { return pdFAIL; }
static inline void vTaskDelete(TaskHandle_t) { }

#endif
