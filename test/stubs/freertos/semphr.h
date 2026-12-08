#ifndef TEST_STUB_SEMPHR_H
#define TEST_STUB_SEMPHR_H

#include "FreeRTOS.h"

typedef void *SemaphoreHandle_t;

typedef struct {
    int unused;
} StaticSemaphore_t;

SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(StaticSemaphore_t *buf);
SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t ticks);
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex);

#endif
