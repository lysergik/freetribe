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
 * @file    eos_mod.h
 *
 * @brief   Eight slot modulation matrix, evaluated at control rate.
 *
 * Sources are normalised to -1024..1024. Depth is -1024..1023, i.e. one
 * full parameter range either way. Audio rate modulation (oscillator pitch,
 * amp and filter envelopes) lives on the DSP; this matrix moves knobs and
 * step parameters, which is what a hardware groovebox actually needs.
 */

#ifndef EOS_MOD_H
#define EOS_MOD_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_MOD_VALUE_MAX 1024
#define EOS_MOD_DEPTH_MAX 1024

/*----- Typedefs -----------------------------------------------------*/

enum eos_mod_source {
    EOS_SRC_NONE = 0,
    EOS_SRC_LFO1,
    EOS_SRC_LFO2,
    EOS_SRC_AMP_ENV,
    EOS_SRC_FILTER_ENV,
    EOS_SRC_PITCH_ENV,
    EOS_SRC_VELOCITY,
    EOS_SRC_KEYTRACK,
    EOS_SRC_MODWHEEL,
    EOS_SRC_AFTERTOUCH,
    EOS_SRC_STEP_VALUE,
    EOS_SRC_STEP_RANDOM,
    EOS_SRC_COUNT
};

typedef struct {
    uint8_t source;
    uint8_t dest;
    int16_t depth;
} t_eos_mod_slot;

typedef struct {
    t_eos_mod_slot slot[EOS_MOD_SLOT_COUNT];
} t_eos_mod_matrix;

/*----- Extern function prototypes -----------------------------------*/

void eos_mod_init(t_eos_mod_matrix *matrix);
bool eos_mod_set_slot(t_eos_mod_matrix *matrix, uint8_t slot, uint8_t source,
                      uint8_t dest, int16_t depth);
const char *eos_mod_source_name(uint8_t source);

int32_t eos_mod_offset(uint8_t dest, int32_t source_value, int16_t depth);

/**
 * @brief   Sum all slots that target `dest` and return the modulation offset.
 *
 * @param[in]   matrix      Matrix to evaluate.
 * @param[in]   sources     Source values, EOS_SRC_COUNT entries, -1024..1024.
 * @param[in]   dest        Destination parameter id.
 */
int32_t eos_mod_sum(const t_eos_mod_matrix *matrix, const int16_t *sources,
                    uint8_t dest);

/** A per step random value, stable for a given step, part and instance. */
int16_t eos_mod_step_random_source(uint32_t step, uint8_t part,
                                   uint8_t instance);

/** Envelope value 0..1 as a mod source. */
int16_t eos_mod_env_source(float env);

/** Velocity as a mod source: 0 at silence, 1024 at full velocity. */
int16_t eos_mod_velocity_source(uint8_t vel);

/**
 * @brief   A step's place in the pattern as a mod source.
 *
 * The first of `length` steps is -1024 and every step moves up an equal
 * slice, so routing this to cutoff sweeps the part across its pattern. A
 * length of zero counts as one step, and a step past the end is clamped to
 * the last one.
 */
int16_t eos_mod_step_value_source(uint8_t step, uint8_t length);

/**
 * @brief   A performance control (mod wheel, aftertouch) as a mod source.
 *
 * 0..127 in, 0..1024 out, so both controls reach the same range as the
 * envelopes and the LFOs.
 */
int16_t eos_mod_wheel_source(uint8_t value);

/** Key track as a mod source: 0 at C4, scaled over four octaves. */
int16_t eos_mod_keytrack_source(uint8_t note);

/** Frequency factor for a pitch offset, 48 semitones over the full range. */
float eos_mod_pitch_scale(int32_t offset);

/** Linear gain for an amp offset: 1.0 is unmodulated, clamped to 0..2. */
float eos_mod_amp_gain(int32_t offset);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_MOD_H */
