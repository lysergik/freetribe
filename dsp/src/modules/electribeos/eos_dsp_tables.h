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
 * @file    eos_dsp_tables.h
 *
 * @brief   Control-rate lookup tables for cutoff, resonance and note pitch.
 *
 * The tables replace the `powf`, `sinf` and `sqrtf` calls that ran on the
 * control path. They are filled once in `module_init`, before the first
 * parameter update, and read-only after that.
 */

#ifndef EOS_DSP_TABLES_H
#define EOS_DSP_TABLES_H

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>

#include "eos_dsp.h"

/*----- Macros -------------------------------------------------------*/

/** One entry per cutoff or resonance value, 0..EOS_PARAM_MAX. */
#define EOS_CUTOFF_TABLE_SIZE (EOS_PARAM_MAX + 1)

/** One octave of `2^(i/1024)`, with the guard entry for interpolation. */
#define EOS_NOTE_TABLE_SIZE 1025

/** `2^(i - EOS_OCTAVE_BIAS)`, which covers the note and bend range. */
#define EOS_OCTAVE_TABLE_SIZE 32
#define EOS_OCTAVE_BIAS 12

/** Pitch mod scale for offsets -512..512; beyond that it is clamped. */
#define EOS_PITCH_TABLE_SIZE 1025
#define EOS_PITCH_TABLE_OFFSET 512

/*----- Extern variable declarations ---------------------------------*/

extern float g_cutoff_g[EOS_CUTOFF_TABLE_SIZE];
extern float g_filter_limit[EOS_CUTOFF_TABLE_SIZE];
extern float g_note_ratio[EOS_NOTE_TABLE_SIZE];
extern float g_octave_scale[EOS_OCTAVE_TABLE_SIZE];
extern float g_pitch_scale[EOS_PITCH_TABLE_SIZE];

/*----- Extern function prototypes -----------------------------------*/

/** Fill every table from the current `g_sample_rate`. */
EOS_DSP_INTERNAL void eos_dsp_tables_init(void);

/** Frequency scale for a pitch mod offset, clamped to +/- 4 octaves. */
EOS_DSP_INTERNAL float eos_dsp_pitch_scale(int32_t offset);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DSP_TABLES_H */
