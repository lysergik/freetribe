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
 * @file    svc_panel.c
 *
 * @brief   Interface to panel controls and LED.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include <stdio.h>

#include "dev_mcu.h"

#include "FreeRTOS.h"
#include "task.h"

#include "knl_bootlog.h"
#include "knl_sdlog.h"
#include "svc_debug.h"

#ifdef FREETRIBE_FREERTOS
#include "knl_tasks.h"
#endif

#include "svc_panel.h"



/*----- Macros -------------------------------------------------------*/

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
	STATE_INIT,
	STATE_RUN,
	STATE_ERROR,
} t_panel_task_state;

typedef enum {
	MSG_ID_CONTROL = 0x05,
	MSG_ID_ACK = 0x80,
	MSG_ID_BUTTONS_LSW = 0x91, // Low word of 64 bit held buttons mask.
	MSG_ID_BUTTONS_MSW = 0x92  // High word.
} t_panel_msg_id;

typedef void (*t_button_callback)(u8 button, bool state);
typedef void (*t_encoder_callback)(u8 enc, s8 val);
typedef void (*t_knob_callback)(u8 knob, u8 val);
typedef void (*t_undefined_callback)(void);
typedef void (*t_trigger_callback)(u8 pad, u8 vel, bool state);
typedef void (*t_xy_pad_callback)(u32 x_val, u32 y_val);
typedef void (*t_panel_ack_callback)(u32 version);
typedef void (*t_held_buttons_callback)(u32 *held_buttons);

typedef struct {
	t_panel_event event;
	u32 value0;
	u32 value1;
	u32 value2;
} t_panel_user_event;

/*----- Static variable definitions ----------------------------------*/


static t_button_callback p_button_callback = NULL;
static t_encoder_callback p_encoder_callback = NULL;
static t_knob_callback p_knob_callback = NULL;
static t_undefined_callback p_undefined_callback = NULL;
static t_trigger_callback p_trigger_callback = NULL;
static t_xy_pad_callback p_xy_pad_callback = NULL;
static t_panel_ack_callback p_panel_ack_callback = NULL;
static t_held_buttons_callback p_held_buttons_callback = NULL;

/*----- Extern variable definitions ----------------------------------*/

/*----- Static function prototypes -----------------------------------*/

static bool _panel_init(void);
static bool _panel_parse(u8 *msg);
static void _panel_dispatch_event(const t_panel_user_event *event);
#ifdef FREETRIBE_FREERTOS
static void _panel_user_event_dispatch(const void *payload);
static void _panel_post_user_event(const t_panel_user_event *event);
#else
static void _panel_post_user_event(const t_panel_user_event *event);
#endif

/*----- Extern function implementations ------------------------------*/

void svc_panel_task(void *param)
{
	(void)param;

	DLOG("panel task running");
	knl_boot_log_stage(KNL_BOOT_PANEL, true, "task");
	knl_sdlog_line("panel", "task");
	svc_debug_log("boot panel: ok");

#ifdef FREETRIBE_EMULATOR
	/* No panel MCU is attached to the emulator yet. */
	while (true) {
		vTaskDelay(pdMS_TO_TICKS(100));
	}
#else
	/* dev_mcu has no receive callback yet, so the loop below polls. When it
	 * does, this task can wait on a notification from it instead. */

	while (true) {
		svc_panel_process();
#ifdef FREETRIBE_FREERTOS
		/* dev_mcu does not raise a notification on RX yet (see the #if 0
		 * above), so waiting on one would park this task for good after a
		 * single pass. A 4 ms ceiling is 250 passes a second: at 115200
		 * baud that is about 46 bytes per pass, well inside the FIFO. */
		(void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(4));
#endif
	}
#endif
}

void svc_panel_process(void)
{

	static t_panel_task_state state = STATE_INIT;
	static u8 panel_msg[5] = {0};

	switch (state) {

	case STATE_INIT:
		if (_panel_init()) {
			state = STATE_RUN;
		}
		// Remain in INIT state until initialisation successful.
		break;

	case STATE_RUN:

		while (dev_mcu_rx_dequeue(panel_msg)) {
			_panel_parse(panel_msg);
		}
		// No error if MCU message not available.
		break;

	case STATE_ERROR:
	default:
		PANIC(PANIC_UNHANDLED_STATE);
		break;
	}
}

