#include "boot_proto.h"

#include "sysex_codec.h"

#include <string.h>

static uint32_t _decoded_size(uint32_t encoded_len)
{
    uint32_t blocks = encoded_len / 8u;
    uint32_t remainder = encoded_len % 8u;

    return blocks * 7u + (remainder ? remainder - 1u : 0u);
}

static eos_boot_result _decode_words(const uint8_t *payload,
                                     uint32_t payload_len, uint32_t *first,
                                     uint32_t *second)
{
    uint8_t decoded[8];
    uint32_t decoded_len;

    if ((payload == NULL) || (payload_len != 10u)) {
        return EOS_BOOT_ERR_FORMAT;
    }

    decoded_len = sysex_decode(payload, decoded, payload_len);
    if (decoded_len != sizeof(decoded)) {
        return EOS_BOOT_ERR_FORMAT;
    }

    if (first != NULL) {
        *first = (uint32_t)decoded[0] | ((uint32_t)decoded[1] << 8) |
                 ((uint32_t)decoded[2] << 16) | ((uint32_t)decoded[3] << 24);
    }
    if (second != NULL) {
        *second = (uint32_t)decoded[4] | ((uint32_t)decoded[5] << 8) |
                  ((uint32_t)decoded[6] << 16) | ((uint32_t)decoded[7] << 24);
    }

    return EOS_BOOT_OK;
}

eos_boot_result eos_boot_parse(const uint8_t *msg, uint32_t len,
                               eos_boot_msg *out)
{
    uint8_t command;

    if ((msg == NULL) || (out == NULL)) {
        return EOS_BOOT_ERR_FORMAT;
    }

    memset(out, 0, sizeof(*out));

    if (len < 6u || msg[0] != EOS_BOOT_SYSEX_SOX ||
        msg[len - 1u] != EOS_BOOT_SYSEX_EOX || msg[1] != 0x42u) {
        return EOS_BOOT_ERR_SHORT;
    }

    /* Korg search device request: F0 42 50 00 <echo> F7. */
    if (msg[2] == EOS_BOOT_CMD_SEARCH) {
        if (len != 6u || msg[3] != 0x00u) {
            return EOS_BOOT_ERR_FORMAT;
        }
        out->kind = EOS_BOOT_MSG_SEARCH;
        out->command = EOS_BOOT_CMD_SEARCH;
        out->echo_id = msg[4];
        return EOS_BOOT_OK;
    }

    if (len < 8u || (msg[2] & 0xF0u) != 0x30u || msg[3] != 0x00u ||
        msg[4] != 0x01u || msg[5] != EOS_BOOT_DEVICE_ID) {
        return EOS_BOOT_ERR_FORMAT;
    }

    command = msg[6];
    out->command = command;
    out->payload = msg + 7;
    out->payload_len = len - 8u;

    switch (command) {
    case EOS_BOOT_CMD_SET_ADDRESS:
        out->kind = EOS_BOOT_MSG_SET_ADDRESS;
        break;
    case EOS_BOOT_CMD_WRITE:
        out->kind = EOS_BOOT_MSG_WRITE;
        break;
    case EOS_BOOT_CMD_EXECUTE:
        out->kind = EOS_BOOT_MSG_EXECUTE;
        break;
    default:
        return EOS_BOOT_ERR_COMMAND;
    }

    return EOS_BOOT_OK;
}

eos_boot_result eos_boot_decode_address_length(const uint8_t *payload,
                                               uint32_t payload_len,
                                               uint32_t *address,
                                               uint32_t *length)
{
    return _decode_words(payload, payload_len, address, length);
}

eos_boot_result eos_boot_decode_execute(const uint8_t *payload,
                                        uint32_t payload_len, uint32_t *entry)
{
    return _decode_words(payload, payload_len, entry, NULL);
}

eos_boot_result eos_boot_decode_write(const uint8_t *payload,
                                      uint32_t payload_len, uint8_t *out,
                                      uint32_t out_cap, uint32_t *out_len)
{
    uint32_t decoded_len;

    if ((payload == NULL) || (out == NULL) || (out_len == NULL) ||
        payload_len == 0u) {
        return EOS_BOOT_ERR_FORMAT;
    }

    decoded_len = _decoded_size(payload_len);
    if (decoded_len > out_cap) {
        return EOS_BOOT_ERR_OVERFLOW;
    }

    decoded_len = sysex_decode(payload, out, payload_len);
    if (decoded_len == 0u) {
        return EOS_BOOT_ERR_FORMAT;
    }

    *out_len = decoded_len;
    return EOS_BOOT_OK;
}

bool eos_boot_range_ok(uint32_t address, uint32_t length)
{
    uint64_t end = (uint64_t)address + (uint64_t)length;

    return length != 0u && address >= EOS_BOOT_LOAD_START &&
           end <= (uint64_t)EOS_BOOT_LOAD_END;
}

bool eos_boot_entry_ok(uint32_t entry)
{
    return entry == EOS_BOOT_LOAD_START;
}

uint32_t eos_boot_build_response(uint8_t command, uint8_t *out,
                                 uint32_t out_cap)
{
    if ((out == NULL) || (out_cap < 7u)) {
        return 0u;
    }

    out[0] = EOS_BOOT_SYSEX_SOX;
    out[1] = 0x42u;
    out[2] = 0x30u;
    out[3] = 0x00u;
    out[4] = 0x01u;
    out[5] = command;
    out[6] = EOS_BOOT_SYSEX_EOX;
    return 7u;
}

uint32_t eos_boot_build_search_response(uint8_t echo_id, uint8_t *out,
                                        uint32_t out_cap)
{
    static const uint8_t response[15] = {
        EOS_BOOT_SYSEX_SOX, 0x42u, 0x50u, 0x01u, 0x30u, 0x00u,
        0x24u,              0x01u, 0x01u, 0x00u, 0x00u, 0x00u,
        0x00u,              0x00u, EOS_BOOT_SYSEX_EOX
    };

    if ((out == NULL) || (out_cap < sizeof(response))) {
        return 0u;
    }

    memcpy(out, response, sizeof(response));
    out[5] = echo_id;
    return sizeof(response);
}
