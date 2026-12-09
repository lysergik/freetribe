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
 * @file    test_step.c
 *
 * @brief   The eight step detail fields and their ranges.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

/*----- Extern function implementations ------------------------------*/

void run_step(void) {

    t_eos_pattern pattern;
    t_eos_ui ui;
    t_eos_step *step;

    eos_patch_defaults(&pattern);
    eos_ui_init(&ui);

    step = &pattern.pattern[0].steps[4];
    step->lock_count = 1;
    step->locks[0].param = EOS_P_CUTOFF;
    step->locks[0].value = 512;

    /* Note: zero is OFF, one to 255 covers C0..G10. */
    check(eos_ui_step_edit(&ui, &pattern, 4, 0, 255),
          "the note field takes a value", __LINE__);
    check(step->note == 127, "the top knob value is G10", __LINE__);
    check((step->flags & EOS_STEP_ACTIVE) != 0,
          "a note starts the step", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 0, 128),
          "the note field takes a middle value", __LINE__);
    check(step->note == 63, "the middle knob value is D#4", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 0, 1),
          "the low note value is the bottom note", __LINE__);
    check(step->note == 0, "the bottom note is reachable", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 0, 0),
          "zero is a note value", __LINE__);
    check(step->note == EOS_DSP_NO_NOTE, "zero turns the note off",
          __LINE__);
    check((step->flags & EOS_STEP_ACTIVE) == 0,
          "an OFF step does not fire", __LINE__);

    /* Velocity 1..127 and gate 1..255. */
    check(eos_ui_step_edit(&ui, &pattern, 4, 1, 0),
          "the velocity field takes a value", __LINE__);
    check(step->vel == 1, "the lowest velocity is one", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 1, 255),
          "the top velocity is 127", __LINE__);
    check(step->vel == 127, "the velocity reaches 127", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 2, 0),
          "the gate field takes a value", __LINE__);
    check(step->gate == 1, "the lowest gate is one", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 2, 255),
          "the top gate is 255", __LINE__);
    check(step->gate == 255, "the gate reaches 255", __LINE__);

    /* Probability 0..127 and ratchet 1..4. */
    check(eos_ui_step_edit(&ui, &pattern, 4, 3, 255),
          "the probability field takes a value", __LINE__);
    check(step->prob == 127, "the top probability is 127", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 3, 0),
          "probability can be zero", __LINE__);
    check(step->prob == 0, "zero probability is kept", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 4, 255),
          "the ratchet field takes a value", __LINE__);
    check(step->ratchet == 4, "the top ratchet is four", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 4, 0),
          "the low ratchet is one", __LINE__);
    check(step->ratchet == 1, "a ratchet never reaches zero", __LINE__);

    /* Micro timing is -24..+24. */
    check(eos_ui_step_edit(&ui, &pattern, 4, 5, 0),
          "the micro field takes a value", __LINE__);
    check(step->micro == -24, "the low micro is -24", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 5, 128),
          "the middle micro is zero", __LINE__);
    check(step->micro == 0, "the middle micro is in time", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 5, 255),
          "the top micro is +24", __LINE__);
    check(step->micro == 24, "the top micro is late", __LINE__);

    /* Tie and fill are switches. */
    step->flags = 0;
    check(eos_ui_step_edit(&ui, &pattern, 4, 6, 200),
          "the tie field takes a value", __LINE__);
    check((step->flags & EOS_STEP_TIE) != 0, "the tie turns on", __LINE__);
    check((step->flags & EOS_STEP_ACTIVE) != 0,
          "a tie starts the step", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 6, 20),
          "the tie field can turn off", __LINE__);
    check((step->flags & EOS_STEP_TIE) == 0, "the tie turns off", __LINE__);
    step->flags = 0;
    check(eos_ui_step_edit(&ui, &pattern, 4, 7, 200),
          "the fill field takes a value", __LINE__);
    check((step->flags & EOS_STEP_FILL) != 0, "the fill turns on", __LINE__);
    check((step->flags & EOS_STEP_ACTIVE) != 0,
          "a fill starts the step", __LINE__);
    check(eos_ui_step_edit(&ui, &pattern, 4, 7, 20),
          "the fill field can turn off", __LINE__);
    check((step->flags & EOS_STEP_FILL) == 0, "the fill turns off",
          __LINE__);

    /* The step stays focused, keeps its locks and leaves its neighbours. */
    check(ui.lock_focus && (ui.lock_step == 4),
          "the edited step is focused", __LINE__);
    check(step->lock_count == 1, "the locks are kept", __LINE__);
    check(step->locks[0].value == 512, "the lock value is kept", __LINE__);
    check(pattern.pattern[0].steps[5].note == 60,
          "the next step is untouched", __LINE__);

    check(!eos_ui_step_edit(&ui, &pattern, 4, 8, 100),
          "an unknown field is rejected", __LINE__);
    check(!eos_ui_step_edit(&ui, &pattern, EOS_MAX_STEPS, 0, 100),
          "a step outside the grid is rejected", __LINE__);
}

/*----- End of file --------------------------------------------------*/
