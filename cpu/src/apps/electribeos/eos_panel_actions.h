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
 * @file    eos_panel_actions.h
 *
 * @brief   The panel routes that edit state and show a message.
 *
 * These are the real knob, storage and sample routes, with no hardware and
 * no globals. The panel callbacks call them, and the host suite calls the
 * same functions, so a test covers the code the panel runs.
 */

#ifndef EOS_PANEL_ACTIONS_H
#define EOS_PANEL_ACTIONS_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_screen.h"
#include "eos_storage.h"
#include "eos_ui.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    bool handled; ///< A route took the control.
    bool dirty;   ///< The pattern changed and must be published.
    bool master;  ///< The master effect changed; sync it now.
    bool send;    ///< Send `param` and `value` to the DSP now.
    uint16_t param;
    uint16_t value;
} t_eos_panel_edit_result;

typedef enum {
    EOS_PANEL_SAMPLE_OK = 0,
    EOS_PANEL_SAMPLE_NO_CARD,
    EOS_PANEL_SAMPLE_NO_FILE,
    EOS_PANEL_SAMPLE_BAD_WAV,
    EOS_PANEL_SAMPLE_NO_MEMORY,
    EOS_PANEL_SAMPLE_READ,
    EOS_PANEL_SAMPLE_IMPORT,
    EOS_PANEL_SAMPLE_REGISTER,
    EOS_PANEL_SAMPLE_MISSING
} eos_panel_sample_result;

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Run one knob through the step, master, lock and part routes.
 *
 * The step detail takes the first eight knobs. Otherwise the knob edits the
 * master effect while it is lit, then a focused lock, then the part. Every
 * route that changes a value shows the parameter overlay.
 */
void eos_panel_knob(t_eos_screen *screen, t_eos_ui *ui,
                    t_eos_pattern *pattern, uint8_t index, uint8_t value,
                    t_eos_panel_edit_result *out);

/**
 * @brief   Run one encoder through the oscillator, filter and mod routes.
 *
 * The encoder writes the part and shows the same page and parameter overlay
 * as a knob. An unknown encoder does nothing.
 */
void eos_panel_encoder(t_eos_screen *screen, t_eos_ui *ui,
                       t_eos_pattern *pattern, uint8_t index, uint8_t value,
                       t_eos_panel_edit_result *out);

/** Show the save or load result: a toast on success, a dialog on failure. */
void eos_panel_storage_message(t_eos_screen *screen, int result, bool save);

/** Show why the card cannot be used: no card, not FAT, or a card error. */
void eos_panel_storage_mount_message(t_eos_screen *screen,
                                     t_eos_storage_mount status);

/** Show the sample import result: a toast on success, a dialog on failure. */
void eos_panel_sample_message(t_eos_screen *screen,
                              eos_panel_sample_result result);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PANEL_ACTIONS_H */
