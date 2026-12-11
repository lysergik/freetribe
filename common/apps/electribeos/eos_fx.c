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
 * @file    eos_fx.c
 *
 * @brief   Effect type registry.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>

#include "eos_fx.h"

/*----- Static variable definitions ----------------------------------*/

static const t_eos_fx_info g_fx[EOS_FX_COUNT] = {

    [EOS_FX_NONE] = {"Bypass", {"-", "-", "-"}, 0},
    [EOS_FX_OVERDRIVE] = {"Overdrive", {"Drive", "Tone", "Level"}, 0},
    [EOS_FX_FOLD] = {"Wavefold", {"Fold", "Sym", "Level"}, 0},
    [EOS_FX_BITCRUSH] = {"Bitcrush", {"Bits", "Rate", "Level"}, 0},
    [EOS_FX_DECIMATOR] = {"Decimator", {"Rate", "Jitter", "Level"}, 0},
    [EOS_FX_RING_MOD] = {"Ring Mod", {"Freq", "Depth", "Level"}, 0},
    [EOS_FX_CHORUS] = {"Chorus", {"Rate", "Depth", "Feedback"}, 1},
    [EOS_FX_FLANGER] = {"Flanger", {"Rate", "Depth", "Feedback"}, 1},
    [EOS_FX_PHASER] = {"Phaser", {"Rate", "Depth", "Feedback"}, 1},
    [EOS_FX_TREMOLO] = {"Tremolo", {"Rate", "Depth", "Shape"}, 1},
    [EOS_FX_DELAY] = {"Delay", {"Time", "Feedback", "Tone"}, 1},
    [EOS_FX_PINGPONG] = {"Pingpong", {"Time", "Feedback", "Width"}, 1},
    [EOS_FX_TAPE_ECHO] = {"Tape Echo", {"Time", "Feedback", "Wow"}, 1},
    [EOS_FX_PLATE] = {"Plate", {"Size", "Damp", "Predelay"}, 1},
    [EOS_FX_HALL] = {"Hall", {"Size", "Damp", "Predelay"}, 1},
    [EOS_FX_SPRING] = {"Spring", {"Size", "Damp", "Predelay"}, 1},
    [EOS_FX_COMPRESSOR] = {"Compressor", {"Thresh", "Ratio", "Makeup"}, 0},
};

/* Bypass first, then the six shaping models. The order is the UI order. */
static const uint8_t g_insert[EOS_FX_INSERT_COUNT] = {
    EOS_FX_NONE,     EOS_FX_OVERDRIVE, EOS_FX_FOLD, EOS_FX_BITCRUSH,
    EOS_FX_DECIMATOR, EOS_FX_RING_MOD, EOS_FX_COMPRESSOR,
};

/*----- Extern function implementations ------------------------------*/

const t_eos_fx_info *eos_fx_info(uint8_t type) {

    if (type >= EOS_FX_COUNT) {
        return &g_fx[EOS_FX_NONE];
    }

    return &g_fx[type];
}

const char *eos_fx_name(uint8_t type) { return eos_fx_info(type)->name; }

const char *eos_fx_param_name(uint8_t type, uint8_t index) {

    if (index > 2) {
        return "-";
    }

    return eos_fx_info(type)->param[index];
}

bool eos_fx_is_time_based(uint8_t type) {

    return eos_fx_info(type)->is_time_based != 0;
}

uint8_t eos_fx_count(void) { return EOS_FX_COUNT; }

uint8_t eos_fx_insert_count(void) { return EOS_FX_INSERT_COUNT; }

uint8_t eos_fx_insert_type(uint8_t slot) {

    if (slot >= EOS_FX_INSERT_COUNT) {
        return EOS_FX_NONE;
    }

    return g_insert[slot];
}

uint8_t eos_fx_insert_slot(uint8_t type) {

    uint8_t slot;

    for (slot = 0; slot < EOS_FX_INSERT_COUNT; slot++) {
        if (g_insert[slot] == type) {
            return slot;
        }
    }

    return EOS_FX_INSERT_INVALID;
}

bool eos_fx_is_insert(uint8_t type) {

    return eos_fx_insert_slot(type) != EOS_FX_INSERT_INVALID;
}

/*----- End of file --------------------------------------------------*/
