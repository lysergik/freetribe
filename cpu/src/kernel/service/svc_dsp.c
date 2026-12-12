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
 * @file    svc_dsp.c
 *
 * @brief   Interface to Blackfin DSP.
 */

/*----- Includes -----------------------------------------------------*/

#include "ft.h"

#include "ft_error.h"
#include "ring_buffer.h"

#include <FreeRTOS.h>
#include <task.h>

#include "dev_dsp.h"
#include "dev_dsp_boot.h"
#include "dev_dsp_guard.h"
#include "dev_dsp_ipc.h"

#include "fatal_error.h"

#include "dev_delay.h"
#include "svc_debug.h"
#include "svc_dsp.h"
#include "knl_bootlog.h"
#include "knl_sdlog.h"

#include "knl_tasks.h"
#include "bfin_ldr.h"
#include "bfin_ldr_fallback.h"

/*----- Macros -------------------------------------------------------*/

#define MSG_START 0xf0

/* A DSP reply is a handful of bytes over the SPI link: 100 ms is a hundred
 * times what the protocol needs, and short enough that a dead DSP is noticed
 * well before a queued transfer could fill the in-flight ring. */
#define DSP_RESPONSE_TIMEOUT_MS 100

/* A DSP that has not announced itself this long after boot is not going to.
 * Retry the reset and the loader a few times before showing a panic. */
#define DSP_READY_TIMEOUT_MS 500
#define DSP_BOOT_ATTEMPTS 3

_Static_assert(configTICK_RATE_HZ == 1000,
               "the DSP timeout reads milliseconds straight from the tick");

/*----- Typedefs -----------------------------------------------------*/

typedef enum {
	STATE_INIT,
	STATE_ASSERT_RESET,
	STATE_RELEASE_RESET,
	STATE_BOOT,
	STATE_CHECK_READY,
	STATE_WAIT_READY,
	STATE_RUN,
	STATE_ERROR
} t_dsp_task_state;

typedef enum {
	PARSE_START,
	PARSE_MSG_TYPE,
	PARSE_MSG_ID,
	PARSE_PAYLOAD_LENGTH,
	PARSE_PAYLOAD
} t_msg_parse_state;

/*----- Static variable definitions ----------------------------------*/

/* Replies that are expected and have not arrived, with the deadline of the
 * oldest request. */
static t_dsp_guard g_response_guard;

static volatile bool g_dsp_ready = false;

/* Sticky reason the DSP is not running, readable from any task that can
 * report it. The DSP task traps on the same value, so the panel shows it. */
static volatile t_dsp_fault g_dsp_fault = DSP_FAULT_NONE;

static TaskHandle_t g_dsp_ready_wait_task = NULL;

static t_dsp_boot g_boot;

/* The boot frame parser. File scope so every attempt can reset it: a frame
 * cut short by a reset must not shift the next attempt's bytes. */
static t_msg_parse_state g_parse_state = PARSE_START;
static u8 g_parse_type;
static u8 g_parse_id;
static u8 g_parse_length;
static u8 g_parse_payload[0xff];
static u8 g_parse_count;

/* The fallback is a second image and a second boot attempt. It runs once:
 * a fallback that also fails must not loop, and the fatal screen names both
 * reasons. */
static bool g_fallback_used;
static bool g_fallback_active;
static t_dsp_fault g_primary_fault;

/* The profile is requested once per boot, after the engine is ready. */
static bool g_profile_requested = false;

typedef void (*t_module_param_value_callback)(u16 module_id,
                                              u16 param_index,
                                              s32 param_value);
typedef void (*t_system_port_state_callback)(u16 port_f, u16 port_g,
                                             u16 port_h);
typedef void (*t_system_profile_callback)(u32 period, u32 cycles);

typedef struct {
	u16 module_id;
	u16 param_index;
	s32 param_value;
} t_dsp_module_param_event;

typedef struct {
	u16 port_f;
	u16 port_g;
	u16 port_h;
} t_dsp_port_state_event;

typedef struct {
	u32 period;
	u32 cycles;
} t_dsp_profile_event;

static t_module_param_value_callback p_module_param_value_callback;
static t_system_port_state_callback p_system_port_state_callback;
static t_system_profile_callback p_system_profile_callback;

/*----- Extern variable definitions ----------------------------------*/

/*----- Static function prototypes -----------------------------------*/

