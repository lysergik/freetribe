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
 * @file    eos_panel_actions.c
 *
 * @brief   The panel routes that edit state and show a message.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_panel_actions.h"
#include "eos_panel_nav.h"
#include "eos_param.h"
#include "eos_storage.h"

/*----- Static function prototypes -----------------------------------*/

static void _overlay_title(char *out, uint8_t page, const char *name);
static void _lock_title(char *out, const char *name);

/*----- Extern function implementations ------------------------------*/

void eos_panel_knob(t_eos_screen *screen, t_eos_ui *ui,
                    t_eos_pattern *pattern, uint8_t index, uint8_t value,
                    t_eos_panel_edit_result *out) {

    static const char *const fields[8] = {"NOTE", "VEL",   "GATE", "PROB",
                                          "RAT",  "MICRO", "TIE",  "FILL"};
    uint16_t param;
    uint16_t scaled;
    char title[EOS_SCREEN_OVERLAY_LEN];

    if (out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));

    if ((screen == NULL) || (ui == NULL) || (pattern == NULL)) {
        return;
    }

    if (screen->kind == EOS_SCREEN_SAMPLE) {

        static const uint16_t sample_params[4] = {
            EOS_P_SAMPLE_START, EOS_P_SAMPLE_END, EOS_P_SAMPLE_LOOP,
            EOS_P_SAMPLE_TUNE};

        if (index >= 4u) {
            return;
        }

        param = sample_params[index];
        scaled = eos_param_knob_to_value(param, value);
        eos_patch_set(&pattern->part[ui->part], param, scaled);
        screen->focus = index;
        eos_screen_overlay(screen, eos_param_name(param), scaled,
                           EOS_PARAM_MAX);
        out->handled = true;
        out->dirty = true;
        out->send = true;
        out->param = param;
        out->value = scaled;
        return;
    }

    if (screen->kind == EOS_SCREEN_STEP) {

        if (eos_panel_step_edit(screen, ui, pattern, index, value)) {
            eos_screen_overlay(screen, fields[(index < 8u) ? index : 0u],
                               value, 255u);
            out->handled = true;
            out->dirty = true;
        }
        return;
    }

    /* In the scene layer the last knob is the selected part's trim. */
    if ((ui->layer == EOS_LAYER_PERFORM) && ui->mute_armed &&
        (ui->scene < EOS_SCENE_COUNT) && (index == (EOS_KNOB_COUNT - 1u))) {
        pattern->scene[ui->scene].trim[ui->part] = value;
        eos_screen_overlay(screen, "SCENE TRIM", value, EOS_GAIN_UNITY);
        out->handled = true;
        out->dirty = true;
        return;
    }

    param = eos_ui_knob_param_for(ui->part_page, index);

    /* The first two knobs are the performance controls while that mode is
     * on, and the next publish hands them to the DSP. */
    if (eos_ui_perform_knob(ui, index, value)) {
        out->handled = true;
        return;
    }

    if (param == 0xffffu) {
        return;
    }

    /* The parameter page highlights the cell under the knob; the rail
     * highlights all eleven physical knobs. */
    screen->focus = index;

    scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);

    /* With MFX_HOLD lit the knobs edit the master, then the sequencer's
     * focused step, and only then the part itself. */
    if (eos_ui_master_knob(ui, pattern, index, scaled)) {
        eos_screen_overlay(screen, "MASTER FX", scaled, EOS_PARAM_MAX);
        out->handled = true;
        out->dirty = true;
        out->master = true;
        return;
    }

    if (eos_ui_lock_knob(ui, pattern, index, scaled)) {
        _lock_title(title, eos_param_name(param));
        eos_screen_overlay(screen, title, scaled, EOS_PARAM_MAX);
        out->handled = true;
        out->dirty = true;
        return;
    }

    /* SHIFT edits the same parameter on every part; the next publish
     * carries all of them and the LIBRARY snapshot can undo the sweep. */
    if (ui->shift &&
        ((ui->layer == EOS_LAYER_PERFORM) || (ui->layer == EOS_LAYER_PART))) {
        uint8_t part;

        for (part = 0u; part < EOS_PART_COUNT; part++) {
            eos_patch_set(&pattern->part[part], param, scaled);
        }
        eos_screen_overlay(screen, "CONTROL ALL", scaled, EOS_PARAM_MAX);
        out->handled = true;
        out->dirty = true;
        out->send = true;
        out->param = param;
        out->value = scaled;
        return;
    }

    eos_patch_set(&pattern->part[ui->part], param, scaled);
    _overlay_title(title, ui->part_page, eos_param_name(param));
    eos_screen_overlay(screen, title, scaled, EOS_PARAM_MAX);
    out->handled = true;
    out->dirty = true;
    out->send = true;
    out->param = param;
    out->value = scaled;
}

