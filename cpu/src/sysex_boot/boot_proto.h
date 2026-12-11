/*
 * SysEx bootloader protocol.
 *
 * The first stage is the Hacktribe Freetribe loader: it copies a small raw
 * image to 0x80000000 and jumps there. This protocol is the second stage:
 * the image at 0x80000000 receives a flat kernel image in DDR and jumps to
 * 0xC0000000.
 */

#ifndef EOS_BOOT_PROTO_H
#define EOS_BOOT_PROTO_H

#include <stdbool.h>
#include <stdint.h>

#define EOS_BOOT_SYSEX_SOX 0xF0u
#define EOS_BOOT_SYSEX_EOX 0xF7u
#define EOS_BOOT_DEVICE_ID 0x24u

#define EOS_BOOT_CMD_SEARCH 0x50u
#define EOS_BOOT_CMD_SET_ADDRESS 0x53u
#define EOS_BOOT_CMD_WRITE 0x54u
#define EOS_BOOT_CMD_EXECUTE 0x57u
#define EOS_BOOT_CMD_READY 0x59u
#define EOS_BOOT_CMD_ACK 0x21u
#define EOS_BOOT_CMD_ERROR 0x22u

#define EOS_BOOT_LOAD_START 0xC0000000u
#define EOS_BOOT_LOAD_END 0xC4000000u

#define EOS_BOOT_MAX_CHUNK 1024u
#define EOS_BOOT_MSG_MAX 2048u
#define EOS_BOOT_RESPONSE_MAX 8u
#define EOS_BOOT_SEARCH_RESPONSE_MAX 16u

typedef enum {
    EOS_BOOT_OK = 0,
    EOS_BOOT_ERR_SHORT,
    EOS_BOOT_ERR_FORMAT,
    EOS_BOOT_ERR_COMMAND,
    EOS_BOOT_ERR_RANGE,
    EOS_BOOT_ERR_OVERFLOW
} eos_boot_result;

typedef enum {
    EOS_BOOT_MSG_NONE = 0,
    EOS_BOOT_MSG_SEARCH,
    EOS_BOOT_MSG_SET_ADDRESS,
    EOS_BOOT_MSG_WRITE,
    EOS_BOOT_MSG_EXECUTE
} eos_boot_msg_kind;

typedef struct {
    eos_boot_msg_kind kind;
    uint8_t command;
    uint8_t echo_id;
    const uint8_t *payload;
    uint32_t payload_len;
} eos_boot_msg;

eos_boot_result eos_boot_parse(const uint8_t *msg, uint32_t len,
                               eos_boot_msg *out);
eos_boot_result eos_boot_decode_address_length(const uint8_t *payload,
                                               uint32_t payload_len,
                                               uint32_t *address,
                                               uint32_t *length);
eos_boot_result eos_boot_decode_execute(const uint8_t *payload,
                                        uint32_t payload_len,
                                        uint32_t *entry);
eos_boot_result eos_boot_decode_write(const uint8_t *payload,
                                      uint32_t payload_len, uint8_t *out,
                                      uint32_t out_cap, uint32_t *out_len);
bool eos_boot_range_ok(uint32_t address, uint32_t length);
bool eos_boot_entry_ok(uint32_t entry);
uint32_t eos_boot_build_response(uint8_t command, uint8_t *out,
                                 uint32_t out_cap);
uint32_t eos_boot_build_search_response(uint8_t echo_id, uint8_t *out,
                                        uint32_t out_cap);

#endif
