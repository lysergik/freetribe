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
 * @file    test_svc_midi.c
 *
 * @brief   Host checks for the MIDI service init and byte path.
 *
 * The FSM and the TRS UART are stubs. The test calls the real
 * svc_midi_process(): the first call initialises the service and the second
 * must be in the run state and pass one queued byte to midi_receive_byte().
 * A successful midi_init_fsm() returns zero; treating that as failure leaves
 * the service in init and drops the byte.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "FreeRTOS.h"
#include "task.h"

#include <midi_fsm.h>

#include "svc_midi.h"
#include "svc_debug.h"

/*----- Static variable definitions ----------------------------------*/

static int g_checks;
static int g_failures;

static int g_init_calls;
static int g_dev_init_calls;
static int g_sysex_register_calls;
static int g_received;
static uint8_t g_received_byte;

static bool g_rx_ready;
static uint8_t g_rx_byte;
static t_midi_sysex_callback g_sysex_callback;

/*----- Static function prototypes -----------------------------------*/

static void check(int condition, const char *what, int line);

/*----- Extern function implementations ------------------------------*/

/*----- FSM and UART stand-ins ---------------------------------------*/

midi_status_t midi_init_fsm(void) {

    g_init_calls++;

    return MIDI_FSM_OK;
}

midi_status_t midi_register_sysex_handler(t_midi_sysex_callback callback) {

    g_sysex_register_calls++;
    g_sysex_callback = callback;

    return MIDI_FSM_OK;
}

midi_status_t midi_receive_byte(char byte) {

    g_received++;
    g_received_byte = (uint8_t)byte;

    return MIDI_FSM_OK;
}

e_sysex_parse_result sysex_parse(u8 *msg, u32 length) {

    (void)msg;
    (void)length;

    return SYSEX_PARSE_ERROR;
}

void dev_trs_init(void) {

    g_dev_init_calls++;
}

void dev_trs_register_rx_callback(void (*callback)(void)) {

    (void)callback;
}

bool dev_trs_rx_dequeue(u8 *byte) {

    if (!g_rx_ready) {
        return false;
    }

    *byte = g_rx_byte;
    g_rx_ready = false;

    return true;
}

void dev_trs_tx_enqueue(u8 *byte) {

    (void)byte;
}

/*----- FreeRTOS stand-ins -------------------------------------------*/

TaskHandle_t xTaskGetCurrentTaskHandle(void) {

    static int dummy;

    return &dummy;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) {

    (void)clear;
    (void)ticks;

    return 0;
}

void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t *woken) {

    (void)task;
    (void)woken;
}

void fatal_error(const char *format, ...) {

    (void)format;

    abort();
}

/*----- Test entry point ---------------------------------------------*/

/* The debug drain has its own path; this test only owns the MIDI byte path. */
void svc_debug_init(void) { }
uint32_t svc_debug_process(void (*send)(const char *text)) { (void)send; return 0; }

int main(void) {

    /* Init: one successful FSM init and one TRS init. */
    svc_midi_process();

    check(g_init_calls == 1, "the FSM initialises once", __LINE__);
    check(g_dev_init_calls == 1, "the TRS UART initialises once", __LINE__);
    check(g_sysex_register_calls == 1,
          "the sysex handler registers once", __LINE__);
    check(g_sysex_callback != NULL, "the sysex callback is set", __LINE__);
    check(g_received == 0, "no byte is parsed during init", __LINE__);

    /* Run: the next call takes one queued byte and does not init again. */
    g_rx_byte = 0x90u;
    g_rx_ready = true;
    svc_midi_process();

    check(g_init_calls == 1, "a successful init reaches the run state",
          __LINE__);
    check(g_received == 1, "one byte reaches the FSM", __LINE__);
    check(g_received_byte == 0x90u, "the byte value is exact", __LINE__);

    /* An empty run consumes nothing and stays in the run state. */
    svc_midi_process();

    check(g_init_calls == 1, "an empty run does not init again", __LINE__);
    check(g_received == 1, "an empty run parses no extra byte", __LINE__);

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- Static function implementations ------------------------------*/

static void check(int condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        g_failures++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

/*----- End of file --------------------------------------------------*/
