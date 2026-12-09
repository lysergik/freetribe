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

#include <stdint.h>

#include "eos_dsp.h"
#include "eos_dsp_tables.h"
#include "eos_fx_engine.h"

/*----- Static function prototypes -----------------------------------*/

static float _param(uint8_t part, uint16_t index);
static float _fm_ratio(uint16_t value);
static float _noise_coef(uint16_t shape, uint16_t pitch);

/*----- Extern function implementations ------------------------------*/

/**
 * @brief   Filter coefficients from a cutoff value, modulated or not.
 */
void eos_dsp_apply_cutoff(uint8_t part, int32_t cutoff) {

    int32_t resonance = (int32_t)g_part[part].param[EOS_P_RESONANCE];
    float damp;
    float limit;

    if (cutoff < 0) {
        cutoff = 0;
    }

    if (cutoff > EOS_PARAM_MAX) {
        cutoff = EOS_PARAM_MAX;
    }

    if (resonance < 0) {
        resonance = 0;
    }

    if (resonance > EOS_PARAM_MAX) {
        resonance = EOS_PARAM_MAX;
    }

    damp = 1.6f - (1.5f * ((float)resonance / (float)EOS_PARAM_MAX));

    /* The coefficient and the stability limit are in the tables. The loop
     * is stable while g * (g + damp) < 2, so the highest usable coefficient
     * depends on the resonance; solving g^2 + damp*g - 2 = 0 gives that
     * limit for the current damping. */
    g_part[part].cutoff_g = g_cutoff_g[cutoff];
    g_part[part].cutoff_damp = damp;
    limit = g_filter_limit[resonance];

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
    int32_t octave = (int32_t)(semitones / 12.0f);
    int32_t index;
    int32_t octave_index;
    float frac = semitones - ((float)octave * 12.0f);
    float scaled;
    float ratio;

    if (frac < 0.0f) {
        frac += 12.0f;
        octave--;
    }

    scaled = frac * (1024.0f / 12.0f);
    index = (int32_t)scaled;

    if (index >= 1024) {
        index = 1023;
    }

    frac = scaled - (float)index;
    ratio = g_note_ratio[index] +
            ((g_note_ratio[index + 1] - g_note_ratio[index]) * frac);

    octave_index = octave + EOS_OCTAVE_BIAS;

    if (octave_index < 0) {
        octave_index = 0;
    } else if (octave_index >= EOS_OCTAVE_TABLE_SIZE) {
        octave_index = EOS_OCTAVE_TABLE_SIZE - 1;
    }

    return 440.0f * g_octave_scale[octave_index] * ratio;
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

    p->c_special = 0;

    if ((p->param[EOS_P_OSC1_TYPE] == EOS_OSC_FM) ||
        (p->param[EOS_P_OSC1_TYPE] == EOS_OSC_NOISE) ||
        (p->param[EOS_P_OSC1_TYPE] == EOS_OSC_KARPLUS)) {
        p->c_special |= 0x01u;
    }

    if ((p->param[EOS_P_OSC2_TYPE] == EOS_OSC_FM) ||
        (p->param[EOS_P_OSC2_TYPE] == EOS_OSC_NOISE) ||
        (p->param[EOS_P_OSC2_TYPE] == EOS_OSC_KARPLUS)) {
        p->c_special |= 0x02u;
    }

    if ((p->param[EOS_P_OSC3_TYPE] == EOS_OSC_FM) ||
        (p->param[EOS_P_OSC3_TYPE] == EOS_OSC_NOISE) ||
        (p->param[EOS_P_OSC3_TYPE] == EOS_OSC_KARPLUS)) {
        p->c_special |= 0x04u;
    }

    p->c_shape1 = (float)p->param[EOS_P_OSC1_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm1 = (float)p->param[EOS_P_OSC1_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level1 = (float)p->param[EOS_P_OSC1_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_shape2 = (float)p->param[EOS_P_OSC2_SHAPE] / (float)EOS_PARAM_MAX;
    p->c_fm2 = (float)p->param[EOS_P_OSC2_FM_DEPTH] / (float)EOS_PARAM_MAX;
    p->c_level2 = (float)p->param[EOS_P_OSC2_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_level3 = (float)p->param[EOS_P_OSC3_LEVEL] / (float)EOS_PARAM_MAX;
    p->c_pan = (float)p->param[EOS_P_PAN] / (float)EOS_PARAM_MAX;

    p->c_ratio[0] = _fm_ratio(p->param[EOS_P_OSC1_FM_RATIO]);
    p->c_ratio[1] = _fm_ratio(p->param[EOS_P_OSC2_FM_RATIO]);
    p->c_ratio[2] = 1.0f;
    p->c_noise[0] = _noise_coef(p->param[EOS_P_OSC1_SHAPE],
                                p->param[EOS_P_OSC1_PITCH]);
    p->c_noise[1] = _noise_coef(p->param[EOS_P_OSC2_SHAPE],
                                p->param[EOS_P_OSC2_PITCH]);
    p->c_noise[2] = _noise_coef((uint16_t)(EOS_PARAM_MAX / 2),
                                p->param[EOS_P_OSC3_PITCH]);
}

float eos_dsp_param_norm(uint8_t part, uint16_t index) {

    return _param(part, index) / (float)EOS_PARAM_MAX;
}

/*----- Static function implementations ------------------------------*/

/**
 * @brief   FM ratio from the control: 1.0 at the centre, 0.0625 to 16.
 *
 * Nine octaves around 1.0 in an exponential control, so the musical ratios
 * sit where the ear expects them. The two tables cover the whole octave and
 * the exponent, which keeps `powf` off even the control rate path.
 */
static float _fm_ratio(uint16_t value) {

    float octaves = (((float)value - ((float)EOS_PARAM_MAX * 0.5f)) /
                     (float)EOS_PARAM_MAX) * 8.0f;
    int32_t octave = (int32_t)octaves;
    float frac = octaves - (float)octave;
    int32_t octave_index;
    int32_t index;
    float scaled;
    float ratio;

    if (frac < 0.0f) {
        frac += 1.0f;
        octave--;
    }

    scaled = frac * 1024.0f;
    index = (int32_t)scaled;

    if (index >= 1024) {
        index = 1023;
    }

    frac = scaled - (float)index;
    ratio = g_note_ratio[index] +
            ((g_note_ratio[index + 1] - g_note_ratio[index]) * frac);

    octave_index = octave + EOS_OCTAVE_BIAS;

    if (octave_index < 0) {
        octave_index = 0;
    } else if (octave_index >= EOS_OCTAVE_TABLE_SIZE) {
        octave_index = EOS_OCTAVE_TABLE_SIZE - 1;
    }

    return g_octave_scale[octave_index] * ratio;
}

/**
 * @brief   Noise colour: shape sets it, pitch moves it darker or brighter.
 *
 * A one pole low pass at the coefficient. Zero is nearly closed updates,
 * full is the raw shift register, so the default mid control is white.
 */
static float _noise_coef(uint16_t shape, uint16_t pitch) {

    float colour = (float)shape / (float)EOS_PARAM_MAX;
    float offset = ((float)pitch / (float)EOS_PARAM_MAX) - 0.5f;

    colour += offset * 0.5f;

    if (colour < 0.0f) {
        colour = 0.0f;
    } else if (colour > 1.0f) {
        colour = 1.0f;
    }

    return 0.02f + (0.98f * colour * colour);
}

static float _param(uint8_t part, uint16_t index) {

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return 0.0f;
    }

    return (float)g_part[part].param[index];
}

/*----- End of file --------------------------------------------------*/
