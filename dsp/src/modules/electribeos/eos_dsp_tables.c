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
 * @file    eos_dsp_tables.c
 *
 * @brief   The cutoff, resonance and note tables and their first fill.
 *
 * Filling them costs a few thousand library calls once at start up. Reading
 * one costs a load, which is the point: the control period made 128 library
 * calls a block before this.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>

#include "eos_dsp.h"
#include "eos_dsp_tables.h"

/*----- Static variable definitions ----------------------------------*/

float g_cutoff_g[EOS_CUTOFF_TABLE_SIZE];
float g_filter_limit[EOS_CUTOFF_TABLE_SIZE];
float g_note_ratio[EOS_NOTE_TABLE_SIZE];
float g_octave_scale[EOS_OCTAVE_TABLE_SIZE];
float g_pitch_scale[EOS_PITCH_TABLE_SIZE];

/*----- Extern function implementations ------------------------------*/

void eos_dsp_tables_init(void) {

    float sr = (float)g_sample_rate;
    uint32_t i;

    /* Cutoff and resonance share the 0..1023 parameter range. */
    for (i = 0; i <= EOS_PARAM_MAX; i++) {

        float norm = (float)i / (float)EOS_PARAM_MAX;
        float damp = 1.6f - (1.5f * norm);
        float hz = 30.0f * powf(1000.0f, norm);

        if (hz > (0.45f * sr)) {
            hz = 0.45f * sr;
        }

        g_cutoff_g[i] = 2.0f * sinf(3.14159265f * hz / sr);
        g_filter_limit[i] =
            0.5f * (sqrtf((damp * damp) + 8.0f) - damp);
    }

    /* One octave of ratios, with a guard for the interpolation. */
    for (i = 0; i < EOS_NOTE_TABLE_SIZE; i++) {
        g_note_ratio[i] = powf(2.0f, (float)i / 1024.0f);
    }

    /* Whole octave scales, centred on 2^0. */
    for (i = 0; i < EOS_OCTAVE_TABLE_SIZE; i++) {
        g_octave_scale[i] = powf(2.0f, (float)i - (float)EOS_OCTAVE_BIAS);
    }

    /* A pitch mod offset spans four octaves before the common function's
     * clamp at two, so the table covers -512..512 and clamps at the edge. */
    for (i = 0; i < EOS_PITCH_TABLE_SIZE; i++) {

        int32_t offset = (int32_t)i - EOS_PITCH_TABLE_OFFSET;
        float scale = powf(2.0f, (float)offset * 4.0f /
                                 (float)EOS_PARAM_MAX);

        if (scale < 0.25f) {
            scale = 0.25f;
        }

        if (scale > 4.0f) {
            scale = 4.0f;
        }

        g_pitch_scale[i] = scale;
    }
}

float eos_dsp_pitch_scale(int32_t offset) {

    if (offset < -EOS_PITCH_TABLE_OFFSET) {
        offset = -EOS_PITCH_TABLE_OFFSET;
    }

    if (offset > EOS_PITCH_TABLE_OFFSET) {
        offset = EOS_PITCH_TABLE_OFFSET;
    }

    return g_pitch_scale[offset + EOS_PITCH_TABLE_OFFSET];
}

/*----- End of file --------------------------------------------------*/
