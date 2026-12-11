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
 * @file    eos_screen.c
 *
 * @brief   The screen stack and the drawings in the user manual.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_param.h"
#include "eos_project.h"
#include "eos_screen.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SCREEN_LINE 33u
#define EOS_SCREEN_STATUS_H 6u
#define EOS_SCREEN_HEADER_Y 6u
#define EOS_SCREEN_HEADER_H 6u
#define EOS_SCREEN_RAIL_Y 52u
#define EOS_SCREEN_RAIL_H 6u
#define EOS_SCREEN_RAIL_LEFT 2u
#define EOS_SCREEN_RAIL_CELL 11u
#define EOS_SCREEN_KNOB_COUNT 11u
#define EOS_SCREEN_FOOTER_Y 58u
#define EOS_SCREEN_NO_BUTTON 0xffu

/*----- Static variable definitions ----------------------------------*/

static const char *const g_page_names[EOS_PART_PAGES] = {
    "SOUND", "OSC1", "OSC2", "ENV", "MOD", "SAMPLE"};

static const char *const g_note_names[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* The eleven printed knob labels, left to right. */
static const char *const g_knob_labels[EOS_SCREEN_KNOB_COUNT] = {
    "LV", "PA", "PI", "RS", "EG", "MD", "AT", "IF", "DE", "OS", "MS"};

/* The inline step detail reassigns the first eight knobs to step fields. */
static const char *const g_step_rail_labels[EOS_SCREEN_KNOB_COUNT] = {
    "NO", "VE", "GA", "PR", "RA", "MI", "TI", "FI", "DE", "OS", "MS"};

/*----- Static function prototypes -----------------------------------*/

static void _copy_text(char *dst, uint8_t cap, const char *src);
static void _append(char *line, uint8_t *pos, const char *text);
static void _append_num(char *line, uint8_t *pos, uint16_t value,
                        uint8_t digits);
static void _append_u32(char *line, uint8_t *pos, uint32_t value);
static void _append_plain(char *line, uint8_t *pos, uint16_t value);
static void _part_name(const t_eos_pattern *pattern, uint8_t part, char *out,
                       uint8_t cap);
static void _short_name(const char *src, char *out);
static const char *_transport(const t_eos_screen_status *status);
static void _draw_status(t_eos_gfx *gfx, const t_eos_screen_status *status);
static void _header(t_eos_gfx *gfx, const char *line);
static void _footer(t_eos_gfx *gfx, const char *line);
static void _draw_home(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern, const t_eos_ui *ui,
                       const t_eos_screen_status *status);
static void _draw_param(t_eos_gfx *gfx, const t_eos_screen *screen,
                        const t_eos_pattern *pattern, const t_eos_ui *ui,
                        const t_eos_screen_status *status);
static void _draw_steps(t_eos_gfx *gfx, const t_eos_screen *screen,
                        const t_eos_pattern *pattern, const t_eos_ui *ui,
                        const t_eos_screen_status *status);
static void _draw_step_detail(t_eos_gfx *gfx, const t_eos_screen *screen,
                              const t_eos_pattern *pattern,
                              const t_eos_ui *ui);
static void _draw_song_list(t_eos_gfx *gfx, const t_eos_screen *screen,
                            const t_eos_ui *ui,
                            const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;
    uint8_t i;
    uint8_t page = (uint8_t)(ui->browse_page & 1u);
    uint16_t selected = (uint16_t)(page * 16u + screen->slot);

    _append(line, &pos, "LIBRARY SONGS ");
    line[pos] = (char)('A' + page);
    pos++;
    line[pos] = '\0';
    _header(gfx, line);

    for (i = 0; i < 16u; i++) {

        uint8_t col = (uint8_t)(i % 8u);
        uint8_t row = (uint8_t)(i / 8u);
        uint16_t slot = (uint16_t)(page * 16u + i);
        int16_t x = (int16_t)(col * 16);
        int16_t y = (int16_t)(12 + (row * 8));
        bool occupied = status->song_map_valid &&
            (((status->song_map[slot >> 3] >> (slot & 7u)) & 1u) != 0u);
        char mark[2];

        if (i == screen->slot) {
            eos_gfx_fill(gfx, x, y, 16, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 16, 8, true);
        }

        mark[0] = occupied ? '*' : '.';
        mark[1] = '\0';

        if (i == screen->slot) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        }
    }

    pos = 0;
    _append(line, &pos, "SONG ");
    _append_num(line, &pos, (uint16_t)(selected + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos,
            (status->song_map_valid &&
             ((status->song_map[selected >> 3] >> (selected & 7u)) & 1u))
                ? "SAVED" : "EMPTY");

    if ((status->song != NULL) && (selected == screen->song)) {
        _append(line, &pos, " LEN ");
        _append_num(line, &pos, status->song->length, 2);
        _append(line, &pos, " BPM ");
        _append_num(line, &pos, status->bpm, 3);
    }

    eos_gfx_text(gfx, 1, 32, line, 1);

    _footer(gfx, "PAD SLOT  BAR PAGE  LOAD SAVE");
}

static void _draw_pattern(t_eos_gfx *gfx, const t_eos_screen *screen,

                          const t_eos_pattern *pattern, const t_eos_ui *ui,
                          const t_eos_screen_status *status);

static void _draw_song(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern,
                       const t_eos_screen_status *status);
static void _draw_sample_wave(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_sample(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_pattern *pattern, const t_eos_ui *ui,
                         const t_eos_screen_status *status);
static void _draw_samples(t_eos_gfx *gfx, const t_eos_screen *screen,
                          const t_eos_pattern *pattern, const t_eos_ui *ui);
static void _draw_system(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_screen_status *status);
static void _draw_knob_rail(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_boot(t_eos_gfx *gfx);
static void _draw_dialog(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_toast(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_overlay(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_graph(t_eos_gfx *gfx, uint8_t page,
                        const t_eos_part_patch *part);

/*----- Extern function implementations ------------------------------*/

void eos_screen_init(t_eos_screen *screen) {

    if (screen == NULL) {
        return;
    }

    memset(screen, 0, sizeof(*screen));
    screen->kind = EOS_SCREEN_HOME;
    screen->stack[0] = EOS_SCREEN_HOME;
    screen->depth = 1;
    screen->held_button = EOS_SCREEN_NO_BUTTON;
}

void eos_screen_set_root(t_eos_screen *screen, uint8_t kind) {

    if ((screen == NULL) || (kind >= EOS_SCREEN_COUNT)) {
        return;
    }

    screen->kind = kind;
    screen->stack[0] = kind;
    screen->depth = 1;
    screen->dialog_open = false;
    screen->dialog_depth = 0;
}

void eos_screen_open(t_eos_screen *screen, uint8_t kind) {

    if ((screen == NULL) || (kind >= EOS_SCREEN_COUNT)) {
        return;
    }

    if (screen->depth == 0u) {
        screen->stack[0] = EOS_SCREEN_HOME;
        screen->depth = 1;
    }

    if (screen->depth < EOS_SCREEN_STACK_MAX) {
        screen->stack[screen->depth] = kind;
        screen->depth++;
    } else {
        screen->stack[EOS_SCREEN_STACK_MAX - 1u] = kind;
    }

    screen->kind = kind;
}

bool eos_screen_back(t_eos_screen *screen) {

    if (screen == NULL) {
        return false;
    }

    if (screen->dialog_depth > 0u) {
        (void)eos_screen_dialog_answer(screen, false);
        return true;
    }

    if (screen->depth > 1u) {
        screen->depth--;
        screen->kind = screen->stack[screen->depth - 1u];
        return true;
    }

    if (screen->kind != EOS_SCREEN_HOME) {
        screen->kind = EOS_SCREEN_HOME;
        screen->stack[0] = EOS_SCREEN_HOME;
        screen->depth = 1;
        return true;
    }

    return false;
}

void eos_screen_dialog(t_eos_screen *screen, const char *title,
                       const char *body) {

    uint8_t index;

    if (screen == NULL) {
        return;
    }

    index = screen->dialog_depth;

    if (index >= EOS_SCREEN_DIALOG_MAX) {
        return;
    }

    screen->dialog_depth++;

    _copy_text(screen->dialog_title[index],
               sizeof(screen->dialog_title[index]), title);
    _copy_text(screen->dialog_body[index],
               sizeof(screen->dialog_body[index]), body);
    screen->dialog_open = true;
}

bool eos_screen_dialog_answer(t_eos_screen *screen, bool yes) {

    if ((screen == NULL) || (screen->dialog_depth == 0u)) {
        return false;
    }

    screen->dialog_depth--;
    screen->dialog_open = (screen->dialog_depth != 0u);
    return yes;
}

void eos_screen_toast(t_eos_screen *screen, const char *text) {

    if (screen == NULL) {
        return;
    }

    if (text == NULL) {
        screen->toast = false;
        screen->toast_ms = 0;
        screen->toast_text[0] = '\0';
        return;
    }

    _copy_text(screen->toast_text, sizeof(screen->toast_text), text);
    screen->toast = true;
    screen->toast_ms = 1500u;
}

void eos_screen_overlay(t_eos_screen *screen, const char *title,
                        uint16_t value, uint16_t max) {

    if (screen == NULL) {
        return;
    }

    if (title == NULL) {
        screen->overlay = false;
        screen->overlay_ms = 0;
        return;
    }

    _copy_text(screen->overlay_title, sizeof(screen->overlay_title), title);
    screen->overlay_value = value;
    screen->overlay_max = (max == 0u) ? 1u : max;
    screen->overlay_ms = 1500u;
    screen->overlay = true;
}

void eos_screen_tick(t_eos_screen *screen, uint16_t ms) {

    if (screen == NULL) {
        return;
    }

    if (screen->toast) {

        if (ms >= screen->toast_ms) {
            screen->toast = false;
            screen->toast_ms = 0;
        } else {
            screen->toast_ms = (uint16_t)(screen->toast_ms - ms);
        }
    }

    if (screen->overlay) {

        if (ms >= screen->overlay_ms) {
            screen->overlay = false;
            screen->overlay_ms = 0;
        } else {
            screen->overlay_ms = (uint16_t)(screen->overlay_ms - ms);
        }
    }
}

bool eos_screen_button(t_eos_screen *screen, uint8_t button, bool pressed) {

    if (screen == NULL) {
        return false;
    }

    if (!pressed) {
        if (button == screen->held_button) {
            screen->held_button = EOS_SCREEN_NO_BUTTON;
        }
        return false;
    }

    if (button == screen->held_button) {
        return false;
    }

    screen->held_button = button;

    if (screen->dialog_open) {
        if (button == EOS_BTN_ENTER) {
            (void)eos_screen_dialog_answer(screen, true);
            return true;
        }

        if (button == EOS_BTN_EXIT) {
            (void)eos_screen_dialog_answer(screen, false);
            return true;
        }

        return false;
    }

    switch (button) {

    case EOS_BTN_EXIT:
        return eos_screen_back(screen);

    case EOS_BTN_ENTER:
        if (screen->kind == EOS_SCREEN_HOME) {
            eos_screen_open(screen, EOS_SCREEN_PARAM);
            return true;
        }
        return false;

    case EOS_BTN_LEFT:
        if (screen->focus > 0u) {
            screen->focus--;
        }
        return true;

    case EOS_BTN_RIGHT:
        if (screen->focus < 7u) {
            screen->focus++;
        }
        return true;

    default:
        return false;
    }
}

void eos_screen_draw(const t_eos_screen *screen, const t_eos_pattern *pattern,
                     const t_eos_ui *ui, const t_eos_screen_status *status,
                     t_eos_gfx *gfx) {

    if ((screen == NULL) || (pattern == NULL) || (ui == NULL) ||
        (status == NULL) || (gfx == NULL)) {
        return;
    }

    eos_gfx_clear(gfx, false);

    if (screen->kind != EOS_SCREEN_BOOT) {
        _draw_status(gfx, status);
    }

    switch (screen->kind) {

    case EOS_SCREEN_PARAM:
        _draw_param(gfx, screen, pattern, ui, status);
        break;

    case EOS_SCREEN_STEPS:
        _draw_steps(gfx, screen, pattern, ui, status);
        break;

    case EOS_SCREEN_STEP:
        _draw_step_detail(gfx, screen, pattern, ui);
        break;

    case EOS_SCREEN_PATTERN:
        _draw_pattern(gfx, screen, pattern, ui, status);
        break;

    case EOS_SCREEN_SONG:
        _draw_song(gfx, screen, pattern, status);
        break;

    case EOS_SCREEN_SAMPLE:
        _draw_sample(gfx, screen, pattern, ui, status);
        break;

    case EOS_SCREEN_SAMPLES:
        _draw_samples(gfx, screen, pattern, ui);
        break;

    case EOS_SCREEN_SYSTEM:
        _draw_system(gfx, screen, status);
        break;

    case EOS_SCREEN_BOOT:
        _draw_boot(gfx);
        break;

    case EOS_SCREEN_HOME:
    default:
        _draw_home(gfx, screen, pattern, ui, status);
        break;
    }

    if (screen->kind != EOS_SCREEN_BOOT) {
        _draw_knob_rail(gfx, screen);
    }

    if (screen->overlay && (screen->overlay_ms > 0u)) {
        _draw_overlay(gfx, screen);
    }

    if (screen->dialog_depth > 0u) {
        _draw_dialog(gfx, screen);
    }

    if (screen->toast && (screen->toast_ms > 0u)) {
        _draw_toast(gfx, screen);
    }
}

/*----- Static function implementations ------------------------------*/

static void _copy_text(char *dst, uint8_t cap, const char *src) {

    uint8_t i = 0;

    if ((dst == NULL) || (cap == 0u)) {
        return;
    }

    if (src != NULL) {
        while ((src[i] != '\0') && (i < (uint8_t)(cap - 1u))) {
            char c = src[i];

            if ((c >= 'a') && (c <= 'z')) {
                c = (char)(c - 'a' + 'A');
            }

            dst[i] = c;
            i++;
        }
    }

    dst[i] = '\0';
}

static void _append(char *line, uint8_t *pos, const char *text) {

    while ((*text != '\0') && (*pos < 32u)) {
        line[*pos] = *text;
        (*pos)++;
        text++;
    }

    line[*pos] = '\0';
}

static void _append_num(char *line, uint8_t *pos, uint16_t value,
                        uint8_t digits) {

    char buf[6];
    uint8_t i;

    if (digits > 5u) {
        digits = 5u;
    }

    for (i = 0; i < digits; i++) {
        buf[digits - 1u - i] = (char)('0' + (value % 10u));
        value = (uint16_t)(value / 10u);
    }

    buf[digits] = '\0';
    _append(line, pos, buf);
}

static void _append_u32(char *line, uint8_t *pos, uint32_t value) {

    char buf[11];
    uint8_t i = 0;

    do {
        buf[i++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while ((value > 0u) && (i < 10u));

    while (i > 0u) {
        i--;
        line[*pos] = buf[i];
        (*pos)++;
    }

    line[*pos] = '\0';
}

static void _append_plain(char *line, uint8_t *pos, uint16_t value) {

    char buf[6];
    uint8_t i = 0;

    if (value == 0u) {
        buf[i++] = '0';
    } else {
        while ((value > 0u) && (i < 5u)) {
            buf[i++] = (char)('0' + (value % 10u));
            value = (uint16_t)(value / 10u);
        }
    }

    while (i > 0u) {
        i--;
        line[*pos] = buf[i];
        (*pos)++;
    }

    line[*pos] = '\0';
}

static void _part_name(const t_eos_pattern *pattern, uint8_t part, char *out,
                       uint8_t cap) {

    if ((pattern == NULL) || (part >= EOS_PART_COUNT)) {
        _copy_text(out, cap, "PART");
        return;
    }

    if (pattern->part[part].name[0] == '\0') {
        _copy_text(out, cap, "PART");
        return;
    }

    _copy_text(out, cap, pattern->part[part].name);
}

static void _short_name(const char *src, char *out) {

    uint8_t i;

    if (src == NULL) {
        out[0] = '\0';
        return;
    }

    for (i = 0; (i < 3u) && (src[i] != '\0'); i++) {
        char c = src[i];

        if ((c >= 'a') && (c <= 'z')) {
            c = (char)(c - 'a' + 'A');
        }

        out[i] = c;
    }

    out[i] = '\0';
}

void eos_screen_note_name(uint8_t note, char *out) {

    uint8_t octave;
    uint8_t pos = 0;

    if (out == NULL) {
        return;
    }

    if (note >= 128u) {
        _copy_text(out, 5, "OFF");
        return;
    }

    _copy_text(out, 5, g_note_names[note % 12u]);
    octave = (uint8_t)(note / 12u);
    pos = (uint8_t)strlen(out);

    /* The manual names note 0 C0, so 120 is C10 and 127 is G10. */
    if (octave >= 10u) {
        out[pos++] = '1';
        out[pos++] = '0';
    } else {
        out[pos++] = (char)('0' + octave);
    }

    out[pos] = '\0';
}

static const char *_transport(const t_eos_screen_status *status) {

    if (status->recording) {
        return "REC";
    }

    return status->playing ? "PLAY" : "STOP";
}

void eos_screen_status_line(const t_eos_screen_status *status, char *out,
                            uint8_t cap) {

    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;

    if ((status == NULL) || (out == NULL)) {
        return;
    }

    _append(line, &pos, "S");
    _append_num(line, &pos, (uint16_t)(status->scene + 1u), 1);
    _append(line, &pos, " P");
    _append_num(line, &pos, (uint16_t)(status->part + 1u), 2);
    _append(line, &pos, " ");
    _append_num(line, &pos, status->bpm, 3);
    _append(line, &pos, " ");
    _append(line, &pos, _transport(status));
    _append(line, &pos, " B");
    _append_num(line, &pos, (uint16_t)(status->bar + 1u), 1);

    if (status->dirty) {
        _append(line, &pos, " *");
    }

    _copy_text(out, cap, line);
}

static void _draw_status(t_eos_gfx *gfx, const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];

    eos_screen_status_line(status, line, EOS_SCREEN_LINE);
    eos_gfx_fill(gfx, 0, 0, EOS_GFX_WIDTH, EOS_SCREEN_STATUS_H, true);
    eos_gfx_text_inv(gfx, 1, 0, line, 1);
}

static void _header(t_eos_gfx *gfx, const char *line) {

    eos_gfx_fill(gfx, 0, EOS_SCREEN_HEADER_Y, EOS_GFX_WIDTH,
                 EOS_SCREEN_HEADER_H, true);
    eos_gfx_text_inv(gfx, 1, EOS_SCREEN_HEADER_Y, line, 1);
}

static void _footer(t_eos_gfx *gfx, const char *line) {

    eos_gfx_fill(gfx, 0, EOS_SCREEN_FOOTER_Y, EOS_GFX_WIDTH,
                 EOS_GFX_HEIGHT - EOS_SCREEN_FOOTER_Y, true);
    eos_gfx_text_inv(gfx, 1, EOS_SCREEN_FOOTER_Y, line, 1);
}

static char _pan_letter(uint16_t pan) {

    if (pan < (EOS_PARAM_MAX / 3u)) {
        return 'L';
    }

    if (pan > ((EOS_PARAM_MAX * 2u) / 3u)) {
        return 'R';
    }

    return 'C';
}

static void _draw_home(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern, const t_eos_ui *ui,
                       const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    char name[8];
    uint8_t pos = 0;
    uint8_t part;
    uint16_t level;
    uint16_t cutoff;
    uint16_t pan;

    (void)screen;

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "PERFORM  ");
    _append(line, &pos, name);

    if (ui->layer == EOS_LAYER_PART) {
        _append(line, &pos, "  KEYBOARD");
    }

    _header(gfx, line);

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t col = (uint8_t)(part % 4u);
        uint8_t row = (uint8_t)(part / 4u);
        int16_t x = (int16_t)(col * 32);
        int16_t y = (int16_t)(12 + (row * 8));
        uint16_t part_level =
            eos_patch_get(&pattern->part[part], EOS_P_AMP_LEVEL);
        uint8_t meter = (uint8_t)((part_level * 4u) / EOS_PARAM_MAX);
        bool selected = (part == ui->part);
        bool muted = ((pattern->scene[ui->scene].mute >> part) & 1u) != 0;
        bool solo = ((pattern->scene[ui->scene].solo >> part) & 1u) != 0;

        if (selected) {
            eos_gfx_fill(gfx, x, y, 32, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 32, 8, true);
        }

        pos = 0;
        _append_num(line, &pos, (uint16_t)(part + 1u), 2);
        line[pos] = '\0';
        if (selected) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 1), (int16_t)(y + 1), line, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 1), (int16_t)(y + 1), line, 1);
        }

        _part_name(pattern, part, name, sizeof(name));
        _short_name(name, line);
        if (selected) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 9), (int16_t)(y + 1), line, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 9), (int16_t)(y + 1), line, 1);
        }

        if (meter > 0u) {
            eos_gfx_fill(gfx, (int16_t)(x + 1), (int16_t)(y + 6), meter, 2,
                         !selected);
        }

        if (muted) {
            eos_gfx_text(gfx, (int16_t)(x + 28), (int16_t)(y + 1), "-", 1);
        }

        if (solo) {
            eos_gfx_text(gfx, (int16_t)(x + 28), (int16_t)(y + 1), "S", 1);
        }

        if (status->playing && (part == ui->part)) {
            eos_gfx_pixel(gfx, (int16_t)(x + 29), (int16_t)(y + 6),
                          !selected);
        }
    }

    level = eos_patch_get(&pattern->part[ui->part], EOS_P_AMP_LEVEL);
    cutoff = eos_patch_get(&pattern->part[ui->part], EOS_P_CUTOFF);
    pan = eos_patch_get(&pattern->part[ui->part], EOS_P_PAN);

    _part_name(pattern, ui->part, name, sizeof(name));
    _short_name(name, line);
    pos = (uint8_t)strlen(line);
    _append(line, &pos, "  LVL ");
    _append_num(line, &pos, (uint16_t)((level * 100u) / EOS_PARAM_MAX), 3);
    _append(line, &pos, "  CUT ");
    _append_num(line, &pos, cutoff, 4);
    _append(line, &pos, "  PAN ");
    line[pos] = _pan_letter(pan);
    pos++;
    line[pos] = '\0';
    eos_gfx_text(gfx, 1, 45, line, 1);

    _footer(gfx, "PAD PART TRIG PAGE ENTER SOUND");
}

