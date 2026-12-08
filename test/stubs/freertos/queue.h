#ifndef TEST_STUB_QUEUE_H
#define TEST_STUB_QUEUE_H

#include "FreeRTOS.h"

typedef void *QueueHandle_t;

/* Gated as the kernel gates it. */
#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size);
#endif

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait);

#endif
