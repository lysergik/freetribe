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

----------------------------------------------------------------------*/

/**
 * @file    eos_glide.c
 *
 * @brief   Glide maths.
 *
 * The ratio is what the voice scales its phase increments by when it
 * starts, so a glide is a straight multiply up to 1.0 in frequency, which
 * is what a listener hears as an even slide between two notes.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>

#include "eos_glide.h"

/*----- Extern function implementations ------------------------------*/

float eos_glide_ratio(uint8_t from_note, uint8_t to_note) {

    float semitones = (float)((int16_t)from_note - (int16_t)to_note);
    float ratio = powf(2.0f, semitones / 12.0f);

    if (ratio < 0.0625f) {
        ratio = 0.0625f;
    }

    if (ratio > 16.0f) {
        ratio = 16.0f;
    }

    return ratio;
}

float eos_glide_increment(uint32_t frames) {

    if (frames < 1u) {
        return 1.0f;
    }

    return 1.0f / (float)frames;
}

/*----- End of file --------------------------------------------------*/
