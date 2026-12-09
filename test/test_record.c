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
 * @file    test_record.c
 *
 * @brief   Live record rounding and step note entry.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

/*----- Extern function implementations ------------------------------*/

void run_record(void) {

    t_eos_pattern pattern;
    t_eos_ui ui;
    t_eos_step *step;

    eos_patch_defaults(&pattern);
    eos_ui_init(&ui);

    pattern.pattern[0].length = 16;
    pattern.pattern[0].play_mode = EOS_PLAY_FORWARD;

    /* A press in the first half writes the current step. */
    check(eos_ui_record_step_index(&ui, &pattern, 4, 500, 1000) == 4,
          "the first half records the current step", __LINE__);
    check(eos_ui_record_step_index(&ui, &pattern, 4, 499, 1000) == 5,
          "the second half records the next step", __LINE__);
    check(eos_ui_record_step_index(&ui, &pattern, 15, 499, 1000) == 0,
          "the next step wraps at the part length", __LINE__);
    check(eos_ui_record_step_index(&ui, &pattern, 7, 499, 0) == 7,
          "no step clock keeps the current step", __LINE__);
    check(eos_ui_record_step_index(&ui, &pattern, 7, 0, 1000) == 8,
          "the end of a step records the next one", __LINE__);

    pattern.pattern[0].length = 8;
    check(eos_ui_record_step_index(&ui, &pattern, 7, 499, 1000) == 0,
          "a short part wraps at its own length", __LINE__);
    pattern.pattern[0].length = 16;

    /* Writing a note keeps the step's other values and its locks. */
    step = &pattern.pattern[0].steps[3];
    step->gate = 40;
    step->prob = 100;
    step->ratchet = 2;
    step->flags = EOS_STEP_TIE;
    step->lock_count = 1;
    step->locks[0].param = EOS_P_CUTOFF;
    step->locks[0].value = 500;

    check(eos_ui_write_step(&ui, &pattern, 3, 67, 90),
          "a step takes the recorded note", __LINE__);
    check(step->note == 67, "the note is written", __LINE__);
    check(step->vel == 90, "the velocity is written", __LINE__);
    check((step->flags & EOS_STEP_ACTIVE) != 0, "the step starts firing",
          __LINE__);
    check((step->flags & EOS_STEP_TIE) != 0, "the tie is kept", __LINE__);
    check(step->gate == 40, "the gate is kept", __LINE__);
    check(step->prob == 100, "the probability is kept", __LINE__);
    check(step->ratchet == 2, "the ratchet is kept", __LINE__);
    check(step->lock_count == 1, "the locks are kept", __LINE__);

    /* A fresh step gets values that can sound. */
    step = &pattern.pattern[0].steps[5];
    memset(step, 0, sizeof(*step));
    check(eos_ui_write_step(&ui, &pattern, 5, 64, 0),
          "a fresh step takes a note", __LINE__);
    check(step->vel == 1, "a zero velocity is lifted to one", __LINE__);
    check(step->gate == 200, "a fresh step gets a gate", __LINE__);
    check(step->prob == EOS_PROB_ALWAYS,
          "a fresh step always plays", __LINE__);
    check(step->ratchet == 1, "a fresh step fires once", __LINE__);

    /* Changing one note does not retype the pattern. */
    check(eos_ui_write_step(&ui, &pattern, 5, 72, 110),
          "the same step takes a new note", __LINE__);
    check(step->note == 72, "the new note is in place", __LINE__);
    check(step->vel == 110, "the new velocity is in place", __LINE__);
    check(pattern.pattern[0].steps[4].note == 60,
          "the rest of the pattern is untouched", __LINE__);

    /* Values are clamped, and a step outside the grid is rejected. */
    check(eos_ui_write_step(&ui, &pattern, 6, 200, 200),
          "an out of range note is clamped", __LINE__);
    check(pattern.pattern[0].steps[6].note == 127,
          "the note clamps to 127", __LINE__);
    check(pattern.pattern[0].steps[6].vel == 127,
          "the velocity clamps to 127", __LINE__);
    check(!eos_ui_write_step(&ui, &pattern, EOS_MAX_STEPS, 60, 100),
          "a step outside the grid is rejected", __LINE__);

    /* A muted step becomes audible when it takes a note. */
    pattern.pattern[0].steps[7].flags = EOS_STEP_ACTIVE | EOS_STEP_MUTED;
    check(eos_ui_write_step(&ui, &pattern, 7, 62, 99),
          "a muted step takes a note", __LINE__);
    check((pattern.pattern[0].steps[7].flags & EOS_STEP_MUTED) == 0,
          "the recorded step is unmuted", __LINE__);

    /* Writing a later step grows the part length, as a pad edit does. */
    pattern.pattern[0].length = 8;
    check(eos_ui_write_step(&ui, &pattern, 10, 60, 100),
          "a later step is written", __LINE__);
    check(pattern.pattern[0].length == 11, "the part length grows",
          __LINE__);

    /* The selected part owns the write. */
    ui.part = 1;
    check(eos_ui_write_step(&ui, &pattern, 2, 65, 80),
          "another part takes a note", __LINE__);
    check(pattern.pattern[1].steps[2].note == 65,
          "the other part has the note", __LINE__);
    check(pattern.pattern[0].steps[2].note == 60,
          "part one did not take it", __LINE__);

    /* The record route is one decision: layer, transport and focus. */
    eos_patch_defaults(&pattern);
    eos_ui_init(&ui);
    ui.recording = true;

    check(eos_ui_record(&ui, &pattern, EOS_LAYER_PART, 3, 90, true, 4, 499,
                        1000) == 5,
          "KEYBOARD records the nearest step", __LINE__);
    check(pattern.pattern[0].steps[5].note == 51,
          "KEYBOARD records the pad note", __LINE__);
    check(pattern.pattern[0].steps[5].vel == 90,
          "KEYBOARD records the pad velocity", __LINE__);
    check(!ui.lock_focus, "live record does not move the lock focus",
          __LINE__);
    check(eos_ui_record(&ui, &pattern, EOS_LAYER_PART, 3, 90, false, 4, 0,
                        1000) == 0xffu,
          "KEYBOARD does not record while stopped", __LINE__);

    ui.lock_focus = true;
    ui.lock_step = 10;
    check(eos_ui_record(&ui, &pattern, EOS_LAYER_SEQUENCER, 2, 80, false, 0,
                        0, 0) == 10,
          "SEQUENCER writes the focused step", __LINE__);
    check(pattern.pattern[0].steps[10].note == 50,
          "the focused step takes the pad note", __LINE__);
    check(pattern.pattern[0].steps[10].vel == 80,
          "the focused step takes the pad velocity", __LINE__);
    check(ui.lock_step == 10, "the focused step stays focused", __LINE__);

    ui.lock_focus = false;
    check(eos_ui_record(&ui, &pattern, EOS_LAYER_SEQUENCER, 2, 0, false, 0,
                        0, 0) == 2,
          "SEQUENCER without focus writes the pressed step", __LINE__);
    check(pattern.pattern[0].steps[2].vel == 100,
          "a zero pad velocity becomes 100", __LINE__);
    check(ui.lock_focus && (ui.lock_step == 2),
          "step record focuses the written step", __LINE__);

    check(eos_ui_record(&ui, &pattern, EOS_LAYER_SEQUENCER, 4, 70, true, 4,
                        499, 1000) == 5,
          "SEQUENCER records the nearest step while playing", __LINE__);
    check(eos_ui_record(&ui, &pattern, EOS_LAYER_PERFORM, 1, 100, true, 4,
                        499, 1000) == 0xffu,
          "PERFORM does not record", __LINE__);

    ui.recording = false;
    check(eos_ui_record(&ui, &pattern, EOS_LAYER_PART, 1, 100, true, 4, 499,
                        1000) == 0xffu,
          "RECORD off writes nothing", __LINE__);
}

/*----- End of file --------------------------------------------------*/