static void _draw_param(t_eos_gfx *gfx, const t_eos_screen *screen,
                        const t_eos_pattern *pattern, const t_eos_ui *ui,
                        const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];

    (void)status;
    char name[8];
    char value[8];
    uint8_t pos = 0;
    uint8_t knob;
    uint8_t page = ui->part_page;

    if (page >= EOS_PART_PAGES) {
        page = 0;
    }

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "A");
    _append_num(line, &pos, (uint16_t)((eos_ui_slot_of(ui) % 16u) + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _append(line, &pos, " ");
    _append(line, &pos, g_page_names[page]);
    _append(line, &pos, " ");
    _append_num(line, &pos, (uint16_t)(page + 1u), 1);
    _append(line, &pos, "/6");
    _header(gfx, line);

    for (knob = 0; knob < 8u; knob++) {

        uint16_t param = eos_ui_knob_param_for(page, knob);
        int16_t x = (int16_t)(knob * 16);
        const char *enum_name;
        uint16_t raw;

        if (param == 0xffffu) {
            _short_name("---", line);
            eos_gfx_text(gfx, (int16_t)(x + 1), 12, line, 1);
            continue;
        }

        _short_name(eos_param_name(param), line);
        eos_gfx_text(gfx, (int16_t)(x + 1), 12, line, 1);

        raw = eos_patch_get(&pattern->part[ui->part], param);
        enum_name = eos_param_value_name(param, raw);

        if (enum_name != NULL) {
            _short_name(enum_name, value);
        } else {
            uint16_t shown = (raw > 999u) ? 999u : raw;
            uint8_t vpos = 0;

            _append_num(value, &vpos, shown, 3);
            value[vpos] = '\0';
        }

        eos_gfx_text(gfx, (int16_t)(x + 1), 18, value, 1);

        if (knob == screen->focus) {
            eos_gfx_invert(gfx, x, 11, 16, 13);
        }
    }

    _draw_graph(gfx, page, &pattern->part[ui->part]);

    pos = 0;
    _append(line, &pos, "PAGE ");
    _append_num(line, &pos, (uint16_t)(page + 1u), 1);
    _append(line, &pos, "/6 ");
    for (knob = 0; knob < EOS_PART_PAGES; knob++) {
        _append(line, &pos, (knob == page) ? "*" : ".");
    }
    _append(line, &pos, " KNOB EDIT");
    _footer(gfx, line);
}

static int16_t _filter_graph_y(const t_eos_part_patch *part, int16_t x) {

    uint16_t type = eos_patch_get(part, EOS_P_FILTER_TYPE);
    uint16_t cutoff = eos_patch_get(part, EOS_P_CUTOFF);
    uint16_t resonance = eos_patch_get(part, EOS_P_RESONANCE);
    int16_t knee = (int16_t)(((uint32_t)cutoff * 127u) / EOS_PARAM_MAX);
    int16_t y;

    if (knee < 2) {
        knee = 2;
    }
    if (knee > 125) {
        knee = 125;
    }

    if (type == EOS_FILTER_HP) {
        y = (x < knee) ? (int16_t)(50 - (x * 20 / knee)) : 30;
    } else if (type == EOS_FILTER_BP) {
        int16_t d = (x < knee) ? (int16_t)(knee - x) : (int16_t)(x - knee);

        y = (int16_t)(26 + (d * 24 / 64));
        if (y > 50) {
            y = 50;
        }
    } else {
        y = (x < knee) ? 30
                       : (int16_t)(30 + ((x - knee) * 20 / (127 - knee)));
    }

    if ((x >= (knee - 2)) && (x <= (knee + 2))) {
        y -= (int16_t)(((uint32_t)resonance * 4u) / EOS_PARAM_MAX);
        if (y < 26) {
            y = 26;
        }
    }

    return y;
}

static int16_t _env_graph_y(const t_eos_part_patch *part, int16_t x) {

    uint16_t attack = eos_patch_get(part, EOS_P_AMP_ATTACK);
    uint16_t decay = eos_patch_get(part, EOS_P_AMP_DECAY);
    uint16_t sustain = eos_patch_get(part, EOS_P_AMP_SUSTAIN);
    int16_t ax = (int16_t)(((uint32_t)attack * 31u) / EOS_PARAM_MAX);
    int16_t dx = (int16_t)(((uint32_t)decay * 31u) / EOS_PARAM_MAX);
    int16_t sy = (int16_t)(50 - (((uint32_t)sustain * 24u) / EOS_PARAM_MAX));

    if (ax < 2) {
        ax = 2;
    }
    if (dx < 2) {
        dx = 2;
    }

    if (x < ax) {
        return (int16_t)(50 - (x * 24 / ax));
    }
    if (x < (ax + dx)) {
        return (int16_t)(26 + ((x - ax) * (sy - 26) / dx));
    }
    if (x < 96) {
        return sy;
    }

    return (int16_t)(sy + ((x - 96) * (50 - sy) / 31));
}

static int16_t _osc_graph_y(const t_eos_part_patch *part, uint8_t page,
                            int16_t x) {

    uint16_t type = eos_patch_get(part,
                                  (page == EOS_PAGE_OSC1) ? EOS_P_OSC1_TYPE
                                                          : EOS_P_OSC2_TYPE);
    uint16_t shape = eos_patch_get(part,
                                   (page == EOS_PAGE_OSC1) ? EOS_P_OSC1_SHAPE
                                                           : EOS_P_OSC2_SHAPE);
    int16_t phase = (int16_t)((x * 4) % 32);
    int16_t tri = (int16_t)((phase < 16) ? phase : (31 - phase));
    int16_t peak = (int16_t)(8 + (((uint32_t)shape * 8u) / 256u));

    switch (type) {
    case EOS_OSC_WAVETABLE:
        return (int16_t)(50 - (phase * 24 / 31));
    case EOS_OSC_FM:
        return (phase < 16) ? 26 : 50;
    case EOS_OSC_NOISE:
        return (int16_t)(38 + ((x % 7) - 3));
    case EOS_OSC_OFF:
        return 38;
    default: {
        int16_t y = (int16_t)(50 - (tri * 24 / peak));

        return (y < 26) ? 26 : y;
    }
    }
}

static int16_t _sample_graph_y(const t_eos_part_patch *part, int16_t x) {

    uint16_t start = eos_patch_get(part, EOS_P_SAMPLE_START);
    uint16_t end = eos_patch_get(part, EOS_P_SAMPLE_END);
    int16_t sx = (int16_t)(((uint32_t)start * 127u) / EOS_PARAM_MAX);
    int16_t ex = (int16_t)(((uint32_t)end * 127u) / EOS_PARAM_MAX);

    if (ex <= sx) {
        ex = sx + 1;
    }
    if ((x < sx) || (x > ex)) {
        return 50;
    }

    return (int16_t)(38 + ((x % 7) - 3));
}

static void _draw_mod_graph(t_eos_gfx *gfx, const t_eos_part_patch *part) {

    uint8_t i;

    for (i = 0; i < EOS_MOD_SLOT_COUNT; i++) {

        const t_eos_mod_slot *slot = &part->mod.slot[i];
        int16_t y = (int16_t)(27 + (i * 3));
        int16_t x1;
        int16_t x2;

        if (slot->source == EOS_SRC_NONE) {
            continue;
        }

        x1 = (int16_t)(((uint16_t)slot->source * 40u) /
                       (EOS_SRC_COUNT - 1u));
        x2 = (int16_t)(40 + (((uint16_t)slot->dest * 86u) /
                             EOS_PART_PARAM_COUNT));

        eos_gfx_line(gfx, x1, y, x2, y, true);
        eos_gfx_pixel(gfx, x1, y, true);
        eos_gfx_pixel(gfx, x2, y, true);
    }
}

static void _draw_graph(t_eos_gfx *gfx, uint8_t page,
                        const t_eos_part_patch *part) {

    int16_t x;

    eos_gfx_box(gfx, 0, 25, EOS_GFX_WIDTH, 27, true);

    if (page == EOS_PAGE_MOD) {
        _draw_mod_graph(gfx, part);
        return;
    }

    for (x = 1; x < 127; x++) {

        int16_t y;

        if (page == EOS_PAGE_ENVELOPES) {
            y = _env_graph_y(part, x);
        } else if (page == EOS_PAGE_OSC1 || page == EOS_PAGE_OSC2) {
            y = _osc_graph_y(part, page, x);
        } else if (page == EOS_PAGE_SAMPLER) {
            y = _sample_graph_y(part, x);
        } else {
            y = _filter_graph_y(part, x);
        }

        eos_gfx_pixel(gfx, x, y, true);
    }
}

static void _draw_steps(t_eos_gfx *gfx, const t_eos_screen *screen,
                        const t_eos_pattern *pattern, const t_eos_ui *ui,
                        const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    char name[8];
    char note[8];
    uint8_t pos = 0;
    uint8_t i;
    uint8_t first = (uint8_t)(ui->page * 16u);
    uint8_t step_index = (screen->step < EOS_MAX_STEPS) ? screen->step : 0u;
    const t_eos_step *step = &pattern->pattern[ui->part].steps[step_index];

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "SEQUENCE ");
    _append(line, &pos, name);
    _append(line, &pos, " ");
    _append_num(line, &pos, (uint16_t)(first + 1u), 1);
    _append(line, &pos, "-");
    _append_num(line, &pos, (uint16_t)(first + 16u), 1);
    _header(gfx, line);

    for (i = 0; i < 16u; i++) {

        uint8_t index = (uint8_t)(first + i);
        uint8_t col = (uint8_t)(i % 8u);
        uint8_t row = (uint8_t)(i / 8u);
        int16_t x = (int16_t)(col * 16);
        int16_t y = (int16_t)(12 + (row * 8));
        const t_eos_step *s = &pattern->pattern[ui->part].steps[index];
        bool focused = (index == screen->step);
        bool playing = status->playing && (status->bar == ui->page) &&
                       (status->step == i);
        char mark[2];

        if (playing) {
            eos_gfx_fill(gfx, x, y, 16, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 16, 8, true);
        }

        /* The focus ring stays visible on a filled playhead cell. */
        if (focused) {
            eos_gfx_box(gfx, (int16_t)(x + 1), (int16_t)(y + 1), 14, 6,
                        !playing);
        }

        if ((s->flags & EOS_STEP_TIE) != 0) {
            mark[0] = 'T';
        } else if ((s->flags & EOS_STEP_SLIDE) != 0) {
            mark[0] = 'S';
        } else if ((s->flags & EOS_STEP_FILL) != 0) {
            mark[0] = 'F';
        } else if ((s->flags & EOS_STEP_ACTIVE) != 0) {
            mark[0] = '#';
        } else {
            mark[0] = '.';
        }
        mark[1] = '\0';

        if (playing) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
            eos_gfx_fill(gfx, (int16_t)(x + 6), (int16_t)(y + 3), 4, 2, false);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        }

        if (s->lock_count > 0u) {
            eos_gfx_pixel(gfx, (int16_t)(x + 13), (int16_t)(y + 2), !playing);
        }
    }

    eos_screen_note_name(step->note, note);
    pos = 0;
    _append(line, &pos, "STEP ");
    _append_num(line, &pos, (uint16_t)(step_index + 1u), 2);
    _append(line, &pos, " NOTE ");
    _append(line, &pos, note);
    _append(line, &pos, " VEL ");
    _append_num(line, &pos, step->vel, 3);
    _append(line, &pos, " GATE ");
    _append_num(line, &pos, step->gate, 3);
    eos_gfx_text(gfx, 1, 32, line, 1);

    pos = 0;
    _append(line, &pos, "PROB ");
    _append_num(line, &pos, step->prob, 3);
    _append(line, &pos, " RAT ");
    _append_num(line, &pos, step->ratchet, 1);
    _append(line, &pos, " MICRO ");
    if (step->micro < 0) {
        _append(line, &pos, "-");
        _append_num(line, &pos, (uint16_t)(-step->micro), 2);
    } else {
        _append(line, &pos, "+");
        _append_num(line, &pos, (uint16_t)step->micro, 2);
    }
    _append(line, &pos, " LOCKS ");
    _append_num(line, &pos, step->lock_count, 1);
    eos_gfx_text(gfx, 1, 40, line, 1);

    if (ui->lock_focus) {
        eos_gfx_text(gfx, 1, 46, "LOCK EDIT", 1);
    }

    _footer(gfx, "PAD STEP BAR PAGE ENTER DETAIL");
}

