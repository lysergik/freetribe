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
 * @file    eos_sync.h
 *
 * @brief   Push a patch's parameters to the DSP.
 *
 * The engine starts with its own defaults; a loaded pattern only reaches it
 * when the CPU sends every parameter once. Sends go through a sink so the
 * host harness can check exactly which indices and values would be written
 * over the link.
 */

#ifndef EOS_SYNC_H
#define EOS_SYNC_H

#include <stdint.h>

#include "eos_patch.h"

/*----- Typedefs -----------------------------------------------------*/

/** One parameter write: `index` is the part packed DSP index. */
typedef void (*t_eos_sync_send)(void *ctx, uint16_t index, uint16_t value);

typedef struct {
    t_eos_sync_send send;
    void *ctx;
} t_eos_sync;

/*----- Extern function prototypes -----------------------------------*/

void eos_sync_init(t_eos_sync *sync, t_eos_sync_send send, void *ctx);

uint32_t eos_sync_part(t_eos_sync *sync, const t_eos_pattern *pattern,
                       uint8_t part);

uint32_t eos_sync_all(t_eos_sync *sync, const t_eos_pattern *pattern);

uint32_t eos_sync_master(t_eos_sync *sync, const t_eos_pattern *pattern);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SYNC_H */
