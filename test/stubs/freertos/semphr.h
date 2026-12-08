#ifndef TEST_STUB_SEMPHR_H
#define TEST_STUB_SEMPHR_H

#include "FreeRTOS.h"

typedef void *SemaphoreHandle_t;

SemaphoreHandle_t xSemaphoreCreateMutex(void);

/* Gated exactly as the kernel gates it: with the option off these do not
 * exist, and the syntax pass has to say so. */
#if (configUSE_RECURSIVE_MUTEXES == 1)
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void);
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex);
#endif

#endif
