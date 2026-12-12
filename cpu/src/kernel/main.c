/*----------------------------------------------------------------------

                     This file is part of Freetribe

                https://github.com/bangcorrupt/freetribe

                                License

                   GNU AFFERO GENERAL PUBLIC LICENSE
                      Version 3, 19 November 2007

                           AGPL-3.0-or-later

 Freetribe is free software: you can redistribute it and/or modify it
under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

     Freetribe is distributed in the hope that it will be useful,
      but WITHOUT ANY WARRANTY; without even the implied warranty
        of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

                       Copyright bangcorrupt 2023

----------------------------------------------------------------------*/

/**
 * @file    main.c
 *
 * @brief   Main function for Freetribe CPU firmware.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include <FreeRTOS.h>
#include <task.h>

#include "dev_board.h"
#include "dev_lcd.h"
#include "dev_dsp_ipc.h"

#include "svc_system.h"

#include "system/fatal_error.h"

#include "svc_debug.h"

#include "knl_bootlog.h"
#include "knl_sdlog.h"
#include "knl_tasks.h"

#include "usr_main.h"

/*----- Macros -------------------------------------------------------*/



/*----- Typedefs -----------------------------------------------------*/

/*----- Static variable definitions ----------------------------------*/

/*----- Extern variable definitions ----------------------------------*/

/*----- Static function prototypes -----------------------------------*/

static void _startup_task(void *params);
static void _create_startup_task(void);
static void _create_user_task(void);

/*----- Extern function implementations ------------------------------*/


/**
* @brief  Run kernel and app.
*
*/
int main(void)
{
#ifndef FREETRIBE_EMULATOR
	knl_boot_log_reset();
	knl_sdlog_line("main", NULL);
#endif

	dev_board_init();
#ifndef FREETRIBE_EMULATOR
	knl_boot_log_stage(KNL_BOOT_BOARD, true, "devices");
	knl_sdlog_line("board", NULL);
#endif
	dev_lcd_set_backlight(true, true, true);
#ifndef FREETRIBE_EMULATOR
	knl_sdlog_line("lcd", NULL);
#endif
	dev_dsp_ipc_init();
#ifndef FREETRIBE_EMULATOR
	knl_sdlog_line("dsp", NULL);
#endif

#ifdef FREETRIBE_EMULATOR
	svc_debug_init();
	svc_debug_log("eos boot");
#endif

	_create_startup_task();
	
	DLOG("starting scheduler");
#ifndef FREETRIBE_EMULATOR
	knl_sdlog_line("scheduler", NULL);
#endif
	vTaskStartScheduler();
	
	return 0;
}

/*----- Static function implementations ------------------------------*/

static void _startup_task(void *params)
{
	(void)params;

#ifndef FREETRIBE_EMULATOR
    svc_debug_init();
    svc_debug_log("eos boot");
#endif

    DLOG("startup task running");
#ifndef FREETRIBE_EMULATOR
    knl_boot_log_stage(KNL_BOOT_STARTUP, true, "scheduler");
    knl_sdlog_line("startup", NULL);
#endif
	
	// @TODO: wait for MCU to be ready
	
	// @TODO: start DSP task
	// @TODO: start USB task
	
	// svc_dsp_wait_ready(); ///////// IMPORTANT: user task must be sealed from kernel init!
	
	_create_user_task();

    /* Panel, display, DSP and MIDI each get their own FreeRTOS task. They
     * used to be written as tasks and never created, which left the whole
     * firmware running on one thread. */
    {
            bool tasks_ok = knl_tasks_start();

#ifndef FREETRIBE_EMULATOR
            knl_boot_log_stage(KNL_BOOT_TASKS, tasks_ok, "services");
            knl_sdlog_line("tasks", tasks_ok ? "ok" : "failed");
#endif

            if (!tasks_ok) {
                    /* knl_tasks_start logged which queue, lock or task
                     * failed. The trap halts with that message and the
                     * register frame. */
                    DLOG("kernel service tasks did not start");
                    fatal_error_impl("kernel service task did not start");
            }
    }

    DLOG("kernel service tasks running");

	// svc_system_print("Starting user task...");

#ifndef FREETRIBE_EMULATOR
	/* The serial dump is not written yet; the debugger log shows the same
	 * entries until a console exists. */
	{
		char line[64];
		uint32_t i;

		for (i = 0; i < knl_boot_log_count(); i++) {
			(void)knl_boot_log_format(i, line, sizeof(line));
			DLOG("%s", line);
			svc_debug_log("boot %s", line);
		}
	}
#endif

	/* Setup is done; the scheduler must not come back into a task that has
	 * returned. */
	vTaskDelete(NULL);
	
	// svc_system_print("Freetribe initialised!");
	
	// taskYIELD();
}


static void _create_startup_task(void)
{
	#define STARTUP_TASK_PRIORITY       KNL_PRIO_STARTUP
	#define STARTUP_TASK_STACK_WORDS 1024
	
	BaseType_t result = xTaskCreate(
		_startup_task, "startup",
		STARTUP_TASK_STACK_WORDS, NULL,
		STARTUP_TASK_PRIORITY, NULL
	);

	if (result != pdPASS) {
		DLOG("startup task create failed");
	}

	configASSERT(result == pdPASS);
}

static void _create_user_task(void)
{
	#define USER_TASK_STACK_WORDS    1024
	#define USER_TASK_PRIORITY          KNL_PRIO_USER
	
	BaseType_t result = xTaskCreate(
		usr_main_task, "user",
		USER_TASK_STACK_WORDS, NULL,
		USER_TASK_PRIORITY, NULL
	);

	if (result != pdPASS) {
		DLOG("user task create failed");
	}

	configASSERT(result == pdPASS);
}

/*----- End of file --------------------------------------------------*/