static void _step_value(const t_eos_step *step, uint8_t field, char *value) {

    uint8_t pos = 0;
    int16_t micro;

    switch (field) {

    case 0:
        eos_screen_note_name(step->note, value);
        return;

    case 1:
        _append_num(value, &pos, step->vel, 3);
        return;

    case 2:
        _append_num(value, &pos, step->gate, 3);
        return;

    case 3:
        _append_num(value, &pos, step->prob, 3);
        return;

    case 4:
        _append_num(value, &pos, step->ratchet, 1);
        return;

    case 5:
        micro = step->micro;
        value[0] = (micro < 0) ? '-' : '+';

        if (micro < 0) {
            micro = (int16_t)-micro;
        }

        pos = 1;
        _append_num(value, &pos, (uint16_t)micro, 2);
        return;

    case 6:
        _copy_text(value, 4,
                   ((step->flags & EOS_STEP_TIE) != 0) ? "ON" : "OFF");
        return;

    default:
        _copy_text(value, 4,
                   ((step->flags & EOS_STEP_FILL) != 0) ? "ON" : "OFF");
        return;
    }
}

static void _draw_step_detail(t_eos_gfx *gfx, const t_eos_screen *screen,
                              const t_eos_pattern *pattern,
                              const t_eos_ui *ui) {

    static const char *const labels[8] = {
        "NOTE", "VEL", "GATE", "PROB", "RAT", "MICRO", "TIE", "FILL"};
    char line[EOS_SCREEN_LINE];
    char value[8];
    uint8_t pos = 0;
    uint8_t step_index = (screen->step < EOS_MAX_STEPS) ? screen->step : 0u;
    const t_eos_step *step = &pattern->pattern[ui->part].steps[step_index];
    uint8_t field;
    uint8_t focus = (screen->focus < 8u) ? screen->focus : 0u;

    _append(line, &pos, "STEP ");
    _append_num(line, &pos, (uint16_t)(step_index + 1u), 2);
    _append(line, &pos, " PART ");
    _append_num(line, &pos, (uint16_t)(ui->part + 1u), 2);
    _append(line, &pos, " LOCK ");
    _append_num(line, &pos, step->lock_count, 1);
    _header(gfx, line);

    for (field = 0; field < 8u; field++) {

        int16_t x = (int16_t)((field % 2u) * 64u);
        int16_t y = (int16_t)(14u + ((field / 2u) * 10u));

        _step_value(step, field, value);
        eos_gfx_text(gfx, (int16_t)(x + 1), y, labels[field], 1);
        eos_gfx_text(gfx, (int16_t)(x + 34), y, value, 1);

        if (field == focus) {
            eos_gfx_invert(gfx, x, y, 63, 8);
        }
    }

    _footer(gfx, "KNOB EDIT ENTER OK EXIT NO");
}

