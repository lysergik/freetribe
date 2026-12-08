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
 * @file    eos_display.c
 *
 * @brief   Text on the panel: a 3x5 font, drawn at double size.
 *
 * Pixels go to a sink rather than straight to the display service, so the
 * host tests draw into a buffer and check the glyphs and their polarity
 * without any hardware.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_display.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_DISPLAY_SCALE 2u
#define EOS_DISPLAY_ADVANCE 7u ///< Five pixels of glyph plus a one pixel gap.
#define EOS_DISPLAY_GLYPH_H 5u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    char c;
    uint8_t row[EOS_DISPLAY_GLYPH_H]; ///< Bits 2..0, left to right.
} t_eos_glyph;

/*----- Static variable definitions ----------------------------------*/

/*
 * Three pixels wide is enough for A..Z, 0..9 and the punctuation a scene
 * name uses, and wide enough to read at double size. Anything else draws
 * blank.
 */
static const t_eos_glyph g_font[] = {
    {' ', {0, 0, 0, 0, 0}}, {'A', {2, 5, 7, 5, 5}}, {'B', {6, 5, 6, 5, 6}},
    {'C', {3, 4, 4, 4, 3}}, {'D', {6, 5, 5, 5, 6}}, {'E', {7, 4, 6, 4, 7}},
    {'F', {7, 4, 6, 4, 4}}, {'G', {3, 4, 5, 5, 3}}, {'H', {5, 5, 7, 5, 5}},
    {'I', {7, 2, 2, 2, 7}}, {'J', {1, 1, 1, 5, 2}}, {'K', {5, 5, 6, 5, 5}},
    {'L', {4, 4, 4, 4, 7}}, {'M', {5, 7, 7, 5, 5}}, {'N', {5, 7, 5, 5, 5}},
    {'O', {2, 5, 5, 5, 2}}, {'P', {6, 5, 6, 4, 4}}, {'Q', {2, 5, 5, 6, 3}},
    {'R', {6, 5, 6, 5, 5}}, {'S', {3, 4, 2, 1, 6}}, {'T', {7, 2, 2, 2, 2}},
    {'U', {5, 5, 5, 5, 3}}, {'V', {5, 5, 5, 5, 2}}, {'W', {5, 5, 7, 7, 5}},
    {'X', {5, 5, 2, 5, 5}}, {'Y', {5, 5, 2, 2, 2}}, {'Z', {7, 1, 2, 4, 7}},
    {'0', {7, 5, 5, 5, 7}}, {'1', {2, 6, 2, 2, 7}}, {'2', {6, 1, 2, 4, 7}},
    {'3', {6, 1, 2, 1, 6}}, {'4', {5, 5, 7, 1, 1}}, {'5', {7, 4, 6, 1, 6}},
    {'6', {3, 4, 7, 5, 2}}, {'7', {7, 1, 2, 2, 2}}, {'8', {7, 5, 7, 5, 7}},
    {'9', {7, 5, 7, 4, 6}}, {'-', {0, 0, 7, 0, 0}}, {'_', {0, 0, 0, 0, 7}},
    {'.', {0, 0, 0, 0, 2}}, {'!', {2, 2, 2, 0, 2}}, {'?', {6, 1, 2, 0, 2}},
    {'/', {1, 1, 2, 4, 4}}, {'+', {0, 2, 7, 2, 0}}, {'*', {0, 5, 2, 5, 0}},
    {'(', {1, 2, 2, 2, 1}}, {')', {4, 2, 2, 2, 4}}, {'#', {5, 7, 5, 7, 5}},
};

static const uint8_t g_blank_row[EOS_DISPLAY_GLYPH_H] = {0, 0, 0, 0, 0};

static t_eos_display_pixel g_pixel;                    ///< Sink, or NULL.
static char g_lines[EOS_DISPLAY_ROWS][EOS_DISPLAY_COLS + 1];
static bool g_shown[EOS_DISPLAY_ROWS]; ///< The cached line is on the panel.

/*----- Static function prototypes -----------------------------------*/

static void _draw_char(uint16_t x, uint16_t y, char c);
static const uint8_t *_glyph_rows(char c);
static uint8_t _append_text(char *line, uint8_t pos, const char *text);
static uint8_t _append_number(char *line, uint8_t pos, uint16_t value);

/*----- Extern function implementations ------------------------------*/

void eos_display_init(t_eos_display_pixel pixel) {

    g_pixel = pixel;

    memset(g_lines, 0, sizeof(g_lines));
    memset(g_shown, 0, sizeof(g_shown));
}

void eos_display_scene_title(char *line, uint8_t scene) {

    uint8_t pos;

    if (line == NULL) {
        return;
    }

    pos = _append_text(line, 0, "SCENE ");
    pos = _append_number(line, pos, (uint16_t)(scene + 1u));
    line[pos] = '\0';
}

void eos_display_scene_name(char *line, const char *name, bool editing) {

    uint8_t pos;

    if (line == NULL) {
        return;
    }

    pos = _append_text(line, 0, (name != NULL) ? name : "");

    if (editing) {
        pos = _append_text(line, pos, "_");
    }

    line[pos] = '\0';
}

