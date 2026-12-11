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
 * @file    eos_dsp_fx.c
 *
 * @brief   Insert and master effect state and the calls that set them.
 *
 * The render loop still calls the effect processors directly on `g_insert`
 * and `g_master_fx`, so a per frame call does not cross a file boundary.
 * This file owns those objects and the control rate calls that configure
 * them.
 */

/*----- Includes -----------------------------------------------------*/

#include <stdint.h>

#include "eos_dsp.h"
#include "eos_fx_engine.h"

/*----- Static variable definitions ----------------------------------*/

t_eos_master_fx g_master_fx __attribute__((section(".sdram")));
t_eos_insert_fx g_insert[EOS_PART_COUNT];
float g_mfx[6];
static uint32_t g_mfx_tempo = EOS_TEMPO_DEFAULT_MILLI;

/*----- Extern function implementations ------------------------------*/

void eos_dsp_fx_init(void) {

    uint8_t part;

    eos_fx_master_init(&g_master_fx, g_sample_rate);

    for (part = 0; part < EOS_PART_COUNT; part++) {
        eos_fx_insert_init(&g_insert[part], g_sample_rate);
    }

    g_mfx[0] = (float)EOS_FX_NONE;
    g_mfx[5] = 0.0f;
    g_mfx_tempo = EOS_TEMPO_DEFAULT_MILLI;
    eos_fx_master_set_tempo(&g_master_fx, g_mfx_tempo, 0u);
}

void eos_dsp_fx_set_global(uint16_t param_index, int32_t value) {

    switch (param_index) {

    case EOS_DSP_MFX_TYPE_PARAM:
        g_mfx[0] = (float)value;
        break;

    case EOS_DSP_MFX_MIX_PARAM:
    case EOS_DSP_MFX_A_PARAM:
    case EOS_DSP_MFX_B_PARAM:
    case EOS_DSP_MFX_C_PARAM:
        g_mfx[1 + (param_index - EOS_DSP_MFX_MIX_PARAM)] =
            (float)((value < 0) ? 0 : value) / 1023.0f;
        break;

    case EOS_DSP_MFX_SYNC_PARAM:
        g_mfx[5] = (value != 0) ? 1.0f : 0.0f;
        break;

    default:
        break;
    }

    eos_fx_master_set_tempo(&g_master_fx, g_mfx_tempo, (g_mfx[5] != 0.0f));
    eos_fx_master_set(&g_master_fx, (uint8_t)g_mfx[0], g_mfx[1], g_mfx[2],
                      g_mfx[3], g_mfx[4]);
}

void eos_dsp_fx_set_tempo(uint32_t tempo_milli) {

    if (tempo_milli == g_mfx_tempo) {
        return;
    }

    g_mfx_tempo = tempo_milli;
    eos_fx_master_set_tempo(&g_master_fx, g_mfx_tempo, (g_mfx[5] != 0.0f));
}

/*----- End of file --------------------------------------------------*/
