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
 * @file    dev_dsp_boot.h
 *
 * @brief   Boot policy for the DSP: attempts, ready deadline and fault.
 *
 * The DSP boots from an image the CPU sends, then announces itself with a
 * SYSTEM_READY message. Two things can go wrong and neither is rare enough
 * to ignore: the loader can refuse the image, and the DSP can stay silent
 * after a load. This module holds only the decision, with no kernel calls,
 * so the loader failure, the retry and the timeout are host tests.
 */

#ifndef DEV_DSP_BOOT_H
#define DEV_DSP_BOOT_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*----- Typedefs -----------------------------------------------------*/

/** What the caller should do after a policy call. */
typedef enum {
    DSP_BOOT_WAIT = 0, /* no decision yet: keep polling the link */
    DSP_BOOT_RETRY,    /* the deadline passed and an attempt remains */
    DSP_BOOT_READY,    /* the DSP announced itself */
    DSP_BOOT_FAULT     /* no more attempts: the fault says why */
} t_dsp_boot_result;

/** Why the DSP is not running. Sticky until the policy is re-initialised. */
typedef enum {
    DSP_FAULT_NONE = 0,
    DSP_FAULT_LOADER, /* the loader did not accept the image */
    DSP_FAULT_READY   /* no ready message after the last attempt */
} t_dsp_fault;

typedef struct {
    uint32_t started_ms;
    uint32_t timeout_ms;
    uint8_t attempts;
    uint8_t max_attempts;
    t_dsp_fault fault;
    bool waiting;
} t_dsp_boot;

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Start a boot sequence, or start it again after a reset.
 *
 * @param[in]   boot        State. May be NULL, which does nothing.
 * @param[in]   attempts    How many loads are allowed. 0 means one.
 * @param[in]   timeout_ms  How long the DSP has to announce itself after
 *                          each load. A message at the limit is in time.
 */
void dev_dsp_boot_init(t_dsp_boot *boot, uint8_t attempts,
                       uint32_t timeout_ms);

/**
 * @brief   Record that the loader ran, and whether it accepted the image.
 *
 * A refused image is a fault at once: reloading the same bytes will not
 * help, and the panel should say so. An accepted image starts the ready
 * deadline and returns DSP_BOOT_WAIT.
 */
t_dsp_boot_result dev_dsp_boot_attempt(t_dsp_boot *boot, bool loaded,
                                       uint32_t now_ms);

/**
 * @brief   Check the ready deadline.
 *
 * Returns DSP_BOOT_RETRY when an attempt remains, and DSP_BOOT_FAULT with
 * the fault set when they are used up. A retry is reported once: the
 * deadline is disarmed until the next attempt arms it again.
 */
t_dsp_boot_result dev_dsp_boot_poll(t_dsp_boot *boot, uint32_t now_ms);

/** Record that the DSP sent its ready message. A fault is not cleared. */
t_dsp_boot_result dev_dsp_boot_ready(t_dsp_boot *boot);

/** A short name for the fault, for the boot log and the fatal screen. */
const char *dev_dsp_fault_name(t_dsp_fault fault);

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
