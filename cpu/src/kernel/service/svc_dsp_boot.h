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
 * @file    svc_dsp_boot.h
 *
 * @brief   The DSP boot and ready window, without the devices around it.
 *
 * The service resets the DSP, loads it and waits for SYSTEM_READY. That
 * policy has no hardware in it: it counts attempts, arms a deadline and
 * decides between wait, retry, ready and fault. Keeping it here lets the
 * host suite drive the loader failure, the timeout and the retry exactly.
 */

#ifndef SVC_DSP_BOOT_H
#define SVC_DSP_BOOT_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*----- Typedefs -----------------------------------------------------*/

/** What the service should do after one step. */
typedef enum {
    DSP_BOOT_WAIT,       ///< Still inside the ready window.
    DSP_BOOT_RETRY,      ///< The window closed; reset and load again.
    DSP_BOOT_READY,      ///< The DSP announced itself.
    DSP_BOOT_FAULT_LOAD, ///< The loader refused the image.
    DSP_BOOT_FAULT_READY ///< The last window closed without SYSTEM_READY.
} t_dsp_boot_action;

typedef struct {
    uint8_t attempts;    ///< Loads made since init.
    uint32_t deadline_ms;///< When the current window closes.
    bool waiting;        ///< A load is waiting for SYSTEM_READY.
} t_dsp_boot;

/*----- Extern function prototypes -----------------------------------*/

void dsp_boot_init(t_dsp_boot *boot);

t_dsp_boot_action dsp_boot_loaded(t_dsp_boot *boot, bool loaded,
                                  uint32_t now_ms, uint32_t timeout_ms);

t_dsp_boot_action dsp_boot_poll(t_dsp_boot *boot, bool ready,
                                uint32_t now_ms, uint8_t max_attempts);

#ifdef __cplusplus
}
#endif
#endif /* SVC_DSP_BOOT_H */

/*----- End of file --------------------------------------------------*/
