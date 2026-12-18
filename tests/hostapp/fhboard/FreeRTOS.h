// T327 review 2 (test gap T2): the part of FreeRTOS that host/app/lib/guard_board.cc uses, so tests/hostapp/test_flashhealth.cc compiles guard_board.cc's real flash-drive lock (fdrive_*).
// The bench has one thread; a "task" is a number it sets (g_bench_task) before it calls the lock, and vTaskDelay calls a hook the bench sets (the other task finishing).
#ifndef FHBOARD_FREERTOS_H
#define FHBOARD_FREERTOS_H

#include <stdint.h>

typedef void *TaskHandle_t;
typedef uint32_t TickType_t;
typedef int BaseType_t;
#define pdPASS 1
#define pdFAIL 0
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define tskIDLE_PRIORITY 0
#define configMINIMAL_STACK_SIZE 128
#define taskENTER_CRITICAL() do { } while (0)
#define taskEXIT_CRITICAL() do { } while (0)

#endif
