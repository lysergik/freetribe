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
 * @file    dev_dsp_guard.c
 *
 * @brief   Deadline for DSP requests that may never answer.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "dev_dsp_guard.h"

/*----- Extern function implementations ------------------------------*/

void dev_dsp_guard_required(t_dsp_guard *guard, uint32_t now_ms,
                            uint32_t limit_ms) {

    if (guard == NULL) {
        return;
    }

    guard->timeout.started = now_ms;
    guard->timeout.limit = limit_ms;
    guard->timeout.armed = true;
    guard->pending++;
}

void dev_dsp_guard_received(t_dsp_guard *guard) {

    if (guard == NULL) {
        return;
    }

    if (guard->pending > 0) {
        guard->pending--;
    }

    if (guard->pending == 0) {
        guard->timeout.armed = false;
    }
}

bool dev_dsp_guard_overrun(t_dsp_guard *guard, uint32_t now_ms) {

    if ((guard == NULL) || (!guard->timeout.armed)) {
        return false;
    }

    if ((int32_t)(now_ms - guard->timeout.started) <=
        (int32_t)guard->timeout.limit) {
        return false;
    }

    guard->pending = 0;
    guard->timeout.armed = false;

    return true;
}

/*----- End of file --------------------------------------------------*/
