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
 * @file    eos_mod.c
 *
 * @brief   Modulation matrix evaluation.
 */

/*----- Includes -----------------------------------------------------*/

#include <math.h>
#include <stddef.h>

#include "eos_mod.h"
#include "eos_param.h"

/*----- Static variable definitions ----------------------------------*/

static const char *g_source_names[EOS_SRC_COUNT] = {
    "None",  "LFO 1", "LFO 2",   "Amp Env", "Filt Env", "Pitch Env",
    "Vel",   "Key",   "Mod Whl", "Aftertch", "Step Val", "Step Rnd"};

/*----- Extern function implementations ------------------------------*/

void eos_mod_init(t_eos_mod_matrix *matrix) {

    uint8_t i;

    if (matrix == NULL) {
        return;
    }

    for (i = 0; i < EOS_MOD_SLOT_COUNT; i++) {
        matrix->slot[i].source = EOS_SRC_NONE;
        matrix->slot[i].dest = 0;
        matrix->slot[i].depth = 0;
    }
}

bool eos_mod_set_slot(t_eos_mod_matrix *matrix, uint8_t slot, uint8_t source,
                      uint8_t dest, int16_t depth) {

    if ((matrix == NULL) || (slot >= EOS_MOD_SLOT_COUNT)) {
        return false;
    }

    if (source >= EOS_SRC_COUNT) {
        return false;
    }

    if (dest >= EOS_PART_PARAM_COUNT) {
        return false;
    }

    if (!eos_param_is_mod(dest)) {
        return false;
    }

    if (depth > EOS_MOD_DEPTH_MAX) {
        depth = EOS_MOD_DEPTH_MAX;
    }

    if (depth < -EOS_MOD_DEPTH_MAX) {
        depth = -EOS_MOD_DEPTH_MAX;
    }

    matrix->slot[slot].source = source;
    matrix->slot[slot].dest = dest;
    matrix->slot[slot].depth = depth;

    return true;
}

const char *eos_mod_source_name(uint8_t source) {

    if (source >= EOS_SRC_COUNT) {
        return "?";
    }

    return g_source_names[source];
}

/**
 * @brief   Offset of one slot in parameter units.
 *
 * source is -1024..1024, depth -1024..1023, range up to 1023. The product
 * of the first two fits in 21 bits and the final scale in 31, so this stays
 * inside 32 bit arithmetic on the ARM.
 */
int32_t eos_mod_offset(uint8_t dest, int32_t source_value, int16_t depth) {

    const t_eos_param_info *info = eos_param_info(dest);
    int32_t range;
    int32_t scaled;

    if ((info == NULL) || (source_value == 0) || (depth == 0)) {
        return 0;
    }

    if (!eos_param_is_mod(dest)) {
        return 0;
    }

    if (source_value > EOS_MOD_VALUE_MAX) {
        source_value = EOS_MOD_VALUE_MAX;
    }

    if (source_value < -EOS_MOD_VALUE_MAX) {
        source_value = -EOS_MOD_VALUE_MAX;
    }

    range = (int32_t)(info->max - info->min);

    scaled = (source_value * (int32_t)depth) >> 10;

    return (scaled * range) >> 10;
}

int32_t eos_mod_sum(const t_eos_mod_matrix *matrix, const int16_t *sources,
                    uint8_t dest) {

    uint8_t i;
    int32_t sum = 0;

    if ((matrix == NULL) || (sources == NULL)) {
        return 0;
    }

    for (i = 0; i < EOS_MOD_SLOT_COUNT; i++) {

        const t_eos_mod_slot *slot = &matrix->slot[i];

        if ((slot->source == EOS_SRC_NONE) || (slot->dest != dest)) {
            continue;
        }

        sum += eos_mod_offset(dest, sources[slot->source], slot->depth);
    }

    return sum;
}

int16_t eos_mod_step_random_source(uint32_t step, uint8_t part,
                                   uint8_t instance) {

    uint32_t x = (step * 2654435761u) + ((uint32_t)part << 8) + instance;

    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;

    return (int16_t)((int32_t)(x % (2u * EOS_MOD_VALUE_MAX)) -
                     EOS_MOD_VALUE_MAX);
}

int16_t eos_mod_env_source(float env) {

    float scaled;

    if (env < 0.0f) {
        env = 0.0f;
    }

    if (env > 1.0f) {
        env = 1.0f;
    }

    scaled = env * (float)EOS_MOD_VALUE_MAX;

    return (int16_t)scaled;
}

int16_t eos_mod_velocity_source(uint8_t vel) {

    if (vel > 127u) {
        vel = 127u;
    }

    return (int16_t)(((int32_t)vel * EOS_MOD_VALUE_MAX) / 127);
}

int16_t eos_mod_step_value_source(uint8_t step, uint8_t length) {

    if (length == 0u) {
        length = 1u;
    }

    if (step >= length) {
        step = (uint8_t)(length - 1u);
    }

    return (int16_t)(((int32_t)step * 2 * EOS_MOD_VALUE_MAX) / length -
                     EOS_MOD_VALUE_MAX);
}

int16_t eos_mod_wheel_source(uint8_t value) {

    if (value > 127u) {
        value = 127u;
    }

    return (int16_t)(((int32_t)value * EOS_MOD_VALUE_MAX) / 127);
}

int16_t eos_mod_keytrack_source(uint8_t note) {

    int32_t offset = ((int32_t)note - 60) * EOS_MOD_VALUE_MAX / 48;

    if (offset > EOS_MOD_VALUE_MAX) {
        offset = EOS_MOD_VALUE_MAX;
    }

    if (offset < -EOS_MOD_VALUE_MAX) {
        offset = -EOS_MOD_VALUE_MAX;
    }

    return (int16_t)offset;
}

float eos_mod_pitch_scale(int32_t offset) {

    float semitones = (float)offset * 48.0f / (float)EOS_PARAM_MAX;
    float scale = powf(2.0f, semitones / 12.0f);

    if (scale < 0.25f) {
        scale = 0.25f;
    }

    if (scale > 4.0f) {
        scale = 4.0f;
    }

    return scale;
}

float eos_mod_amp_gain(int32_t offset) {

    float gain = 1.0f + ((float)offset / (float)EOS_PARAM_MAX);

    if (gain < 0.0f) {
        gain = 0.0f;
    }

    if (gain > 2.0f) {
        gain = 2.0f;
    }

    return gain;
}

/*----- End of file --------------------------------------------------*/
