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

#ifdef FREETRIBE_EMULATOR
#include "svc_sysex.h"
#endif

/*----- Macros -------------------------------------------------------*/

#define EOS_DEBUG_LINE 96u
#define EOS_DEBUG_LINES 32u

#ifdef FREETRIBE_EMULATOR
/* Host debug commands: F0 7D 01 <type> ... F7. These are compiled only for
 * the emulator; the target keeps the read-only log ring. */
#define EOS_SYSEX_MANUFACTURER 0x7d
#define EOS_SYSEX_DEVICE       0x01
#define EOS_SYSEX_LOG          0x01
#define EOS_SYSEX_COMMAND      0x02
#define EOS_SYSEX_READ         0x03
#define EOS_SYSEX_WRITE_ACK    0x04
#define EOS_SYSEX_PONG         0x05

#define EOS_DEBUG_CMD_SET_LEVEL 0x01
#define EOS_DEBUG_CMD_READ      0x02
#define EOS_DEBUG_CMD_WRITE     0x03
#define EOS_DEBUG_CMD_PING      0x04
#endif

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

#ifdef FREETRIBE_EMULATOR
/** Log a line from an emulator device shim. */
void eos_debug_log(const char *format, ...);

/** Handle a host debug SysEx command in the emulator build. */
e_sysex_parse_result svc_debug_sysex(uint8_t *msg, uint32_t length);
#endif

#ifdef __cplusplus
}
#endif
#endif

/*----- End of file --------------------------------------------------*/
