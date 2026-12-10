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
 * @file    test_boot.c
 *
 * @brief   Host checks for the DSP boot and ready window.
 *
 * The service used to treat a loader failure and a missing SYSTEM_READY as
 * the same generic panic, and nothing tested the retry. These checks drive
 * the policy through a refused load, a timeout on the first, second and
 * last attempt, a ready inside the window, a ready that is already waiting
 * when the poll runs late, and a tick counter that wraps.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"
#include "svc_dsp_boot.h"

/*----- Extern function implementations ------------------------------*/

void run_boot(void) {

    t_dsp_boot boot;

    dsp_boot_init(&boot);
    CHECK(boot.attempts == 0u);
    CHECK(!boot.waiting);

    /* A refused image is a load fault, not a timeout, and makes no
     * attempt that could be retried. */
    CHECK(dsp_boot_loaded(&boot, false, 1000u, 500u) == DSP_BOOT_FAULT_LOAD);
    CHECK(boot.attempts == 0u);
    CHECK(!boot.waiting);

    /* A load arms one window. */
    dsp_boot_init(&boot);
    CHECK(dsp_boot_loaded(&boot, true, 1000u, 500u) == DSP_BOOT_WAIT);
    CHECK(boot.attempts == 1u);
    CHECK(boot.deadline_ms == 1500u);
    CHECK(boot.waiting);

    CHECK(dsp_boot_poll(&boot, false, 1499u, 3u) == DSP_BOOT_WAIT);
    CHECK(boot.waiting);

    /* At the deadline the window closes. */
    CHECK(dsp_boot_poll(&boot, false, 1500u, 3u) == DSP_BOOT_RETRY);
    CHECK(!boot.waiting);

    /* The second window closes the same way; the third is the last. */
    CHECK(dsp_boot_loaded(&boot, true, 2000u, 500u) == DSP_BOOT_WAIT);
    CHECK(dsp_boot_poll(&boot, false, 2500u, 3u) == DSP_BOOT_RETRY);
    CHECK(dsp_boot_loaded(&boot, true, 3000u, 500u) == DSP_BOOT_WAIT);
    CHECK(dsp_boot_poll(&boot, false, 3500u, 3u) == DSP_BOOT_FAULT_READY);
    CHECK(boot.attempts == 3u);

    /* A ready inside the window ends it. */
    dsp_boot_init(&boot);
    CHECK(dsp_boot_loaded(&boot, true, 4000u, 500u) == DSP_BOOT_WAIT);
    CHECK(dsp_boot_poll(&boot, true, 4100u, 3u) == DSP_BOOT_READY);
    CHECK(!boot.waiting);

    /* A reply that is already waiting is valid even when the poll runs
     * after the deadline: the DSP did announce itself. */
    dsp_boot_init(&boot);
    CHECK(dsp_boot_loaded(&boot, true, 4000u, 500u) == DSP_BOOT_WAIT);
    CHECK(dsp_boot_poll(&boot, true, 4600u, 3u) == DSP_BOOT_READY);

    /* The tick counter can wrap inside a window. */
    dsp_boot_init(&boot);
    CHECK(dsp_boot_loaded(&boot, true, 0xFFFFFF00u, 500u) == DSP_BOOT_WAIT);
    CHECK(boot.deadline_ms == 0x000000F4u);
    CHECK(dsp_boot_poll(&boot, false, 0x000000F0u, 3u) == DSP_BOOT_WAIT);
    CHECK(dsp_boot_poll(&boot, false, 0x000000F4u, 3u) == DSP_BOOT_RETRY);

    /* A poll with no window open does nothing. */
    dsp_boot_init(&boot);
    CHECK(dsp_boot_poll(&boot, false, 0u, 3u) == DSP_BOOT_WAIT);
}

/*----- End of file --------------------------------------------------*/