static bool _dsp_boot(void);
static void _dsp_receive(u8 byte);
static void _dsp_parser_reset(void);
static void _dsp_check_ready(void);
static bool _dsp_try_fallback(const char *reason);
static void _dsp_poll_rx(void);
static u32 _now_ms(void);

static void _dsp_response_required(void);
static void _dsp_response_received(void);
static void _dsp_signal_ready(void);
static void _dsp_signal_fault(t_dsp_fault fault);

static void _transmit_message(u8 msg_type, u8 msg_id,
							  u8 *payload, u8 length);

static void _handle_message(u8 msg_type, u8 msg_id, u8 *payload, u8 length);

static bool _handle_module_message(u8 msg_id, u8 *payload, u8 length);
static bool _handle_system_message(u8 msg_id, u8 *payload, u8 length);
static bool _handle_module_param_value(u8 *payload, u8 length);
static bool _handle_system_port_state(u8 *payload, u8 length);
static bool _handle_system_ready(u8 *payload, u8 length);

static bool _handle_system_profile(u8 *payload, u8 length);
static void _dispatch_module_param_value(const void *payload);
static void _dispatch_system_port_state(const void *payload);
static void _dispatch_system_profile(const void *payload);

void _register_module_callback(u8 msg_id, void *callback);
void _register_system_callback(u8 msg_id, void *callback);

/*----- Extern function implementations ------------------------------*/

void svc_dsp_task(void *param)
{
	(void)param;

	DLOG("dsp task running");
	knl_boot_log_stage(KNL_BOOT_DSP, true, "task");
	knl_sdlog_line("dsp", "task");
	svc_debug_log("boot dsp: ok");

#ifdef FREETRIBE_EMULATOR
	/* The emulator has no Blackfin image. Pretend the boot handshake
	 * completed and keep the task off the IPC path. */
	g_dsp_ready = true;
	while (true) {
		vTaskDelay(pdMS_TO_TICKS(100));
	}
#else
	while (true) {

		/* Callbacks the Host DMA interrupt queued, run here in task context
		 * so they can block on a mutex or post to a queue. */
		(void)dev_dsp_ipc_poll();

		svc_dsp_process();

		vTaskDelay(pdMS_TO_TICKS(5));
	}
#endif
}

