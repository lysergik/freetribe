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
 * @file    svc_panel_led.c
 *
 * @brief   LED state and the MCU message that changes it.
 *
 * The panel paints at 30 Hz, so most calls name a brightness the LED
 * already has. Keep the shown state here, next to the message queue, and
 * send only a real change. The first call for an LED is always sent, even
 * when it asks for off, because the hardware state at boot is unknown.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>

#include "dev_mcu.h"
#include "svc_panel.h"

/*----- Static variable definitions ----------------------------------*/

static u8 g_led_current_brightness[LED_COUNT];
static bool g_led_known[LED_COUNT];

/*----- Extern function implementations ------------------------------*/

void svc_panel_set_led(t_led_index led_index, u8 brightness)
{
	u8 mcu_msg[5] = {0, 0, 0, 0, 0};

	if ((u32)led_index >= LED_COUNT) {
		return;
	}

	if (g_led_known[led_index] &&
	    (g_led_current_brightness[led_index] == brightness)) {
		return;
	}

	g_led_known[led_index] = true;

	mcu_msg[1] = (u8)led_index;
	mcu_msg[2] = brightness;

	dev_mcu_tx_enqueue(mcu_msg);
	g_led_current_brightness[led_index] = brightness;
}

void svc_panel_toggle_led(t_led_index led_index)
{
	if ((u32)led_index >= LED_COUNT) {
		return;
	}

	svc_panel_set_led(led_index,
	                  (g_led_current_brightness[led_index] != 0) ? 0u : 0xffu);
}

/*----- End of file --------------------------------------------------*/
