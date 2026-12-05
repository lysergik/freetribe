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
 * @file    eos_chain.c
 *
 * @brief   Bar counting for chained patterns.
 *
 * A chain of one bar entries is the common case, so the first advance must
 * happen on the first bar boundary, not on the second.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_chain.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_CHAIN_STEPS_PER_BAR 16u

/*----- Extern function implementations ------------------------------*/

void eos_chain_start(t_eos_chain_run *run) {

    if (run == 0) {
        return;
    }

    memset(run, 0, sizeof(*run));
    run->last_bar = 0xffffffffu;
    run->active = true;
}

void eos_chain_stop(t_eos_chain_run *run) {

    if (run == 0) {
        return;
    }

    run->active = false;
}

int16_t eos_chain_tick(t_eos_chain_run *run, const t_eos_pattern *pattern,
                       uint32_t step) {

    uint32_t bar;
    uint8_t length;
    uint8_t bars;

    if ((run == 0) || (pattern == 0) || (!run->active)) {
        return -1;
    }

    length = pattern->chain_length;

    if ((pattern->chain_active == 0) || (length == 0)) {
        return -1;
    }

    if (length > EOS_CHAIN_MAX) {
        length = EOS_CHAIN_MAX;
    }

    if (run->index >= length) {
        run->index = 0;
        run->bars_played = 0;
    }

    bar = step / EOS_CHAIN_STEPS_PER_BAR;

    if (bar == run->last_bar) {
        return -1;
    }

    /* The bar the chain starts in must play out, so the first boundary only
     * records where we are. */
    if (run->last_bar == 0xffffffffu) {
        run->last_bar = bar;
        return -1;
    }

    run->last_bar = bar;
    run->bars_played++;

    bars = pattern->chain[run->index].bars;

    if (bars == 0) {
        bars = 1;
    }

    if (run->bars_played < bars) {
        return -1;
    }

    run->bars_played = 0;
    run->index = (uint8_t)((run->index + 1u) % length);

    return (int16_t)pattern->chain[run->index].pattern;
}

/*----- End of file --------------------------------------------------*/