void svc_dsp_process(void)
{
	static t_dsp_task_state state = STATE_INIT;
	static bool s_fault_logged;

	static t_delay_state reset_delay;

	/* A request the DSP never answered would keep its transfer in the
	 * driver's in-flight ring until the ring filled. The guard's deadline is
	 * where the waiting ends: abort fails everything outstanding with
	 * IPC_FAILED and re-arms the bus, and the next request starts clean. */
	if (dev_dsp_guard_overrun(&g_response_guard, _now_ms())) {
		(void)dev_dsp_ipc_abort();
	}

	switch (state) {

	case STATE_INIT:
		dev_dsp_init();
		dev_dsp_boot_init(&g_boot, DSP_BOOT_ATTEMPTS,
		                  DSP_READY_TIMEOUT_MS);
		g_dsp_fault = DSP_FAULT_NONE;
		g_fallback_used = false;
		g_fallback_active = false;
		g_primary_fault = DSP_FAULT_NONE;
		s_fault_logged = false;
		knl_sdlog_line("dsp", "init");
		svc_debug_log("eos dsp boot");
		state = STATE_ASSERT_RESET;
		break;

	case STATE_ASSERT_RESET:
		/* A ready message from the previous attempt is stale once the DSP
		 * goes back into reset; drop it with the receive ring. */
		knl_sdlog_line("dsp", "reset");
		g_dsp_ready = false;
		_dsp_parser_reset();
		g_profile_requested = false;
		g_dsp_fault = DSP_FAULT_NONE;
		dev_dsp_init();
		dev_dsp_reset(true);
		dev_delay_start(&reset_delay, 2100);
		state = STATE_RELEASE_RESET;
		break;

	case STATE_RELEASE_RESET:
		// Hold in reset for 2.1 ms.
		if (dev_delay_us(&reset_delay)) {
			dev_dsp_reset(false);
			dev_delay_start(&reset_delay, 1000);
			state = STATE_BOOT;
		}
		break;

	case STATE_BOOT:
		// Wait 1 ms after reset released.
		if (dev_delay_us(&reset_delay)) {

			if (dev_dsp_boot_attempt(&g_boot, _dsp_boot(), _now_ms()) ==
			    DSP_BOOT_FAULT) {
				if (_dsp_try_fallback(
				        dev_dsp_fault_name(g_boot.fault))) {
					state = STATE_ASSERT_RESET;
					break;
				}
				state = STATE_ERROR;
				break;
			}

			state = STATE_CHECK_READY;
		}
		break;

	case STATE_CHECK_READY:
		_dsp_check_ready();
		state = STATE_WAIT_READY;
		break;

	case STATE_WAIT_READY:

		/* The DSP announces itself on the boot SPI; the CPU has to
		 * clock the reply in before the ready flag can change. */
		_dsp_poll_rx();

		if (g_dsp_ready) {
			state = STATE_RUN;
			break;
		}

		switch (dev_dsp_boot_poll(&g_boot, _now_ms())) {

		case DSP_BOOT_RETRY:
			state = STATE_ASSERT_RESET;
			break;

		case DSP_BOOT_FAULT:
			if (_dsp_try_fallback(
			        dev_dsp_fault_name(g_boot.fault))) {
				state = STATE_ASSERT_RESET;
				break;
			}
			state = STATE_ERROR;
			break;

		default:
			break;
		}
		break;

	case STATE_RUN:
		if (g_boot.fault != DSP_FAULT_NONE) {
			if (_dsp_try_fallback(
			        dev_dsp_fault_name(g_boot.fault))) {
				state = STATE_ASSERT_RESET;
				break;
			}
			state = STATE_ERROR;
			break;
		}

		if (!g_profile_requested) {
			g_profile_requested = true;
			svc_dsp_get_profile();
		}
		_dsp_poll_rx();
		break;

	case STATE_ERROR:
	default:
		/* The reason is on the panel: the fatal screen shows the
		 * message, and any task can read g_dsp_fault. When a fallback
		 * ran, both reasons are named so the next build knows which
		 * image failed and why. */
		if (g_boot.fault == DSP_FAULT_VERSION) {
			DLOG("dsp fault: protocol %u, need %u",
			     (unsigned)g_boot.seen_version,
			     (unsigned)g_boot.expected_version);
			svc_debug_log("eos dsp protocol %u need %u",
			              (unsigned)g_boot.seen_version,
			              (unsigned)g_boot.expected_version);
		}

		if (!s_fault_logged) {
			knl_sdlog_line("dsp", dev_dsp_fault_name(g_boot.fault));
			s_fault_logged = true;
		}
		_dsp_signal_fault(g_boot.fault);

		if (g_fallback_used) {
			DLOG("dsp boot failed: primary %s; fallback %s",
			     dev_dsp_fault_name(g_primary_fault),
			     dev_dsp_fault_name(g_boot.fault));
			svc_debug_log("eos dsp failed: primary %s; fallback %s",
			              dev_dsp_fault_name(g_primary_fault),
			              dev_dsp_fault_name(g_boot.fault));
			fatal_error_impl("DSP boot failed: %s; fallback %s",
			                 dev_dsp_fault_name(g_primary_fault),
			                 dev_dsp_fault_name(g_boot.fault));
		} else {
			DLOG("dsp boot failed: %s (no fallback image)",
			     dev_dsp_fault_name(g_boot.fault));
			svc_debug_log("eos dsp failed: %s (no fallback)",
			              dev_dsp_fault_name(g_boot.fault));
			fatal_error_impl("DSP boot failed: %s",
			                 dev_dsp_fault_name(g_boot.fault));
		}
		break;
	}
}

void svc_dsp_register_callback(u8 msg_type, u8 msg_id,
                               void *callback)
{
	switch (msg_type) {

	case MSG_TYPE_MODULE:

		_register_module_callback(msg_id, callback);
		break;

	case MSG_TYPE_SYSTEM:
		_register_system_callback(msg_id, callback);
		break;

	default:
		break;
	}
}

/// TODO: Move to separate module.
void svc_dsp_set_module_param(u16 module_id, u16 param_index,
                              s32 param_value)
{
	const u8 msg_type = MSG_TYPE_MODULE;
	const u8 msg_id = MODULE_SET_PARAM_VALUE;

	/// TODO: Union struct / static allocation?
	u8 payload[] = {
		(module_id & 0xff),         (module_id >> 8) & 0xff,
		(param_index & 0xff),       (param_index >> 8) & 0xff,
		(param_value & 0xff),       (param_value >> 8) & 0xff,
		(param_value >> 16) & 0xff, (param_value >> 24) & 0xff};

	_transmit_message(msg_type, msg_id, payload, sizeof(payload));
}

