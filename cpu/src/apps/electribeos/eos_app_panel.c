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
 * @file    eos_app_panel.c
 *
 * @brief   Panel events into UI calls, and the state back onto the panel.
 *
 * The callbacks keep no state of their own. They read and write the live
 * pattern and the layer state owned by `electribeos.c`, through `eos_app.h`,
 * and every edit marks the state dirty so the next publish picks it up.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "svc_display.h"
#include "svc_panel.h"
#include "freetribe.h"

#include "eos_app.h"
#include "eos_display.h"
#include "eos_gfx.h"
#include "eos_panel_nav.h"
#include "eos_scene.h"
#include "eos_screen.h"
#include "eos_live.h"
#include "eos_param.h"
#include "eos_patch.h"
#include "eos_publish.h"
#include "eos_shared.h"
#include "eos_storage_fatfs.h"
#include "eos_ui.h"

/*----- Static function prototypes -----------------------------------*/

static void _paint_leds(void);
static void _paint_display(void);
static void _paint_text_display(const t_eos_screen_status *status);
static void _flush_gfx(void);
static void _display_pixel(uint16_t x, uint16_t y, bool lit);
static void _button_callback(uint8_t index, bool state);
static void _trigger_callback(uint8_t pad, uint8_t vel, bool state);
static uint8_t _record_pad(uint8_t pad, uint8_t vel, bool playing);
static void _record_result(uint8_t step);
static void _knob_callback(uint8_t index, uint8_t value);
static void _encoder_callback(uint8_t index, uint8_t value);
static void _send_param(uint16_t param, uint16_t value);
static void _overlay_title(char *out, const char *name);

/*----- Extern function implementations ------------------------------*/

void eos_app_panel_attach(void) {

    ft_register_panel_callback(BUTTON_EVENT, _button_callback);
    ft_register_panel_callback(TRIGGER_EVENT, _trigger_callback);
    ft_register_panel_callback(KNOB_EVENT, _knob_callback);
    ft_register_panel_callback(ENCODER_EVENT, _encoder_callback);

    eos_display_init(_display_pixel);
}

void eos_app_panel_paint(void) {

    _paint_leds();
}

/*----- Static function implementations ------------------------------*/

static t_eos_gfx g_gfx;
static t_eos_gfx g_gfx_shown;
static bool g_gfx_valid;
static bool g_clear_pending;
static uint8_t g_painted_layer = 0xffu;

static void _paint_leds(void) {

    t_eos_ui_leds leds;
    uint8_t pad;
    uint8_t bar;

    eos_ui_refresh_leds(&g_ui, &g_pattern, &leds);

    ft_set_led(LED_SEQUENCER, g_ui.layer == EOS_LAYER_SEQUENCER);
    ft_set_led(LED_KEYBOARD, g_ui.layer == EOS_LAYER_PART);
    ft_set_led(LED_PATTERN_SET, g_ui.layer == EOS_LAYER_PATTERN);

    for (pad = 0; pad < EOS_PAD_COUNT; pad++) {
        ft_set_led((t_led_index)(LED_PAD_0_RED + (pad * 2)),
                   leds.pad_red[pad]);
        ft_set_led((t_led_index)(LED_PAD_0_BLUE + (pad * 2)),
                   leds.pad_blue[pad]);
    }

    for (bar = 0; bar < EOS_BAR_COUNT; bar++) {
        ft_set_led((t_led_index)(LED_BAR_0_RED + bar), leds.bar_red[bar]);
    }

    ft_set_led(LED_BAR_0_BLUE, leds.bar_blue[0]);
    ft_set_led(LED_BAR_1_BLUE, leds.bar_blue[1]);
    ft_set_led(LED_BAR_2_BLUE, leds.bar_blue[2]);
    ft_set_led(LED_BAR_3_BLUE, leds.bar_blue[3]);

    ft_set_led(LED_PLAY, g_playing);
    ft_set_led(LED_REC, g_ui.recording);
    ft_set_led(LED_PART_MUTE, g_ui.mute_armed);
    ft_set_led(LED_TOUCH_SCALE, leds.touch_led);

    _paint_display();
}

