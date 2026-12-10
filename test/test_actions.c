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
 * @file    test_actions.c
 *
 * @brief   The real panel routes: knob overlays, storage messages and sample
 *          import messages.
 */

/*----- Includes -----------------------------------------------------*/

#include "test_host.h"

#include "eos_panel_actions.h"

/*----- Macros -------------------------------------------------------*/

#define CHECK_DIALOG(screen, title, body)                                     \
    do {                                                                      \
        check((screen).dialog_open, "the route opens a dialog", __LINE__);    \
        if ((screen).dialog_open) {                                           \
            check(strcmp((screen).dialog_title[(screen).dialog_depth - 1u],   \
                         (title)) == 0,                                       \
                  "the dialog title is exact", __LINE__);                     \
            check(strcmp((screen).dialog_body[(screen).dialog_depth - 1u],    \
                         (body)) == 0,                                        \
                  "the dialog body is exact", __LINE__);                      \
        }                                                                     \
        _clear_dialogs(&(screen));                                            \
    } while (0)

/*----- Static function implementations ------------------------------*/

static void _clear_dialogs(t_eos_screen *screen) {

    while (screen->dialog_depth > 0u) {
        (void)eos_screen_dialog_answer(screen, false);
    }
}

/*----- Extern function implementations ------------------------------*/

