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
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    knl_bootlog.h
 *
 * @brief   Named boot stages and task creation results, kept in a ring.
 *
 * The kernel logs through the debugger today. This records the same facts
 * in RAM first, so a boot that fails before a console exists still leaves a
 * named trail: which stage ran, which task was created, and which one was
 * refused. A later dump can print it.
 */

#ifndef KNL_BOOTLOG_H
#define KNL_BOOTLOG_H

#include <stdbool.h>
#include <stdint.h>

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
    KNL_BOOT_BOARD,   ///< Board and device setup.
    KNL_BOOT_STARTUP, ///< The startup task and the scheduler.
    KNL_BOOT_TASKS,   ///< Queue, lock and service task creation.
    KNL_BOOT_PANEL,   ///< Panel service.
    KNL_BOOT_DSP      ///< DSP service.
} t_knl_boot_stage;

/** A detail longer than this is cut, so the ring needs no allocation. */
#define KNL_BOOT_LOG_DETAIL_SIZE 16

/** Entries kept. The oldest is dropped when the ring wraps. */
#define KNL_BOOT_LOG_LENGTH 32

typedef struct {
    t_knl_boot_stage stage;
    bool ok;
    char detail[KNL_BOOT_LOG_DETAIL_SIZE];
} t_knl_boot_log_entry;

/*----- Extern function prototypes -----------------------------------*/

/** Clear every entry and the failure count. */
void knl_boot_log_reset(void);

/**
 * @brief   Record one event.
 *
 * A null or empty detail is allowed. A false @p ok also counts a failure.
 */
void knl_boot_log_stage(t_knl_boot_stage stage, bool ok, const char *detail);

/** @return the number of entries kept, at most KNL_BOOT_LOG_LENGTH. */
uint32_t knl_boot_log_count(void);

/** @return the entry, oldest first, or NULL when @p index is out of range. */
const t_knl_boot_log_entry *knl_boot_log_at(uint32_t index);

/**
 * @brief   Format one entry as @c "stage detail: ok" or @c "stage: FAIL".
 *
 * Writes at most @p size - 1 characters and always terminates when
 * @p size is not zero. Returns the full length, as snprintf does, so a
 * short buffer is visible in the result.
 */
uint32_t knl_boot_log_format(uint32_t index, char *buffer, uint32_t size);

/** @return the failures recorded since the last reset, including dropped. */
uint32_t knl_boot_log_failures(void);

#endif /* KNL_BOOTLOG_H */
/*----- End of file --------------------------------------------------*/