static void _draw_pattern(t_eos_gfx *gfx, const t_eos_screen *screen,
                          const t_eos_pattern *pattern, const t_eos_ui *ui,
                          const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    char name[8];
    uint8_t pos = 0;
    uint8_t i;
    uint8_t bank = ui->browse_page;

    if (ui->browse_songs) {
        _draw_song_list(gfx, screen, ui, status);
        return;
    }

    _short_name(pattern->name, name);

    _append(line, &pos, "LIBRARY PATTERNS ");
    line[pos] = (char)('A' + (bank % 16u));
    pos++;
    line[pos] = '\0';
    _header(gfx, line);

    for (i = 0; i < 16u; i++) {

        uint8_t col = (uint8_t)(i % 8u);
        uint8_t row = (uint8_t)(i / 8u);
        uint16_t slot = (uint16_t)((uint16_t)bank * 16u + i);
        int16_t x = (int16_t)(col * 16);
        int16_t y = (int16_t)(12 + (row * 8));
        bool occupied = status->bank_map_valid &&
            (((status->bank_map[slot >> 3] >> (slot & 7u)) & 1u) != 0u);
        char mark[2];

        if (i == screen->slot) {
            eos_gfx_fill(gfx, x, y, 16, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 16, 8, true);
        }

        mark[0] = occupied ? '*' : '.';
        mark[1] = '\0';

        if (i == screen->slot) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        }
    }

    pos = 0;
    _append(line, &pos, "NAME ");
    _append(line, &pos, name);
    _append(line, &pos, " LEN ");
    _append_num(line, &pos, pattern->pattern[ui->part].length, 3);
    _append(line, &pos, " TEMPO ");
    _append_num(line, &pos, status->bpm, 3);
    eos_gfx_text(gfx, 1, 32, line, 1);

    pos = 0;
    _append(line, &pos, status->dirty ? "DIRTY" : "SAVED");
    _append(line, &pos, " SLOT ");
    _append_num(line, &pos,
                (uint16_t)((uint16_t)bank * 16u + screen->slot + 1u), 3);
    _append(line, &pos, " SW ");
    _append_num(line, &pos, pattern->swing, 2);
    eos_gfx_text(gfx, 1, 40, line, 1);

    _footer(gfx, "PAD SLOT  BAR BANK  LOAD");
}

