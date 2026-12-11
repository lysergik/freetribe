#include "boot_proto.h"
#include "sysex_codec.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned int checks;

#define CHECK(condition)                                                       \
    do {                                                                       \
        checks++;                                                              \
        if (!(condition)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,           \
                    #condition);                                               \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static uint32_t make_command(uint8_t command, const uint8_t *payload,
                             uint32_t payload_len, uint8_t *out,
                             uint32_t out_cap)
{
    uint32_t length = 8u + payload_len;

    if (length > out_cap) {
        return 0u;
    }

    out[0] = EOS_BOOT_SYSEX_SOX;
    out[1] = 0x42u;
    out[2] = 0x30u;
    out[3] = 0x00u;
    out[4] = 0x01u;
    out[5] = EOS_BOOT_DEVICE_ID;
    out[6] = command;
    if (payload_len != 0u) {
        memcpy(out + 7, payload, payload_len);
    }
    out[7u + payload_len] = EOS_BOOT_SYSEX_EOX;
    return length;
}

static uint32_t make_words(uint32_t first, uint32_t second, uint8_t *payload)
{
    uint8_t words[8];

    words[0] = (uint8_t)(first & 0xFFu);
    words[1] = (uint8_t)((first >> 8) & 0xFFu);
    words[2] = (uint8_t)((first >> 16) & 0xFFu);
    words[3] = (uint8_t)((first >> 24) & 0xFFu);
    words[4] = (uint8_t)(second & 0xFFu);
    words[5] = (uint8_t)((second >> 8) & 0xFFu);
    words[6] = (uint8_t)((second >> 16) & 0xFFu);
    words[7] = (uint8_t)((second >> 24) & 0xFFu);
    return sysex_encode(words, payload, sizeof(words));
}

static int test_search(void)
{
    static const uint8_t request[] = {0xF0, 0x42, 0x50, 0x00, 0x2A, 0xF7};
    eos_boot_msg msg;
    uint8_t response[EOS_BOOT_SEARCH_RESPONSE_MAX];

    CHECK(eos_boot_parse(request, sizeof(request), &msg) == EOS_BOOT_OK);
    CHECK(msg.kind == EOS_BOOT_MSG_SEARCH);
    CHECK(msg.echo_id == 0x2A);

    CHECK(eos_boot_build_search_response(msg.echo_id, response,
                                         sizeof(response)) == 15u);
    CHECK(response[0] == 0xF0);
    CHECK(response[1] == 0x42);
    CHECK(response[2] == 0x50);
    CHECK(response[3] == 0x01);
    CHECK(response[4] == 0x30);
    CHECK(response[5] == 0x2A);
    CHECK(response[6] == 0x24);
    CHECK(response[14] == 0xF7);

    return 0;
}

static int test_set_address(void)
{
    uint8_t payload[16];
    uint8_t message[64];
    uint32_t payload_len = make_words(0xC0000000u, 0x100u, payload);
    uint32_t message_len = make_command(EOS_BOOT_CMD_SET_ADDRESS, payload,
                                        payload_len, message, sizeof(message));
    eos_boot_msg msg;
    uint32_t address = 0;
    uint32_t length = 0;

    CHECK(payload_len == 10u);
    CHECK(eos_boot_parse(message, message_len, &msg) == EOS_BOOT_OK);
    CHECK(msg.kind == EOS_BOOT_MSG_SET_ADDRESS);
    CHECK(eos_boot_decode_address_length(msg.payload, msg.payload_len, &address,
                                         &length) == EOS_BOOT_OK);
    CHECK(address == 0xC0000000u);
    CHECK(length == 0x100u);
    CHECK(eos_boot_range_ok(address, length));

    return 0;
}

static int test_write(void)
{
    uint8_t words[EOS_BOOT_MAX_CHUNK];
    uint8_t payload[EOS_BOOT_MAX_CHUNK * 2];
    uint8_t message[EOS_BOOT_MSG_MAX];
    uint8_t decoded[EOS_BOOT_MAX_CHUNK];
    uint32_t payload_len;
    uint32_t message_len;
    uint32_t decoded_len = 0;
    eos_boot_msg msg;

    for (uint32_t i = 0; i < sizeof(words); i++) {
        words[i] = (uint8_t)(i ^ 0xA5u);
    }

    payload_len = sysex_encode(words, payload, sizeof(words));
    message_len = make_command(EOS_BOOT_CMD_WRITE, payload, payload_len,
                               message, sizeof(message));

    CHECK(eos_boot_parse(message, message_len, &msg) == EOS_BOOT_OK);
    CHECK(msg.kind == EOS_BOOT_MSG_WRITE);
    CHECK(eos_boot_decode_write(msg.payload, msg.payload_len, decoded,
                                sizeof(decoded), &decoded_len) == EOS_BOOT_OK);
    CHECK(decoded_len == sizeof(words));
    CHECK(memcmp(words, decoded, sizeof(words)) == 0);

    CHECK(eos_boot_decode_write(msg.payload, msg.payload_len, decoded,
                                16u, &decoded_len) == EOS_BOOT_ERR_OVERFLOW);

    return 0;
}

static int test_execute(void)
{
    uint8_t payload[16];
    uint8_t message[64];
    uint32_t payload_len = make_words(0xC0000000u, 0u, payload);
    uint32_t message_len = make_command(EOS_BOOT_CMD_EXECUTE, payload,
                                        payload_len, message, sizeof(message));
    eos_boot_msg msg;
    uint32_t entry = 0;

    CHECK(eos_boot_parse(message, message_len, &msg) == EOS_BOOT_OK);
    CHECK(msg.kind == EOS_BOOT_MSG_EXECUTE);
    CHECK(eos_boot_decode_execute(msg.payload, msg.payload_len, &entry) ==
          EOS_BOOT_OK);
    CHECK(entry == 0xC0000000u);
    CHECK(eos_boot_entry_ok(entry));
    CHECK(!eos_boot_entry_ok(0x80000000u));

    return 0;
}

static int test_rejects(void)
{
    static const uint8_t short_message[] = {0xF0, 0x42, 0xF7};
    static const uint8_t bad_header[] = {
        0xF0, 0x42, 0x40, 0x00, 0x01, 0x24, 0x53, 0xF7
    };
    static const uint8_t bad_command[] = {
        0xF0, 0x42, 0x30, 0x00, 0x01, 0x24, 0x55, 0xF7
    };
    eos_boot_msg msg;

    CHECK(eos_boot_parse(short_message, sizeof(short_message), &msg) !=
          EOS_BOOT_OK);
    CHECK(eos_boot_parse(bad_header, sizeof(bad_header), &msg) != EOS_BOOT_OK);
    CHECK(eos_boot_parse(bad_command, sizeof(bad_command), &msg) !=
          EOS_BOOT_OK);

    CHECK(!eos_boot_range_ok(0xBFFFFFFFu, 1u));
    CHECK(!eos_boot_range_ok(0xC0000000u, 0u));
    CHECK(!eos_boot_range_ok(0xC3FFFFFFu, 2u));
    CHECK(!eos_boot_range_ok(0xFFFFFFFFu, 1u));
    CHECK(eos_boot_range_ok(0xC0000000u, EOS_BOOT_LOAD_END -
                                                  EOS_BOOT_LOAD_START));

    return 0;
}

static int test_responses(void)
{
    uint8_t response[EOS_BOOT_RESPONSE_MAX];

    CHECK(eos_boot_build_response(EOS_BOOT_CMD_ACK, response,
                                  sizeof(response)) == 7u);
    CHECK(response[0] == 0xF0);
    CHECK(response[1] == 0x42);
    CHECK(response[2] == 0x30);
    CHECK(response[3] == 0x00);
    CHECK(response[4] == 0x01);
    CHECK(response[5] == EOS_BOOT_CMD_ACK);
    CHECK(response[6] == 0xF7);
    CHECK(eos_boot_build_response(EOS_BOOT_CMD_ACK, response, 6u) == 0u);

    return 0;
}

int main(void)
{
    if (test_search() || test_set_address() || test_write() ||
        test_execute() || test_rejects() || test_responses()) {
        return 1;
    }

    printf("boot protocol: %u checks\n", checks);
    return 0;
}