void eos_panel_encoder(t_eos_screen *screen, t_eos_ui *ui,
                       t_eos_pattern *pattern, uint8_t index, uint8_t value,
                       t_eos_panel_edit_result *out) {

    uint16_t param;
    uint16_t scaled;
    char title[EOS_SCREEN_OVERLAY_LEN];

    if (out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));

    if ((screen == NULL) || (ui == NULL) || (pattern == NULL)) {
        return;
    }

    scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);

    switch (index) {

    case 0x01: /* OSC */
        param = EOS_P_OSC1_TYPE;
        scaled = (uint16_t)(value % EOS_OSC_COUNT);
        break;

    case 0x02: /* FILTER */
        param = EOS_P_CUTOFF;
        break;

    case 0x03: /* MOD */
        param = EOS_P_OSC2_DETUNE;
        break;

    default:
        return;
    }

    eos_patch_set(&pattern->part[ui->part], param, scaled);
    _overlay_title(title, ui->part_page, eos_param_name(param));
    eos_screen_overlay(screen, title, scaled, EOS_PARAM_MAX);
    out->handled = true;
    out->dirty = true;
    out->send = true;
    out->param = param;
    out->value = scaled;
}

void eos_panel_storage_message(t_eos_screen *screen, int result, bool save) {

    if (screen == NULL) {
        return;
    }

    if (save) {

        if (result == EOS_STORAGE_OK) {
            eos_screen_toast(screen, "SAVED");
        } else if (result == EOS_STORAGE_E_NOSPACE) {
            eos_screen_dialog(screen, "CARD FULL", "DELETE A PATTERN");
        } else if ((result == EOS_STORAGE_E_IO) ||
                   (result == EOS_STORAGE_E_CLOSE)) {
            eos_screen_dialog(screen, "WRITE ERROR", "CHECK THE CARD");
        } else {
            eos_screen_dialog(screen, "SAVE FAILED", "SLOT UNCHANGED");
        }
        return;
    }

    if (result == EOS_STORAGE_OK) {
        eos_screen_toast(screen, "LOADED");
    } else if (result == EOS_STORAGE_E_FORMAT) {
        eos_screen_dialog(screen, "BAD FILE", "KEPT PATTERN");
    } else if (result == EOS_STORAGE_E_OPEN) {
        eos_screen_dialog(screen, "NO FILE", "CHOOSE A SLOT");
    } else {
        eos_screen_dialog(screen, "LOAD FAILED", "KEPT PATTERN");
    }
}

void eos_panel_storage_mount_message(t_eos_screen *screen,
                                     t_eos_storage_mount status) {

    if (screen == NULL) {
        return;
    }

    if (status == EOS_STORAGE_MOUNT_NO_CARD) {
        eos_screen_dialog(screen, "NO CARD", "INSERT A CARD");
    } else if (status == EOS_STORAGE_MOUNT_NOT_FAT) {
        eos_screen_dialog(screen, "CARD NOT FAT", "FORMAT ON A PC");
    } else if (status == EOS_STORAGE_MOUNT_FAILED) {
        eos_screen_dialog(screen, "CARD ERROR", "CHECK THE CARD");
    }
}

void eos_panel_sample_message(t_eos_screen *screen,
                              eos_panel_sample_result result) {

    if (screen == NULL) {
        return;
    }

    switch (result) {

    case EOS_PANEL_SAMPLE_OK:
        eos_screen_toast(screen, "SAMPLE LOADED");
        break;

    case EOS_PANEL_SAMPLE_NO_CARD:
        eos_screen_dialog(screen, "NO CARD", "FIT A CARD");
        break;

    case EOS_PANEL_SAMPLE_NO_FILE:
        eos_screen_dialog(screen, "NO SAMPLE", "SELECT A SLOT");
        break;

    case EOS_PANEL_SAMPLE_BAD_WAV:
        eos_screen_dialog(screen, "BAD WAV", "KEPT THE OLD ONE");
        break;

    case EOS_PANEL_SAMPLE_NO_MEMORY:
        eos_screen_dialog(screen, "NO SAMPLE MEMORY", "DELETE A SAMPLE");
        break;

    case EOS_PANEL_SAMPLE_READ:
        eos_screen_dialog(screen, "READ FAILED", "CHECK THE CARD");
        break;

    case EOS_PANEL_SAMPLE_IMPORT:
        eos_screen_dialog(screen, "IMPORT FAILED", "CHECK THE WAV");
        break;

    case EOS_PANEL_SAMPLE_REGISTER:
        eos_screen_dialog(screen, "REGISTER FAILED", "SLOT UNCHANGED");
        break;

    case EOS_PANEL_SAMPLE_MISSING:
        eos_screen_dialog(screen, "MISSING SAMPLE", "PART SILENT");
        break;

    default:
        eos_screen_dialog(screen, "IMPORT FAILED", "CHECK THE WAV");
        break;
    }
}

/*----- Static function implementations ------------------------------*/

static void _overlay_title(char *out, uint8_t page, const char *name) {

    uint8_t pos = 0;
    uint8_t shown = (uint8_t)(page + 1u);

    out[pos++] = 'P';
    out[pos++] = (char)('0' + (shown % 10u));
    out[pos++] = ' ';

    while ((name != NULL) && (*name != '\0') &&
           (pos < (EOS_SCREEN_OVERLAY_LEN - 1u))) {
        out[pos++] = *name++;
    }

    out[pos] = '\0';
}

static void _lock_title(char *out, const char *name) {

    uint8_t pos = 0;

    out[pos++] = 'L';
    out[pos++] = 'O';
    out[pos++] = 'C';
    out[pos++] = 'K';
    out[pos++] = ' ';

    while ((name != NULL) && (*name != '\0') &&
           (pos < (EOS_SCREEN_OVERLAY_LEN - 1u))) {
        out[pos++] = *name++;
    }

    out[pos] = '\0';
}

/*----- End of file --------------------------------------------------*/
