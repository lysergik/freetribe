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
 * @file    dev_dsp_boot.c
 *
 * @brief   Boot policy for the DSP: attempts, ready deadline and fault.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "dev_dsp_boot.h"

/*----- Extern function implementations ------------------------------*/

void dev_dsp_boot_init(t_dsp_boot *boot, uint8_t attempts,
                       uint32_t timeout_ms) {

    if (boot == NULL) {
        return;
    }

    boot->started_ms = 0;
    boot->timeout_ms = timeout_ms;
    boot->attempts = 0;
    boot->max_attempts = (attempts == 0) ? 1 : attempts;
    boot->expected_version = DSP_PROTOCOL_VERSION;
    boot->seen_version = 0;
    boot->fault = DSP_FAULT_NONE;
    boot->waiting = false;
    boot->fallback = false;
}

void dev_dsp_boot_fallback(t_dsp_boot *boot, uint32_t timeout_ms) {

    if (boot == NULL) {
        return;
    }

    boot->started_ms = 0;
    boot->timeout_ms = timeout_ms;
    boot->attempts = 0;
    boot->max_attempts = 1;
    boot->seen_version = 0;
    boot->fault = DSP_FAULT_NONE;
    boot->waiting = false;
    boot->fallback = true;
}

bool dev_dsp_boot_is_fallback(const t_dsp_boot *boot) {

    return (boot != NULL) && boot->fallback;
}

t_dsp_boot_result dev_dsp_boot_attempt(t_dsp_boot *boot, bool loaded,
                                       uint32_t now_ms) {

    if (boot == NULL) {
        return DSP_BOOT_FAULT;
    }

    /* A fault is final until the caller re-initialises the policy, so a
     * late retry cannot hide a boot that never worked. */
    if (boot->fault != DSP_FAULT_NONE) {
        return DSP_BOOT_FAULT;
    }

    if (boot->attempts < UINT8_MAX) {
        boot->attempts++;
    }

    if (!loaded) {
        boot->waiting = false;
        boot->fault = DSP_FAULT_LOADER;
        return DSP_BOOT_FAULT;
    }

    boot->started_ms = now_ms;
    boot->waiting = true;

    return DSP_BOOT_WAIT;
}

t_dsp_boot_result dev_dsp_boot_poll(t_dsp_boot *boot, uint32_t now_ms) {

    if (boot == NULL) {
        return DSP_BOOT_FAULT;
    }

    if (boot->fault != DSP_FAULT_NONE) {
        return DSP_BOOT_FAULT;
    }

    if (!boot->waiting) {
        return DSP_BOOT_WAIT;
    }

    /* Signed difference, so the 32 bit millisecond counter wrapping after
     * 49 days at 1 kHz does not fire the deadline. */
    if ((int32_t)(now_ms - boot->started_ms) <= (int32_t)boot->timeout_ms) {
        return DSP_BOOT_WAIT;
    }

    boot->waiting = false;

    if (boot->attempts < boot->max_attempts) {
        return DSP_BOOT_RETRY;
    }

    boot->fault = DSP_FAULT_READY;

    return DSP_BOOT_FAULT;
}

t_dsp_boot_result dev_dsp_boot_version(t_dsp_boot *boot, uint16_t version) {

    if (boot == NULL) {
        return DSP_BOOT_FAULT;
    }

    if (boot->fault != DSP_FAULT_NONE) {
        return DSP_BOOT_FAULT;
    }

    boot->seen_version = version;

    if (version != boot->expected_version) {
        boot->waiting = false;
        boot->fault = DSP_FAULT_VERSION;
        return DSP_BOOT_FAULT;
    }

    boot->waiting = false;

    return DSP_BOOT_READY;
}

const char *dev_dsp_fault_name(t_dsp_fault fault) {

    switch (fault) {

    case DSP_FAULT_NONE:
        return "none";

    case DSP_FAULT_LOADER:
        return "loader failed";

    case DSP_FAULT_READY:
        return "no ready";

    case DSP_FAULT_VERSION:
        return "version mismatch";

    default:
        return "unknown";
    }
}

/*----- End of file --------------------------------------------------*/
