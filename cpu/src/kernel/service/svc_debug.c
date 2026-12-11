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

   You should have received a copy of the GNU Affero General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    svc_debug.c
 *
 * @brief   Runtime debug ring drained by the MIDI task.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include <FreeRTOS.h>
#include <task.h>

#include <string.h>
#include <tinyprintf.h>

#include "svc_debug.h"

/*----- Static variable definitions ----------------------------------*/

static char g_lines[EOS_DEBUG_LINES][EOS_DEBUG_LINE];
static volatile uint8_t g_head;
static volatile uint8_t g_tail;

/*----- Extern function implementations ------------------------------*/

void svc_debug_init(void)
{
        taskENTER_CRITICAL();
        g_head = 0u;
        g_tail = 0u;
        taskEXIT_CRITICAL();
}

void svc_debug_log(const char *fmt, ...)
{
        char line[EOS_DEBUG_LINE];
        va_list ap;
        uint8_t next;

        if (fmt == NULL) {
                return;
        }

        va_start(ap, fmt);
        (void)tfp_vsnprintf(line, sizeof(line), fmt, ap);
        va_end(ap);

        taskENTER_CRITICAL();

        next = (uint8_t)((g_head + 1u) % EOS_DEBUG_LINES);

        if (next != g_tail) {
                strncpy(g_lines[g_head], line, EOS_DEBUG_LINE - 1u);
                g_lines[g_head][EOS_DEBUG_LINE - 1u] = '\0';
                g_head = next;
        }

        taskEXIT_CRITICAL();
}

uint32_t svc_debug_process(void (*send)(const char *text))
{
        char line[EOS_DEBUG_LINE];
        uint32_t count = 0u;

        if (send == NULL) {
                return 0u;
        }

        for (;;) {

                taskENTER_CRITICAL();

                if (g_head == g_tail) {
                        taskEXIT_CRITICAL();
                        break;
                }

                strncpy(line, g_lines[g_tail], EOS_DEBUG_LINE - 1u);
                line[EOS_DEBUG_LINE - 1u] = '\0';
                g_tail = (uint8_t)((g_tail + 1u) % EOS_DEBUG_LINES);

                taskEXIT_CRITICAL();

                send(line);
                count++;
        }

        return count;
}

/*----- End of file --------------------------------------------------*/
