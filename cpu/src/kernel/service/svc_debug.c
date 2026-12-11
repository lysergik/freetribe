/*
 * ElectribeOS debug log and SysEx control service.
 *
 * Logs are sent as SysEx on the TRS MIDI port once the port is ready. Before
 * that, they go through the semihosting path so an emulator or debugger can
 * still see early boot messages.
 */

#include "ft.h"

#undef print_semihosting
extern void print_semihosting(const char *format, ...);

#include <stdarg.h>
#include <string.h>

#include <tinyprintf.h>

#include "dev_trs.h"
#include "svc_debug.h"

#define LOG_TEXT_MAX 192

static u8 s_sequence;
static u8 s_level = 3;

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

void svc_debug_init(void)
{
        dev_trs_init();
}

void eos_debug_log(const char *format, ...)
{
        char text[LOG_TEXT_MAX];
        va_list ap;
        int length;

        va_start(ap, format);
        length = tfp_vsnprintf(text, sizeof(text), format, ap);
        va_end(ap);

        if (length < 0) {
                return;
        }
        if ((u32)length >= sizeof(text)) {
                length = sizeof(text) - 1;
        }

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
        dev_trs_tx_bytes((const u8 *)text, (u32)length);
        _send_eox();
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
                        s_level = args[0];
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
