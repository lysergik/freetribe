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
 * @file    eos_dsp_filter.h
 *
 * @brief   The per-sample filter stage, compiled into the render unit.
 *
 * `_filter` runs once per voice per frame, so it stays in the same
 * translation unit as the render loop. The coefficients come from
 * `eos_dsp_apply_cutoff` in `eos_dsp_params.c` at control rate.
 */

#ifndef EOS_DSP_FILTER_H
#define EOS_DSP_FILTER_H

/*----- Includes -----------------------------------------------------*/

#include "eos_dsp.h"
#include "eos_sat.h"

/*----- Static function implementations ------------------------------*/

static float _filter(t_voice *voice, uint8_t part, float input, float g) {

    float damp = g_part[part].cutoff_damp;
    float high;

    voice->low += g * voice->band;
    high = input - voice->low - (damp * voice->band);
    voice->band += g * high;

    switch (g_part[part].c_filter) {

    case EOS_FILTER_HP:
        return high;

    case EOS_FILTER_BP:
        return voice->band;

    case EOS_FILTER_NOTCH:
        return high + voice->low;

    case EOS_FILTER_LADDER:
        return eos_ladder_sat(voice->low * 1.5f);

    case EOS_FILTER_ACID:
        return voice->low + (voice->band * 0.3f);

    case EOS_FILTER_COMB:
        return input - voice->band;

    case EOS_FILTER_LP:
    default:
        return voice->low;
    }
}

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DSP_FILTER_H */
