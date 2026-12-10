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
 * @file    test_panel_led.c
 *
 * @brief   The LED cache at the MCU message boundary.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "dev_mcu.h"
#include "svc_panel.h"

/*----- Static variable definitions ----------------------------------*/

static u32 g_messages;
static u8 g_last_led;
static u8 g_last_brightness;

/*----- Extern function implementations ------------------------------*/

void dev_mcu_tx_enqueue(u8 *mcu_msg)
{
	g_messages++;
	g_last_led = mcu_msg[1];
	g_last_brightness = mcu_msg[2];
}

void run_panel_led(void)
{
	g_messages = 0;

	svc_panel_set_led(LED_REC, 1);
	check(g_messages == 1, "the first LED state is sent", __LINE__);
	check(g_last_led == (u8)LED_REC, "the message names the LED", __LINE__);
	check(g_last_brightness == 1, "the message carries the brightness",
	      __LINE__);

	svc_panel_set_led(LED_REC, 1);
	check(g_messages == 1, "a repeated LED sends no message", __LINE__);

	svc_panel_set_led(LED_REC, 0);
	check(g_messages == 2, "a changed LED sends one message", __LINE__);

	svc_panel_toggle_led(LED_REC);
	check(g_messages == 3, "a toggle sends one message", __LINE__);
	check(g_last_brightness == 0xff, "a toggle turns the LED on", __LINE__);

	svc_panel_set_led(LED_REC, 0xff);
	check(g_messages == 3, "a set after a toggle is not repeated", __LINE__);

	g_messages = 0;
	svc_panel_set_led(LED_PLAY, 0);
	check(g_messages == 1, "the first off state is sent too", __LINE__);
}

/*----- End of file --------------------------------------------------*/
