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
 * @file    eos_gfx.c
 *
 * @brief   Pixels, lines, boxes, bitmaps and the 3 by 5 font.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_gfx.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_GFX_GLYPH_H 5u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    char c;
    uint8_t row[EOS_GFX_GLYPH_H];
} t_eos_gfx_glyph;

/*----- Static variable definitions ----------------------------------*/

static const t_eos_gfx_glyph g_font[] = {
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

static const uint8_t g_blank[EOS_GFX_GLYPH_H] = {0, 0, 0, 0, 0};

/*----- Static function prototypes -----------------------------------*/

static const uint8_t *_glyph(char c);
static void _glyph_run(t_eos_gfx *gfx, int16_t x, int16_t y, char c,
                       uint8_t scale, bool lit);

/*----- Extern function implementations ------------------------------*/

void eos_gfx_clear(t_eos_gfx *gfx, bool lit) {

    if (gfx == NULL) {
        return;
    }

    memset(gfx->bits, lit ? 0xff : 0x00, sizeof(gfx->bits));
}

void eos_gfx_pixel(t_eos_gfx *gfx, int16_t x, int16_t y, bool lit) {

    uint8_t mask;

    if ((gfx == NULL) || (x < 0) || (y < 0) || (x >= EOS_GFX_WIDTH) ||
        (y >= EOS_GFX_HEIGHT)) {
        return;
    }

    mask = (uint8_t)(0x80u >> (x & 7));

    if (lit) {
        gfx->bits[y][x >> 3] |= mask;
    } else {
        gfx->bits[y][x >> 3] &= (uint8_t)~mask;
    }
}

bool eos_gfx_get(const t_eos_gfx *gfx, int16_t x, int16_t y) {

    if ((gfx == NULL) || (x < 0) || (y < 0) || (x >= EOS_GFX_WIDTH) ||
        (y >= EOS_GFX_HEIGHT)) {
        return false;
    }

    return (gfx->bits[y][x >> 3] & (uint8_t)(0x80u >> (x & 7))) != 0;
}

void eos_gfx_line(t_eos_gfx *gfx, int16_t x0, int16_t y0, int16_t x1,
                  int16_t y1, bool lit) {

    int16_t dx = (x1 >= x0) ? (int16_t)(x1 - x0) : (int16_t)(x0 - x1);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = (y1 >= y0) ? (int16_t)(y0 - y1) : (int16_t)(y1 - y0);
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = (int16_t)(dx + dy);

    for (;;) {
        eos_gfx_pixel(gfx, x0, y0, lit);

        if ((x0 == x1) && (y0 == y1)) {
            break;
        }

        {
            int16_t e2 = (int16_t)(2 * err);

            if (e2 >= dy) {
                err = (int16_t)(err + dy);
                x0 = (int16_t)(x0 + sx);
            }

            if (e2 <= dx) {
                err = (int16_t)(err + dx);
                y0 = (int16_t)(y0 + sy);
            }
        }
    }
}

void eos_gfx_box(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w, int16_t h,
                 bool lit) {

    if ((w <= 0) || (h <= 0)) {
        return;
    }

    eos_gfx_line(gfx, x, y, (int16_t)(x + w - 1), y, lit);
    eos_gfx_line(gfx, x, (int16_t)(y + h - 1), (int16_t)(x + w - 1),
                 (int16_t)(y + h - 1), lit);
    eos_gfx_line(gfx, x, y, x, (int16_t)(y + h - 1), lit);
    eos_gfx_line(gfx, (int16_t)(x + w - 1), y, (int16_t)(x + w - 1),
                 (int16_t)(y + h - 1), lit);
}

void eos_gfx_fill(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w, int16_t h,
                  bool lit) {

    int16_t row;
    int16_t col;

    if ((w <= 0) || (h <= 0)) {
        return;
    }

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            eos_gfx_pixel(gfx, (int16_t)(x + col), (int16_t)(y + row), lit);
        }
    }
}

void eos_gfx_invert(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w,
                    int16_t h) {

    int16_t row;
    int16_t col;

    if ((w <= 0) || (h <= 0)) {
        return;
    }

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            int16_t px = (int16_t)(x + col);
            int16_t py = (int16_t)(y + row);

            eos_gfx_pixel(gfx, px, py, !eos_gfx_get(gfx, px, py));
        }
    }
}

void eos_gfx_bitmap(t_eos_gfx *gfx, int16_t x, int16_t y, const uint8_t *rows,
                    uint8_t w, uint8_t h) {

    uint8_t row;
    uint8_t col;

    if ((rows == NULL) || (w > 8u)) {
        return;
    }

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            if ((rows[row] & (uint8_t)(0x80u >> col)) != 0) {
                eos_gfx_pixel(gfx, (int16_t)(x + col), (int16_t)(y + row),
                              true);
            }
        }
    }
}

void eos_gfx_text(t_eos_gfx *gfx, int16_t x, int16_t y, const char *text,
                  uint8_t scale) {

    if ((gfx == NULL) || (text == NULL) || (scale == 0u) || (scale > 2u)) {
        return;
    }

    while (*text != '\0') {
        char c = *text;

        if ((c >= 'a') && (c <= 'z')) {
            c = (char)(c - 'a' + 'A');
        }

        _glyph_run(gfx, x, y, c, scale, true);
        x = (int16_t)(x + (3 * scale) + 1);
        text++;
    }
}

void eos_gfx_text_inv(t_eos_gfx *gfx, int16_t x, int16_t y, const char *text,
                      uint8_t scale) {

    if ((gfx == NULL) || (text == NULL) || (scale == 0u) || (scale > 2u)) {
        return;
    }

    while (*text != '\0') {
        char c = *text;

        if ((c >= 'a') && (c <= 'z')) {
            c = (char)(c - 'a' + 'A');
        }

        _glyph_run(gfx, x, y, c, scale, false);
        x = (int16_t)(x + (3 * scale) + 1);
        text++;
    }
}

uint16_t eos_gfx_text_width(const char *text, uint8_t scale) {

    uint16_t count = 0;

    if ((text == NULL) || (scale == 0u) || (scale > 2u)) {
        return 0;
    }

    while (*text != '\0') {
        count++;
        text++;
    }

    return (uint16_t)(count * ((3u * scale) + 1u));
}

/*----- Static function implementations ------------------------------*/

static const uint8_t *_glyph(char c) {

    uint32_t i;

    for (i = 0; i < (sizeof(g_font) / sizeof(g_font[0])); i++) {
        if (g_font[i].c == c) {
            return g_font[i].row;
        }
    }

    return g_blank;
}

static void _glyph_run(t_eos_gfx *gfx, int16_t x, int16_t y, char c,
                       uint8_t scale, bool lit) {

    const uint8_t *rows = _glyph(c);
    uint8_t row;
    uint8_t col;
    uint8_t dx;
    uint8_t dy;

    for (row = 0; row < EOS_GFX_GLYPH_H; row++) {
        for (col = 0; col < 3u; col++) {
            if ((rows[row] & (uint8_t)(4u >> col)) == 0) {
                continue;
            }

            for (dy = 0; dy < scale; dy++) {
                for (dx = 0; dx < scale; dx++) {
                    eos_gfx_pixel(gfx, (int16_t)(x + (col * scale) + dx),
                                  (int16_t)(y + (row * scale) + dy), lit);
                }
            }
        }
    }
}

/*----- End of file --------------------------------------------------*/
