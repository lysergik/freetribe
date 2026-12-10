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
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    test_boot_service.c
 *
 * @brief   Drive the real DSP service through both boot faults.
 *
 * `test_boot` checks the retry policy on its own. This file links the real
 * `svc_dsp.c` and replaces the devices and FreeRTOS with fakes, so the
 * panic calls at the two fault sites are what is observed: a refused loader
 * must reach PANIC_DSP_BOOT, and three closed ready windows must reach
 * PANIC_DSP_READY.
 */

/*----- Includes -----------------------------------------------------*/

#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "dev_delay.h"
#include "dev_dsp.h"
#include "dev_dsp_ipc.h"
#include "ft_error.h"
#include "knl_tasks.h"
#include "svc_dsp.h"

/*----- Macros -------------------------------------------------------*/

#define CHECK(condition) check((condition), #condition, __LINE__)

/*----- Static variable definitions ----------------------------------*/

static int g_checks;
static int g_failures;
static jmp_buf g_panic_jump;
static int g_panic_code;
static uint32_t g_tick;
static bool g_boot_ok;
static int g_boots;

/*----- Static function prototypes -----------------------------------*/

static void check(int condition, const char *what, int line);

/*----- Extern function implementations ------------------------------*/

/*----- The kernel's fault path, captured instead of halting. --------*/

void fatal_error(const char *format, ...) {

    char line[128];
    va_list ap;
    int code = -1;

    va_start(ap, format);
    (void)vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);

    (void)sscanf(line, "ERROR %d", &code);
    g_panic_code = code;

    longjmp(g_panic_jump, 1);
}

/*----- FreeRTOS stand-ins -------------------------------------------*/

TaskHandle_t xTaskGetCurrentTaskHandle(void) { return NULL; }

TickType_t xTaskGetTickCount(void) { return (TickType_t)g_tick; }

void xTaskNotifyGive(TaskHandle_t task) { (void)task; }

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) {

    (void)clear;
    (void)ticks;
    return 1;
}

void vTaskDelay(TickType_t ticks) { (void)ticks; }

/*----- Device stand-ins ---------------------------------------------*/

void dev_dsp_init(void) { }

void dev_dsp_reset(bool state) { (void)state; }

void dev_dsp_spi_poll(void) { }

void dev_dsp_spi_tx_enqueue(u8 *msg) { (void)msg; }

bool dev_dsp_spi_rx_dequeue(u8 *msg) {

    (void)msg;
    return false;
}

bool dev_dsp_spi_boot(const u8 *buffer, u32 length) {

    (void)buffer;
    (void)length;
    g_boots++;

    return g_boot_ok;
}

u32 dev_dsp_ipc_poll(void) { return 0; }

u32 dev_dsp_ipc_abort(void) { return 0; }

/* The reset and settle delays are complete on the next poll. */
void dev_delay_start(t_delay_state *state, u32 time) {

    state->start_time = 0;
    state->delay_time = time;
    state->elapsed_cycles = 0;
    state->elapsed_us = 0;
    state->expired = false;
}

bool dev_delay_us(t_delay_state *state) {

    state->expired = true;
    return true;
}

bool knl_post_user_event(t_knl_user_event_handler handler,
                         const void *payload, uint32_t payload_size) {

    (void)handler;
    (void)payload;
    (void)payload_size;
    return true;
}

/*----- The checks ---------------------------------------------------*/

int main(void) {

    volatile int seen;
    int i;

    /* A refused image reaches the load fault on the first attempt. */
    g_boot_ok = false;

    if (setjmp(g_panic_jump) == 0) {
        for (i = 0; i < 20; i++) {
            svc_dsp_process();
        }
    }

    CHECK(g_panic_code == PANIC_DSP_BOOT);
    CHECK(g_boots == 1);

    /* With the loader fixed, three closed ready windows reach the ready
     * fault. The service carries on from the state the first fault left,
     * so the loader is tried three more times. */
    g_panic_code = 0;
    g_boot_ok = true;
    seen = g_boots;

    if (setjmp(g_panic_jump) == 0) {
        for (i = 0; i < 200; i++) {
            svc_dsp_process();

            if (g_boots > seen) {
                seen = g_boots;
                g_tick += 600u;
            }
        }
    }

    CHECK(g_panic_code == PANIC_DSP_READY);
    CHECK(g_boots - 1 == 3);

    printf("%d checks, %d failures\n", g_checks, g_failures);

    return (g_failures == 0) ? 0 : 1;
}

/*----- Static function implementations ------------------------------*/

static void check(int condition, const char *what, int line) {

    g_checks++;

    if (!condition) {
        printf("FAIL %s:%d: %s\n", __FILE__, line, what);
        g_failures++;
    }
}

/*----- End of file --------------------------------------------------*/
