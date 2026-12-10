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
 * @file    eos_panel_nav.c
 *
 * @brief   The bridge between the panel layer and the screen stack.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "eos_panel_nav.h"

/*----- Extern function implementations ------------------------------*/

uint8_t eos_panel_kind_for_layer(uint8_t layer) {

    switch (layer) {

    case EOS_LAYER_PART:
        return EOS_SCREEN_PARAM;

    case EOS_LAYER_SEQUENCER:
        return EOS_SCREEN_STEPS;

    case EOS_LAYER_PATTERN:
        return EOS_SCREEN_PATTERN;

    default:
        return EOS_SCREEN_HOME;
    }
}

uint8_t eos_panel_layer_for_kind(uint8_t kind) {

    switch (kind) {

    case EOS_SCREEN_PARAM:
        return EOS_LAYER_PART;

    case EOS_SCREEN_STEPS:
    case EOS_SCREEN_STEP:
        return EOS_LAYER_SEQUENCER;

    case EOS_SCREEN_PATTERN:
        return EOS_LAYER_PATTERN;

    case EOS_SCREEN_SAMPLE:
    case EOS_SCREEN_SAMPLES:
        return EOS_LAYER_PART;

    default:
        return EOS_LAYER_PERFORM;
    }
}

void eos_panel_follow_layer(t_eos_screen *screen, uint8_t layer) {

    uint8_t kind;

    if (screen == NULL) {
        return;
    }

    /* The sample list and detail sit over the part layer, not a layer itself. */
    if ((layer == EOS_LAYER_PART) &&
        ((screen->kind == EOS_SCREEN_SAMPLES) ||
         (screen->kind == EOS_SCREEN_SAMPLE))) {
        return;
    }

    if (layer == EOS_LAYER_PERFORM) {

        while (screen->dialog_depth > 0u) {
            (void)eos_screen_dialog_answer(screen, false);
        }

        screen->dialog_open = false;

        while (screen->depth > 1u) {
            if (!eos_screen_back(screen)) {
                break;
            }
        }

        if (screen->kind != EOS_SCREEN_HOME) {
            eos_screen_set_root(screen, EOS_SCREEN_HOME);
        }
        return;
    }

    /* The step detail is part of the sequencer layer, not another push. */
    if ((layer == EOS_LAYER_SEQUENCER) &&
        (screen->kind == EOS_SCREEN_STEP)) {
        return;
    }

    kind = eos_panel_kind_for_layer(layer);

    if (screen->kind != kind) {
        eos_screen_open(screen, kind);
    }
}

bool eos_panel_button(t_eos_screen *screen, t_eos_ui *ui, uint8_t button,
                      bool state, bool *answered, bool *yes) {

    if (answered != NULL) {
        *answered = false;
    }

    if (yes != NULL) {
        *yes = false;
    }

    if ((screen == NULL) || (ui == NULL)) {
        return false;
    }

    /* A release only clears the held key. The UI ignores releases too. */
    if (!state) {
        (void)eos_screen_button(screen, button, false);
        return false;
    }

    /* A key that is still down does not act a second time. */
    if (screen->held_button == button) {
        return true;
    }

    if (screen->dialog_open) {

        /* Transport keys keep working under a prompt. */
        if ((button == EOS_BTN_PLAY) || (button == EOS_BTN_STOP)) {
            return false;
        }

        if ((button == EOS_BTN_ENTER) || (button == EOS_BTN_EXIT)) {

            bool acted = eos_screen_button(screen, button, true);

            if (acted && (answered != NULL)) {
                *answered = true;

                if (yes != NULL) {
                    *yes = (button == EOS_BTN_ENTER);
                }
            }
        }

        /* A dialog is modal: every other key is consumed. */
        return true;
    }

    /* ENTER opens the focused step and closes the detail again. */
    if ((button == EOS_BTN_ENTER) && (screen->kind == EOS_SCREEN_STEP)) {

        screen->held_button = button;

        if (eos_screen_back(screen)) {
            ui->layer = eos_panel_layer_for_kind(screen->kind);
        }

        return true;
    }

    if ((button == EOS_BTN_ENTER) && (screen->kind == EOS_SCREEN_STEPS) &&
        (ui->layer == EOS_LAYER_SEQUENCER) && (!ui->shift) &&
        ui->lock_focus && (ui->lock_step < EOS_MAX_STEPS)) {

        screen->held_button = button;
        screen->step = ui->lock_step;
        screen->focus = 0;
        eos_screen_open(screen, EOS_SCREEN_STEP);
        return true;
    }

    if ((button == EOS_BTN_EXIT) && (screen->depth > 1u)) {

        if (eos_screen_button(screen, button, true)) {
            ui->layer = eos_panel_layer_for_kind(screen->kind);

            if (screen->kind == EOS_SCREEN_HOME) {
                ui->mute_armed = false;
                ui->perform_mod = false;
            }
        }
        return true;
    }

    return false;
}

bool eos_panel_step_edit(t_eos_screen *screen, t_eos_ui *ui,
                         t_eos_pattern *pattern, uint8_t index,
                         uint8_t value) {

    if ((screen == NULL) || (ui == NULL) || (pattern == NULL) ||
        (screen->kind != EOS_SCREEN_STEP) || (index >= 8u)) {
        return false;
    }

    screen->focus = index;
    return eos_ui_step_edit(ui, pattern, screen->step, index, value);
}

bool eos_panel_step_pad(t_eos_screen *screen, t_eos_ui *ui,
                        t_eos_pattern *pattern, uint8_t pad, uint8_t vel,
                        bool state, uint8_t *note, bool *on) {

    if ((screen == NULL) || (ui == NULL) || (pattern == NULL) ||
        (note == NULL) || (on == NULL) ||
        (screen->kind != EOS_SCREEN_STEP)) {
        return false;
    }

    if (!eos_ui_key(ui, pad, state, note, on)) {
        return false;
    }

    if (state && (*on)) {

        if (!eos_ui_write_step(ui, pattern, screen->step, *note,
                               (vel == 0u) ? 100u : vel)) {
            return false;
        }

        ui->lock_focus = true;
        ui->lock_step = screen->step;
    }

    return true;
}

/*----- End of file --------------------------------------------------*/
