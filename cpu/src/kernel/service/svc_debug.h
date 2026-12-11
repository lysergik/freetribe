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
 * @file    svc_debug.h
 *
 * @brief   Runtime debug lines, sent as MIDI sysex over TRS.
 *
 * Semihosting works only under a debugger; after the Hacktribe sysex boot
 * there is no console. This ring keeps short lines from the boot path and the
 * MIDI task drains them as `F0 <text> F7`, which a MIDI monitor can read.
 */

#ifndef SVC_DEBUG_H
#define SVC_DEBUG_H

#ifdef __cplusplus
extern "C" {
#endif

/*----- Includes -----------------------------------------------------*/

#include <stdarg.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_DEBUG_LINE 96u
#define EOS_DEBUG_LINES 8u

/*----- Extern function prototypes -----------------------------------*/

/** Clear the ring. Call once before the first log. */
void svc_debug_init(void);

/** Format one line and queue it. A full ring drops the new line. */
void svc_debug_log(const char *fmt, ...);

/**
 * @brief   Send queued lines through `send`.
 *
 * @param[in] send  The transport, usually svc_midi_send_string().
 * @return          Number of lines sent.
 */
uint32_t svc_debug_process(void (*send)(const char *text));

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