void svc_dsp_get_module_param(u16 module_id, u16 param_index)
{
	const u8 msg_type = MSG_TYPE_MODULE;
	const u8 msg_id = MODULE_GET_PARAM_VALUE;

	u8 payload[] = {(module_id & 0xff), (module_id >> 8) & 0xff,
						 (param_index & 0xff), (param_index >> 8) & 0xff};

	_dsp_response_required();

	_transmit_message(msg_type, msg_id, payload, sizeof(payload));
}

/// TODO: svc_dsp_get_module_param_count
///       svc_dsp_get_module_param_name

// Request state of Port F, Port G, Port H GPIO.
void svc_dsp_get_port_state(void)
{
	const u8 msg_type = MSG_TYPE_SYSTEM;
	const u8 msg_id = SYSTEM_GET_PORT_STATE;

	_dsp_response_required();

	_transmit_message(msg_type, msg_id, NULL, 0);
}

void svc_dsp_get_profile(void)
{
	const u8 msg_type = MSG_TYPE_SYSTEM;
	const u8 msg_id = SYSTEM_GET_PROFILE;

	_dsp_response_required();

	_transmit_message(msg_type, msg_id, NULL, 0);
}

bool svc_dsp_is_ready(void)
{
	return g_dsp_ready;
}

void svc_dsp_wait_ready(void)
{
	taskENTER_CRITICAL();
	if (!g_dsp_ready) {
		g_dsp_ready_wait_task = xTaskGetCurrentTaskHandle();
	}
	taskEXIT_CRITICAL();

	while ((!g_dsp_ready) && (g_dsp_fault == DSP_FAULT_NONE)) {
		ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
	}
	g_dsp_ready_wait_task = NULL;
}

t_dsp_fault svc_dsp_fault(void)
{
	return g_dsp_fault;
}

/*----- Static function implementations ------------------------------*/

void _dsp_check_ready(void)
{
	/* The DSP sends SYSTEM_READY after its module is live. Polling is the
	 * handshake; there is no command to send on the disabled TX path. */
	_dsp_poll_rx();
}

static void _dsp_poll_rx(void)
{
	u8 dsp_byte;

	dev_dsp_spi_poll();

	while (dev_dsp_spi_rx_dequeue(&dsp_byte)) {
		_dsp_receive(dsp_byte);
	}
}

void _register_module_callback(u8 msg_id, void *callback)
{
	switch (msg_id) {

	case MODULE_PARAM_VALUE:
		p_module_param_value_callback = (t_module_param_value_callback)callback;
		break;

	default:
		break;
	}
}

void _register_system_callback(u8 msg_id, void *callback)
{
	switch (msg_id) {

	case SYSTEM_PORT_STATE:
		p_system_port_state_callback = (t_system_port_state_callback)callback;
		break;

	case SYSTEM_PROFILE:
		p_system_profile_callback = (t_system_profile_callback)callback;
		break;

	default:
		break;
	}
}

/// TODO: Return status.
static void _transmit_message(u8 msg_type, u8 msg_id,
                              u8 *payload, u8 length)
{
	//
	u8 msg_start = MSG_START;

	dev_dsp_spi_tx_enqueue(&msg_start);
	dev_dsp_spi_tx_enqueue(&msg_type);
	dev_dsp_spi_tx_enqueue(&msg_id);
	dev_dsp_spi_tx_enqueue(&length);

	while (length--) {
		dev_dsp_spi_tx_enqueue(payload++);
	}
}


static bool _dsp_boot(void)
{
	const unsigned char *image = g_fallback_active ? bfin_ldr_fallback
	                                               : bfin_ldr;
	unsigned int length = g_fallback_active ? bfin_ldr_fallback_len
	                                        : bfin_ldr_len;

	/* The boot SPI needs the ENA handshake, which is too slow for the
	 * hardware's interrupt timeout, so the loader polls it. */
	knl_sdlog_line("dsp", "boot");
	bool ok = dev_dsp_spi_boot(image, length);
	knl_sdlog_line("dsp", ok ? "boot_ok" : "boot_fail");
	return ok;
}

