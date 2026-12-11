/*
 * ElectribeOS debug log and SysEx control service.
 */

#ifndef SVC_DEBUG_H
#define SVC_DEBUG_H

#include "ft.h"
#include "svc_sysex.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Debug SysEx: F0 7D 01 <type> ... F7.
 * 0x01 log, 0x02 host command, 0x03 memory response, 0x04 write ack, 0x05 pong.
 */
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

void svc_debug_init(void);
void eos_debug_log(const char *format, ...);
e_sysex_parse_result svc_debug_sysex(u8 *msg, u32 length);

#ifdef __cplusplus
}
#endif

#endif
