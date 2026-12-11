/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

                    A clean-room Electribe 2 firmware.

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

        ElectribeOS is distributed in the hope that it will be useful,
       but WITHOUT ANY WARRANTY; without even the implied warranty of
        MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program.  If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    test_uevent.c
 *
 * @brief   Host checks for the kernel's user event queue.
 *
 * The queue is the only path from the panel, DSP and MIDI services into the
 * product loop. A full queue used to lose an event with no trace; these
 * checks pin the refusal, the count and the rate limited log.
 *
 * FreeRTOS is replaced with a small queue and task stand-in. Nothing links
 * against the real kernel, and no target is involved: this proves the queue
 * bookkeeping, not the scheduler.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "knl_tasks.h"

/*----- Macros -------------------------------------------------------*/

#define FAKE_QUEUE_ITEMS 64
#define FAKE_ITEM_SIZE 64

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t item[FAKE_QUEUE_ITEMS][FAKE_ITEM_SIZE];
    UBaseType_t length;
    UBaseType_t item_size;
    UBaseType_t count;
    UBaseType_t head;
} t_fake_queue;

/*----- Static variable definitions ----------------------------------*/

static t_fake_queue g_queue;
static int g_tasks_created;
static int g_notifications;
static int g_logs;
static char g_first_log[128];
static char g_last_log[128];
static int g_checks;
static int g_failures;
static int g_handled;
static uint8_t g_last_payload[KNL_USER_EVENT_PAYLOAD_SIZE];

/*----- Static function prototypes -----------------------------------*/

static void check(int condition, const char *what, int line);
static void count_event(const void *payload);

/*----- Extern function implementations ------------------------------*/

/* The service tasks are only addresses in the kernel's task table. */
void svc_display_task(void *param) { (void)param; }
void svc_panel_task(void *param) { (void)param; }
void svc_dsp_task(void *param) { (void)param; }

/* DLOG is live because the test is built with -DDEBUG, as the kernel is. */
void (print_semihosting)(const char *format, ...) {

    char line[128];
    va_list ap;

    va_start(ap, format);
    vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);

    if (g_logs == 0) {
        snprintf(g_first_log, sizeof(g_first_log), "%s", line);
    }

    snprintf(g_last_log, sizeof(g_last_log), "%s", line);
    g_logs++;
}

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size) {

    if (length > FAKE_QUEUE_ITEMS) {
        return NULL;
    }

    g_queue.length = length;
    g_queue.item_size = item_size;
    g_queue.count = 0;
    g_queue.head = 0;

    return &g_queue;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait) {

    t_fake_queue *q = (t_fake_queue *)queue;
    UBaseType_t tail;

    (void)wait;

    if ((q == NULL) || (q->count >= q->length) ||
        (q->item_size > FAKE_ITEM_SIZE)) {
        return pdFAIL;
    }

    tail = (q->head + q->count) % FAKE_QUEUE_ITEMS;
    memcpy(q->item[tail], item, q->item_size);
    q->count++;

    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait) {

    t_fake_queue *q = (t_fake_queue *)queue;

    (void)wait;

    if ((q == NULL) || (q->count == 0)) {
        return pdFAIL;
    }

    memcpy(item, q->item[q->head], q->item_size);
    q->head = (q->head + 1) % FAKE_QUEUE_ITEMS;
    q->count--;

    return pdPASS;
}

BaseType_t xTaskCreate(TaskFunction_t entry, const char *name,
                       uint16_t stack_words, void *arg, UBaseType_t priority,
                       TaskHandle_t *handle) {

    (void)entry;
    (void)name;
    (void)stack_words;
    (void)arg;
    (void)priority;
    (void)handle;

    g_tasks_created++;

    return pdPASS;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void) {

    static int dummy;

    return &dummy;
}

void xTaskNotifyGive(TaskHandle_t task) {

    (void)task;
    g_notifications++;
}

SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void) {

    static int dummy;

    return &dummy;
}

BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t wait) {

    (void)mutex;
    (void)wait;

    return pdPASS;
}

BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex) {

    (void)mutex;

    return pdPASS;
}

eSchedState xTaskGetSchedulerState(void) { return taskSCHEDULER_RUNNING; }

/* The kernel task table names the MIDI task; this host test does not run it. */
void svc_midi_task(void *param) { (void)param; }

