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
#include "eos_screen.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SCREEN_LINE 33u
#define EOS_SCREEN_HEADER_H 6u
#define EOS_SCREEN_FOOTER_Y 58u
#define EOS_SCREEN_NO_BUTTON 0xffu

/*----- Static variable definitions ----------------------------------*/

static const char *const g_page_names[EOS_PART_PAGES] = {
    "SOUND", "OSC1", "OSC2", "ENV", "MOD", "SAMPLE"};

static const char *const g_note_names[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/*----- Static function prototypes -----------------------------------*/

static void _copy_text(char *dst, uint8_t cap, const char *src);
static void _append(char *line, uint8_t *pos, const char *text);
static void _append_num(char *line, uint8_t *pos, uint16_t value,
                        uint8_t digits);
static void _part_name(const t_eos_pattern *pattern, uint8_t part, char *out,
                       uint8_t cap);
static void _short_name(const char *src, char *out);
static const char *_transport(const t_eos_screen_status *status);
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
static void _draw_pattern(t_eos_gfx *gfx, const t_eos_screen *screen,
                          const t_eos_pattern *pattern, const t_eos_ui *ui,
                          const t_eos_screen_status *status);
static void _draw_song(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern,
                       const t_eos_screen_status *status);
static void _draw_sample(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_pattern *pattern, const t_eos_ui *ui,
                         const t_eos_screen_status *status);
static void _draw_system(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_screen_status *status);
static void _draw_boot(t_eos_gfx *gfx);
static void _draw_dialog(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_toast(t_eos_gfx *gfx, const t_eos_screen *screen);
static void _draw_graph(t_eos_gfx *gfx, uint8_t page);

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

    if (screen->dialog_open) {
        screen->dialog_open = false;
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

    if (screen == NULL) {
        return;
    }

    _copy_text(screen->dialog_title, sizeof(screen->dialog_title), title);
    _copy_text(screen->dialog_body, sizeof(screen->dialog_body), body);
    screen->dialog_open = true;
}

bool eos_screen_dialog_answer(t_eos_screen *screen, bool yes) {

    if ((screen == NULL) || (!screen->dialog_open)) {
        return false;
    }

    screen->dialog_open = false;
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

void eos_screen_tick(t_eos_screen *screen, uint16_t ms) {

    if ((screen == NULL) || (!screen->toast)) {
        return;
    }

    if (ms >= screen->toast_ms) {
        screen->toast = false;
        screen->toast_ms = 0;
    } else {
        screen->toast_ms = (uint16_t)(screen->toast_ms - ms);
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

    if (screen->toast && (screen->toast_ms > 0u)) {
        _draw_toast(gfx, screen);
    }

    if (screen->dialog_open) {
        _draw_dialog(gfx, screen);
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

    char buf[5];
    uint8_t i;

    if (digits > 4u) {
        digits = 4u;
    }

    for (i = 0; i < digits; i++) {
        buf[digits - 1u - i] = (char)('0' + (value % 10u));
        value = (uint16_t)(value / 10u);
    }

    buf[digits] = '\0';
    _append(line, pos, buf);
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

static void _header(t_eos_gfx *gfx, const char *line) {

    eos_gfx_fill(gfx, 0, 0, EOS_GFX_WIDTH, EOS_SCREEN_HEADER_H, true);
    eos_gfx_text_inv(gfx, 1, 0, line, 1);
}

static void _footer(t_eos_gfx *gfx, const char *line) {

    eos_gfx_fill(gfx, 0, EOS_SCREEN_FOOTER_Y, EOS_GFX_WIDTH,
                 EOS_GFX_HEIGHT - EOS_SCREEN_FOOTER_Y, true);
    eos_gfx_text_inv(gfx, 1, EOS_SCREEN_FOOTER_Y, line, 1);
}

static void _draw_home(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern, const t_eos_ui *ui,
                       const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];

    (void)screen;
    char name[8];
    uint8_t pos = 0;
    uint8_t part;

    _part_name(pattern, ui->part, name, sizeof(name));

    _append(line, &pos, "A");
    _append_num(line, &pos, (uint16_t)((eos_ui_slot_of(ui) % 16u) + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _append(line, &pos, " ");
    _append_num(line, &pos, status->bpm, 3);
    _append(line, &pos, " BPM ");
    _append(line, &pos, _transport(status));
    _append(line, &pos, ">");
    _header(gfx, line);

    for (part = 0; part < EOS_PART_COUNT; part++) {

        uint8_t col = (uint8_t)(part % 4u);
        uint8_t row = (uint8_t)(part / 4u);
        int16_t x = (int16_t)(col * 32);
        int16_t y = (int16_t)(6 + (row * 13));
        uint16_t level = eos_patch_get(&pattern->part[part], EOS_P_AMP_LEVEL);
        uint8_t meter = (uint8_t)((level * 4u) / EOS_PARAM_MAX);
        bool selected = (part == ui->part);
        bool muted = ((pattern->scene[ui->scene].mute >> part) & 1u) != 0;
        bool solo = ((pattern->scene[ui->scene].solo >> part) & 1u) != 0;

        if (selected) {
            eos_gfx_fill(gfx, x, y, 32, 13, true);
        } else {
            eos_gfx_box(gfx, x, y, 32, 13, true);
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
            eos_gfx_fill(gfx, (int16_t)(x + 1), (int16_t)(y + 8), meter, 2,
                         !selected);
        }

        if (muted) {
            eos_gfx_text(gfx, (int16_t)(x + 28), (int16_t)(y + 1), "-", 1);
        }

        if (solo) {
            eos_gfx_text(gfx, (int16_t)(x + 28), (int16_t)(y + 1), "S", 1);
        }

        if (status->playing && (part == ui->part)) {
            eos_gfx_pixel(gfx, (int16_t)(x + 29), (int16_t)(y + 9), true);
        }
    }

    _footer(gfx, "PAD SEL TRIG PAGE 1/6 ENTER ED");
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
            eos_gfx_text(gfx, (int16_t)(x + 1), 8, line, 1);
            continue;
        }

        _short_name(eos_param_name(param), line);
        eos_gfx_text(gfx, (int16_t)(x + 1), 8, line, 1);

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

        eos_gfx_text(gfx, (int16_t)(x + 1), 14, value, 1);

        if (knob == screen->focus) {
            eos_gfx_invert(gfx, x, 7, 16, 13);
        }
    }

    _draw_graph(gfx, page);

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

static void _draw_graph(t_eos_gfx *gfx, uint8_t page) {

    int16_t x;
    int16_t y;

    eos_gfx_box(gfx, 0, 24, EOS_GFX_WIDTH, 30, true);

    for (x = 1; x < 127; x++) {

        if (page == EOS_PAGE_ENVELOPES) {
            if (x < 32) {
                y = (int16_t)(50 - ((x * 24) / 32));
            } else if (x < 64) {
                y = (int16_t)(26 + ((x - 32) * 12 / 32));
            } else if (x < 96) {
                y = 38;
            } else {
                y = (int16_t)(38 + ((x - 96) * 12 / 31));
            }
        } else if (page == EOS_PAGE_OSC1 || page == EOS_PAGE_OSC2) {
            int16_t phase = (int16_t)((x * 4) % 32);

            y = (int16_t)(38 - ((phase < 16) ? (phase - 8) : (24 - phase)));
        } else if (page == EOS_PAGE_MOD) {
            int16_t phase = (int16_t)((x * 2) % 32);

            y = (int16_t)(38 - ((phase < 16) ? (phase - 8) : (24 - phase)));
        } else if (page == EOS_PAGE_SAMPLER) {
            y = (int16_t)(38 + ((x % 7) - 3));
        } else {
            y = (int16_t)(50 - ((x * 24) / 127));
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

    (void)status;

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "A");
    _append_num(line, &pos, (uint16_t)((eos_ui_slot_of(ui) % 16u) + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _append(line, &pos, " SEQ ");
    _append_num(line, &pos, (uint16_t)(first + 1u), 2);
    _append(line, &pos, "-");
    _append_num(line, &pos, (uint16_t)(first + 16u), 2);
    _append(line, &pos, " PART ");
    _append_num(line, &pos, (uint16_t)(ui->part + 1u), 2);
    _header(gfx, line);

    for (i = 0; i < 16u; i++) {

        uint8_t index = (uint8_t)(first + i);
        uint8_t col = (uint8_t)(i % 8u);
        uint8_t row = (uint8_t)(i / 8u);
        int16_t x = (int16_t)(col * 16);
        int16_t y = (int16_t)(8 + (row * 8));
        const t_eos_step *s = &pattern->pattern[ui->part].steps[index];
        char mark[2];

        if (index == screen->step) {
            eos_gfx_fill(gfx, x, y, 16, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 16, 8, true);
        }

        mark[0] = ((s->flags & EOS_STEP_ACTIVE) != 0) ? '#' : '.';
        if ((s->flags & EOS_STEP_FILL) != 0) {
            mark[0] = '*';
        }
        if ((s->flags & EOS_STEP_TIE) != 0) {
            mark[0] = '-';
        }
        mark[1] = '\0';

        if (index == screen->step) {
            eos_gfx_text_inv(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        } else {
            eos_gfx_text(gfx, (int16_t)(x + 1), (int16_t)(y + 1), mark, 1);
        }
    }

    eos_screen_note_name(step->note, note);
    pos = 0;
    _append(line, &pos, "STEP ");
    _append_num(line, &pos, (uint16_t)(screen->step + 1u), 2);
    _append(line, &pos, " NOTE ");
    _append(line, &pos, note);
    _append(line, &pos, " VEL ");
    _append_num(line, &pos, step->vel, 3);
    _append(line, &pos, " GATE ");
    _append_num(line, &pos, step->gate, 3);
    eos_gfx_text(gfx, 1, 28, line, 1);

    pos = 0;
    _append(line, &pos, "PROB ");
    _append_num(line, &pos, step->prob, 3);
    _append(line, &pos, " RAT ");
    _append_num(line, &pos, step->ratchet, 1);
    _append(line, &pos, " MICRO ");
    _append_num(line, &pos, (uint16_t)(step->micro + 24), 2);
    _append(line, &pos, " LOCKS ");
    _append_num(line, &pos, step->lock_count, 1);
    eos_gfx_text(gfx, 1, 36, line, 1);

    if (ui->lock_focus) {
        eos_gfx_text(gfx, 1, 44, "LOCK EDIT", 1);
    }

    _footer(gfx, "BAR PAGE SHIFT 5-8 ENTER DETAIL");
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
        int16_t y = (int16_t)(10u + ((field / 2u) * 10u));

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

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "BANK A PAT ");
    _append_num(line, &pos,
                (uint16_t)((ui->browse_page * 16u) + screen->slot + 1u), 3);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _append(line, &pos, " ");
    _append_num(line, &pos, status->bpm, 3);
    _header(gfx, line);

    for (i = 0; i < 16u; i++) {

        uint8_t col = (uint8_t)(i % 8u);
        uint8_t row = (uint8_t)(i / 8u);
        int16_t x = (int16_t)(col * 16);
        int16_t y = (int16_t)(8 + (row * 8));
        char mark[2];

        if (i == screen->slot) {
            eos_gfx_fill(gfx, x, y, 16, 8, true);
        } else {
            eos_gfx_box(gfx, x, y, 16, 8, true);
        }

        mark[0] = (i == 0u) ? '*' : '.';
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
    _append(line, &pos, " SMP ");
    _append_num(line, &pos, pattern->part[ui->part].p[EOS_P_SAMPLE_SLOT], 2);
    eos_gfx_text(gfx, 1, 28, line, 1);

    pos = 0;
    _append(line, &pos, "SAVED 09 DEC 26 TEMPO ");
    _append_num(line, &pos, status->bpm, 3);
    _append(line, &pos, " SW ");
    _append_num(line, &pos, pattern->swing, 2);
    eos_gfx_text(gfx, 1, 36, line, 1);

    _footer(gfx, "ENTER LOAD WRITE SAVE SH SAVE");
}

static void _draw_song(t_eos_gfx *gfx, const t_eos_screen *screen,
                       const t_eos_pattern *pattern,
                       const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];
    uint8_t pos = 0;
    uint8_t i;
    uint8_t playing = 0;

    _append(line, &pos, "SONG ");
    _append_num(line, &pos, (uint16_t)(screen->song + 1u), 2);
    _append(line, &pos, " NIGHT SET BAR ");
    _append_num(line, &pos, (uint16_t)(status->bar + 1u), 2);
    _append(line, &pos, "/16");
    _header(gfx, line);

    if (pattern->chain_length > 0u) {
        playing = (uint8_t)(status->bar % pattern->chain_length);
    }

    for (i = 0; i < 4u; i++) {

        int16_t y = (int16_t)(8 + (i * 10));
        uint8_t entry = (uint8_t)(screen->entry + i);

        if (entry >= pattern->chain_length) {
            break;
        }

        if (entry == playing) {
            eos_gfx_fill(gfx, 0, y, EOS_GFX_WIDTH, 9, true);
        }

        pos = 0;
        _append_num(line, &pos, (uint16_t)(entry + 1u), 2);
        _append(line, &pos, " A");
        _append_num(line, &pos,
                    (uint16_t)((pattern->chain[entry].pattern % 16u) + 1u), 2);
        _append(line, &pos, " KICK x");
        _append_num(line, &pos, pattern->chain[entry].bars, 1);
        _append(line, &pos, " +0 S1");

        if (entry == playing) {
            eos_gfx_text_inv(gfx, 1, y, line, 1);
        } else {
            eos_gfx_text(gfx, 1, y, line, 1);
        }
    }

    if (pattern->chain_length == 0u) {
        eos_gfx_text(gfx, 1, 12, "NO ENTRIES", 1);
    }

    _footer(gfx, "ENTER ADD KNOB ED ERASE DEL");
}

static void _draw_sample(t_eos_gfx *gfx, const t_eos_screen *screen,
                         const t_eos_pattern *pattern, const t_eos_ui *ui,
                         const t_eos_screen_status *status) {

    char line[EOS_SCREEN_LINE];

    (void)status;
    char name[8];
    uint8_t pos = 0;
    int16_t x;

    _part_name(pattern, ui->part, name, sizeof(name));
    _append(line, &pos, "SAMPLE ");
    _append_num(line, &pos, (uint16_t)(screen->slot + 1u), 2);
    _append(line, &pos, " ");
    _append(line, &pos, name);
    _append(line, &pos, " 48K MONO 1.0S");
    _header(gfx, line);

    eos_gfx_box(gfx, 2, 8, 124, 32, true);

    for (x = 4; x < 124; x++) {
        int16_t y = (int16_t)(24 - (((x * 13) % 17) - 8));

        eos_gfx_pixel(gfx, x, y, true);
    }

    eos_gfx_line(gfx, 4, 38, 4, 34, true);
    eos_gfx_line(gfx, 62, 38, 62, 34, true);
    eos_gfx_line(gfx, 118, 38, 118, 34, true);

    pos = 0;
    _append(line, &pos, "START 0 END 24000 LOOP FWD");
    eos_gfx_text(gfx, 1, 42, line, 1);

    pos = 0;
    _append(line, &pos, "ROOT C3 TUNE +0 96 KB");
    eos_gfx_text(gfx, 1, 50, line, 1);

    _footer(gfx, "ENTER AUD WRI IMP SH ASSIGN");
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

    eos_gfx_text(gfx, 1, 10, "TEMPO 120.0  SWING 0", 1);
    eos_gfx_text(gfx, 1, 18, "METRO OFF    VEL NORMAL", 1);
    eos_gfx_text(gfx, 1, 26, "SCENE FADE 1 BEAT", 1);
    eos_gfx_text(gfx, 1, 34, "MIDI CH 01   CLOCK INT", 1);
    eos_gfx_text(gfx, 1, 42, "USB MIDI     CONTRAST 7", 1);
    eos_gfx_text(gfx, 1, 50, "PROJECT 01   CARD 12.4G", 1);

    _footer(gfx, "KNOB EDIT LEFT RIGHT PAGE");
}

static void _draw_boot(t_eos_gfx *gfx) {

    eos_gfx_text(gfx, 1, 2, "ELECTRIBEOS", 2);
    eos_gfx_text(gfx, 1, 18, "CHECKING CARD", 1);
    eos_gfx_text(gfx, 1, 26, "LOAD PROJECT 01", 1);
    eos_gfx_text(gfx, 1, 34, "A01 KICK LOOP", 1);
    eos_gfx_text(gfx, 1, 42, "READY", 1);
}

static void _draw_dialog(t_eos_gfx *gfx, const t_eos_screen *screen) {

    eos_gfx_fill(gfx, 8, 12, 112, 40, false);
    eos_gfx_box(gfx, 8, 12, 112, 40, true);
    eos_gfx_fill(gfx, 9, 13, 110, 8, true);
    eos_gfx_text_inv(gfx, 11, 14, screen->dialog_title, 1);
    eos_gfx_text(gfx, 11, 24, screen->dialog_body, 1);
    eos_gfx_text(gfx, 11, 42, "ENTER YES      EXIT NO", 1);
}

static void _draw_toast(t_eos_gfx *gfx, const t_eos_screen *screen) {

    eos_gfx_fill(gfx, 8, 48, 112, 10, true);
    eos_gfx_text_inv(gfx, 10, 50, screen->toast_text, 1);
}

/*----- End of file --------------------------------------------------*/