static bool _dsp_try_fallback(const char *reason)
{
	(void)reason; /* DLOG may compile out in the syntax build */

	if (g_fallback_used || (bfin_ldr_fallback_len == 0u)) {
		DLOG("dsp fallback: none (%s)", reason);
		svc_debug_log("eos dsp fallback: none (%s)", reason);
		return false;
	}

	g_primary_fault = g_boot.fault;
	g_fallback_used = true;
	g_fallback_active = true;
	dev_dsp_boot_fallback(&g_boot, DSP_READY_TIMEOUT_MS);

	DLOG("dsp fallback: %s, trying %u bytes", reason,
	     (unsigned)bfin_ldr_fallback_len);
	svc_debug_log("eos dsp fallback: %s (%u bytes)", reason,
	              (unsigned)bfin_ldr_fallback_len);

	return true;
}

/// TODO: Move to protocol separate module.
///          Maybe this should be userspace?
//
static void _dsp_parser_reset(void)
{
	g_parse_state = PARSE_START;
	g_parse_count = 0;
}

static void _dsp_receive(u8 byte)
{
	switch (g_parse_state) {

		/// TODO: Handshake.

	case PARSE_START:
		if (byte == MSG_START) {
			g_parse_count = 0;
			g_parse_state = PARSE_MSG_TYPE;
		}
		break;

	case PARSE_MSG_TYPE:
		g_parse_type = byte;
		g_parse_state = PARSE_MSG_ID;
		break;

	case PARSE_MSG_ID:
		g_parse_id = byte;
		g_parse_state = PARSE_PAYLOAD_LENGTH;
		break;

	case PARSE_PAYLOAD_LENGTH:
		g_parse_length = byte;
		if (g_parse_length == 0) {
			g_parse_count = 0;
			_handle_message(g_parse_type, g_parse_id, g_parse_payload,
			                g_parse_length);
			g_parse_state = PARSE_START;
		} else {
			g_parse_state = PARSE_PAYLOAD;
		}
		break;

	case PARSE_PAYLOAD:
		if (g_parse_count < g_parse_length) {
			g_parse_payload[g_parse_count] = byte;
			g_parse_count++;
		}
		if (g_parse_count >= g_parse_length) {
			g_parse_count = 0;
			_handle_message(g_parse_type, g_parse_id, g_parse_payload,
			                g_parse_length);
			g_parse_state = PARSE_START;
		}
		break;

	default:
		break;
	}
}

static void _handle_message(u8 msg_type, u8 msg_id, u8 *payload,
                            u8 length) {
	bool success = false;

	switch (msg_type) {

	case MSG_TYPE_MODULE:
		success = _handle_module_message(msg_id, payload, length);
		break;

	case MSG_TYPE_SYSTEM:
		success = _handle_system_message(msg_id, payload, length);
		break;

	default:
		break;
	}

	/* A message this build does not know is not a reason to stop the audio
	 * engine. */
	(void)success;
}

static bool _handle_module_message(u8 msg_id, u8 *payload, u8 length)
{
	bool success = false;

	switch (msg_id) {

	case MODULE_PARAM_VALUE:
		success = _handle_module_param_value(payload, length);
		break;

	default:
		break;
	}

	/// TODO: Error handling and protocol reset.
	if (success) {
		_dsp_response_received();
	}

	return success;
}

static bool _handle_system_message(u8 msg_id, u8 *payload, u8 length) {

	bool success = false;
	switch (msg_id) {
	    case SYSTEM_READY:
		success = _handle_system_ready(payload, length);
		break;
	case SYSTEM_PORT_STATE:
		success = _handle_system_port_state(payload, length);
		break;
	case SYSTEM_PROFILE:
		success = _handle_system_profile(payload, length);
		break;
	default:
		break;
	}

	/// TODO: Error handling and protocol reset.
	if (success) {
		_dsp_response_received();
	}

	return success;
}

/// TODO: Test payload length.
static bool _handle_module_param_value(u8 *payload, u8 length)
{
	t_dsp_module_param_event event;

	if (length < 8) {
		return false;
	}

	/// TODO: Union struct for message parsing.

	event.module_id = (payload[1] << 8) | payload[0];

	event.param_index = (payload[3] << 8) | payload[2];

	event.param_value = (s32)((payload[7] << 24) | (payload[6] << 16) |
	                          (payload[5] << 8) | payload[4]);

	if (p_module_param_value_callback != NULL) {
		(void)knl_post_user_event(
			_dispatch_module_param_value,
			&event,
			sizeof(event));
	}

	return true;
}