void svc_panel_register_callback(t_panel_event event, void *callback)
{

	switch (event) {

	case BUTTON_EVENT:
		p_button_callback = (t_button_callback)callback;
		break;

	case ENCODER_EVENT:
		p_encoder_callback = (t_encoder_callback)callback;
		break;

	case KNOB_EVENT:
		p_knob_callback = (t_knob_callback)callback;
		break;

	case UNDEFINED_EVENT:
		p_undefined_callback = (t_undefined_callback)callback;
		break;

	case TRIGGER_EVENT:
		p_trigger_callback = (t_trigger_callback)callback;
		break;

	case XY_PAD_EVENT:
		p_xy_pad_callback = (t_xy_pad_callback)callback;
		break;

	case PANEL_ACK_EVENT:
		p_panel_ack_callback = (t_panel_ack_callback)callback;
		break;

	case HELD_BUTTONS_EVENT:
		p_held_buttons_callback = (t_held_buttons_callback)callback;
		break;

	default:
		break;
	}
}

void svc_panel_request_buttons(void)
{

	u8 msg[5] = {0};

	msg[0] = 0x91;

	dev_mcu_tx_enqueue(msg);
}

void svc_panel_calib_xy(u32 xcal, u32 ycal)
{
	u8 msg[5];

	msg[0] = 0x85;
	msg[1] = (xcal >> 24) & 0xff;
	msg[2] = (xcal >> 16) & 0xff;
	msg[3] = (xcal >> 8) & 0xff;
	msg[4] = xcal & 0xff;

	dev_mcu_tx_enqueue(msg);

	msg[0] = 0x86;
	msg[1] = (ycal >> 24) & 0xff;
	msg[2] = (ycal >> 16) & 0xff;
	msg[3] = (ycal >> 8) & 0xff;
	msg[4] = ycal & 0xff;

	dev_mcu_tx_enqueue(msg);
}

void svc_panel_set_trigger_mode(u8 mode)
{
	u8 msg[5] = {0};

	if (mode != 0) {
		mode = 1;
	}

	msg[0] = 0x84;
	msg[1] = mode;

	dev_mcu_tx_enqueue(msg);
}

/*----- Static function implementations ------------------------------*/

#define PANEL_INIT_TIMEOUT_MS 100

static bool _panel_init(void)
{
	static bool s_init_logged;
#ifdef FREETRIBE_FREERTOS
	static bool s_no_ack_logged;
#endif

	if (!s_init_logged) {
		knl_sdlog_line("panel", "init_start");
		s_init_logged = true;
	}

	dev_mcu_init();

	u8 panel_msg[5] = {0};

	// Send initial message to MCU.
	panel_msg[0] = 0x80;

	dev_mcu_tx_enqueue(panel_msg);

#ifdef FREETRIBE_FREERTOS
	/* This runs in the panel task, above the user loop: spinning here for
	 * an MCU that never answers would stop the display and the product
	 * loop too, with no way to see why. Give the MCU 100 ms and report. */
	for (u32 waited = 0; waited < PANEL_INIT_TIMEOUT_MS; waited++) {

		if (dev_mcu_rx_dequeue(panel_msg)) {
			_panel_parse(panel_msg);
			knl_sdlog_line("panel", "ack");
			s_no_ack_logged = false;
			return true;
		}

		vTaskDelay(pdMS_TO_TICKS(1));
	}

	DLOG("panel MCU did not answer in %u ms", PANEL_INIT_TIMEOUT_MS);
	if (!s_no_ack_logged) {
		knl_sdlog_line("panel", "no_ack");
		s_no_ack_logged = true;
	}

	return false;
#else
	// Block until MCU acknowledges.
	// System is not useful without MCU running.
	while (!dev_mcu_rx_dequeue(panel_msg)) {
		;
	}

	_panel_parse(panel_msg);

	return true;
#endif
}

