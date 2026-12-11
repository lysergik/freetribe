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
 * @file    eos_dsp_module.c
 *
 * @brief   The DSP module's public entry points.
 *
 * The kernel calls `module_init` once and then sends parameter writes. The
 * audio clock calls `module_process` in `electribeos.c`; nothing here runs
 * on the render path.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>
#include <string.h>

#include "module.h"
#include "types.h"

#include "eos_dsp.h"
#include "eos_dsp_tables.h"

/*----- Extern function implementations ------------------------------*/

void module_init(void) {

    uint8_t part;

    memset(g_voice, 0, sizeof(g_voice));
    memset(g_part, 0, sizeof(g_part));

    eos_dsp_osc_init();
    eos_dsp_tables_init();

    g_shared = eos_shared_dsp();

    eos_sample_bank_init(&g_samples);
    eos_dsp_fx_init();

    eos_playhead_init(&g_playhead, g_sample_rate);
    eos_playhead_set_state(&g_playhead, &g_shared->playhead);

    for (part = 0; part < EOS_PART_COUNT; part++) {

        g_mod_pitch[part] = 1.0f;
        g_mod_amp[part] = 1.0f;
        g_scene_gain[part] = 1.0f;
        g_part[part].param[EOS_P_AMP_LEVEL] = 700;
        g_part[part].param[EOS_P_AMP_VELOCITY] = 600;
        g_part[part].param[EOS_P_PAN] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_VOICE_MODE] = 0;
        g_part[part].param[EOS_P_VOICE_CAP] = 4;
        g_part[part].param[EOS_P_OSC1_TYPE] = 1;
        g_part[part].param[EOS_P_OSC1_LEVEL] = 800;
        g_part[part].param[EOS_P_OSC1_PITCH] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC1_DETUNE] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC1_SHAPE] = 256;
        g_part[part].param[EOS_P_OSC2_TYPE] = 1;
        g_part[part].param[EOS_P_OSC2_LEVEL] = 500;
        g_part[part].param[EOS_P_OSC2_PITCH] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC2_DETUNE] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_OSC2_SHAPE] = 768;
        g_part[part].param[EOS_P_OSC3_TYPE] = 0;
        g_part[part].param[EOS_P_OSC3_LEVEL] = 0;
        g_part[part].param[EOS_P_FILTER_TYPE] = 0;
        g_part[part].param[EOS_P_CUTOFF] = 800;
        g_part[part].param[EOS_P_RESONANCE] = 128;
        g_part[part].param[EOS_P_AMP_ATTACK] = 0;
        g_part[part].param[EOS_P_AMP_DECAY] = 400;
        g_part[part].param[EOS_P_AMP_SUSTAIN] = 900;
        g_part[part].param[EOS_P_AMP_RELEASE] = 200;
        g_part[part].param[EOS_P_FILTER_EG_AMOUNT] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_IFX_TYPE] = EOS_FX_NONE;
        g_part[part].param[EOS_P_IFX_MIX] = EOS_PARAM_MAX;
        g_part[part].param[EOS_P_IFX_A] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_IFX_B] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_IFX_C] = EOS_PARAM_MAX / 2;
        g_part[part].param[EOS_P_MFX_SEND] = EOS_PARAM_MAX;

        eos_dsp_cache_part(part);
        eos_dsp_update_coefficients(part);
    }
}

void module_set_param(uint16_t param_index, int32_t value) {

    uint8_t part;
    uint16_t index;

    if ((param_index & EOS_DSP_GLOBAL_MASK) == EOS_DSP_GLOBAL_BASE) {

        switch (param_index) {

        case EOS_DSP_TRANSPORT_PARAM:

            if (value != 0) {
                g_transport = 1;
                eos_playhead_play(&g_playhead);
            } else {
                g_transport = 0;
                eos_playhead_stop(&g_playhead);
                /* STOP means silence, not a drone that outlives the transport. */
                eos_dsp_voice_release_all();
            }
            break;

        case EOS_DSP_VOLUME_PARAM:
            g_volume = (float)((value < 0) ? 0 : value) / 1023.0f;
            break;

        default:
            break;
        }

        eos_dsp_fx_set_global(param_index, value);

        return;
    }

    part = (uint8_t)(param_index >> 8);
    index = param_index & 0xffu;

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return;
    }

    if (value < 0) {
        value = 0;
    }

    if (value > EOS_PARAM_MAX) {
        value = EOS_PARAM_MAX;
    }

    g_part[part].param[index] = (uint16_t)value;
    eos_dsp_cache_part(part);

    /* Anything the filter or the insert effect keeps a copy of has to be
     * refreshed here, or an edit never reaches the audio. */
    if ((index == EOS_P_CUTOFF) || (index == EOS_P_RESONANCE) ||
        (index == EOS_P_FILTER_TYPE) || (index == EOS_P_AMP_LEVEL) ||
        (index == EOS_P_PAN) || (index == EOS_P_IFX_TYPE) ||
        (index == EOS_P_IFX_MIX) || (index == EOS_P_IFX_A) ||
        (index == EOS_P_IFX_B) || (index == EOS_P_IFX_C)) {
        eos_dsp_update_coefficients(part);
    }
}

int32_t module_get_param(uint16_t param_index) {

    uint8_t part = (uint8_t)(param_index >> 8);
    uint16_t index = param_index & 0xffu;

    if ((part >= EOS_PART_COUNT) || (index >= EOS_PART_PARAM_COUNT)) {
        return 0;
    }

    return (int32_t)g_part[part].param[index];
}

uint32_t module_get_param_count(void) { return EOS_PART_PARAM_COUNT; }

void module_get_param_name(uint16_t param_index, char *text) {

    (void)param_index;

    if (text != 0) {
        text[0] = 'P';
        text[1] = '\0';
    }
}

/*----- End of file --------------------------------------------------*/
