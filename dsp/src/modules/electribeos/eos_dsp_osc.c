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
 * @file    eos_dsp_osc.c
 *
 * @brief   Oscillator setup: the sine table and its first fill.
 *
 * The per-sample shapes are in `eos_dsp_osc.h`, compiled into the render
 * unit so the measured inlining does not change. This file owns the table
 * they read.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>

#include "eos_dsp.h"

/*----- Static variable definitions ----------------------------------*/

float g_sine[EOS_SINE_GUARD];

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Fill the sine table, with the first entry repeated as a guard.
 */
void eos_dsp_osc_init(void) {

    uint32_t i;

    for (i = 0; i < EOS_SINE_GUARD; i++) {
        g_sine[i] = sinf(EOS_TWO_PI * (float)i / (float)EOS_SINE_SIZE);
    }
}

/*----- End of file --------------------------------------------------*/