static bool _panel_parse(u8 *msg)
{
	t_panel_user_event event = {0};
	static u32 held_buttons[2];
	u32 version;

	DLOG("_panel_parse: %u, %u, %u, %u, %u",
	     (unsigned int)msg[0],
	     (unsigned int)msg[1],
	     (unsigned int)msg[2],
	     (unsigned int)msg[3],
	     (unsigned int)msg[4]);

	switch (msg[0]) {

	case BUTTON_EVENT:
		if (p_button_callback != NULL) {
			event.event = BUTTON_EVENT;
			event.value0 = msg[1];
			event.value1 = (bool)msg[2];
			_panel_post_user_event(&event);
		}
		break;

	case ENCODER_EVENT:
		if (p_encoder_callback != NULL) {
			event.event = ENCODER_EVENT;
			event.value0 = msg[1];
			event.value1 = msg[3];
			_panel_post_user_event(&event);
		}
		break;

	case KNOB_EVENT:
		// In continuous mode, trigger pads use KNOB_EVENT message ID.
		if (msg[1] >= 0x11) {
			if (p_trigger_callback != NULL) {
				event.event = TRIGGER_EVENT;
				event.value0 = msg[1];
				event.value1 = msg[3];
				event.value2 = (bool)msg[4];
				_panel_post_user_event(&event);
			}

		} else {
			if (p_knob_callback != NULL) {
				event.event = KNOB_EVENT;
				event.value0 = msg[1];
				event.value1 = msg[3];
				_panel_post_user_event(&event);
			}
		}
		break;

	case UNDEFINED_EVENT:
		if (p_undefined_callback != NULL) {
			event.event = UNDEFINED_EVENT;
			_panel_post_user_event(&event);
		}
		break;

	case TRIGGER_EVENT:
		if (p_trigger_callback != NULL) {
			event.event = TRIGGER_EVENT;
			event.value0 = msg[1];
			event.value1 = msg[3];
			event.value2 = (bool)msg[4];
			_panel_post_user_event(&event);
		}
		break;

	case XY_PAD_EVENT:
		if (p_xy_pad_callback != NULL) {
			event.event = XY_PAD_EVENT;
			event.value0 = msg[1] << 8 | msg[2];
			event.value1 = msg[3] << 8 | msg[4];
			_panel_post_user_event(&event);
		}
		break;

	case MSG_ID_ACK:
		/// TODO: Is this actually version number?
		version = msg[1] << 0x18 | msg[2] << 0x10 | msg[3] << 0x8 | msg[4];

		if (p_panel_ack_callback != NULL) {
			event.event = PANEL_ACK_EVENT;
			event.value0 = version;
			_panel_post_user_event(&event);
		}
		break;

	case MSG_ID_BUTTONS_LSW:
		held_buttons[0] =
			msg[1] << 0x18 | msg[2] << 0x10 | msg[3] << 0x8 | msg[4];
		// Callback not triggered until MSW received.
		break;

	case MSG_ID_BUTTONS_MSW:
		held_buttons[1] =
			msg[1] << 0x18 | msg[2] << 0x10 | msg[3] << 0x8 | msg[4];

		if (p_held_buttons_callback != NULL) {
			event.event = HELD_BUTTONS_EVENT;
			event.value0 = held_buttons[0];
			event.value1 = held_buttons[1];
			_panel_post_user_event(&event);
		}

		/// TODO: Clear state?
		// held_buttons[0] = 0;
		// held_buttons[1] = 0;

		break;

	default:
		/// TODO: Handle unknown msg_id.
		DLOG("Unknown msg_id");
		return false;
	}

	return true;
}

static void _panel_dispatch_event(const t_panel_user_event *event)
{
	switch (event->event) {

	case BUTTON_EVENT:
		if (p_button_callback != NULL) {
			p_button_callback((u8)event->value0, (bool)event->value1);
		}
		break;

	case ENCODER_EVENT:
		if (p_encoder_callback != NULL) {
			p_encoder_callback((u8)event->value0,
							   (s8)event->value1);
		}
		break;

	case KNOB_EVENT:
		if (p_knob_callback != NULL) {
			p_knob_callback((u8)event->value0, (u8)event->value1);
		}
		break;

	case UNDEFINED_EVENT:
		if (p_undefined_callback != NULL) {
			p_undefined_callback();
		}
		break;

	case TRIGGER_EVENT:
		if (p_trigger_callback != NULL) {
			p_trigger_callback((u8)event->value0,
							   (u8)event->value1,
							   (bool)event->value2);
		}
		break;

	case XY_PAD_EVENT:
		if (p_xy_pad_callback != NULL) {
			p_xy_pad_callback(event->value0, event->value1);
		}
		break;

	case PANEL_ACK_EVENT:
		if (p_panel_ack_callback != NULL) {
			p_panel_ack_callback(event->value0);
		}
		break;

	case HELD_BUTTONS_EVENT:
		if (p_held_buttons_callback != NULL) {
			u32 held_buttons[2] = {event->value0, event->value1};
			p_held_buttons_callback(held_buttons);
		}
		break;

	default:
		break;
	}
}

#ifdef FREETRIBE_FREERTOS
static void _panel_user_event_dispatch(const void *payload)
{

	_panel_dispatch_event((const t_panel_user_event *)payload);
}

static void _panel_post_user_event(const t_panel_user_event *event)
{

	(void)knl_post_user_event(_panel_user_event_dispatch, event,
							  sizeof(*event));
}
#else
static void _panel_post_user_event(const t_panel_user_event *event)
{

	_panel_dispatch_event(event);
}
#endif

/*----- End of file --------------------------------------------------*/
