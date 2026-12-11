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
 * @file    knl_tasks.h
 *
 * @brief   The task plane: priorities, service tasks, and the filesystem
 *          lock they share.
 *
 * The kernel runs FreeRTOS preemptively (configUSE_PREEMPTION 1, a 1 kHz
 * tick and time slicing on), so what is left to get right is who runs at
 * what priority and what has to be serialised between them.
 *
 * Priorities are modelled on the recovered factory firmware, which runs ten
 * tasks between priority 0 and 8: the sequencer and voice owner above the
 * display, the DSP and SD services above the user loop, and the USB worker
 * at the bottom. ElectribeOS needs four of those: the user task, the panel,
 * the display and the DSP. Fewer tasks than the factory image is deliberate
 * - the sequencer and the voice allocation live in one task here, because
 * splitting them is what the shared block's double buffer exists to avoid.
 *
 * Every priority here must stay below configMAX_PRIORITIES. The startup task
 * used to ask for 9 while FreeRTOS was configured for 5, so xTaskCreate
 * failed and the scheduler had nothing to run; the table is one place now.
 */

#ifndef KNL_TASKS_H
#define KNL_TASKS_H

#include <stdbool.h>
#include <stdint.h>

/*----- Typedefs -----------------------------------------------------*/

/**
 * @brief   Task priorities, highest number runs first.
 *
 * The gaps are deliberate: a driver that must beat the user loop has room to
 * be inserted without renumbering everything.
 */
typedef enum {
    KNL_PRIO_MIDI = 2,    ///< TRS MIDI and the sysex debug drain (upstream 2).
    KNL_PRIO_DISPLAY = 2, ///< 60 Hz framebuffer flush, never late for audio.
    KNL_PRIO_USER = 3,    ///< Sequencer, voices, UI: the product loop.
    KNL_PRIO_PANEL = 4,   ///< UART from the panel MCU, 5 byte packets.
    KNL_PRIO_DSP = 5,     ///< Host DMA and the DSP state machine.
    KNL_PRIO_STARTUP = 6, ///< Runs once, creates the rest, deletes itself.
} t_knl_priority;

/*----- Function types ------------------------------------------------*/

/** Runs in the user task, not in the service that posted it. */
typedef void (*t_knl_user_event_handler)(const void *payload);

/*----- Macros -------------------------------------------------------*/

#define KNL_USER_EVENT_QUEUE_LENGTH 32
#define KNL_USER_EVENT_PAYLOAD_SIZE 16
#define KNL_USER_EVENT_MAX_PER_PUMP 8

/* Log the first drop, then every this many, so a queue that stays full does
 * not turn the console into the bottleneck. The count stays exact. */
#define KNL_USER_EVENT_DROP_LOG_INTERVAL 64

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Create the service tasks. Call from a running task, not from
 *          main() before the scheduler.
 *
 * @return  true when every task was created.
 */
bool knl_tasks_start(void);

/**
 * @brief   Serialise filesystem calls between tasks.
 *
 * FatFS is compiled without reentrancy (FF_FS_REENTRANT 0), so two tasks in
 * f_open at once corrupt the volume. The lock is recursive because a save
 * makes several FatFS calls and may call back into the storage layer.
 */
void knl_fs_lock(void);
void knl_fs_unlock(void);

/**
 * @brief   Hand an event to the user task.
 *
 * Services run at higher priorities than the product loop, so they do not
 * call into it: they post a handler and a small payload, and the user task
 * runs it when it next pumps. The queue is created by knl_tasks_start().
 *
 * @return  true when the event was queued.
 */
bool knl_post_user_event(t_knl_user_event_handler handler,
                         const void *payload, uint32_t payload_size);

/**
 * @brief   Run the queued user events, up to KNL_USER_EVENT_MAX_PER_PUMP.
 *
 * @return  the number of events run.
 */
uint32_t knl_user_event_process(void);

/**
 * @brief   Count the events refused because the queue was full.
 *
 * A refusal drops a knob, button or note event. The count is exact and the
 * first refusal, then every KNL_USER_EVENT_DROP_LOG_INTERVAL-th, is logged.
 * An invalid post (no handler, oversized payload) is a caller bug and is not
 * counted here.
 *
 * Call from a task, not an ISR: the read uses taskENTER_CRITICAL. The
 * diagnostics page in R12 is the first intended caller.
 *
 * @return  the number of events dropped since boot.
 */
uint32_t knl_user_event_drops(void);

/** Tell the kernel which task receives the notifications. */
void knl_register_user_task(void);

/*----- End of file --------------------------------------------------*/

#endif /* KNL_TASKS_H */
