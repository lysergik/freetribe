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
 * @file    test_bootlog.c
 *
 * @brief   Host checks for the boot log ring.
 *
 * The log has to keep the order, name a failure, cut a long detail, drop
 * the oldest entry when it wraps and format a line a serial dump can send.
 * A short output buffer must stay terminated.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdio.h>
#include <string.h>

#include "test_host.h"
#include "knl_bootlog.h"

/*----- Extern function implementations ------------------------------*/

void run_bootlog(void) {

    const t_knl_boot_log_entry *entry;
    char line[64];
    char detail[8];
    uint32_t i;
    uint32_t length;

    knl_boot_log_reset();
    CHECK(knl_boot_log_count() == 0u);
    CHECK(knl_boot_log_at(0) == NULL);
    CHECK(knl_boot_log_failures() == 0u);

    knl_boot_log_stage(KNL_BOOT_BOARD, true, "devices");
    CHECK(knl_boot_log_count() == 1u);
    CHECK(knl_boot_log_failures() == 0u);

    entry = knl_boot_log_at(0);
    CHECK(entry != NULL);
    CHECK(entry->stage == KNL_BOOT_BOARD);
    CHECK(entry->ok);
    CHECK(strcmp(entry->detail, "devices") == 0);

    length = knl_boot_log_format(0, line, sizeof(line));
    CHECK(length == 17u);
    CHECK(strcmp(line, "board devices: ok") == 0);

    knl_boot_log_stage(KNL_BOOT_TASKS, false, "queue");
    CHECK(knl_boot_log_count() == 2u);
    CHECK(knl_boot_log_failures() == 1u);

    CHECK(knl_boot_log_format(1, line, sizeof(line)) == 17u);
    CHECK(strcmp(line, "tasks queue: FAIL") == 0);

    knl_boot_log_stage(KNL_BOOT_PANEL, true,
                       "abcdefghijklmnopqrstuvwxyz");
    entry = knl_boot_log_at(2);
    CHECK(entry != NULL);
    CHECK(strlen(entry->detail) == (KNL_BOOT_LOG_DETAIL_SIZE - 1u));
    CHECK(strcmp(entry->detail, "abcdefghijklmno") == 0);

    knl_boot_log_stage(KNL_BOOT_DSP, true, "");
    CHECK(knl_boot_log_format(3, line, sizeof(line)) == 7u);
    CHECK(strcmp(line, "dsp: ok") == 0);

    memset(line, 'x', sizeof(line));
    CHECK(knl_boot_log_format(0, line, 8u) == 17u);
    CHECK(strlen(line) == 7u);
    CHECK(strcmp(line, "board d") == 0);

    CHECK(knl_boot_log_at(4) == NULL);
    CHECK(knl_boot_log_format(4, line, sizeof(line)) == 0u);
    CHECK(knl_boot_log_format(0, NULL, sizeof(line)) == 0u);

    knl_boot_log_reset();
    CHECK(knl_boot_log_count() == 0u);
    CHECK(knl_boot_log_failures() == 0u);

    for (i = 0; i < (KNL_BOOT_LOG_LENGTH + 8u); i++) {
        (void)snprintf(detail, sizeof(detail), "e%u", (unsigned int)i);
        knl_boot_log_stage(KNL_BOOT_TASKS, true, detail);
    }

    CHECK(knl_boot_log_count() == KNL_BOOT_LOG_LENGTH);
    CHECK(knl_boot_log_failures() == 0u);

    entry = knl_boot_log_at(0);
    CHECK(entry != NULL);
    CHECK(strcmp(entry->detail, "e8") == 0);

    entry = knl_boot_log_at(KNL_BOOT_LOG_LENGTH - 1u);
    CHECK(entry != NULL);
    CHECK(strcmp(entry->detail, "e39") == 0);

    CHECK(knl_boot_log_at(KNL_BOOT_LOG_LENGTH) == NULL);
}

/*----- End of file --------------------------------------------------*/
