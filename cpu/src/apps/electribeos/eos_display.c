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
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "svc_display.h"

#include "eos_display.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_DISPLAY_WIDTH 128u
#define EOS_DISPLAY_HEIGHT 64u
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
 * name uses, and wide enough to read at double size.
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
    {'9', {7, 5, 7, 1, 6}}, {'-', {0, 0, 7, 0, 0}}, {'_', {0, 0, 0, 0, 7}},
    {'.', {0, 0, 0, 0, 2}}, {'!', {2, 2, 2, 0, 2}}, {'?', {6, 1, 2, 0, 2}},
    {'/', {1, 1, 2, 4, 4}}, {'+', {0, 2, 7, 2, 0}}, {'*', {0, 5, 2, 5, 0}},
    {'(', {1, 2, 2, 2, 1}}, {')', {4, 2, 2, 2, 4}}, {'#', {5, 7, 5, 7, 5}},
};

#define EOS_FONT_COUNT (sizeof(g_font) / sizeof(g_font[0]))

static char g_lines[EOS_DISPLAY_ROWS][EOS_DISPLAY_COLS + 1];

/*----- Static function prototypes -----------------------------------*/

static void _pixel(uint16_t x, uint16_t y, bool lit);
static void _clear_band(uint16_t y);
static void _draw_char(uint16_t x, uint16_t y, char c);
static const t_eos_glyph *_glyph(char c);

/*----- Extern function implementations ------------------------------*/

void eos_display_reset(void) {

    uint8_t row;
    uint8_t col;

    /* Nothing printable, so the first show() draws. */
    for (row = 0; row < EOS_DISPLAY_ROWS; row++) {
        for (col = 0; col < EOS_DISPLAY_COLS; col++) {
            g_lines[row][col] = (char)0x01;
        }
        g_lines[row][EOS_DISPLAY_COLS] = '\0';
    }
}

void eos_display_show(uint8_t row, const char *text) {

    char line[EOS_DISPLAY_COLS + 1];
    uint8_t i;
    uint16_t y;

    if (row >= EOS_DISPLAY_ROWS) {
        return;
    }

    for (i = 0; i < EOS_DISPLAY_COLS; i++) {

        char c = ' ';

        if ((text != NULL) && (text[i] != '\0')) {
            c = text[i];
        }

        if ((c >= 'a') && (c <= 'z')) {
            c = (char)(c - 'a' + 'A');
        }

        line[i] = _glyph(c) != NULL ? c : ' ';
    }

    line[EOS_DISPLAY_COLS] = '\0';

    if (strcmp(g_lines[row], line) == 0) {
        return;
    }

    memcpy(g_lines[row], line, sizeof(line));

    y = (uint16_t)(row * EOS_DISPLAY_ROW_H);
    _clear_band(y);

    for (i = 0; i < EOS_DISPLAY_COLS; i++) {
        _draw_char((uint16_t)((i * EOS_DISPLAY_ADVANCE) + 1u), y, line[i]);
    }
}

/*----- Static function implementations ------------------------------*/

/**
 * @brief   One panel pixel.
 *
 * The display service stores the bit as it is sent to the LCD, where a set
 * bit means dark, so `lit` is inverted here. This matches the demo app,
 * which drives the same service.
 */
static void _pixel(uint16_t x, uint16_t y, bool lit) {

    if ((x >= EOS_DISPLAY_WIDTH) || (y >= EOS_DISPLAY_HEIGHT)) {
        return;
    }

    svc_display_put_pixel(x, y, !lit);
}

static void _clear_band(uint16_t y) {

    uint16_t row;
    uint16_t x;

    for (row = 0; row < EOS_DISPLAY_ROW_H; row++) {
        for (x = 0; x < EOS_DISPLAY_WIDTH; x++) {
            _pixel(x, (uint16_t)(y + row), false);
        }
    }
}

static void _draw_char(uint16_t x, uint16_t y, char c) {

    const t_eos_glyph *glyph = _glyph(c);
    uint8_t row;
    uint8_t col;

    if (glyph == NULL) {
        return;
    }

    for (row = 0; row < EOS_DISPLAY_GLYPH_H; row++) {
        for (col = 0; col < 3u; col++) {

            uint16_t px;
            uint16_t py;
            uint8_t dx;
            uint8_t dy;

            if ((glyph->row[row] & (uint8_t)(4u >> col)) == 0) {
                continue;
            }

            px = (uint16_t)(x + (col * EOS_DISPLAY_SCALE));
            py = (uint16_t)(y + (row * EOS_DISPLAY_SCALE));

            for (dy = 0; dy < EOS_DISPLAY_SCALE; dy++) {
                for (dx = 0; dx < EOS_DISPLAY_SCALE; dx++) {
                    _pixel((uint16_t)(px + dx), (uint16_t)(py + dy), true);
                }
            }
        }
    }
}

static const t_eos_glyph *_glyph(char c) {

    uint32_t i;

    for (i = 0; i < EOS_FONT_COUNT; i++) {
        if (g_font[i].c == c) {
            return &g_font[i];
        }
    }

    return NULL;
}

/*----- End of file --------------------------------------------------*/