static bool _handle_system_ready(u8 *payload, u8 length)
{
	/* A DSP that sends no version is version 0, an old build, and no
	 * current CPU accepts it. */
	u16 version = (length < 2) ? 0 : (u16)((payload[1] << 8) | payload[0]);

	if (dev_dsp_boot_version(&g_boot, version) == DSP_BOOT_FAULT) {
		/* The state machine sees the sticky fault and decides whether
		 * a fallback image is left. Do not signal the fatal screen
		 * here: that would skip the fallback. */
		return false;
	}

	if (dev_dsp_boot_is_fallback(&g_boot)) {
		DLOG("dsp fallback ready");
		svc_debug_log("eos dsp fallback ready");
	}

	_dsp_signal_ready();

	return true;
}

static bool _handle_system_port_state(u8 *payload, u8 length)
{
	t_dsp_port_state_event event;

	if (length < 6) {
		return false;
	}

	event.port_f = (payload[1] << 8) | payload[0];
	event.port_g = (payload[3] << 8) | payload[2];
	event.port_h = (payload[5] << 8) | payload[4];

	if (p_system_port_state_callback != NULL) {
		(void)knl_post_user_event(
			_dispatch_system_port_state,
			&event,
			sizeof(event));
	}

	return true;
}

static bool _handle_system_profile(u8 *payload, u8 length)
{
	t_dsp_profile_event event;

	if (length < 8) {
		return false;
	}

	event.period = (payload[3] << 24 | payload[2] << 16 | payload[1] << 8 |
					payload[0]);

	event.cycles = (payload[7] << 24 | payload[6] << 16 | payload[5] << 8 |
					payload[4]);

	DLOG("dsp profile period=%u cycles=%u",
	     (unsigned)event.period, (unsigned)event.cycles);
	svc_debug_log("eos dsp profile period=%u cycles=%u",
	              (unsigned)event.period, (unsigned)event.cycles);

	if (p_system_profile_callback != NULL) {
		(void)knl_post_user_event(_dispatch_system_profile,
			&event,
			sizeof(event));
	}

	return true;
}

static void _dispatch_module_param_value(const void *payload)
{
	const t_dsp_module_param_event *event =
		(const t_dsp_module_param_event *)payload;

	if (p_module_param_value_callback != NULL) {
		p_module_param_value_callback(
			event->module_id,
			event->param_index,
			event->param_value);
	}
}

static void _dispatch_system_port_state(const void *payload)
{
	const t_dsp_port_state_event *event =
		(const t_dsp_port_state_event *)payload;

	if (p_system_port_state_callback != NULL) {
		p_system_port_state_callback
		(event->port_f, event->port_g, event->port_h);
	}
}

static void _dispatch_system_profile(const void *payload)
{
	const t_dsp_profile_event *event =
		(const t_dsp_profile_event *)payload;

	if (p_system_profile_callback != NULL) {
		p_system_profile_callback(event->period, event->cycles);
	}
}

static void _dsp_response_required(void)
{
	dev_dsp_guard_required(&g_response_guard, _now_ms(),
	                       DSP_RESPONSE_TIMEOUT_MS);
}

static void _dsp_response_received(void)
{
	dev_dsp_guard_received(&g_response_guard);
}

static u32 _now_ms(void)
{
	/* configTICK_RATE_HZ is 1000 and asserted above, so the tick count is
	 * already milliseconds. */
	return (u32)xTaskGetTickCount();
}

static void _dsp_signal_ready(void)
{
	TaskHandle_t ready_wait_task = NULL;
	bool became_ready = false;

	/* The boot policy has already checked the protocol version in
	 * _handle_system_ready; a wrong one never reaches this point. */
	taskENTER_CRITICAL();
	if (!g_dsp_ready) {
		g_dsp_ready = true;
		became_ready = true;
		ready_wait_task = g_dsp_ready_wait_task;
	}
	taskEXIT_CRITICAL();

	if (became_ready) {
		knl_sdlog_line("dsp", "ready");
		svc_debug_log("eos dsp ready");
	}

	if (ready_wait_task != NULL) {
		xTaskNotifyGive(ready_wait_task);
	}
}

static void _dsp_signal_fault(t_dsp_fault fault)
{
	TaskHandle_t ready_wait_task = NULL;

	taskENTER_CRITICAL();
	if (!g_dsp_ready) {
		g_dsp_fault = fault;
		ready_wait_task = g_dsp_ready_wait_task;
	}
	taskEXIT_CRITICAL();

	if (ready_wait_task != NULL) {
		xTaskNotifyGive(ready_wait_task);
	}
}
