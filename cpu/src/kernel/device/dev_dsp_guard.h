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
 * @file    dev_dsp_guard.h
 *
 * @brief   Deadline for DSP requests that may never answer.
 *
 * The DSP protocol allows a request to go unanswered: the byte was queued,
 * the DSP never replied, and whatever was waiting on the reply waits for
 * ever. On the Host DMA side that shows up as a transfer parked in the
 * in-flight ring until the ring is full and new reads are dropped.
 *
 * The guard counts requests that are still waiting and holds the time the
 * oldest one was issued. When that time is older than the limit, the driver
 * aborts its in-flight work rather than letting it accumulate. Plain C with
 * no kernel dependency, so the overrun path is a host test.
 */

#ifndef DEV_DSP_GUARD_H
#define DEV_DSP_GUARD_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint32_t started;
    uint32_t limit;
    bool armed;
} t_dsp_timeout;

typedef struct {
    t_dsp_timeout timeout;
    uint32_t pending;
} t_dsp_guard;

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Record that a request is waiting for an answer.
 *
 * Every outstanding request re-arms the deadline, so a stream of requests
 * that each arrive late cannot postpone the deadline for a request that is
 * never answered.
 *
 * @param[in]   guard       State. May be NULL, which does nothing.
 * @param[in]   now_ms      Current time in milliseconds.
 * @param[in]   limit_ms    How long an answer may take. The answer may
 *                          arrive exactly at the limit; 0 allows one
 *                          millisecond.
 */
void dev_dsp_guard_required(t_dsp_guard *guard, uint32_t now_ms,
                            uint32_t limit_ms);

/** Record that an answer arrived, cancelling one outstanding request. */
void dev_dsp_guard_received(t_dsp_guard *guard);

/**
 * @brief   True when waiting requests have overrun, and forgets them.
 *
 * Returns true at most once per overrun: the pending count is cleared and
 * the deadline disarmed, so the caller can abort the channel and carry on
 * without calling abort on every pass. A request answered at the limit is
 * not an overrun; the comparison is on a signed difference, so the 32 bit
 * millisecond counter wrapping (every 49 days at 1 kHz) does not fire it.
 */
bool dev_dsp_guard_overrun(t_dsp_guard *guard, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