void run_actions(void) {

    t_eos_screen screen;
    t_eos_ui ui;
    t_eos_pattern pattern;
    t_eos_panel_edit_result result;
    t_eos_step *step;
    uint8_t part;

    eos_screen_init(&screen);
    eos_ui_init(&ui);
    eos_patch_defaults(&pattern);

    /* A part knob edits the part, sends the value and shows the page and
     * parameter name in the overlay. */
    screen.kind = EOS_SCREEN_PARAM;
    ui.part_page = EOS_PAGE_OSC1;
    eos_panel_knob(&screen, &ui, &pattern, 4, 255, &result);
    check(result.handled, "the part knob is handled", __LINE__);
    check(result.dirty, "the part knob marks the pattern dirty", __LINE__);
    check(result.send, "the part knob sends the value", __LINE__);
    check(result.param == EOS_P_OSC1_SHAPE,
          "the part knob picks the parameter", __LINE__);
    check(result.value == EOS_PARAM_MAX, "the part knob scales to the top",
          __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_OSC1_SHAPE) == EOS_PARAM_MAX,
          "the part knob writes the pattern", __LINE__);
    check(screen.overlay, "the part knob shows the overlay", __LINE__);
    check(strcmp(screen.overlay_title, "P2 OSC1 SHAPE") == 0,
          "the overlay names the page and parameter", __LINE__);
    check(screen.overlay_value == EOS_PARAM_MAX,
          "the overlay shows the value", __LINE__);
    check(screen.overlay_max == EOS_PARAM_MAX,
          "the overlay shows the range", __LINE__);
    check(screen.focus == 4u, "the part knob focuses its cell", __LINE__);

    /* SHIFT + knob edits the same parameter on all sixteen parts. */
    eos_ui_init(&ui);
    eos_patch_defaults(&pattern);
    ui.part_page = EOS_PAGE_OSC1;
    ui.shift = true;
    screen.kind = EOS_SCREEN_PARAM;
    eos_panel_knob(&screen, &ui, &pattern, 4, 128, &result);
    check(result.handled, "control all is handled", __LINE__);
    check(result.dirty, "control all marks the pattern dirty", __LINE__);
    for (part = 0u; part < EOS_PART_COUNT; part++) {
        check(eos_patch_get(&pattern.part[part], EOS_P_OSC1_SHAPE) ==
                  result.value,
              "control all writes every part", __LINE__);
    }
    check(strcmp(screen.overlay_title, "CONTROL ALL") == 0,
          "control all names itself", __LINE__);
    ui.shift = false;

    /* The sample detail maps its first four knobs to the sample trim. */
    eos_ui_init(&ui);
    eos_patch_defaults(&pattern);
    screen.kind = EOS_SCREEN_SAMPLE;
    screen.slot = 3u;

    eos_panel_knob(&screen, &ui, &pattern, 0, 255, &result);
    check(result.handled, "sample start is handled", __LINE__);
    check(result.param == EOS_P_SAMPLE_START,
          "knob 1 edits sample start", __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_SAMPLE_START) ==
              EOS_PARAM_MAX,
          "sample start reaches the top", __LINE__);
    check(strcmp(screen.overlay_title, "SAMPLE START") == 0,
          "sample start names the overlay", __LINE__);

    eos_panel_knob(&screen, &ui, &pattern, 1, 255, &result);
    check(result.param == EOS_P_SAMPLE_END,
          "knob 2 edits sample end", __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_SAMPLE_END) == EOS_PARAM_MAX,
          "sample end reaches the top", __LINE__);

    eos_panel_knob(&screen, &ui, &pattern, 2, 255, &result);
    check(result.param == EOS_P_SAMPLE_LOOP,
          "knob 3 edits sample loop", __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_SAMPLE_LOOP) == 3u,
          "sample loop selects the last mode", __LINE__);
    check(strcmp(screen.overlay_title, "SAMPLE LOOP") == 0,
          "sample loop names the overlay", __LINE__);

    eos_panel_knob(&screen, &ui, &pattern, 3, 255, &result);
    check(result.param == EOS_P_SAMPLE_TUNE,
          "knob 4 edits sample tune", __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_SAMPLE_TUNE) ==
              EOS_PARAM_MAX,
          "sample tune reaches the top", __LINE__);

    eos_panel_knob(&screen, &ui, &pattern, 4, 255, &result);
    check(!result.handled, "the root knob belongs to the app route",
          __LINE__);

    /* The master edit key takes the knob before the part. */
    eos_ui_init(&ui);
    ui.master_edit = true;
    screen.kind = EOS_SCREEN_PARAM;
    eos_panel_knob(&screen, &ui, &pattern, 0, 128, &result);
    check(result.handled && result.master,
          "the master knob takes the master route", __LINE__);
    check(!result.send, "the master knob does not send a part parameter",
          __LINE__);
    check(pattern.master[EOS_M_FX_MIX] == 513,
          "the master knob writes the master", __LINE__);
    check(strcmp(screen.overlay_title, "MASTER FX") == 0,
          "the master overlay names the master", __LINE__);
    check(screen.overlay_value == 513, "the master overlay shows the value",
          __LINE__);

    /* A focused lock takes the knob before the part. */
    eos_ui_init(&ui);
    ui.layer = EOS_LAYER_SEQUENCER;
    ui.lock_focus = true;
    ui.lock_step = 4;
    screen.kind = EOS_SCREEN_STEPS;
    {
        uint16_t part_pan = eos_patch_get(&pattern.part[0], EOS_P_PAN);
        eos_panel_knob(&screen, &ui, &pattern, 0, 255, &result);
        check(eos_patch_get(&pattern.part[0], EOS_P_PAN) == part_pan,
              "the lock knob leaves the part unchanged", __LINE__);
    }
    step = &pattern.pattern[0].steps[4];
    check(result.handled && result.dirty,
          "the lock knob takes the lock route", __LINE__);
    check(!result.send && !result.master,
          "the lock knob does not send a part value", __LINE__);
    check(step->lock_count == 1u, "the lock knob writes one lock", __LINE__);
    check(step->locks[0].param == EOS_P_PAN,
          "the lock knob writes the parameter", __LINE__);
    check(step->locks[0].value == EOS_PARAM_MAX,
          "the lock knob writes the value", __LINE__);
    check(strcmp(screen.overlay_title, "LOCK PAN") == 0,
          "the lock overlay names the lock and parameter", __LINE__);

    /* The step detail takes the first eight knobs and names the field. */
    eos_ui_init(&ui);
    screen.kind = EOS_SCREEN_STEP;
    screen.step = 4;
    eos_panel_knob(&screen, &ui, &pattern, 1, 200, &result);
    check(result.handled && result.dirty,
          "the detail knob takes the detail route", __LINE__);
    check(step->vel == 99u, "the detail knob writes the velocity", __LINE__);
    check(strcmp(screen.overlay_title, "VEL") == 0,
          "the detail overlay names the field", __LINE__);
    check(screen.overlay_value == 200 && screen.overlay_max == 255,
          "the detail overlay shows the raw value", __LINE__);

    /* The encoder writes the part and shows the same overlay. */
    eos_screen_init(&screen);
    eos_ui_init(&ui);
    screen.kind = EOS_SCREEN_PARAM;
    eos_panel_encoder(&screen, &ui, &pattern, 1, 9, &result);
    check(result.handled && result.send,
          "the oscillator encoder is handled", __LINE__);
    check(result.param == EOS_P_OSC1_TYPE,
          "the oscillator encoder picks the parameter", __LINE__);
    check(result.value == 1u, "the oscillator encoder wraps the type",
          __LINE__);
    check(eos_patch_get(&pattern.part[0], EOS_P_OSC1_TYPE) == 1u,
          "the oscillator encoder writes the part", __LINE__);
    check(strcmp(screen.overlay_title, "P1 OSC1 TYPE") == 0,
          "the encoder overlay names the parameter", __LINE__);
    eos_panel_encoder(&screen, &ui, &pattern, 2, 255, &result);
    check(result.param == EOS_P_CUTOFF && result.value == EOS_PARAM_MAX,
          "the filter encoder reaches the top cutoff", __LINE__);
    check(strcmp(screen.overlay_title, "P1 CUTOFF") == 0,
          "the filter encoder overlay is exact", __LINE__);
    eos_panel_encoder(&screen, &ui, &pattern, 3, 128, &result);
    check(result.param == EOS_P_OSC2_DETUNE && result.value == 513u,
          "the mod encoder scales the detune", __LINE__);
    check(strcmp(screen.overlay_title, "P1 OSC2 DETUNE") == 0,
          "the mod encoder overlay is exact", __LINE__);
    eos_screen_init(&screen);
    eos_panel_encoder(&screen, &ui, &pattern, 0, 255, &result);
    check(!result.handled, "an unknown encoder is not handled", __LINE__);
    check(!screen.overlay, "an unknown encoder shows no overlay", __LINE__);

    /* The performance knobs take the knob before any parameter. */
    eos_screen_init(&screen);
    eos_ui_init(&ui);
    ui.perform_mod = true;
    screen.kind = EOS_SCREEN_PARAM;
    eos_panel_knob(&screen, &ui, &pattern, 0, 200, &result);
    check(result.handled && !result.dirty,
          "the performance knob is handled without a pattern edit", __LINE__);
    check(ui.modwheel == 100u, "the performance knob writes the mod wheel",
          __LINE__);
    check(!screen.overlay, "the performance knob shows no overlay", __LINE__);

    /* With the scene layer armed the last knob trims the selected part. */
    eos_screen_init(&screen);
    eos_ui_init(&ui);
    ui.layer = EOS_LAYER_PERFORM;
    ui.mute_armed = true;
    ui.part = 2;
    ui.scene = 1;
    eos_panel_knob(&screen, &ui, &pattern, EOS_KNOB_COUNT - 1u, 64, &result);
    check(result.handled && result.dirty,
          "the scene trim is handled as a pattern edit", __LINE__);
    check(pattern.scene[1].trim[2] == 64, "the scene trim is stored",
          __LINE__);
    check(screen.overlay && (strcmp(screen.overlay_title, "SCENE TRIM") == 0),
          "the scene trim names the overlay", __LINE__);

    /* An empty knob cell does nothing. */
    eos_screen_init(&screen);
    eos_ui_init(&ui);
    ui.part_page = EOS_PAGE_SAMPLER;
    screen.kind = EOS_SCREEN_PARAM;
    eos_panel_knob(&screen, &ui, &pattern, 9, 255, &result);
    check(!result.handled, "an empty knob cell is not handled", __LINE__);
    check(!screen.overlay, "an empty knob cell shows no overlay", __LINE__);

    /* Save results: success is a toast, each failure is an exact dialog. */
    eos_screen_init(&screen);
    eos_panel_storage_message(&screen, EOS_STORAGE_OK, true);
    check(screen.toast && (strcmp(screen.toast_text, "SAVED") == 0),
          "a save shows SAVED", __LINE__);
    check(!screen.dialog_open, "a save success opens no dialog", __LINE__);
    eos_panel_storage_message(&screen, EOS_STORAGE_E_NOSPACE, true);
    CHECK_DIALOG(screen, "CARD FULL", "DELETE A PATTERN");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_IO, true);
    CHECK_DIALOG(screen, "WRITE ERROR", "CHECK THE CARD");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_CLOSE, true);
    CHECK_DIALOG(screen, "WRITE ERROR", "CHECK THE CARD");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_ARG, true);
    CHECK_DIALOG(screen, "SAVE FAILED", "SLOT UNCHANGED");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_FORMAT, true);
    CHECK_DIALOG(screen, "SAVE FAILED", "SLOT UNCHANGED");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_OPEN, true);
    CHECK_DIALOG(screen, "SAVE FAILED", "SLOT UNCHANGED");

    /* Load results: success is a toast, each failure is an exact dialog. */
    eos_panel_storage_message(&screen, EOS_STORAGE_OK, false);
    check(screen.toast && (strcmp(screen.toast_text, "LOADED") == 0),
          "a load shows LOADED", __LINE__);
    check(!screen.dialog_open, "a load success opens no dialog", __LINE__);
    eos_panel_storage_message(&screen, EOS_STORAGE_E_FORMAT, false);
    CHECK_DIALOG(screen, "BAD FILE", "KEPT PATTERN");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_OPEN, false);
    CHECK_DIALOG(screen, "NO FILE", "CHOOSE A SLOT");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_IO, false);
    CHECK_DIALOG(screen, "LOAD FAILED", "KEPT PATTERN");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_ARG, false);
    CHECK_DIALOG(screen, "LOAD FAILED", "KEPT PATTERN");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_NOSPACE, false);
    CHECK_DIALOG(screen, "LOAD FAILED", "KEPT PATTERN");
    eos_panel_storage_message(&screen, EOS_STORAGE_E_CLOSE, false);
    CHECK_DIALOG(screen, "LOAD FAILED", "KEPT PATTERN");

    /* A card that cannot be used says why. */
    eos_screen_init(&screen);
    eos_panel_storage_mount_message(&screen, EOS_STORAGE_MOUNT_OK);
    check(!screen.dialog_open, "a good mount shows no dialog", __LINE__);
    eos_panel_storage_mount_message(&screen, EOS_STORAGE_MOUNT_NO_CARD);
    CHECK_DIALOG(screen, "NO CARD", "INSERT A CARD");
    eos_screen_init(&screen);
    eos_panel_storage_mount_message(&screen, EOS_STORAGE_MOUNT_NOT_FAT);
    CHECK_DIALOG(screen, "CARD NOT FAT", "FORMAT ON A PC");
    eos_screen_init(&screen);
    eos_panel_storage_mount_message(&screen, EOS_STORAGE_MOUNT_FAILED);
    CHECK_DIALOG(screen, "CARD ERROR", "CHECK THE CARD");

    /* Sample import results: success is a toast, each failure is exact. */
    eos_screen_init(&screen);
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_OK);
    check(screen.toast && (strcmp(screen.toast_text, "SAMPLE LOADED") == 0),
          "a sample import shows SAMPLE LOADED", __LINE__);
    check(!screen.dialog_open, "a sample success opens no dialog", __LINE__);
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_NO_CARD);
    CHECK_DIALOG(screen, "NO CARD", "FIT A CARD");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_NO_FILE);
    CHECK_DIALOG(screen, "NO SAMPLE", "SELECT A SLOT");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_BAD_WAV);
    CHECK_DIALOG(screen, "BAD WAV", "KEPT THE OLD ONE");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_NO_MEMORY);
    CHECK_DIALOG(screen, "NO SAMPLE MEMORY", "DELETE A SAMPLE");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_READ);
    CHECK_DIALOG(screen, "READ FAILED", "CHECK THE CARD");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_IMPORT);
    CHECK_DIALOG(screen, "IMPORT FAILED", "CHECK THE WAV");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_REGISTER);
    CHECK_DIALOG(screen, "REGISTER FAILED", "SLOT UNCHANGED");
    eos_panel_sample_message(&screen, EOS_PANEL_SAMPLE_MISSING);
    CHECK_DIALOG(screen, "MISSING SAMPLE", "PART SILENT");
}

/*----- End of file --------------------------------------------------*/
