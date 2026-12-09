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
 * @file    eos_dsp_env.h
 *
 * @brief   The amp, filter and pitch envelope stages.
 *
 * The stages are macros, not functions. A function boundary per voice per
 * frame added 11,983 instructions at 32 voices, so the macros expand inside
 * `_render` and keep the measured count. `EOS_ENV_AMP_STAGE` can jump to
 * `eos_env_voice_done`, the label at the end of the render loop body.
 */

#ifndef EOS_DSP_ENV_H
#define EOS_DSP_ENV_H

/*----- Includes -----------------------------------------------------*/

#include "eos_dsp.h"
#include "eos_dsp_tables.h"
#include "eos_env.h"

/*----- Macros -------------------------------------------------------*/

/** Advance the amp envelope one frame. */
#define EOS_ENV_AMP_STAGE(voice) \
    do { \
        switch ((voice)->stage) { \
        case ENV_ATTACK: \
            (voice)->env += (voice)->attack_step; \
            if ((voice)->env >= 1.0f) { \
                (voice)->env = 1.0f; \
                (voice)->stage = ENV_DECAY; \
            } \
            break; \
        case ENV_DECAY: \
            (voice)->env -= (voice)->decay_step; \
            if ((voice)->env <= (voice)->sustain) { \
                (voice)->env = (voice)->sustain; \
                (voice)->stage = ENV_SUSTAIN; \
            } \
            break; \
        case ENV_SUSTAIN: \
            (voice)->env = (voice)->sustain; \
            break; \
        case ENV_RELEASE: \
            (voice)->env -= (voice)->release_step; \
            if ((voice)->env <= 0.0f) { \
                (voice)->env = 0.0f; \
                (voice)->active = 0; \
                goto eos_env_voice_done; \
            } \
            break; \
        default: \
            goto eos_env_voice_done; \
        } \
    } while (0)

/** Advance the filter envelope one frame. */
#define EOS_ENV_FILTER_STAGE(voice) \
    do { \
        switch ((voice)->fstage) { \
        case ENV_ATTACK: \
            (voice)->fenv += (voice)->fatk; \
            if ((voice)->fenv >= 1.0f) { \
                (voice)->fenv = 1.0f; \
                (voice)->fstage = ENV_DECAY; \
            } \
            break; \
        case ENV_DECAY: \
            (voice)->fenv -= (voice)->fdec; \
            if ((voice)->fenv <= (voice)->fsus) { \
                (voice)->fenv = (voice)->fsus; \
                (voice)->fstage = ENV_SUSTAIN; \
            } \
            break; \
        case ENV_SUSTAIN: \
            (voice)->fenv = (voice)->fsus; \
            break; \
        default: \
            (voice)->fenv -= (voice)->frel; \
            if ((voice)->fenv < 0.0f) { \
                (voice)->fenv = 0.0f; \
            } \
            break; \
        } \
    } while (0)

/** Refresh the filter envelope gain once per control chunk. */
#define EOS_ENV_FILTER_GAIN(voice, part) \
    do { \
        if ((g_frame_count & (EOS_FILTER_EG_CHUNK - 1u)) == 0u) { \
            (voice)->fgain = eos_env_filter_gain(g_part[(part)].cutoff_g, \
                                                 (voice)->famount, \
                                                 (voice)->fenv); \
        } \
    } while (0)

/** Advance the pitch envelope one frame. */
#define EOS_ENV_PITCH_STAGE(voice) \
    do { \
        if ((voice)->pstage == ENV_ATTACK) { \
            (voice)->penv += (voice)->patk; \
            if ((voice)->penv >= 1.0f) { \
                (voice)->penv = 1.0f; \
                (voice)->pstage = ENV_DECAY; \
            } \
        } else if ((voice)->penv > 0.0f) { \
            (voice)->penv -= (voice)->pdec; \
            if ((voice)->penv < 0.0f) { \
                (voice)->penv = 0.0f; \
            } \
        } \
    } while (0)

/** Refresh the pitch envelope scale once per control chunk. */
#define EOS_ENV_PITCH_SCALE(voice, scale) \
    do { \
        if ((voice)->pdepth != 0) { \
            if ((g_frame_count & (EOS_PITCH_EG_CHUNK - 1u)) == 0u) { \
                (voice)->pscale = eos_dsp_pitch_scale( \
                    (int32_t)((float)(voice)->pdepth * (voice)->penv)); \
            } \
            (scale) = (voice)->pscale; \
        } \
    } while (0)

/*----- End of file --------------------------------------------------*/

#endif /* EOS_DSP_ENV_H */
