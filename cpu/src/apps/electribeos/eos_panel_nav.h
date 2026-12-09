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
 * @file    eos_panel_nav.h
 *
 * @brief   The bridge between the panel layer and the screen stack.
 *
 * The panel layer says what the pads and knobs edit. The screen stack says
 * what the display shows and how EXIT backs out. This module keeps the two
 * in step and is free of hardware, so the host suite can test the mapping.
 */

#ifndef EOS_PANEL_NAV_H
#define EOS_PANEL_NAV_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_screen.h"
#include "eos_ui.h"

/*----- Extern function prototypes -----------------------------------*/

/** The screen that belongs to a panel layer. */
uint8_t eos_panel_kind_for_layer(uint8_t layer);

/** The panel layer that belongs to a screen. */
uint8_t eos_panel_layer_for_kind(uint8_t kind);

/**
 * @brief   Push the screen for a new layer, or back out to home.
 *
 * PERFORM returns to HOME and clears the stack. A part, sequencer or
 * pattern layer pushes its screen, so EXIT can return to the previous one.
 */
void eos_panel_follow_layer(t_eos_screen *screen, uint8_t layer);

/**
 * @brief   Give EXIT and dialog keys to the screen first.
 *
 * A dialog takes ENTER or EXIT and consumes every other key. EXIT above the
 * root pops one screen and moves the panel layer with it. A held key acts
 * once.
 *
 * @param[out] answered  true when this press answered a dialog.
 * @param[out] yes       true for ENTER, false for EXIT.
 * @return  true when the screen consumed the key.
 */
bool eos_panel_button(t_eos_screen *screen, t_eos_ui *ui, uint8_t button,
                      bool state, bool *answered, bool *yes);

/** Edit one of the eight step detail fields; focus its column. */
bool eos_panel_step_edit(t_eos_screen *screen, t_eos_ui *ui,
                         t_eos_pattern *pattern, uint8_t index,
                         uint8_t value);

/**
 * @brief   Give a pad to the step detail as a note.
 *
 * A press writes the note to the detail step and focuses it. A release only
 * reports the note, so the caller can stop the audition. Returns false when
 * the pad is not a note key.
 */
bool eos_panel_step_pad(t_eos_screen *screen, t_eos_ui *ui,
                        t_eos_pattern *pattern, uint8_t pad, uint8_t vel,
                        bool state, uint8_t *note, bool *on);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PANEL_NAV_H */
