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
 * @file    eos_app_midi.c
 *
 * @brief   Feed parsed MIDI control changes into the live pattern.
 */

/*----- Includes -----------------------------------------------------*/

#include "freetribe.h"

#include "eos_app.h"
#include "eos_app_midi.h"
#include "eos_midi.h"
#include "eos_midi_clock.h"
#include "eos_param.h"
#include "eos_publish.h"
#include "eos_storage_fatfs.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_MIDI_START 0xfau
#define EOS_MIDI_STOP 0xfcu
#define EOS_MIDI_CLOCK 0xf8u

/*----- Static variable definitions ----------------------------------*/

static t_eos_midi_input g_midi;
static t_eos_midi_clock g_clock;
static t_eos_midi_clock_out g_clock_out;
static t_eos_midi_clock_source g_clock_source = EOS_MIDI_CLOCK_SOURCE_INTERNAL;
static bool g_clock_send;

/*----- Static function prototypes -----------------------------------*/

static uint8_t _selected_part(void);
static void _changed(void *ctx, uint16_t param, uint16_t value);
static void _control_change(char chan, char data1, char data2);
static void _program_change(char chan, char data1, char data2);
static void _clock_tick(char chan, char data1, char data2);
static void _clock_start(char chan, char data1, char data2);
static void _clock_continue(char chan, char data1, char data2);
static void _clock_stop(char chan, char data1, char data2);

/*----- Extern function implementations ------------------------------*/

void eos_app_midi_attach(void) {

    eos_midi_init(&g_midi, NULL, 0u);
    eos_midi_set_change(&g_midi, _changed, NULL);
    eos_midi_clock_init(&g_clock);
    eos_midi_clock_out_init(&g_clock_out, g_pattern.bpm);
    g_clock_source = EOS_MIDI_CLOCK_SOURCE_INTERNAL;
    g_clock_send = false;

    ft_register_midi_callback(EVT_CHAN_CONTROL_CHANGE, _control_change);
    ft_register_midi_callback(EVT_CHAN_PROGRAM_CHANGE, _program_change);
    ft_register_midi_callback(EVT_SYS_REALTIME_TIMING_CLOCK, _clock_tick);
    ft_register_midi_callback(EVT_SYS_REALTIME_SEQ_START, _clock_start);
    ft_register_midi_callback(EVT_SYS_REALTIME_SEQ_CONTINUE, _clock_continue);
    ft_register_midi_callback(EVT_SYS_REALTIME_SEQ_STOP, _clock_stop);
}

void eos_app_midi_set_clock_source(t_eos_midi_clock_source source) {

    g_clock_source = (source == EOS_MIDI_CLOCK_SOURCE_EXTERNAL)
                         ? EOS_MIDI_CLOCK_SOURCE_EXTERNAL
                         : EOS_MIDI_CLOCK_SOURCE_INTERNAL;
    eos_midi_clock_init(&g_clock);
}

t_eos_midi_clock_source eos_app_midi_clock_source(void) {

    return g_clock_source;
}

void eos_app_midi_set_clock_send(bool enabled) {

    g_clock_send = enabled;
}

bool eos_app_midi_clock_send(void) {

    return g_clock_send;
}

void eos_app_midi_tick(uint32_t now_half_ms) {

    uint8_t ticks;

    if (!g_clock_send || (g_clock_source != EOS_MIDI_CLOCK_SOURCE_INTERNAL) ||
        !g_playing) {

        if (eos_midi_clock_out_running(&g_clock_out)) {
            eos_midi_clock_out_stop(&g_clock_out);
            ft_send_midi_byte((char)EOS_MIDI_STOP);
        }

        return;
    }

    eos_midi_clock_out_set_bpm(&g_clock_out, g_pattern.bpm);

    if (!eos_midi_clock_out_running(&g_clock_out)) {
        eos_midi_clock_out_start(&g_clock_out, now_half_ms);
        ft_send_midi_byte((char)EOS_MIDI_START);
        return;
    }

    ticks = eos_midi_clock_out_tick(&g_clock_out, now_half_ms);

    while (ticks > 0u) {
        ft_send_midi_byte((char)EOS_MIDI_CLOCK);
        ticks--;
    }
}