static void _draw_song(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern,
                       const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;
    uint8_t i;
    uint8_t playing = 0;
    uint8_t count = (status->song != 0) ? status->song->length : 0u;

    (void)pattern;

    _append(line, &pos, "SONG ");
    _append_num(line, &pos, (uint16_t)(screen->song + 1u), 2);
    _append(line, &pos, " CHAIN ");
    _append_num(line, &pos, count, 2);
    _append(line, &pos, " BAR ");
    _append_num(line, &pos, (uint16_t)(status->bar + 1u), 2);
    _header(gfx, line);

    if (count > 0u) {
        playing = (uint8_t)(status->bar % count);
    }

    for (i = 0; i < 4u; i++) {

        int16_t y = (int16_t)(12 + (i * 10));
        uint8_t entry = (uint8_t)(screen->entry + i);
        const t_eos_song_entry *song_entry;
        int16_t transpose;

        if ((status->song == 0) || (entry >= count)) {
            break;
        }

        song_entry = &status->song->entry[entry];
        transpose = song_entry->transpose;

        if (entry == playing) {
            eos_gfx_fill(gfx, 0, y, EOS_GFX_WIDTH, 9, true);
        }

        pos = 0;
        _append_num(line, &pos, (uint16_t)(entry + 1u), 2);
        _append(line, &pos, " A");
        _append_num(line, &pos,
                    (uint16_t)((song_entry->pattern % 16u) + 1u), 2);
        _append(line, &pos, " x");
        _append_num(line, &pos, song_entry->repeats, 2);
        _append(line, &pos, (transpose < 0) ? " T-" : " T+");
        _append_num(line, &pos,
                    (uint16_t)((transpose < 0) ? -transpose : transpose), 2);
        _append(line, &pos, " S");
        _append_num(line, &pos, (uint16_t)(song_entry->scene + 1u), 1);
        _append(line, &pos, " B");
        _append_num(line, &pos, song_entry->bars, 2);

        if (entry == playing) {
            eos_gfx_text_inv(gfx, 1, y, line, 1);
        } else {
            eos_gfx_text(gfx, 1, y, line, 1);
        }
    }

    if (count == 0u) {
        eos_gfx_text(gfx, 1, 14, "NO ENTRIES", 1);
    }

    _footer(gfx, "ENTER ADD KNOB ED ERASE DEL");
}

