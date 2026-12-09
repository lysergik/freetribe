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
 * @file    eos_gfx.h
 *
 * @brief   The 128 by 64 pixel drawing layer.
 *
 * One bit is one pixel, so the whole panel is 1 KiB. Every primitive clips
 * to the panel; a caller cannot write outside the buffer.
 */

#ifndef EOS_GFX_H
#define EOS_GFX_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_GFX_WIDTH 128
#define EOS_GFX_HEIGHT 64
#define EOS_GFX_STRIDE (EOS_GFX_WIDTH / 8)

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t bits[EOS_GFX_HEIGHT][EOS_GFX_STRIDE];
} t_eos_gfx;

/*----- Extern function prototypes -----------------------------------*/

void eos_gfx_clear(t_eos_gfx *gfx, bool lit);
void eos_gfx_pixel(t_eos_gfx *gfx, int16_t x, int16_t y, bool lit);
bool eos_gfx_get(const t_eos_gfx *gfx, int16_t x, int16_t y);

void eos_gfx_line(t_eos_gfx *gfx, int16_t x0, int16_t y0, int16_t x1,
                  int16_t y1, bool lit);
void eos_gfx_box(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w, int16_t h,
                 bool lit);
void eos_gfx_fill(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w, int16_t h,
                  bool lit);
void eos_gfx_invert(t_eos_gfx *gfx, int16_t x, int16_t y, int16_t w,
                    int16_t h);

/** Draw an 8 pixel wide bitmap; each row is one byte, MSB on the left. */
void eos_gfx_bitmap(t_eos_gfx *gfx, int16_t x, int16_t y, const uint8_t *rows,
                    uint8_t w, uint8_t h);

/** Draw text in the 3 by 5 font at 1x or 2x. */
void eos_gfx_text(t_eos_gfx *gfx, int16_t x, int16_t y, const char *text,
                  uint8_t scale);

/** Draw text with its glyph pixels dark, for an inverted bar. */
void eos_gfx_text_inv(t_eos_gfx *gfx, int16_t x, int16_t y, const char *text,
                      uint8_t scale);

/** Width in pixels of a text run, including the gap after the last glyph. */
uint16_t eos_gfx_text_width(const char *text, uint8_t scale);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_GFX_H */