void eos_display_chars_title(char *line, uint8_t page) {

    uint8_t pos;

    if (line == NULL) {
        return;
    }

    pos = _append_text(line, 0, "CHARS PAGE ");
    pos = _append_number(line, pos, (uint16_t)(page + 1u));
    line[pos] = '\0';
}

void eos_display_perf_title(char *line) {

    uint8_t pos;

    if (line == NULL) {
        return;
    }

    pos = _append_text(line, 0, "TOUCH CTL ON");
    line[pos] = '\0';
}

void eos_display_perf_line(char *line, uint8_t knob, uint8_t value) {

    uint8_t pos;

    if (line == NULL) {
        return;
    }

    pos = _append_text(line, 0, (knob == 0u) ? "1 MOD WHEEL " : "2 AFTERTOUCH ");
    pos = _append_number(line, pos, (uint16_t)value);
    line[pos] = '\0';
}

void eos_display_show(uint8_t row, const char *text) {

    char line[EOS_DISPLAY_COLS + 1];
    const char *cursor = (text != NULL) ? text : "";
    uint8_t i;
    uint16_t y;
    uint16_t x;

    if (row >= EOS_DISPLAY_ROWS) {
        return;
    }

    for (i = 0; i < EOS_DISPLAY_COLS; i++) {

        char c = ' ';

        /* Read only up to the terminator: a short literal has no more. */
        if (*cursor != '\0') {
            c = *cursor;
            cursor++;
        }

        if ((c >= 'a') && (c <= 'z')) {
            c = (char)(c - 'a' + 'A');
        }

        line[i] = c;
    }

    line[EOS_DISPLAY_COLS] = '\0';

    if (g_shown[row] && (strcmp(g_lines[row], line) == 0)) {
        return;
    }

    memcpy(g_lines[row], line, sizeof(line));
    g_shown[row] = true;

    if (g_pixel == NULL) {
        return;
    }

    y = (uint16_t)(row * EOS_DISPLAY_ROW_H);

    /* Blank the line before drawing, so shorter text leaves no tail. */
    for (i = 0; i < EOS_DISPLAY_ROW_H; i++) {
        for (x = 0; x < EOS_DISPLAY_WIDTH; x++) {
            g_pixel(x, (uint16_t)(y + i), false);
        }
    }

    for (i = 0; i < EOS_DISPLAY_COLS; i++) {
        _draw_char((uint16_t)((i * EOS_DISPLAY_ADVANCE) + 1u), y, line[i]);
    }
}

/*----- Static function implementations ------------------------------*/

static void _draw_char(uint16_t x, uint16_t y, char c) {

    const uint8_t *rows = _glyph_rows(c);
    uint8_t row;
    uint8_t col;

    for (row = 0; row < EOS_DISPLAY_GLYPH_H; row++) {
        for (col = 0; col < 3u; col++) {

            uint16_t px;
            uint16_t py;
            uint8_t dx;
            uint8_t dy;

            if ((rows[row] & (uint8_t)(4u >> col)) == 0) {
                continue;
            }

            px = (uint16_t)(x + (col * EOS_DISPLAY_SCALE));
            py = (uint16_t)(y + (row * EOS_DISPLAY_SCALE));

            for (dy = 0; dy < EOS_DISPLAY_SCALE; dy++) {
                for (dx = 0; dx < EOS_DISPLAY_SCALE; dx++) {

                    uint16_t sx = (uint16_t)(px + dx);
                    uint16_t sy = (uint16_t)(py + dy);

                    if ((sx < EOS_DISPLAY_WIDTH) &&
                        (sy < EOS_DISPLAY_HEIGHT)) {
                        g_pixel(sx, sy, true);
                    }
                }
            }
        }
    }
}

/** Append text to a line, never past its width. */
static uint8_t _append_text(char *line, uint8_t pos, const char *text) {

    while ((*text != '\0') && (pos < EOS_DISPLAY_COLS)) {
        line[pos] = *text;
        pos++;
        text++;
    }

    return pos;
}

/** Append a number, 0 to 999, to a line. */
static uint8_t _append_number(char *line, uint8_t pos, uint16_t value) {

    char digits[3];
    uint8_t count = 0;

    if (value == 0u) {
        digits[count++] = '0';
    }

    while ((value != 0u) && (count < sizeof(digits))) {
        digits[count++] = (char)('0' + (value % 10u));
        value = (uint16_t)(value / 10u);
    }

    while ((count > 0u) && (pos < EOS_DISPLAY_COLS)) {
        count--;
        line[pos] = digits[count];
        pos++;
    }

    return pos;
}

/** Rows for a character; anything the font lacks comes back blank. */
static const uint8_t *_glyph_rows(char c) {

    uint32_t i;

    for (i = 0; i < (sizeof(g_font) / sizeof(g_font[0])); i++) {
        if (g_font[i].c == c) {
            return g_font[i].row;
        }
    }

    return g_blank_row;
}

/*----- End of file --------------------------------------------------*/
