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
 * @file    eos_chain.h
 *
 * @brief   Pattern chain: play each entry for its bar count, then move on.
 *
 * The DSP keeps time, the CPU keeps the chain. A bar boundary is the only
 * place a pattern changes, and the CPU has a whole bar of slack to load the
 * next one from the card before the boundary that switches to it.
 */

#ifndef EOS_CHAIN_H
#define EOS_CHAIN_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t index;      ///< Position in the chain.
    uint8_t bars_played;
    uint32_t last_bar;
    bool active;
} t_eos_chain_run;

/*----- Extern function prototypes -----------------------------------*/

void eos_chain_start(t_eos_chain_run *run);
void eos_chain_stop(t_eos_chain_run *run);

/**
 * @brief   Advance the chain when a bar boundary arrives.
 *
 * @param[in,out] run       Chain position.
 * @param[in]     pattern   Pattern holding the chain.
 * @param[in]     step      Absolute step from the playhead.
 * @return  Pattern slot to load, or -1 when nothing changes this bar.
 */
int16_t eos_chain_tick(t_eos_chain_run *run, const t_eos_pattern *pattern,
                       uint32_t step);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_CHAIN_H */