int main(void) {

    uint8_t payload[KNL_USER_EVENT_PAYLOAD_SIZE];
    uint32_t i;

    check(knl_user_event_drops() == 0, "no drops at boot", __LINE__);

    /* Before the queue exists there is nowhere to put an event, but that is
     * a start up order problem, not a full queue, and the counter says so. */
    check(!knl_post_user_event(count_event, NULL, 0),
          "a post before start is refused", __LINE__);
    check(knl_user_event_drops() == 0, "start up is not a queue drop", __LINE__);

    check(knl_tasks_start(), "the tasks start", __LINE__);
    check(g_tasks_created == 4, "four service tasks", __LINE__);
    check(g_queue.length == KNL_USER_EVENT_QUEUE_LENGTH,
          "the queue is the declared depth", __LINE__);

    /* Start up writes the boot log: one line before the tasks, then one per
     * task. The drop checks below count logs, so they start from here. */
    check(g_logs == 5, "the boot log opens and names four tasks", __LINE__);
    check(strstr(g_first_log, "kernel tasks starting") != NULL,
          "the boot log opens with the kernel", __LINE__);
    check(strstr(g_last_log, "task midi started") != NULL,
          "the last task is named in the log", __LINE__);
    g_logs = 0;
    g_first_log[0] = '\0';

    knl_register_user_task();

    for (i = 0; i < KNL_USER_EVENT_QUEUE_LENGTH; i++) {
        memset(payload, 0, sizeof(payload));
        payload[0] = (uint8_t)i;
        check(knl_post_user_event(count_event, payload, sizeof(payload)),
              "the queue takes an event", __LINE__);
    }

    check(g_notifications == (int)KNL_USER_EVENT_QUEUE_LENGTH,
          "every queued event wakes the user task", __LINE__);
    check(knl_user_event_drops() == 0, "a full queue has dropped nothing",
          __LINE__);

    memset(payload, 0xff, sizeof(payload));
    check(!knl_post_user_event(count_event, payload, sizeof(payload)),
          "a full queue refuses an event", __LINE__);
    check(knl_user_event_drops() == 1, "the refusal is counted", __LINE__);
    check(g_logs == 1, "the first refusal is logged", __LINE__);
    check(strstr(g_first_log, "1 event(s) dropped") != NULL,
          "the first log names the count", __LINE__);

    /* The log is a sample, the count is not: 63 more refusals make 64. */
    for (i = 0; i < 63; i++) {
        (void)knl_post_user_event(count_event, payload, sizeof(payload));
    }

    check(knl_user_event_drops() == 64, "every refusal is counted", __LINE__);
    check(g_logs == 2, "the 64th refusal is logged", __LINE__);
    check(strstr(g_last_log, "64 event(s) dropped") != NULL,
          "the sampled log names the running count", __LINE__);

    /* The queue still holds exactly the events that fitted. */
    for (i = 0; i < (KNL_USER_EVENT_QUEUE_LENGTH /
                     KNL_USER_EVENT_MAX_PER_PUMP); i++) {
        check(knl_user_event_process() == KNL_USER_EVENT_MAX_PER_PUMP,
              "a pump runs its limit", __LINE__);
    }

    check(g_handled == (int)KNL_USER_EVENT_QUEUE_LENGTH,
          "every queued event runs", __LINE__);
    check(g_last_payload[0] == (KNL_USER_EVENT_QUEUE_LENGTH - 1),
          "the last queued event survives", __LINE__);
    check(knl_user_event_process() == 0, "the queue is empty", __LINE__);

    /* Room again: the next post works and changes no counter. */
    memset(payload, 0xaa, sizeof(payload));
    check(knl_post_user_event(count_event, payload, sizeof(payload)),
          "the queue takes events again", __LINE__);
    check(knl_user_event_drops() == 64, "a successful post changes no count",
          __LINE__);
    check(knl_user_event_process() == 1, "the new event runs", __LINE__);
    check(g_last_payload[0] == 0xaa, "the new payload arrives", __LINE__);

    /* Bad arguments are caller bugs, not queue pressure. */
    check(!knl_post_user_event(count_event, payload,
                               KNL_USER_EVENT_PAYLOAD_SIZE + 1),
          "an oversized payload is refused", __LINE__);
    check(!knl_post_user_event(NULL, NULL, 0),
          "a null handler is refused", __LINE__);
    check(knl_user_event_drops() == 64,
          "argument errors are not queue drops", __LINE__);

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- Static function implementations ------------------------------*/

static void check(int condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        g_failures++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

static void count_event(const void *payload) {

    g_handled++;
    memcpy(g_last_payload, payload, sizeof(g_last_payload));
}

/*----- End of file --------------------------------------------------*/
