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
 * @file    svc_dsp_boot.c
 *
 * @brief   The DSP boot and ready window, without the devices around it.
 */

/*----- Includes -----------------------------------------------------*/

#include "svc_dsp_boot.h"

/*----- Extern function implementations ------------------------------*/

void dsp_boot_init(t_dsp_boot *boot) {

    boot->attempts = 0;
    boot->deadline_ms = 0;
    boot->waiting = false;
}

t_dsp_boot_action dsp_boot_loaded(t_dsp_boot *boot, bool loaded,
                                  uint32_t now_ms, uint32_t timeout_ms) {

    if (!loaded) {
        boot->waiting = false;
        return DSP_BOOT_FAULT_LOAD;
    }

    boot->attempts++;
    boot->deadline_ms = now_ms + timeout_ms;
    boot->waiting = true;

    return DSP_BOOT_WAIT;
}

t_dsp_boot_action dsp_boot_poll(t_dsp_boot *boot, bool ready,
                                uint32_t now_ms, uint8_t max_attempts) {

    if (!boot->waiting) {
        return DSP_BOOT_WAIT;
    }

    /* A reply that is already here is valid even if the poll comes after
     * the deadline: the DSP did announce itself. The signed difference
     * keeps the window correct across the tick counter's wrap. */
    if (ready) {
        boot->waiting = false;
        return DSP_BOOT_READY;
    }

    if ((int32_t)(now_ms - boot->deadline_ms) < 0) {
        return DSP_BOOT_WAIT;
    }

    boot->waiting = false;

    if (boot->attempts < max_attempts) {
        return DSP_BOOT_RETRY;
    }

    return DSP_BOOT_FAULT_READY;
}

/*----- End of file --------------------------------------------------*/
