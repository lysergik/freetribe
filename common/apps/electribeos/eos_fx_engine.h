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
 * @file    eos_fx_engine.h
 *
 * @brief   The sixteen effects, implemented once for the DSP and for tests.
 *
 * Cheap shaping effects run per part as inserts; the time based ones run
 * on the master bus. Both are plain C with no hardware dependency so the
 * host harness can listen to them sample by sample.
 */

#ifndef EOS_FX_ENGINE_H
#define EOS_FX_ENGINE_H

#include <stdint.h>

#include "eos_pattern.h"
#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_FX_DELAY_MAX 24000 ///< 0.5 s at 48 kHz.
#define EOS_FX_COMB_COUNT 4
#define EOS_FX_COMB_LEN 1200
#define EOS_FX_ALLPASS_LEN 600
#define EOS_FX_PHASER_STAGES 4

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t type;
    float mix;
    float a;
    float b;
    float c;
    uint32_t sample_rate;
    uint32_t tempo_milli;
    uint8_t tempo_sync;

    /* Delay line, shared by chorus, flanger, echo and pingpong. */
    float delay_l[EOS_FX_DELAY_MAX];
    float delay_r[EOS_FX_DELAY_MAX];
    uint32_t delay_pos;
    float damp_l;
    float damp_r;

    /* Reverb network. */
    float comb_l[EOS_FX_COMB_COUNT][EOS_FX_COMB_LEN];
    float comb_r[EOS_FX_COMB_COUNT][EOS_FX_COMB_LEN];
    uint32_t comb_pos[EOS_FX_COMB_COUNT];
    uint32_t comb_pos_r[EOS_FX_COMB_COUNT];
    float allpass_l[EOS_FX_ALLPASS_LEN];
    float allpass_r[EOS_FX_ALLPASS_LEN];
    uint32_t allpass_pos;
    uint32_t allpass_pos_r;

    /* Modulation. */
    float phase;
    float lfo_inc;
    float phaser[EOS_FX_PHASER_STAGES];
    float phaser_r[EOS_FX_PHASER_STAGES];
    float phaser_fb_l;
    float phaser_fb_r;

    /* Reverb damping. */
    float rev_damp_l;
    float rev_damp_r;

    /* Compressor follower. */
    float env;
} t_eos_master_fx;

typedef struct {
    uint8_t type;
    float mix;
    float a;
    float b;
    float c;
    uint32_t sample_rate;

    float hold;
    uint32_t hold_counter;
    float phase;
    float env;
    float tone;
} t_eos_insert_fx;

/*----- Extern function prototypes -----------------------------------*/

void eos_fx_master_init(t_eos_master_fx *fx, uint32_t sample_rate);
void eos_fx_master_set(t_eos_master_fx *fx, uint8_t type, float mix, float a,
                       float b, float c);

/** Set the tempo and whether the time controls follow it. */
void eos_fx_master_set_tempo(t_eos_master_fx *fx, uint32_t tempo_milli,
                             uint8_t sync);
void eos_fx_master_process(t_eos_master_fx *fx, float *left, float *right);

/** Process a send bus and leave only the wet master output. */
void eos_fx_master_process_send(t_eos_master_fx *fx, float *left,
                                float *right);

void eos_fx_insert_init(t_eos_insert_fx *fx, uint32_t sample_rate);
void eos_fx_insert_set(t_eos_insert_fx *fx, uint8_t type, float mix, float a,
                       float b, float c);
float eos_fx_insert_process(t_eos_insert_fx *fx, float input);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_FX_ENGINE_H */
