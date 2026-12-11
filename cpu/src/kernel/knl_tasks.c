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
 * @file    knl_tasks.c
 *
 * @brief   Service task creation and the filesystem lock.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>
#include <task.h>

#include <string.h>

#include "svc_display.h"
#include "svc_dsp.h"
#include "svc_midi.h"
#include "svc_panel.h"

#include "knl_bootlog.h"
#include "knl_tasks.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    TaskFunction_t entry;
    const char *name;
    uint16_t stack_words;
    UBaseType_t priority;
} t_knl_task;

/*----- Static variable definitions ----------------------------------*/

static SemaphoreHandle_t g_fs_mutex;

typedef struct {
    t_knl_user_event_handler handler;
    uint8_t payload[KNL_USER_EVENT_PAYLOAD_SIZE];
} t_knl_user_event;

static QueueHandle_t g_user_events;
static TaskHandle_t g_user_task;
static uint32_t g_user_event_drops;

/*----- Static constant definitions ----------------------------------*/

/**
 * @brief   The services that run on their own.
 *
 * The stacks are the sizes the service loops were written against: the panel
 * parser has the deepest call chain and four kilobytes of words; the display
 * only formats one page and flushes it. Priorities come from the recovered
 * factory layout (UI 4, SD 5, DSP 8, sequencer 2) with the DSP here below
 * the panel because its work is a state machine and a DMA queue, not an
 * audio deadline: the Blackfin owns the clock.
 */
static const t_knl_task g_tasks[] = {
    {svc_display_task, "display", 1024, KNL_PRIO_DISPLAY},
    {svc_panel_task, "panel", 4096, KNL_PRIO_PANEL},
    {svc_dsp_task, "dsp", 2048, KNL_PRIO_DSP},
    {svc_midi_task, "midi", 1024, KNL_PRIO_MIDI},
};

#define KNL_TASK_COUNT (sizeof(g_tasks) / sizeof(g_tasks[0]))

/*----- Static function prototypes -----------------------------------*/

static void _user_event_drop(void);

/*----- Extern function implementations ------------------------------*/

bool knl_tasks_start(void) {

    size_t i;

    DLOG("kernel tasks starting");

    g_user_events = xQueueCreate(KNL_USER_EVENT_QUEUE_LENGTH,
                                 sizeof(t_knl_user_event));

    if (g_user_events == NULL) {
        DLOG("kernel start failed: user event queue");
#ifndef FREETRIBE_EMULATOR
        knl_boot_log_stage(KNL_BOOT_TASKS, false, "queue");
#endif
        return false;
    }

    if (g_fs_mutex == NULL) {
        g_fs_mutex = xSemaphoreCreateRecursiveMutex();

        if (g_fs_mutex == NULL) {
            DLOG("kernel start failed: filesystem lock");
#ifndef FREETRIBE_EMULATOR
            knl_boot_log_stage(KNL_BOOT_TASKS, false, "mutex");
#endif
            return false;
        }
    }

    for (i = 0; i < KNL_TASK_COUNT; i++) {

        BaseType_t result = xTaskCreate(g_tasks[i].entry, g_tasks[i].name,
                                        g_tasks[i].stack_words, NULL,
                                        g_tasks[i].priority, NULL);

        /* The name is in the log because the FreeRTOS assert names the
         * line, not the task that could not be created. */
#ifndef FREETRIBE_EMULATOR
        knl_boot_log_stage(KNL_BOOT_TASKS, result == pdPASS,
                           g_tasks[i].name);
#endif
        if (result != pdPASS) {
            DLOG("kernel start failed: task %s", g_tasks[i].name);
            return false;
        }

        DLOG("task %s started", g_tasks[i].name);
    }

    return true;
}

void knl_register_user_task(void) {

    g_user_task = xTaskGetCurrentTaskHandle();
}

bool knl_post_user_event(t_knl_user_event_handler handler,
                         const void *payload, uint32_t payload_size) {

    t_knl_user_event event;

    if ((g_user_events == NULL) || (handler == NULL) ||
        (payload_size > KNL_USER_EVENT_PAYLOAD_SIZE)) {
        return false;
    }

    memset(&event, 0, sizeof(event));
    event.handler = handler;

    if ((payload != NULL) && (payload_size > 0)) {
        memcpy(event.payload, payload, payload_size);
    }

    if (xQueueSend(g_user_events, &event, 0) != pdPASS) {
        _user_event_drop();
        return false;
    }

    if (g_user_task != NULL) {
        xTaskNotifyGive(g_user_task);
    }

    return true;
}

uint32_t knl_user_event_drops(void) {

    uint32_t drops;

    taskENTER_CRITICAL();
    drops = g_user_event_drops;
    taskEXIT_CRITICAL();

    return drops;
}

uint32_t knl_user_event_process(void) {

    t_knl_user_event event;
    uint32_t done = 0;

    if (g_user_events == NULL) {
        return 0;
    }

    while ((done < KNL_USER_EVENT_MAX_PER_PUMP) &&
           (xQueueReceive(g_user_events, &event, 0) == pdPASS)) {

        if (event.handler != NULL) {
            event.handler(event.payload);
        }

        done++;
    }

    return done;
}

void knl_fs_lock(void) {

    if ((g_fs_mutex != NULL) &&
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)) {
        (void)xSemaphoreTakeRecursive(g_fs_mutex, portMAX_DELAY);
    }
}

void knl_fs_unlock(void) {

    if ((g_fs_mutex != NULL) &&
        (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)) {
        (void)xSemaphoreGiveRecursive(g_fs_mutex);
    }
}

/*----- Static function implementations ------------------------------*/

/**
 * @brief   Count a refused post, and log the first and every interval-th.
 *
 * A full queue usually stays full for a while, so logging every drop would
 * turn a slow user task into a console flood. The count is always exact;
 * the log is a rate limited sample that says the problem exists.
 */
static void _user_event_drop(void) {

    uint32_t drops;

    taskENTER_CRITICAL();
    drops = ++g_user_event_drops;
    taskEXIT_CRITICAL();

    if ((drops == 1u) ||
        ((drops % KNL_USER_EVENT_DROP_LOG_INTERVAL) == 0u)) {
        DLOG("user event queue full: %u event(s) dropped", (unsigned)drops);
    }
}

/*----- End of file --------------------------------------------------*/