/**
 * @brief   Draw the scene number and its name on the panel.
 *
 * While the name editor is open the second line is what has been typed so
 * far plus a cursor, and the rest of the panel is the key legend, because
 * the pads type letters rather than play.
 */
static void _paint_display(void) {

    t_eos_screen_status status;
    const volatile t_eos_playhead_state *playhead;

    playhead = eos_publish_playhead(&g_publish);
    status.bpm = g_pattern.bpm;
    status.scene = g_ui.scene;
    status.part = g_ui.part;
    status.bar = (playhead != 0) ? (uint8_t)(playhead->step / 16u) : 0u;
    status.playing = g_playing;
    status.recording = g_ui.recording;

    if (g_ui.name_edit) {
        g_gfx_valid = false;
        eos_display_init(_display_pixel);
        _paint_text_display(&status);
        return;
    }

    /* The performance overlay is text, but a dialog must stay visible. */
    if (g_ui.perform_mod && (!g_screen.dialog_open)) {
        g_gfx_valid = false;
        eos_display_init(_display_pixel);
        _paint_text_display(&status);
        return;
    }

    if (g_ui.layer != g_painted_layer) {
        g_painted_layer = g_ui.layer;
        eos_panel_follow_layer(&g_screen, g_ui.layer);
    }

    g_screen.slot = g_ui.browse_slot;

    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && g_ui.lock_focus) {
        g_screen.step = g_ui.lock_step;
    }

    eos_screen_tick(&g_screen, 16u);
    eos_screen_draw(&g_screen, &g_pattern, &g_ui, &status, &g_gfx);
    _flush_gfx();
}

static void _paint_text_display(const t_eos_screen_status *status) {

    char line[EOS_DISPLAY_LINE_LEN];

    if (g_ui.scene >= EOS_SCENE_COUNT) {
        return;
    }

    eos_screen_status_line(status, line, EOS_DISPLAY_LINE_LEN);
    eos_display_show(0, line);

    eos_display_scene_name(line, g_pattern.scene[g_ui.scene].name,
                           g_ui.name_edit);
    eos_display_show(1, line);

    if (g_ui.name_edit) {

        eos_display_chars_title(line, g_ui.name_page);
        eos_display_show(2, line);
        eos_display_show(3, "BARS PICK PAGE");
        eos_display_show(4, "ENTER OK EXIT NO");
        eos_display_show(5, "ERASE DELETES");
        return;
    }

    /* Armed performance controls say which knobs they took, and where the
     * wheel and aftertouch are, so nothing goes quiet. */
    if (g_ui.perform_mod) {

        eos_display_perf_title(line);
        eos_display_show(2, line);
        eos_display_perf_line(line, 0, g_ui.modwheel);
        eos_display_show(3, line);
        eos_display_perf_line(line, 1, g_ui.aftertouch);
        eos_display_show(4, line);
        eos_display_show(5, "EXIT LEAVES");
        return;
    }

    /* The editor legend goes away with the editor. */
    eos_display_show(2, "");
    eos_display_show(3, "");
    eos_display_show(4, "");
    eos_display_show(5, "");
}

/** Send only the pixels that changed since the last shell paint. */
static void _flush_gfx(void) {

    uint8_t y;
    uint8_t x;

    for (y = 0; y < EOS_GFX_HEIGHT; y++) {
        for (x = 0; x < EOS_GFX_WIDTH; x++) {

            bool lit = eos_gfx_get(&g_gfx, (int16_t)x, (int16_t)y);

            if (g_gfx_valid &&
                (lit == eos_gfx_get(&g_gfx_shown, (int16_t)x, (int16_t)y))) {
                continue;
            }

            _display_pixel(x, y, lit);
        }
    }

    memcpy(&g_gfx_shown, &g_gfx, sizeof(g_gfx_shown));
    g_gfx_valid = true;
}

/**
 * @brief   Where a display pixel goes: the panel, lit or dark.
 *
 * The display service sends the bit as it is stored in the LCD, where a set
 * bit is a dark pixel, so `lit` is inverted here. The demo app does the same.
 */
