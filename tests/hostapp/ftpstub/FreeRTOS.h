// Host-test stand-in (T367): what ftpd.cc takes from FreeRTOS; no task runs in the test, the session is run by the test itself.
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int BaseType_t;
typedef unsigned TickType_t;
typedef void *TaskHandle_t;
#define pdPASS 1
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(x) (x)
#define configMINIMAL_STACK_SIZE 1600
#define PRIO_NETSERVICE 1
#define portENTER_CRITICAL()
#define portEXIT_CRITICAL()
#define ENTER_SAFE_SECTION
#define LEAVE_SAFE_SECTION
