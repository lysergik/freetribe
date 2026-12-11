/*
 * Second-stage SysEx bootloader.
 *
 * The Hacktribe Freetribe loader copies this image to on-chip RAM at
 * 0x80000000 and executes it. This image then receives a flat kernel image
 * in DDR and jumps to its entry point.
 */

#include "ft.h"

#include "boot_proto.h"

#include "per_pinmux.h"
#include "per_uart.h"

#include <csl_cp15.h>
#include <csl_cpu.h>
#include <csl_interrupt.h>

#include <string.h>

static uint8_t g_message[EOS_BOOT_MSG_MAX];
static uint8_t g_write_buffer[EOS_BOOT_MAX_CHUNK];
static uint32_t g_write_address;
static uint32_t g_write_length;

static void _init_uart(void);
static void _send_bytes(const uint8_t *data, uint32_t length);
static void _send_command(uint8_t command);
static uint32_t _read_message(uint8_t *buffer, uint32_t capacity);
static void _handle_message(const eos_boot_msg *msg);
static void _handle_set_address(const eos_boot_msg *msg);
static void _handle_write(const eos_boot_msg *msg);
static void _handle_execute(const eos_boot_msg *msg);
static void _drain_write_buffer(void);
static void _jump_to_kernel(uint32_t entry) __attribute__((noreturn));

int main(void)
{
    eos_boot_msg msg;

    per_pinmux_init();
    _init_uart();
    _send_command(EOS_BOOT_CMD_READY);

    for (;;) {
        uint32_t length = _read_message(g_message, sizeof(g_message));

        if (eos_boot_parse(g_message, length, &msg) != EOS_BOOT_OK) {
            _send_command(EOS_BOOT_CMD_ERROR);
            continue;
        }

        _handle_message(&msg);
    }
}

static void _init_uart(void)
{
    static t_uart_config config = {
        .instance = UART_1,
        .baud = 31250,
        .word_length = 8,
        .int_enable = false,
        .int_channel = 6,
        .fifo_enable = true,
        .oversample = OVERSAMPLE_16
    };

    per_uart_init(&config);
}

static void _send_bytes(const uint8_t *data, uint32_t length)
{
    per_uart_transmit(UART_1, (uint8_t *)data, length);
}

static void _send_command(uint8_t command)
{
    uint8_t response[EOS_BOOT_RESPONSE_MAX];
    uint32_t length = eos_boot_build_response(command, response,
                                              sizeof(response));

    _send_bytes(response, length);
}

static uint32_t _read_message(uint8_t *buffer, uint32_t capacity)
{
    uint32_t length = 0;

    for (;;) {
        uint8_t byte;

        per_uart_receive(UART_1, &byte, 1);

        if (byte == EOS_BOOT_SYSEX_SOX) {
            length = 0;
            buffer[length++] = byte;
            continue;
        }

        if (length == 0) {
            continue;
        }

        if (length >= capacity) {
            length = 0;
            continue;
        }

        buffer[length++] = byte;

        if (byte == EOS_BOOT_SYSEX_EOX) {
            return length;
        }
    }
}

static void _handle_message(const eos_boot_msg *msg)
{
    switch (msg->kind) {
    case EOS_BOOT_MSG_SEARCH: {
        uint8_t response[EOS_BOOT_SEARCH_RESPONSE_MAX];
        uint32_t length = eos_boot_build_search_response(
            msg->echo_id, response, sizeof(response));

        _send_bytes(response, length);
        break;
    }

    case EOS_BOOT_MSG_SET_ADDRESS:
        _handle_set_address(msg);
        break;

    case EOS_BOOT_MSG_WRITE:
        _handle_write(msg);
        break;

    case EOS_BOOT_MSG_EXECUTE:
        _handle_execute(msg);
        break;

    default:
        _send_command(EOS_BOOT_CMD_ERROR);
        break;
    }
}

static void _handle_set_address(const eos_boot_msg *msg)
{
    uint32_t address;
    uint32_t length;

    if (eos_boot_decode_address_length(msg->payload, msg->payload_len,
                                       &address, &length) != EOS_BOOT_OK ||
        !eos_boot_range_ok(address, length)) {
        _send_command(EOS_BOOT_CMD_ERROR);
        return;
    }

    g_write_address = address;
    g_write_length = length;
    _send_command(EOS_BOOT_CMD_ACK);
}

static void _handle_write(const eos_boot_msg *msg)
{
    uint32_t length;

    if (g_write_length == 0u ||
        eos_boot_decode_write(msg->payload, msg->payload_len, g_write_buffer,
                              sizeof(g_write_buffer), &length) != EOS_BOOT_OK ||
        length != g_write_length ||
        !eos_boot_range_ok(g_write_address, length)) {
        g_write_address = 0u;
        g_write_length = 0u;
        _send_command(EOS_BOOT_CMD_ERROR);
        return;
    }

    memcpy((void *)(uintptr_t)g_write_address, g_write_buffer, length);
    g_write_address = 0u;
    g_write_length = 0u;
    _send_command(EOS_BOOT_CMD_ACK);
}

static void _handle_execute(const eos_boot_msg *msg)
{
    uint32_t entry;

    if (eos_boot_decode_execute(msg->payload, msg->payload_len, &entry) !=
            EOS_BOOT_OK ||
        !eos_boot_entry_ok(entry)) {
        _send_command(EOS_BOOT_CMD_ERROR);
        return;
    }

    _send_command(EOS_BOOT_CMD_ACK);
    per_uart_terminate(UART_1);
    _jump_to_kernel(entry);
}

static void _drain_write_buffer(void)
{
    asm volatile("mcr p15, 0, r0, c7, c10, 4" : : : "r0");
}

static void _jump_to_kernel(uint32_t entry)
{
    CPUirqd();
    CPUfiqd();
    IntGlobalDisable();

    CP15DCacheCleanFlush();
    _drain_write_buffer();
    CP15ICacheFlush();

    asm volatile("bx %0" : : "r"(entry) : "memory");

    for (;;) {
    }
}
