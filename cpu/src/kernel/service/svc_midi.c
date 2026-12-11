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
 * @file    svc_midi.c
 *
 * @brief   Functions to transmit and receive MIDI messages.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"


#include <midi_fsm.h>
#include <FreeRTOS.h>
#include <task.h>

#include "dev_trs.h"

#include "svc_debug.h"
#include "svc_midi.h"


/*----- Macros -------------------------------------------------------*/

/*----- Typedefs -----------------------------------------------------*/

typedef enum { STATE_INIT, STATE_RUN, STATE_ERROR } t_midi_task_state;

/*----- Static variable definitions ----------------------------------*/

static TaskHandle_t g_midi_task_handle = NULL;
static bool g_midi_ready;

/*----- Extern variable definitions ----------------------------------*/

/*----- Static function prototypes -----------------------------------*/

static bool _midi_init(void);
static void _midi_out(u8 midi_byte);
static void _midi_rx_notify_from_isr(void);
static void _sysex_callback(char *msg, unsigned long length);

/*----- Extern function implementations ------------------------------*/

void svc_midi_task(void *param)
{
	(void)param;

	svc_debug_init();
	g_midi_task_handle = xTaskGetCurrentTaskHandle();
	dev_trs_register_rx_callback(_midi_rx_notify_from_isr);

	while (true) {
		svc_midi_process();
		if (g_midi_ready) {
			(void)svc_debug_process(svc_midi_send_string);
		}
		(void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
	}
}

void svc_midi_process(void)
{

	static t_midi_task_state state = STATE_INIT;

	u8 midi_byte = 0;

	switch (state) {

	// Initialise MIDI task.
	case STATE_INIT:
		if (_midi_init()) {
			state = STATE_RUN;
		}
		// Remain in INIT state until initialisation successful.
		break;

	case STATE_RUN:
		// Fetch and parse queued MIDI bytes.
		while (dev_trs_rx_dequeue(&midi_byte)) {
			midi_receive_byte(midi_byte);
		}
		// No error if MIDI message not available.
		break;

	case STATE_ERROR:
	default:
		PANIC(PANIC_UNHANDLED_STATE);
		break;
	}
}

/// TODO: Abstract this to separate library.
///          Functions returning messages.
/// TODO: Running status, only send changes.
void svc_midi_send_note_on(char chan, char note, char vel)
{
	_midi_out(0x90 | chan);
	_midi_out(note);
	_midi_out(vel);
}

void svc_midi_send_note_off(char chan, char note, char vel)
{
	_midi_out(0x80 | chan);
	_midi_out(note);
	_midi_out(vel);
}

void svc_midi_send_cc(u8 chan, u8 idx, u8 val)
{

	_midi_out(0xb0 | chan);
	_midi_out(idx);
	_midi_out(val);
}

void svc_midi_send_string(const char *text)
{

	_midi_out(0xf0);

	while (*text) {
		_midi_out(*text++);
	}

	_midi_out(0xf7);
}

/// TODO: Refactor svc_midi_send_sysex.
//
void sysex_response(u8 msg_id)
{
	_midi_out(0xf0);

	_midi_out(msg_id);

	_midi_out(0xf7);
}

void svc_midi_send_byte(u8 byte)
{ _midi_out(byte); }

/*----- Static function implementations ------------------------------*/

static bool _midi_init(void)
{
	if (midi_init_fsm() != MIDI_FSM_OK) {
		return false;
	}
	dev_trs_init();
	midi_register_sysex_handler(_sysex_callback);
	g_midi_ready = true;
	
	// Do any other initialisation.

	return true;
}

static void _sysex_callback(char *msg, unsigned long length)
{
	(void)sysex_parse((u8 *)msg, (u32)length);
}

static void _midi_out(u8 midi_byte)
{

	/// TODO: Refactor to use returned error code.
	//
	dev_trs_tx_enqueue(&midi_byte);
}

static void _midi_rx_notify_from_isr(void)
{

	if (g_midi_task_handle != NULL) {
		BaseType_t high_prio_task_woken = pdFALSE;
		vTaskNotifyGiveFromISR(g_midi_task_handle, &high_prio_task_woken);
	}
}

/*----- End of file --------------------------------------------------*/
