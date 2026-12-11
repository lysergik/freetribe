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
#include "eos_param.h"
#include "eos_publish.h"

/*----- Static variable definitions ----------------------------------*/

static t_eos_midi_input g_midi;

/*----- Static function prototypes -----------------------------------*/

static void _changed(void *ctx, uint16_t param, uint16_t value);
static void _control_change(char chan, char data1, char data2);

/*----- Extern function implementations ------------------------------*/

void eos_app_midi_attach(void) {

    eos_midi_init(&g_midi, NULL, 0u);
    eos_midi_set_change(&g_midi, _changed, NULL);

    ft_register_midi_callback(EVT_CHAN_CONTROL_CHANGE, _control_change);
}

/*----- Static function implementations ------------------------------*/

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

    uint8_t part = g_ui.part;

    if (part >= EOS_PART_COUNT) {
        part = 0u;
    }

    g_midi.target = &g_pattern.part[part];
    eos_midi_set_channel(&g_midi, g_pattern.part[part].midi_ch);

    (void)eos_midi_receive_cc(&g_midi, (uint8_t)chan, (uint8_t)data1,
                              (uint8_t)data2);
}

/*----- End of file --------------------------------------------------*/