static void _draw_samples(t_eos_gfx *gfx, const t_eos_screen *screen,
                          const t_eos_pattern *pattern, const t_eos_ui *ui) {

    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;
    uint8_t page = (uint8_t)(screen->slot / EOS_PAD_COUNT);
    uint8_t i;

    if (page > 3u) {
        page = 3u;
    }

    _append(line, &pos, "LIBRARY SAMPLES ");
    _append_num(line, &pos, (uint16_t)(page + 1u), 1);
    _append(line, &pos, "/4");
    _header(gfx, line);

    for (i = 0; i < EOS_PAD_COUNT; i++) {

        uint8_t col = (uint8_t)(i % 4u);
        uint8_t row = (uint8_t)(i / 4u);
        int16_t x = (int16_t)(col * 32);
        int16_t y = (int16_t)(12 + (row * 10));
        uint8_t slot = (uint8_t)((page * EOS_PAD_COUNT) + i);
        bool used = screen->sample_map_valid &&
                    ((screen->sample_map[slot >> 3] >> (slot & 7u)) & 1u);
        bool selected = (slot == screen->slot);
        char mark[5];
        uint8_t mark_pos = 0;

        if (selected) {
            eos_gfx_fill(gfx, x, y, 31, 9, true);
        } else {
            eos_gfx_box(gfx, x, y, 31, 9, true);
        }

        _append_num(mark, &mark_pos, (uint16_t)(slot + 1u), 2);
        mark[mark_pos++] = used ? '*' : '.';
        mark[mark_pos] = '\0';

        if (selected) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 2), (int16_t)(y + 1), mark, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 2), (int16_t)(y + 1), mark, 1);
        }
    }

    pos = 0;
    _append(line, &pos, "PART ");
    _append_num(line, &pos, (uint16_t)(ui->part + 1u), 2);
    _append(line, &pos, " SMP ");
    _append_num(line, &pos, pattern->part[ui->part].p[EOS_P_SAMPLE_SLOT], 2);
    _append(line, &pos, " SEL ");
    _append_num(line, &pos, (uint16_t)(screen->slot + 1u), 2);
    eos_gfx_text(gfx, 1, 46, line, 1);

    _footer(gfx, "ENTER OPEN SH ASSIGN");
}

