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
 * @file    test_panel.c
 *
 * @brief   The panel layer to screen mapping, the stack and the dialogs.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "eos_panel_nav.h"

/*----- Extern function implementations ------------------------------*/

void run_panel(void) {

    t_eos_screen screen;
    t_eos_ui ui;
    bool answered;
    bool yes;

    eos_screen_init(&screen);
    eos_ui_init(&ui);

    /* Every layer has one screen, and every screen has one layer. */
    check(eos_panel_kind_for_layer(EOS_LAYER_PERFORM) == EOS_SCREEN_HOME,
          "performance maps to home", __LINE__);
    check(eos_panel_kind_for_layer(EOS_LAYER_PART) == EOS_SCREEN_PARAM,
          "the part layer maps to the parameter page", __LINE__);
    check(eos_panel_kind_for_layer(EOS_LAYER_SEQUENCER) == EOS_SCREEN_STEPS,
          "the sequencer maps to the step grid", __LINE__);
    check(eos_panel_kind_for_layer(EOS_LAYER_PATTERN) == EOS_SCREEN_PATTERN,
          "the pattern layer maps to the browser", __LINE__);
    check(eos_panel_kind_for_layer(0xffu) == EOS_SCREEN_HOME,
          "an unknown layer falls back to home", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_HOME) == EOS_LAYER_PERFORM,
          "home maps to performance", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_PARAM) == EOS_LAYER_PART,
          "the parameter page maps to the part layer", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_STEPS) == EOS_LAYER_SEQUENCER,
          "the step grid maps to the sequencer", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_STEP) == EOS_LAYER_SEQUENCER,
          "the step detail maps to the sequencer", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_PATTERN) == EOS_LAYER_PATTERN,
          "the browser maps to the pattern layer", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_SAMPLE) == EOS_LAYER_PART,
          "the sample detail maps to the part layer", __LINE__);
    check(eos_panel_layer_for_kind(EOS_SCREEN_SAMPLES) == EOS_LAYER_PART,
          "the sample list maps to the part layer", __LINE__);

    /* The sample list and detail sit over the part layer. */
    eos_screen_open(&screen, EOS_SCREEN_SAMPLES);
    ui.layer = EOS_LAYER_PART;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_SAMPLES,
          "the part layer leaves the sample list open", __LINE__);

    eos_screen_open(&screen, EOS_SCREEN_SAMPLE);
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_SAMPLE,
          "the part layer leaves the sample detail open", __LINE__);

    /* A layer key pushes its screen; the same layer does not push twice. */
    eos_screen_init(&screen);
    ui.layer = EOS_LAYER_PART;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_PARAM, "the part layer opens its page",
          __LINE__);
    check(screen.depth == 2u, "the part page sits over home", __LINE__);
    check(screen.stack[0] == EOS_SCREEN_HOME, "home is the root", __LINE__);
    check(screen.stack[1] == EOS_SCREEN_PARAM, "the part page is on top",
          __LINE__);
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.depth == 2u, "a repeated layer does not push again",
          __LINE__);

    /* EXIT pops the page and moves the layer with it. */
    ui.mute_armed = true;
    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "EXIT is handled above the root", __LINE__);
    check(!answered, "a plain EXIT is not a dialog answer", __LINE__);
    check(screen.kind == EOS_SCREEN_HOME, "EXIT returns home", __LINE__);
    check(ui.layer == EOS_LAYER_PERFORM, "EXIT returns to performance",
          __LINE__);
    check(!ui.mute_armed, "EXIT clears the mute layer", __LINE__);
    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "a held EXIT is consumed", __LINE__);
    check(!answered, "a held EXIT does not answer", __LINE__);
    check(screen.kind == EOS_SCREEN_HOME, "a held EXIT does not pop again",
          __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, false, &answered,
                            &yes),
          "releasing EXIT is not an action", __LINE__);

    /* A dialog is modal and takes ENTER or EXIT. */
    eos_screen_dialog(&screen, "CLEAR SCENE", "ENTER YES EXIT NO");
    check(screen.dialog_open, "the dialog opens", __LINE__);
    check(eos_panel_button(&screen, &ui, EOS_BTN_LEFT, true, &answered, &yes),
          "the dialog consumes another key", __LINE__);
    check(screen.dialog_open, "the other key leaves the dialog open",
          __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_PLAY, true, &answered, &yes),
          "PLAY passes through the dialog", __LINE__);
    check(screen.dialog_open, "PLAY leaves the dialog open", __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_LEFT, false, &answered,
                            &yes),
          "releasing a consumed key is not an action", __LINE__);
    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "EXIT reaches the dialog", __LINE__);
    check(answered && !yes, "EXIT answers no", __LINE__);
    check(!screen.dialog_open, "the answer closes the dialog", __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, false, &answered,
                            &yes),
          "releasing the dialog EXIT is not an action", __LINE__);

    eos_screen_dialog(&screen, "CLEAR SCENE", "ENTER YES EXIT NO");
    check(eos_panel_button(&screen, &ui, EOS_BTN_ENTER, true, &answered, &yes),
          "ENTER reaches the dialog", __LINE__);
    check(answered && yes, "ENTER answers yes", __LINE__);
    check(!screen.dialog_open, "the yes closes the dialog", __LINE__);
    check(eos_panel_button(&screen, &ui, EOS_BTN_ENTER, true, &answered, &yes),
          "a held ENTER is consumed", __LINE__);
    check(!answered, "a held ENTER does not answer twice", __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_ENTER, false, &answered,
                            &yes),
          "releasing the dialog ENTER is not an action", __LINE__);

    /* The stack keeps the layer history, and EXIT walks back through it. */
    ui.layer = EOS_LAYER_PART;
    eos_panel_follow_layer(&screen, ui.layer);
    ui.layer = EOS_LAYER_SEQUENCER;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_STEPS, "the sequencer opens its grid",
          __LINE__);
    check(screen.depth == 3u, "the step grid sits over the part page",
          __LINE__);
    ui.layer = EOS_LAYER_PATTERN;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_PATTERN, "the pattern layer opens its browser",
          __LINE__);
    check(screen.depth == 4u, "the browser sits over the step grid", __LINE__);

    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "EXIT leaves the browser", __LINE__);
    check(screen.kind == EOS_SCREEN_STEPS, "EXIT returns to the step grid",
          __LINE__);
    check(ui.layer == EOS_LAYER_SEQUENCER, "EXIT returns to the sequencer",
          __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, false, &answered,
                            &yes),
          "releasing the browser EXIT is not an action", __LINE__);

    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "EXIT leaves the step grid", __LINE__);
    check(screen.kind == EOS_SCREEN_PARAM, "EXIT returns to the part page",
          __LINE__);
    check(ui.layer == EOS_LAYER_PART, "EXIT returns to the part layer",
          __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, false, &answered,
                            &yes),
          "releasing the step EXIT is not an action", __LINE__);

    check(eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "EXIT leaves the part page", __LINE__);
    check(screen.kind == EOS_SCREEN_HOME, "EXIT returns home again", __LINE__);
    check(ui.layer == EOS_LAYER_PERFORM, "EXIT returns to performance again",
          __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, false, &answered,
                            &yes),
          "releasing the part EXIT is not an action", __LINE__);
    check(!eos_panel_button(&screen, &ui, EOS_BTN_EXIT, true, &answered, &yes),
          "home has nowhere to back out to", __LINE__);

    /* PERFORM clears the history, so the next layer starts from home. */
    ui.layer = EOS_LAYER_PART;
    eos_panel_follow_layer(&screen, ui.layer);
    ui.layer = EOS_LAYER_SEQUENCER;
    eos_panel_follow_layer(&screen, ui.layer);
    ui.layer = EOS_LAYER_PERFORM;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_HOME, "performance returns home", __LINE__);
    check(screen.depth == 1u, "performance clears the stack", __LINE__);

    /* The step detail belongs to the sequencer layer and is not pushed
     * again when that layer is already current. */
    eos_screen_set_root(&screen, EOS_SCREEN_STEP);
    ui.layer = EOS_LAYER_SEQUENCER;
    eos_panel_follow_layer(&screen, ui.layer);
    check(screen.kind == EOS_SCREEN_STEP,
          "the sequencer keeps the step detail", __LINE__);
    check(screen.depth == 1u, "the step detail is not pushed again",
          __LINE__);

    /* PERFORM closes a stack of dialogs that was left open. */
    eos_screen_dialog(&screen, "CLEAR SCENE", "ENTER YES EXIT NO");
    eos_screen_dialog(&screen, "SECOND", "TWO");
    eos_panel_follow_layer(&screen, EOS_LAYER_PERFORM);
    check(!screen.dialog_open, "performance closes the dialog", __LINE__);
    check(screen.dialog_depth == 0u, "performance clears the dialog stack",
          __LINE__);

    /* A root can be replaced without growing the stack. */
    eos_screen_open(&screen, EOS_SCREEN_PARAM);
    eos_screen_set_root(&screen, EOS_SCREEN_STEPS);
    check(screen.kind == EOS_SCREEN_STEPS, "a root replaces the screen",
          __LINE__);
    check(screen.depth == 1u, "a root resets the stack", __LINE__);
}

/*----- End of file --------------------------------------------------*/
