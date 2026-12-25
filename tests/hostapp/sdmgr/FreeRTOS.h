// Stubs of the RTOS and the file manager for the native test of the card manager (test_sdmgr.cc): the real sdcard_manager.cc is compiled against these.
#ifndef SDMGR_FREERTOS_H
#define SDMGR_FREERTOS_H
#include <stdint.h>
#define portTICK_PERIOD_MS 5
#define PRIO_BACKGROUND 1
#define configMINIMAL_STACK_SIZE 128
typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
#endif
