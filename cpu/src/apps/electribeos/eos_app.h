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
 * @file    eos_app.h
 *
 * @brief   State and entry points the ARM application's files share.
 *
 * `electribeos.c` owns this state, runs the boot sequence and pumps the
 * loop. `eos_app_panel.c` turns panel events into UI calls and paints the
 * panel, and `eos_app_sample.c` loads WAV files into the sample arena.
 *
 * This header is private to the app directory. Nothing outside it includes
 * it, and the state stays in the product file so the split moves code
 * without changing where the app keeps its data.
 */

#ifndef EOS_APP_H
#define EOS_APP_H

/*----- Includes -----------------------------------------------------*/

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"
#include "eos_publish.h"
#include "eos_song.h"
#include "eos_screen.h"
#include "eos_ui.h"

/*----- Macros -------------------------------------------------------*/

/**
 * RAM the two history copies may use: the temporary snapshot and the copy
 * clipboard, each one `t_eos_pattern`.
 *
 * External RAM is 64 MiB (`cpu/src/kernel/kernel.lds`), so this cap is 0.3%
 * of it. A change that needs more must shrink or share the copies, not raise
 * this number without a new memory decision.
 */
#define EOS_APP_HISTORY_BUDGET (192u * 1024u)

/*----- Extern variable definitions ----------------------------------*/

/** The live pattern: what the panel edits and the DSP plays. */
extern t_eos_pattern g_pattern;

/** The song the browser chain edits and the transport follows. */
extern t_eos_song g_chain_song;

/** The publisher into the shared block. */
extern t_eos_publish g_publish;

/** The panel and sequencer layer state. */
extern t_eos_ui g_ui;

/** The visible screen and its focus stack. */
extern t_eos_screen g_screen;

/** Set when the live pattern or the layer state needs a publish. */
extern uint8_t g_dirty;

/** Set when the live pattern has edits not yet saved to a slot. */
extern uint8_t g_unsaved;

/** True between PLAY and STOP. */
extern bool g_playing;

/*----- Extern function prototypes -----------------------------------*/

/** Attach the four panel callbacks and the display pixel sink. */
void eos_app_panel_attach(void);

/** Load the last saved project, its settings and its first pattern. A
 *  missing card, pointer or project leaves the current state alone. */
void eos_app_project_restore(void);

/** Paint the LEDs and display from the current state, at most every 33 ms.
 *  `now_half_ms` is the 500 us clock count, so it wraps at 2^32, not 2^31. */
void eos_app_panel_paint(uint32_t now_half_ms);

/** Advance the song chain at a step. Returns the slot to load, or -1. */
int16_t eos_app_chain_tick(uint32_t step);

/** Import the selected part's WAV into its sample slot. */
void eos_app_sample_import(void);

/** Import one sample slot's WAV from the card. */
void eos_app_sample_import_slot(uint8_t slot);

/** Set the root note of a registered sample slot. */
bool eos_app_sample_set_root(uint8_t slot, uint8_t root);

/** Import every sample the live pattern's sampler parts name. */
void eos_app_sample_import_pattern(void);

/** Samples the last pattern import could not load, so the panel can say so. */
uint8_t eos_app_sample_missing(void);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_APP_H */