static void _display_pixel(uint16_t x, uint16_t y, bool lit) {

    svc_display_put_pixel(x, y, !lit);
}

static void _button_callback(uint8_t index, bool state) {

    bool answered = false;
    bool yes = false;

    /* The screen gets EXIT and dialog keys before the layer does. */
    if (eos_panel_button(&g_screen, &g_ui, index, state, &answered, &yes)) {

        if (answered) {

            if (yes && g_clear_pending &&
                (g_ui.scene < EOS_SCENE_COUNT)) {
                eos_scene_clear(&g_pattern.scene[g_ui.scene]);
                g_dirty = 1;
                eos_screen_toast(&g_screen, "SCENE CLEARED");
            }

            g_clear_pending = false;
        }
        return;
    }

    switch (index) {

    case EOS_BTN_PLAY:
        if (state) {
            g_playing = true;
            ft_set_module_param(0, EOS_DSP_TRANSPORT_PARAM,
                                EOS_DSP_TRANSPORT_PLAY);
        }
        return;

    case EOS_BTN_STOP:
        if (state) {
            g_playing = false;
            ft_set_module_param(0, EOS_DSP_TRANSPORT_PARAM,
                                EOS_DSP_TRANSPORT_STOP);
        }
        return;

    case EOS_BTN_TAP: {

        uint16_t bpm;

        if (!state) {
            return;
        }

        /* clock_get() counts half milliseconds. */
        bpm = eos_ui_tap_tempo(&g_ui, clock_get() / 2u);

        if (bpm != 0u) {
            g_pattern.bpm = bpm;
            g_dirty = 1;
            eos_screen_toast(&g_screen, "TAP TEMPO");
            ft_printf("tap %d bpm", (int)bpm);
        }
        return;
    }

    case EOS_BTN_STEP_JUMP: {

        const volatile t_eos_playhead_state *state =
            eos_publish_playhead(&g_publish);

        if (state != 0) {
            eos_publish_seek(&g_publish, ((state->step / 16u) + 1u) * 16u);
        }
        return;
    }

    case EOS_BTN_WRITE: {

        const t_eos_storage *storage = eos_storage_fatfs();
        uint8_t slot = eos_ui_slot_of(&g_ui);
        int result;

        if (!state) {
            return;
        }

        /* SHIFT + WRITE imports the part's WAV instead of saving a pattern. */
        if (g_ui.shift) {
            eos_app_sample_import();
            return;
        }

        result = (storage != 0)
                     ? eos_storage_save_pattern(storage, 0, slot, &g_pattern)
                     : -1;

        if (result == 0) {
            eos_screen_toast(&g_screen, "SAVED");
        } else if (result == EOS_STORAGE_E_NOSPACE) {
            eos_screen_dialog(&g_screen, "CARD FULL", "DELETE A PATTERN");
        } else if ((result == EOS_STORAGE_E_IO) ||
                   (result == EOS_STORAGE_E_CLOSE)) {
            eos_screen_dialog(&g_screen, "WRITE ERROR", "CHECK THE CARD");
        } else {
            eos_screen_dialog(&g_screen, "SAVE FAILED", "SLOT UNCHANGED");
        }

        ft_printf("save %d slot %d", result, (int)slot + 1);
        return;
    }

    case EOS_BTN_PART_ERASE:

        /* Clearing a scene loses its mutes and name, so ask first. */
        if (state && (g_ui.layer == EOS_LAYER_PERFORM) && g_ui.mute_armed &&
            (!g_ui.shift) && (g_ui.scene < EOS_SCENE_COUNT)) {
            eos_screen_dialog(&g_screen, "CLEAR SCENE", "ENTER YES EXIT NO");
            g_clear_pending = true;
            return;
        }
        break;

    case EOS_BTN_ENTER: {

        const t_eos_storage *storage = eos_storage_fatfs();
        int result;

        if ((!state) || (g_ui.layer != EOS_LAYER_PATTERN)) {
            return;
        }

        result = (storage != 0)
                     ? eos_storage_load_pattern(storage, 0,
                                                eos_ui_slot_of(&g_ui),
                                                &g_pattern)
                     : -1;

        if (result == 0) {
            g_dirty = 1;
            eos_sync_all(&g_sync, &g_pattern);
            eos_sync_master(&g_sync, &g_pattern);
            eos_app_sample_import_pattern();
            eos_screen_toast(&g_screen, "LOADED");
        } else if (result == EOS_STORAGE_E_FORMAT) {
            eos_screen_dialog(&g_screen, "BAD FILE", "KEPT PATTERN");
        } else if (result == EOS_STORAGE_E_OPEN) {
            eos_screen_dialog(&g_screen, "NO FILE", "CHOOSE A SLOT");
        } else {
            eos_screen_dialog(&g_screen, "LOAD FAILED", "KEPT PATTERN");
        }
        return;
    }

    default:
        break;
    }

    if (eos_ui_button(&g_ui, &g_pattern, index, state)) {

        /* The panel just edited part or master parameters, so hand them
         * to the DSP instead of waiting for the next part switch. */
        eos_sync_part(&g_sync, &g_pattern, g_ui.part);
        eos_sync_master(&g_sync, &g_pattern);
        g_dirty = 1;
    }

    /* The performance overlay belongs to PERFORM only. */
    if (g_ui.layer != EOS_LAYER_PERFORM) {
        g_ui.perform_mod = false;
    }

    /* A layer key pushes its screen; PERFORM backs out to home. */
    eos_panel_follow_layer(&g_screen, g_ui.layer);
}