static void _draw_sample_wave(t_eos_gfx *gfx, const t_eos_screen *screen) {

    uint32_t frames = screen->sample_frames;
    uint8_t channels = screen->sample_channels;
    int16_t x;

    eos_gfx_box(gfx, 0, 14, EOS_GFX_WIDTH, 16, true);

    if ((screen->sample_pcm == NULL) || (frames == 0u) ||
        ((channels != 1u) && (channels != 2u))) {
        eos_gfx_text(gfx, 3, 19, "NO WAVEFORM", 1);
        return;
    }

    for (x = 1; x <= 126; x++) {

        uint32_t base = (uint32_t)(((uint64_t)frames * (uint32_t)(x - 1)) /
                                   126u);
        uint32_t span = frames / 126u;
        uint32_t stride;
        uint32_t count;
        uint32_t i;
        int32_t low = 32767;
        int32_t high = -32768;
        int16_t y0;
        int16_t y1;

        if (span == 0u) {
            span = 1u;
        }

        stride = span / 32u;
        if (stride == 0u) {
            stride = 1u;
        }

        count = span / stride;
        if (count > 32u) {
            count = 32u;
        }
        if (count == 0u) {
            count = 1u;
        }

        for (i = 0; i < count; i++) {

            uint32_t frame = base + (i * stride);
            int32_t value;

            if (frame >= frames) {
                break;
            }

            value = screen->sample_pcm[frame * channels];

            if (value < low) {
                low = value;
            }
            if (value > high) {
                high = value;
            }
        }

        if (low > high) {
            low = 0;
            high = 0;
        }

        y0 = (int16_t)(21 - ((high * 6) / 32768));
        y1 = (int16_t)(21 - ((low * 6) / 32768));

        if (y0 < 15) {
            y0 = 15;
        }
        if (y0 > 28) {
            y0 = 28;
        }
        if (y1 < 15) {
            y1 = 15;
        }
        if (y1 > 28) {
            y1 = 28;
        }

        eos_gfx_line(gfx, x, y0, x, y1, true);
    }
}

