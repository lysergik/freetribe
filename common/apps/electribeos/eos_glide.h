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
 * @file    eos_glide.h
 *
 * @brief   Pitch glide from the previous note, used by SLIDE steps.
 */

#ifndef EOS_GLIDE_H
#define EOS_GLIDE_H

#include <stdbool.h>
#include <stdint.h>

/*----- Extern function prototypes -----------------------------------*/

/** Frequency ratio to start a glide from `from_note` to `to_note`. */
float eos_glide_ratio(uint8_t from_note, uint8_t to_note);

/** Per sample increment that reaches 1.0 after `frames`. */
float eos_glide_increment(uint32_t frames);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_GLIDE_H */