static uint8_t _record_pad(uint8_t pad, uint8_t vel, bool playing) {

    const volatile t_eos_playhead_state *playhead;
    uint32_t global_step = 0;
    uint32_t frames_to_next = 0;
    uint32_t frames_per_step = 0;

    if (playing) {

        playhead = eos_publish_playhead(&g_publish);

        if ((playhead == 0) || (!playhead->playing)) {
            return 0xffu;
        }

        global_step = playhead->step;
        frames_to_next = playhead->frames_to_next;
        frames_per_step = playhead->frames_per_step;
    }

    return eos_ui_record(&g_ui, &g_pattern, g_ui.layer, pad, vel, playing,
                         global_step, frames_to_next, frames_per_step);
}

static void _record_result(uint8_t step) {

    if (step != 0xffu) {
        g_screen.step = step;
        g_dirty = 1;
    }
}

static void _trigger_callback(uint8_t pad, uint8_t vel, bool state) {

    /* In the step detail the pads set the note and audition it. */
    if (g_screen.kind == EOS_SCREEN_STEP) {

        volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
        uint8_t note = 0;
        bool on = false;

        if (!eos_panel_step_pad(&g_screen, &g_ui, &g_pattern, pad, vel, state,
                                &note, &on)) {
            return;
        }

        if (on) {
            g_dirty = 1;
            eos_live_note_on(live, g_ui.part, note, (vel == 0) ? 100 : vel);
        } else {
            eos_live_note_off(live, g_ui.part, note);
        }

        return;
    }

    /* KEYBOARD plays; every other layer edits. */
    if (g_ui.layer == EOS_LAYER_PART) {

        volatile t_eos_live_ring *live = &eos_shared_cpu()->live;
        uint8_t note;
        bool on;

        if (!eos_ui_key(&g_ui, pad, state, &note, &on)) {
            return;
        }

        if (on) {
            _record_result(_record_pad(pad, vel, true));
            eos_live_note_on(live, g_ui.part, note, (vel == 0) ? 100 : vel);
        } else {
            eos_live_note_off(live, g_ui.part, note);
        }

        return;
    }

    /* RECORD turns the sequencer pads into step note entry. */
    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && g_ui.recording &&
        (!g_ui.shift)) {

        if (state) {
            _record_result(_record_pad(pad, vel, g_playing));
        }
        return;
    }

    if (eos_ui_pad(&g_ui, &g_pattern, pad, state)) {
        g_dirty = 1;
    }

    if ((g_ui.layer == EOS_LAYER_SEQUENCER) && (!g_ui.shift)) {
        g_screen.step = eos_ui_step_of(&g_ui, pad);
    }

    if (g_ui.layer == EOS_LAYER_PATTERN) {
        g_screen.slot = g_ui.browse_slot;
    }
}

