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
 * @file    eos_dsp_params.c
 *
 * @brief   Parameters, their cached per frame copies, and filter constants.
 *
 * A parameter write lands here first: the checked value goes into the part,
 * the floats the voice loop reads are refreshed, and anything the filter or
 * an insert effect keeps is rebuilt. Nothing here runs per sample.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stdint.h>

#include "eos_dsp.h"
#include "eos_fx_engine.h"

/*----- Static function prototypes -----------------------------------*/

static float _param(uint8_t part, uint16_t index);

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Filter coefficients from a cutoff value, modulated or not.
 */
void eos_dsp_apply_cutoff(uint8_t part, int32_t cutoff) {

    float resonance = eos_dsp_param_norm(part, EOS_P_RESONANCE);
    float damp = 1.6f - (resonance * 1.5f);
    float limit;
    float hz;

    if (cutoff < 0) {
        cutoff = 0;
    }

    if (cutoff > EOS_PARAM_MAX) {
        cutoff = EOS_PARAM_MAX;
    }

    hz = 30.0f * powf(1000.0f, (float)cutoff / (float)EOS_PARAM_MAX);

    if (hz > 0.45f * (float)g_sample_rate) {
        hz = 0.45f * (float)g_sample_rate;
    }

    g_part[part].cutoff_g = 2.0f * sinf(3.14159265f * hz /
                                        (float)g_sample_rate);
    g_part[part].cutoff_damp = damp;

    /* The state variable loop is stable while g * (g + damp) < 2, so the
     * highest usable coefficient depends on the resonance. Past it the
     * filter gains energy every sample and the output runs away; solving
     * g^2 + damp*g - 2 = 0 gives the limit for the current damping. */
    limit = 0.5f * (sqrtf((damp * damp) + 8.0f) - damp);

    if (g_part[part].cutoff_g > limit) {
        g_part[part].cutoff_g = limit;
    }

    if (g_part[part].cutoff_damp < 0.05f) {
        g_part[part].cutoff_damp = 0.05f;
    }
}

void eos_dsp_update_coefficients(uint8_t part) {

    eos_dsp_apply_cutoff(part, (int32_t)g_part[part].param[EOS_P_CUTOFF]);

    g_part[part].amp = eos_dsp_param_norm(part, EOS_P_AMP_LEVEL);

    eos_fx_insert_set(&g_insert[part],
                      (uint8_t)g_part[part].param[EOS_P_IFX_TYPE],
                      eos_dsp_param_norm(part, EOS_P_IFX_MIX),
                      eos_dsp_param_norm(part, EOS_P_IFX_A),
                      eos_dsp_param_norm(part, EOS_P_IFX_B),
                      eos_dsp_param_norm(part, EOS_P_IFX_C));
}

float eos_dsp_note_hz(uint8_t note, int16_t pitch, int16_t detune) {

    float semitones = (float)((int16_t)note - 69) +
                      ((float)pitch / (float)EOS_PARAM_MAX * 48.0f) +
                      ((float)detune / (float)EOS_PARAM_MAX * 2.0f);

    return 440.0f * powf(2.0f, semitones / 12.0f);
}

/**
 * @brief   Copy the parameters the per frame path reads into plain floats.
 *
 * A voice read about a dozen of them every sample, each through a checked
 * call and a division: at 32 voices that was a fifth of the whole engine,
 * spent looking up numbers that only move when a knob, a lock or a mod
 * writes them. They are copied here on every write instead, so a change is
 * still heard on the frame it happens.
 */
void eos_dsp_cache_part(uint8_t part) {

    t_part *p;

    if (part >= EOS_PART_COUNT) {
        return;
    }

    p = &g_part[part];

    p->c_osc1 = (uint8_t)p->param[EOS_P_OSC1_TYPE];
    p->c_osc2 = (uint8_t)p->param[EOS_P_OSC2_TYPE];
    p->c_osc3 = (uint8_t)p->param[EOS_P_OSC3_TYPE];
    p->c_filter = (uint8_t)p->param[EOS_P_FILTER_TYPE];
    p->c_loop = (uint8_t)((p->param[EOS_P_SAMPLE_LOOP] != 0u) ? 1u : 0u);

    p->c_shape1 = (float)p->param[EOS_P_OSC1_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm1 = (float)p->param[EOS_P_OSC1_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level1 = (float)p->param[EOS_P_OSC1_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_shape2 = (float)p->param[EOS_P_OSC2_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm2 = (float)p->param[EOS_P_OSC2_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level2 = (float)p->param[EOS_P_OSC2_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_level3 = (float)p->param[EOS_P_OSC3_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_pan = (float)p->param[EOS_P_PAN] / (float)EOS_PARAM_MAX;
}

float eos_dsp_param_norm(uint8_t part, uint16_t index) {

    return _param(part, index) / (float)EOS_PARAM_MAX;
}

/*----- Static function implementations ------------------------------*/

static float _param(uint8_t part, uint16_t index) {

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return 0.0f;
    }

    return (float)g_part[part].param[index];
}

/*----- End of file --------------------------------------------------*/
