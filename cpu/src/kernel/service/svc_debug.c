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

#ifdef FREETRIBE_EMULATOR
#include "dev_trs.h"
#endif

#ifndef FREETRIBE_EMULATOR

/*----- Static variable definitions ----------------------------------*/

static char g_lines[EOS_DEBUG_LINES][EOS_DEBUG_LINE];
static volatile uint8_t g_head;
static volatile uint8_t g_tail;

#define DEBUG_ENTER_CRITICAL() taskENTER_CRITICAL()
#define DEBUG_EXIT_CRITICAL() taskEXIT_CRITICAL()

/*----- Extern function implementations ------------------------------*/

void svc_debug_init(void)
{
        DEBUG_ENTER_CRITICAL();
        g_head = 0u;
        g_tail = 0u;
        DEBUG_EXIT_CRITICAL();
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

        DEBUG_ENTER_CRITICAL();

        next = (uint8_t)((g_head + 1u) % EOS_DEBUG_LINES);

        if (next != g_tail) {
                strncpy(g_lines[g_head], line, EOS_DEBUG_LINE - 1u);
                g_lines[g_head][EOS_DEBUG_LINE - 1u] = '\0';
                g_head = next;
        }

        DEBUG_EXIT_CRITICAL();
}

uint32_t svc_debug_process(void (*send)(const char *text))
{
        char line[EOS_DEBUG_LINE];
        uint32_t count = 0u;

        if (send == NULL) {
                return 0u;
        }

        for (;;) {

                DEBUG_ENTER_CRITICAL();

                if (g_head == g_tail) {
                        DEBUG_EXIT_CRITICAL();
                        break;
                }

                strncpy(line, g_lines[g_tail], EOS_DEBUG_LINE - 1u);
                line[EOS_DEBUG_LINE - 1u] = '\0';
                g_tail = (uint8_t)((g_tail + 1u) % EOS_DEBUG_LINES);

                DEBUG_EXIT_CRITICAL();

                send(line);
                count++;
        }

        return count;
}

#endif /* !FREETRIBE_EMULATOR */

#ifdef FREETRIBE_EMULATOR

#undef print_semihosting
extern void print_semihosting(const char *format, ...);

static void _send_eox(void);

#define LOG_TEXT_MAX 192

static u8 s_sequence;
static u8 s_level = 3;

void svc_debug_init(void)
{
        dev_trs_init();
}

void svc_debug_log(const char *fmt, ...)
{
        char text[LOG_TEXT_MAX];
        va_list ap;

        if (fmt == NULL) {
                return;
        }

        va_start(ap, fmt);
        (void)tfp_vsnprintf(text, sizeof(text), fmt, ap);
        va_end(ap);
        text[sizeof(text) - 1u] = '\0';

        if (!dev_trs_ready()) {
                (print_semihosting)("%s", text);
                return;
        }

        u8 start = 0xf0;
        u8 header[] = {
                EOS_SYSEX_MANUFACTURER,
                EOS_SYSEX_DEVICE,
                EOS_SYSEX_LOG,
                s_sequence++,
                s_level,
        };

        dev_trs_tx_bytes(&start, 1);
        dev_trs_tx_bytes(header, sizeof(header));
        dev_trs_tx_bytes((const u8 *)text, (u32)strlen(text));
        _send_eox();
}

uint32_t svc_debug_process(void (*send)(const char *text))
{
        (void)send;
        return 0u;
}

void eos_debug_log(const char *format, ...)
{
        char text[EOS_DEBUG_LINE];
        va_list ap;

        va_start(ap, format);
        (void)tfp_vsnprintf(text, sizeof(text), format, ap);
        va_end(ap);
        text[sizeof(text) - 1u] = '\0';

        if (!dev_trs_ready()) {
                (print_semihosting)("%s", text);
                return;
        }

        svc_debug_log("%s", text);
}

static void _send_header(u8 type)
{
        u8 start = 0xf0;
        u8 header[] = {
                EOS_SYSEX_MANUFACTURER,
                EOS_SYSEX_DEVICE,
                type,
        };

        dev_trs_tx_bytes(&start, 1);
        dev_trs_tx_bytes(header, sizeof(header));
}

static void _send_eox(void)
{
        u8 eox = 0xf7;

        dev_trs_tx_bytes(&eox, 1);
}

static bool _valid_range(u32 address, u32 length)
{
        if (length == 0) {
                return true;
        }
        if ((address + length) < address) {
                return false;
        }
        if (address >= 0xc0000000u && (address + length) <= 0xc8000000u) {
                return true;
        }
        if (address >= 0x80000000u && (address + length) <= 0x80020000u) {
                return true;
        }
        if (address >= 0xffff0000u && (address + length) <= 0xffff2000u) {
                return true;
        }
        return false;
}

static u32 _get_le32(const u8 *p)
{
        return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
               ((u32)p[3] << 24);
}

static void _put_le32(u8 *p, u32 value)
{
        p[0] = (u8)value;
        p[1] = (u8)(value >> 8);
        p[2] = (u8)(value >> 16);
        p[3] = (u8)(value >> 24);
}

e_sysex_parse_result svc_debug_sysex(u8 *msg, u32 length)
{
        if (length < 4 || msg[0] != EOS_SYSEX_MANUFACTURER ||
            msg[1] != EOS_SYSEX_DEVICE || msg[2] != EOS_SYSEX_COMMAND) {
                return SYSEX_PARSE_ERROR;
        }

        u8 command = msg[3];
        const u8 *args = msg + 4;
        u32 arg_length = length - 4;

        switch (command) {
        case EOS_DEBUG_CMD_SET_LEVEL:
                if (arg_length >= 1) {
                        return SYSEX_PARSE_COMPLETE;
                }
                break;

        case EOS_DEBUG_CMD_READ:
                if (arg_length >= 8) {
                        u32 address = _get_le32(args);
                        u32 count = _get_le32(args + 4);
                        if (_valid_range(address, count) && count <= 1024) {
                                u8 out[8];
                                _put_le32(out, address);
                                _put_le32(out + 4, count);
                                _send_header(EOS_SYSEX_READ);
                                dev_trs_tx_bytes(out, sizeof(out));
                                dev_trs_tx_bytes((const u8 *)address, count);
                                _send_eox();
                                return SYSEX_PARSE_COMPLETE;
                        }
                }
                break;

        case EOS_DEBUG_CMD_WRITE:
                if (arg_length >= 8) {
                        u32 address = _get_le32(args);
                        u32 count = _get_le32(args + 4);
                        if (_valid_range(address, count) &&
                            arg_length >= (8 + count)) {
                                memcpy((void *)address, args + 8, count);
                                u8 out[8];
                                _put_le32(out, address);
                                _put_le32(out + 4, count);
                                _send_header(EOS_SYSEX_WRITE_ACK);
                                dev_trs_tx_bytes(out, sizeof(out));
                                _send_eox();
                                return SYSEX_PARSE_COMPLETE;
                        }
                }
                break;

        case EOS_DEBUG_CMD_PING:
                _send_header(EOS_SYSEX_PONG);
                dev_trs_tx_bytes((const u8 *)"EOS", 3);
                _send_eox();
                return SYSEX_PARSE_COMPLETE;

        default:
                break;
        }

        return SYSEX_PARSE_ERROR;
}

#endif /* FREETRIBE_EMULATOR */

/*----- End of file --------------------------------------------------*/
