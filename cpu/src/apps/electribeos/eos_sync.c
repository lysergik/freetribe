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
 * @file    eos_sync.c
 *
 * @brief   Whole patch to whole engine, one parameter at a time.
 */

/*----- Includes -----------------------------------------------------*/

#include "eos_param.h"
#include "eos_sync.h"

/*----- Extern function implementations ------------------------------*/

void eos_sync_init(t_eos_sync *sync, t_eos_sync_send send, void *ctx) {

    if (sync == 0) {
        return;
    }

    sync->send = send;
    sync->ctx = ctx;
}

uint32_t eos_sync_part(t_eos_sync *sync, const t_eos_pattern *pattern,
                       uint8_t part) {

    uint32_t sent = 0;
    uint16_t param;

    if ((sync == 0) || (sync->send == 0) || (pattern == 0) ||
        (part >= EOS_PART_COUNT)) {
        return 0;
    }

    for (param = 0; param < EOS_PART_PARAM_COUNT; param++) {

        uint16_t value = pattern->part[part].p[param];

        if (value > EOS_PARAM_MAX) {
            value = EOS_PARAM_MAX;
        }

        sync->send(sync->ctx, (uint16_t)(((uint16_t)part << 8) | param),
                   value);
        sent++;
    }

    return sent;
}

uint32_t eos_sync_all(t_eos_sync *sync, const t_eos_pattern *pattern) {

    uint32_t sent = 0;
    uint8_t part;

    if ((sync == 0) || (pattern == 0)) {
        return 0;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {
        sent += eos_sync_part(sync, pattern, part);
    }

    return sent;
}

/**
 * @brief   Master effect and volume.
 *
 * Tempo sync is a playhead concern, not an engine parameter, so it is not
 * sent here.
 */
uint32_t eos_sync_master(t_eos_sync *sync, const t_eos_pattern *pattern) {

    static const uint16_t map[] = {
        EOS_DSP_MFX_TYPE_PARAM,
        EOS_DSP_MFX_MIX_PARAM,
        EOS_DSP_MFX_A_PARAM,
        EOS_DSP_MFX_B_PARAM,
        EOS_DSP_MFX_C_PARAM,
        EOS_DSP_MFX_SYNC_PARAM,
    };

    static const uint8_t source[] = {
        EOS_M_FX_TYPE,
        EOS_M_FX_MIX,
        EOS_M_FX_A,
        EOS_M_FX_B,
        EOS_M_FX_C,
        EOS_M_TEMPO_SYNC,
    };

    uint32_t sent = 0;
    uint8_t i;

    if ((sync == 0) || (sync->send == 0) || (pattern == 0)) {
        return 0;
    }

    for (i = 0; i < (sizeof(map) / sizeof(map[0])); i++) {

        uint16_t value = pattern->master[source[i]];

        if (value > EOS_PARAM_MAX) {
            value = EOS_PARAM_MAX;
        }

        sync->send(sync->ctx, map[i], value);
        sent++;
    }

    return sent;
}

/*----- End of file --------------------------------------------------*/