/**
 * @brief   The eleven knobs write the selected part's parameter.
 *
 * Values arrive as 0..255 and are scaled to the engine's 10 bit range. The
 * patch keeps a copy so a published pattern and the file agree with what
 * the DSP is playing.
 */
static void _knob_callback(uint8_t index, uint8_t value) {

    static const char *const fields[8] = {"NOTE", "VEL",   "GATE", "PROB",
                                          "RAT",  "MICRO", "TIE",  "FILL"};

    if (g_screen.kind == EOS_SCREEN_STEP) {

        if (eos_panel_step_edit(&g_screen, &g_ui, &g_pattern, index, value)) {
            eos_screen_overlay(&g_screen, fields[(index < 8u) ? index : 0u],
                               value, 255u);
            g_dirty = 1;
        }
        return;
    }

    uint16_t param = eos_ui_knob_param_for(g_ui.part_page, index);
    char title[EOS_SCREEN_OVERLAY_LEN];
    uint16_t scaled;

    /* The first two knobs are the performance controls while that mode is
     * on, and the next publish hands them to the DSP. */
    if (eos_ui_perform_knob(&g_ui, index, value)) {
        return;
    }

    if (param == 0xffffu) {
        return;
    }

    /* The parameter page highlights the cell under the knob. */
    g_screen.focus = (index < 8u) ? index : 7u;

    scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);

    /* With MFX_HOLD lit the knobs edit the master, then the sequencer's
     * focused step, and only then the part itself. */
    if (eos_ui_master_knob(&g_ui, &g_pattern, index, scaled)) {
        eos_sync_master(&g_sync, &g_pattern);
        eos_screen_overlay(&g_screen, "MASTER FX", scaled, EOS_PARAM_MAX);
        g_dirty = 1;
        return;
    }

    if (eos_ui_lock_knob(&g_ui, &g_pattern, index, scaled)) {
        _overlay_title(title, eos_param_name(param));
        eos_screen_overlay(&g_screen, title, scaled, EOS_PARAM_MAX);
        g_dirty = 1;
        return;
    }

    eos_patch_set(&g_pattern.part[g_ui.part], param, scaled);
    _send_param(param, scaled);
    _overlay_title(title, eos_param_name(param));
    eos_screen_overlay(&g_screen, title, scaled, EOS_PARAM_MAX);
    g_dirty = 1;
}

static void _encoder_callback(uint8_t index, uint8_t value) {

    uint16_t scaled = (uint16_t)(((uint32_t)value * EOS_PARAM_MAX) / 255u);
    uint16_t param;
    char title[EOS_SCREEN_OVERLAY_LEN];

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

    eos_patch_set(&g_pattern.part[g_ui.part], param, scaled);
    _send_param(param, scaled);
    _overlay_title(title, eos_param_name(param));
    eos_screen_overlay(&g_screen, title, scaled, EOS_PARAM_MAX);
    g_dirty = 1;
}

static void _overlay_title(char *out, const char *name) {

    uint8_t pos = 0;
    uint8_t page = (uint8_t)(g_ui.part_page + 1u);

    out[pos++] = 'P';
    out[pos++] = (char)('0' + (page % 10u));
    out[pos++] = ' ';

    while ((name != NULL) && (*name != '\0') &&
           (pos < (EOS_SCREEN_OVERLAY_LEN - 1u))) {
        out[pos++] = *name++;
    }

    out[pos] = '\0';
}

static void _send_param(uint16_t param, uint16_t value) {

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    ft_set_module_param(0, (uint16_t)(((uint16_t)g_ui.part << 8) | param),
                        (int32_t)value);
}

/*----- End of file --------------------------------------------------*/
