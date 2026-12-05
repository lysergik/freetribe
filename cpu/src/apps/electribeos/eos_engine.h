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
 * @file    eos_engine.h
 *
 * @brief   Glue between pattern data, sequencer, voices and the DSP.
 *
 * The engine is deliberately hardware free: it talks to the DSP through a
 * sink of function pointers, which the application binds to Freetribe's
 * module and note APIs. That keeps every musical decision testable on a PC.
 */

#ifndef EOS_ENGINE_H
#define EOS_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_mod.h"
#include "eos_patch.h"
#include "eos_scene.h"
#include "eos_seq.h"
#include "eos_voice.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_CONTROL_INTERVAL_US 10000 ///< Modulation and parameter flush rate.

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    void (*part_param)(void *ctx, uint8_t part, uint16_t param,
                       int32_t value);
    void (*part_note)(void *ctx, uint8_t part, uint8_t note, uint8_t vel,
                      bool on);
    void (*master_param)(void *ctx, uint16_t param, int32_t value);
    void (*pattern_request)(void *ctx, uint8_t pattern_index);
    void *ctx;
} t_eos_engine_sink;

typedef struct {
    t_eos_pattern *pattern;
    t_eos_seq seq;
    t_eos_voice_pool voices;
    t_eos_scene_ctx scenes;
    t_eos_engine_sink sink;

    uint16_t cache[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];
    bool cache_valid[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];
    bool lock_active[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];
    uint16_t lock_value[EOS_PART_COUNT][EOS_PART_PARAM_COUNT];

    uint16_t master_cache[EOS_MASTER_PARAM_COUNT];
    bool master_valid[EOS_MASTER_PARAM_COUNT];

    int16_t source[EOS_PART_COUNT][EOS_SRC_COUNT];
    uint32_t lfo_phase[EOS_PART_COUNT][2];
    int16_t lfo_random[EOS_PART_COUNT][2];
    uint32_t lfo_random_step[EOS_PART_COUNT][2];

    uint32_t note_on_ms[EOS_PART_COUNT];
    uint32_t note_off_ms[EOS_PART_COUNT];
    bool gated[EOS_PART_COUNT];
    uint8_t last_note[EOS_PART_COUNT];
    uint8_t last_vel[EOS_PART_COUNT];
    uint8_t last_step[EOS_PART_COUNT];

    uint8_t modwheel;
    uint8_t aftertouch;

    uint16_t scene_fade_ms;
    uint8_t scene_gain[EOS_PART_COUNT];

    uint32_t now_ms;
    uint32_t control_accum_us;
    uint32_t clock_accum_us;

    uint8_t song_index;
    uint16_t song_bars;
    uint32_t song_last_bar;
} t_eos_engine;

/*----- Extern function prototypes -----------------------------------*/

void eos_engine_init(t_eos_engine *engine, t_eos_pattern *pattern,
                     t_eos_engine_sink sink);
void eos_engine_set_pattern(t_eos_engine *engine, t_eos_pattern *pattern);
void eos_engine_set_sink(t_eos_engine *engine, t_eos_engine_sink sink);

void eos_engine_tick(t_eos_engine *engine, uint32_t us);

void eos_engine_transport(t_eos_engine *engine, bool play);
void eos_engine_stop(t_eos_engine *engine);
void eos_engine_set_fill(t_eos_engine *engine, bool fill);
void eos_engine_panic(t_eos_engine *engine);

void eos_engine_note_on(t_eos_engine *engine, uint8_t part, uint8_t note,
                        uint8_t vel);
void eos_engine_note_off(t_eos_engine *engine, uint8_t part, uint8_t note);

void eos_engine_set_param(t_eos_engine *engine, uint8_t part, uint16_t param,
                          int32_t value);
void eos_engine_set_master(t_eos_engine *engine, uint16_t param,
                           int32_t value);

void eos_engine_scene(t_eos_engine *engine, uint8_t index);
void eos_engine_scene_fade(t_eos_engine *engine, uint16_t fade_ms);
void eos_engine_toggle_mute(t_eos_engine *engine, uint8_t part);

void eos_engine_set_modwheel(t_eos_engine *engine, uint8_t value);
void eos_engine_set_aftertouch(t_eos_engine *engine, uint8_t value);

uint16_t eos_engine_param(const t_eos_engine *engine, uint8_t part,
                          uint16_t param);
uint8_t eos_engine_gain(const t_eos_engine *engine, uint8_t part);
void eos_engine_send_all(t_eos_engine *engine);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_ENGINE_H */
