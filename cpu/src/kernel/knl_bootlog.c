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
 * @file    knl_bootlog.c
 *
 * @brief   The boot log ring.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "knl_bootlog.h"

/*----- Static variable definitions ----------------------------------*/

static t_knl_boot_log_entry g_entries[KNL_BOOT_LOG_LENGTH];
static uint32_t g_count;
static uint32_t g_next;
static uint32_t g_failures;

static const char *const STAGE_NAMES[] = {
    "board",
    "startup",
    "tasks",
    "panel",
    "dsp",
};

/*----- Static function prototypes -----------------------------------*/

static uint32_t _append(char *buffer, uint32_t size, uint32_t used,
                        const char *text);

/*----- Extern function implementations ------------------------------*/

void knl_boot_log_reset(void) {

    g_count = 0;
    g_next = 0;
    g_failures = 0;
}

void knl_boot_log_stage(t_knl_boot_stage stage, bool ok,
                        const char *detail) {

    t_knl_boot_log_entry *entry = &g_entries[g_next];
    uint32_t i = 0;

    entry->stage = stage;
    entry->ok = ok;

    if (detail != NULL) {
        while ((detail[i] != '\0') &&
               (i < (KNL_BOOT_LOG_DETAIL_SIZE - 1u))) {
            entry->detail[i] = detail[i];
            i++;
        }
    }

    entry->detail[i] = '\0';

    g_next = (g_next + 1u) % KNL_BOOT_LOG_LENGTH;

    if (g_count < KNL_BOOT_LOG_LENGTH) {
        g_count++;
    }

    if (!ok) {
        g_failures++;
    }
}

uint32_t knl_boot_log_count(void) {

    return g_count;
}

const t_knl_boot_log_entry *knl_boot_log_at(uint32_t index) {

    uint32_t oldest;

    if (index >= g_count) {
        return NULL;
    }

    oldest = (g_next + KNL_BOOT_LOG_LENGTH - g_count) % KNL_BOOT_LOG_LENGTH;

    return &g_entries[(oldest + index) % KNL_BOOT_LOG_LENGTH];
}

uint32_t knl_boot_log_format(uint32_t index, char *buffer, uint32_t size) {

    const t_knl_boot_log_entry *entry = knl_boot_log_at(index);
    uint32_t used = 0;

    if ((entry == NULL) || (buffer == NULL) || (size == 0u)) {
        return 0;
    }

    used = _append(buffer, size, used, STAGE_NAMES[entry->stage]);

    if (entry->detail[0] != '\0') {
        used = _append(buffer, size, used, " ");
        used = _append(buffer, size, used, entry->detail);
    }

    used = _append(buffer, size, used, entry->ok ? ": ok" : ": FAIL");

    if (used < size) {
        buffer[used] = '\0';
    } else {
        buffer[size - 1u] = '\0';
    }

    return used;
}

uint32_t knl_boot_log_failures(void) {

    return g_failures;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _append(char *buffer, uint32_t size, uint32_t used,
                        const char *text) {

    while (*text != '\0') {
        if ((used + 1u) < size) {
            buffer[used] = *text;
        }

        used++;
        text++;
    }

    return used;
}

/*----- End of file --------------------------------------------------*/
