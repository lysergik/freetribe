#ifndef TEST_STUB_SEMPHR_H
#define TEST_STUB_SEMPHR_H

#include "FreeRTOS.h"

typedef void *SemaphoreHandle_t;

/* Gated exactly as the kernel gates them: with an option off these do not
 * exist, and the syntax pass has to say so. */
#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
SemaphoreHandle_t xSemaphoreCreateMutex(void);
#endif

#if (configUSE_RECURSIVE_MUTEXES == 1) && \
    (configSUPPORT_DYNAMIC_ALLOCATION == 1)
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void);
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex);
#endif

#endif
