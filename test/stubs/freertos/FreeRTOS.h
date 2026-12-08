/*
 * A parse-only stand-in for the FreeRTOS kernel headers.
 *
 * The kernel is a git submodule that is not checked out on every machine, and
 * the real target needs both cross toolchains besides. `make -C test
 * kernel_syntax` parses the kernel sources against these declarations to
 * catch type and signature mistakes. Nothing links against this: it is not a
 * FreeRTOS and it must never be on an include path that builds firmware.
 */

#ifndef TEST_STUB_FREERTOS_H
#define TEST_STUB_FREERTOS_H

#include <stddef.h>
#include <stdint.h>

/* The real configuration, so a symbol the kernel would not declare is not
 * declared here either. */
#include "FreeRTOSConfig.h"

typedef long BaseType_t;
typedef unsigned long UBaseType_t;
typedef uint16_t StackType_t;
typedef uint32_t TickType_t;

#define pdPASS 1
#define pdFAIL 0
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) ((TickType_t)(x))
#define portMAX_DELAY ((TickType_t)0xffffu)

#ifndef configASSERT
#define configASSERT(x) do { if (!(x)) { } } while (0)
#endif

#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)

typedef enum {
    taskSCHEDULER_NOT_STARTED = 0,
    taskSCHEDULER_RUNNING,
    taskSCHEDULER_SUSPENDED
} eSchedState;

eSchedState xTaskGetSchedulerState(void);

#endif