static void _draw_sample(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_pattern *pattern, const t_eos_ui *ui,
                         const t_eos_screen_status *status) {

    const char *loop;
    char line[EOS_SCREEN_LINE];
    char name[8];
    uint8_t pos = 0;

    (void)status;

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "SAMPLE ");
    _append_num(line, &pos, (uint16_t)(screen->slot + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _header(gfx, line);

    if (!screen->sample_valid) {
        eos_gfx_text(gfx, 1, 16, "NO SAMPLE", 1);
        eos_gfx_text(gfx, 1, 24, "WRITE TO IMPORT", 1);
        _footer(gfx, "ENTER AUD WRI IMP SH ASSIGN");
        return;
    }

    _draw_sample_wave(gfx, screen);

    if (screen->sample_editable) {

        pos = 0;
        _append(line, &pos, "START ");
        _append_num(line, &pos, screen->sample_start, 4);
        _append(line, &pos, " END ");
        _append_num(line, &pos, screen->sample_end, 4);
        eos_gfx_text(gfx, 1, 32, line, 1);

        loop = eos_param_value_name(EOS_P_SAMPLE_LOOP, screen->sample_loop);

        pos = 0;
        _append(line, &pos, "LOOP ");
        _append(line, &pos, (loop != NULL) ? loop : "OFF");
        _append(line, &pos, " TUNE ");
        _append_num(line, &pos, screen->sample_tune, 4);
        eos_gfx_text(gfx, 1, 40, line, 1);
    } else {
        eos_gfx_text(gfx, 1, 32, "SHIFT+ENTER ASSIGN", 1);
        eos_gfx_text(gfx, 1, 40, "TO EDIT START END", 1);
    }

    pos = 0;
    _append(line, &pos, "CH ");
    _append_num(line, &pos, screen->sample_channels, 1);
    _append(line, &pos, " ROOT ");
    _append_num(line, &pos, screen->sample_root, 3);
    _append(line, &pos, " ");
    _append_u32(line, &pos, screen->sample_rate / 1000u);
    _append(line, &pos, "K");
    eos_gfx_text(gfx, 1, 48, line, 1);

    _footer(gfx, screen->sample_editable ? "K1-5 EDIT ENTER AUD"
                                         : "SH ASSIGN ENTER AUD");
}

static void _draw_system(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_screen_status *status) {

    static const char *const pages[6] = {"GLOBAL", "MIDI", "USB",
                                         "CARD", "INFO", "PROJECT"};
    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;
    uint8_t page = screen->system_page;

    if (page >= 6u) {
        page = 0;
    }

    _append(line, &pos, "SYSTEM ");
    _append(line, &pos, pages[page]);
    _append(line, &pos, " ");
    _append_num(line, &pos, (uint16_t)(page + 1u), 1);
    _append(line, &pos, "/6 ");
    _append_num(line, &pos, status->bpm, 3);
    _append(line, &pos, " BPM");
    _header(gfx, line);

    if (page == 1u) {

        pos = 0;
        _append(line, &pos, "CLOCK ");
        _append(line, &pos, status->clock_external ? "MIDI" : "INT");
        _append(line, &pos, " SEND ");
        _append(line, &pos, status->clock_send ? "ON" : "OFF");
        eos_gfx_text(gfx, 1, 14, line, 1);

        pos = 0;
        _append(line, &pos, "TEMPO ");
        _append_num(line, &pos, status->bpm, 3);
        _append(line, &pos, " BPM");
        eos_gfx_text(gfx, 1, 24, line, 1);

        eos_gfx_text(gfx, 1, 34, "ENTER CLOCK SOURCE", 1);
        eos_gfx_text(gfx, 1, 44, "WRITE CLOCK SEND", 1);

        _footer(gfx, "ENTER SRC WRITE SEND LEFT RIGHT");
        return;
    }

    if (page == 5u) {

        char name[EOS_PATTERN_NAME_LEN];
        bool loaded = status->project_loaded && (status->project != NULL) &&
                      (status->project_slot == screen->project);

        pos = 0;
        _append(line, &pos, "PROJECT ");
        _append_num(line, &pos, (uint16_t)(screen->project + 1u), 2);
        _append(line, &pos, "/");
        _append_num(line, &pos, (uint16_t)EOS_PROJECT_SLOTS, 2);
        _append(line, &pos, loaded ? " LOADED" : " EMPTY");
        eos_gfx_text(gfx, 1, 14, line, 1);

        if (loaded) {
            _copy_text(name, sizeof(name), status->project->name);

            pos = 0;
            _append(line, &pos, "NAME ");
            _append(line, &pos, name);
            eos_gfx_text(gfx, 1, 24, line, 1);

            pos = 0;
            _append(line, &pos, "BPM ");
            _append_num(line, &pos, status->project->bpm, 3);
            _append(line, &pos, " KEY ");
            _append(line, &pos, g_note_names[status->project->root % 12u]);
            _append(line, &pos, " SCALE ");
            _append_num(line, &pos, status->project->scale, 2);
            eos_gfx_text(gfx, 1, 34, line, 1);

            pos = 0;
            _append(line, &pos, "PAT ");
            _append_num(line, &pos, status->project->pattern_count, 2);
            _append(line, &pos, " SONG ");
            _append_num(line, &pos, status->project->song_count, 2);
            _append(line, &pos, " SMP ");
            _append_num(line, &pos, status->project->sample_count, 2);
            eos_gfx_text(gfx, 1, 44, line, 1);
        } else {
            eos_gfx_text(gfx, 1, 24, "PAD SELECT SLOT", 1);
            eos_gfx_text(gfx, 1, 34, "NO PROJECT LOADED", 1);
            eos_gfx_text(gfx, 1, 44, "WRITE SAVES A NEW ONE", 1);
        }

        _footer(gfx, "ENTER LOAD WRITE SAVE SH COLLECT");
        return;
    }

    pos = 0;
    _append(line, &pos, "TEMPO ");
    _append_num(line, &pos, status->bpm, 3);
    _append(line, &pos, " SWING ");
    _append_num(line, &pos, status->swing, 2);
    eos_gfx_text(gfx, 1, 14, line, 1);

    pos = 0;
    _append(line, &pos, "SCENE ");
    _append_num(line, &pos, (uint16_t)(status->scene + 1u), 1);
    _append(line, &pos, " STEP ");
    _append_num(line, &pos, status->step, 3);
    eos_gfx_text(gfx, 1, 22, line, 1);

    pos = 0;
    _append(line, &pos, "PLAY ");
    _append(line, &pos, status->playing ? "ON" : "OFF");
    _append(line, &pos, " REC ");
    _append(line, &pos, status->recording ? "ON" : "OFF");
    eos_gfx_text(gfx, 1, 30, line, 1);

    pos = 0;
    _append(line, &pos, "PATTERN ");
    _append(line, &pos, status->dirty ? "UNSAVED" : "CLEAN");
    eos_gfx_text(gfx, 1, 38, line, 1);

    pos = 0;
    _append(line, &pos, status->card_ready ? "CARD OK" : "CARD NO");
    _append(line, &pos, " VERSION ");
    _append_num(line, &pos, status->version, 2);
    eos_gfx_text(gfx, 1, 46, line, 1);

    _footer(gfx, "KNOB EDIT LEFT RIGHT PAGE");
}

static void _draw_knob_rail(t_eos_gfx *gfx, const t_eos_screen *screen) {

    const char *const *labels = (screen->kind == EOS_SCREEN_STEP)
                                    ? g_step_rail_labels
                                    : g_knob_labels;
    bool select = (screen->kind == EOS_SCREEN_PARAM) ||
                  (screen->kind == EOS_SCREEN_STEP);
    uint8_t knob;

    eos_gfx_fill(gfx, 0, EOS_SCREEN_RAIL_Y, EOS_GFX_WIDTH,
                 EOS_SCREEN_RAIL_H, true);

    for (knob = 0; knob < EOS_SCREEN_KNOB_COUNT; knob++) {

        int16_t x = (int16_t)(EOS_SCREEN_RAIL_LEFT +
                              (knob * EOS_SCREEN_RAIL_CELL));

        if (select && (screen->focus == knob)) {
            eos_gfx_fill(gfx, (int16_t)(x - 1), EOS_SCREEN_RAIL_Y,
                         EOS_SCREEN_RAIL_CELL, EOS_SCREEN_RAIL_H, false);
            eos_gfx_text(gfx, x, EOS_SCREEN_RAIL_Y, labels[knob], 1);
        } else {
            eos_gfx_text_inv(gfx, x, EOS_SCREEN_RAIL_Y, labels[knob], 1);
        }
    }
}

static void _draw_boot(t_eos_gfx *gfx) {

    eos_gfx_text(gfx, 1, 2, "ELECTRIBEOS", 2);
    eos_gfx_text(gfx, 1, 24, "STARTING", 1);
}

static void _draw_dialog(t_eos_gfx *gfx, const t_eos_screen *screen) {

    uint8_t index = (screen->dialog_depth > 0u)
                        ? (uint8_t)(screen->dialog_depth - 1u)
                        : 0u;

    eos_gfx_fill(gfx, 8, 12, 112, 40, false);
    eos_gfx_box(gfx, 8, 12, 112, 40, true);
    eos_gfx_fill(gfx, 9, 13, 110, 8, true);
    eos_gfx_text_inv(gfx, 11, 14, screen->dialog_title[index], 1);
    eos_gfx_text(gfx, 11, 24, screen->dialog_body[index], 1);
    eos_gfx_text(gfx, 11, 42, "ENTER YES      EXIT NO", 1);
}

static void _draw_toast(t_eos_gfx *gfx, const t_eos_screen *screen) {

    eos_gfx_fill(gfx, 8, 44, 112, 8, true);
    eos_gfx_text_inv(gfx, 10, 45, screen->toast_text, 1);
}

static void _draw_overlay(t_eos_gfx *gfx, const t_eos_screen *screen) {

    char bar[11];
    char line[EOS_SCREEN_LINE];
    uint8_t filled = (uint8_t)((screen->overlay_value * 10u) /
                               screen->overlay_max);
    uint8_t pos = 0;
    uint8_t i;

    if (filled > 10u) {
        filled = 10u;
    }

    for (i = 0; i < 10u; i++) {
        bar[i] = (i < filled) ? '#' : '.';
    }

    bar[10] = '\0';

    eos_gfx_fill(gfx, 8, 12, 112, 40, false);
    eos_gfx_box(gfx, 8, 12, 112, 40, true);
    eos_gfx_fill(gfx, 9, 13, 110, 8, true);
    eos_gfx_text_inv(gfx, 11, 14, screen->overlay_title, 1);
    _append_plain(line, &pos, screen->overlay_value);
    eos_gfx_text(gfx, 11, 24, line, 1);
    eos_gfx_text(gfx, 11, 32, bar, 1);

    pos = 0;
    _append(line, &pos, "RANGE 0-");
    _append_num(line, &pos, screen->overlay_max, 4);
    eos_gfx_text(gfx, 11, 40, line, 1);
    eos_gfx_text(gfx, 11, 45, "SHIFT FINE", 1);
}

/*----- End of file --------------------------------------------------*/
