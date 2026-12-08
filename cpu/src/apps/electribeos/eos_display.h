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
 * @file    eos_display.h
 *
 * @brief   Six lines of text on the 128x64 panel, in a 3x5 font.
 *
 * The display service only draws pixels, so this is the smallest thing
 * that turns a scene name into letters: an uppercase 3x5 font drawn at
 * double size, one cached line at a time. Only rows that changed are
 * redrawn, so calling it every pass costs nothing.
 */

#ifndef EOS_DISPLAY_H
#define EOS_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

/*----- Macros -------------------------------------------------------*/

#define EOS_DISPLAY_COLS 18u ///< Characters per line at double size.
#define EOS_DISPLAY_LINE_LEN (EOS_DISPLAY_COLS + 1u) ///< Buffer for a line.
#define EOS_DISPLAY_ROWS 6u  ///< Lines on the panel.
#define EOS_DISPLAY_ROW_H 10u ///< Line pitch in pixels.
#define EOS_DISPLAY_WIDTH 128u
#define EOS_DISPLAY_HEIGHT 64u

/*----- Typedefs -----------------------------------------------------*/

/** Where a lit or dark pixel goes; the host tests point this at a buffer. */
typedef void (*t_eos_display_pixel)(uint16_t x, uint16_t y, bool lit);

/*----- Extern function prototypes -----------------------------------*/

/**
 * @brief   Point the display at a pixel sink and redraw every line.
 *
 * With no sink nothing is drawn, which is what the host tests use to check
 * memory use rather than a panel.
 */
void eos_display_init(t_eos_display_pixel pixel);

/**
 * @brief   Show a line of text.
 *
 * Text is clipped to EOS_DISPLAY_COLS and folded to uppercase; lowercase
 * and anything outside the font become spaces.
 */
void eos_display_show(uint8_t row, const char *text);

/**
 * @brief   Build a line into `line`, which must hold EOS_DISPLAY_LINE_LEN.
 *
 * These are separate from the drawing so the tests can check the exact text
 * of a screen without a panel.
 */
void eos_display_scene_title(char *line, uint8_t scene);

/** The scene name, with a cursor after it while it is being typed. */
void eos_display_scene_name(char *line, const char *name, bool editing);

/** "CHARS PAGE n", the character page the pads type from. */
void eos_display_chars_title(char *line, uint8_t page);

/** "TOUCH CTL ON", the header of the performance control screen. */
void eos_display_perf_title(char *line);

/**
 * @brief   "1 MOD WHEEL nnn" or "2 AFTERTOUCH nnn".
 *
 * @param[in] knob  0 for the first knob, 1 for the second.
 * @param[in] value 0..127, the value the DSP is sent.
 */
void eos_display_perf_line(char *line, uint8_t knob, uint8_t value);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DISPLAY_H */