/*----- Static function implementations ------------------------------*/

static uint8_t _selected_part(void) {

    uint8_t part = g_ui.part;

    return (part < EOS_PART_COUNT) ? part : 0u;
}

/** The router has written the selected part; publish the new parameters. */
static void _changed(void *ctx, uint16_t param, uint16_t value) {

    (void)ctx;
    (void)param;
    (void)value;

    g_dirty = 1;
    g_unsaved = 1;

    eos_publish_params(&g_publish, &g_pattern);
}

/**
 * The MIDI task posts this callback to the user task, so the write and the
 * publish run in the one task that owns the pattern.
 */
static void _control_change(char chan, char data1, char data2) {

    uint8_t part = _selected_part();

    g_midi.target = &g_pattern.part[part];
    eos_midi_set_channel(&g_midi, g_pattern.part[part].midi_ch);

    (void)eos_midi_receive_cc(&g_midi, (uint8_t)chan, (uint8_t)data1,
                              (uint8_t)data2);
}

/**
 * External clock owns the live tempo and transport. The pattern is not
 * marked dirty: following a clock is a performance state, not an edit.
 */
static void _clock_tick(char chan, char data1, char data2) {

    uint16_t bpm;

    (void)chan;
    (void)data1;
    (void)data2;

    if (g_clock_source != EOS_MIDI_CLOCK_SOURCE_EXTERNAL) {
        return;
    }

    eos_midi_clock_tick(&g_clock, clock_get() / 2u);
    bpm = eos_midi_clock_bpm(&g_clock);

    if (bpm != 0u) {
        g_pattern.bpm = bpm;
    }
}

static void _clock_start(char chan, char data1, char data2) {

    (void)chan;
    (void)data1;
    (void)data2;

    if (g_clock_source != EOS_MIDI_CLOCK_SOURCE_EXTERNAL) {
        return;
    }

    eos_midi_clock_start(&g_clock);
    g_playing = true;
}

static void _clock_continue(char chan, char data1, char data2) {

    (void)chan;
    (void)data1;
    (void)data2;

    if (g_clock_source != EOS_MIDI_CLOCK_SOURCE_EXTERNAL) {
        return;
    }

    eos_midi_clock_continue(&g_clock);
    g_playing = true;
}

static void _clock_stop(char chan, char data1, char data2) {

    (void)chan;
    (void)data1;
    (void)data2;

    if (g_clock_source != EOS_MIDI_CLOCK_SOURCE_EXTERNAL) {
        return;
    }

    eos_midi_clock_stop(&g_clock);
    g_playing = false;
}

/**
 * Program change uses the bank from the last CC 0 and a 1-based program
 * number: bank 0, program 1 is pattern slot 0.
 */
static void _program_change(char chan, char data1, char data2) {

    const t_eos_storage *storage;
    uint8_t part = _selected_part();
    uint8_t program = (uint8_t)data1 & 0x7fu;
    uint8_t slot;

    (void)data2;

    eos_midi_set_channel(&g_midi, g_pattern.part[part].midi_ch);

    if (((uint8_t)chan != g_midi.channel) || (program == 0u) ||
        (program > 16u)) {
        return;
    }

    slot = (uint8_t)((g_midi.bank * 16u) + (program - 1u));
    storage = eos_storage_fatfs();

    if ((storage == NULL) ||
        (eos_storage_load_pattern(storage, 0, slot, &g_pattern) != 0)) {
        return;
    }

    g_dirty = 1;
    g_unsaved = 0;
    eos_app_sample_import_pattern();
}

/*----- End of file --------------------------------------------------*/
