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
 * @file    eos_seq.h
 *
 * @brief   128 step, per part length, parameter locked sequencer.
 *
 * The sequencer owns no audio. It turns pattern data and elapsed time into
 * note events, and the engine decides what those events do.
 */

#ifndef EOS_SEQ_H
#define EOS_SEQ_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_pattern.h"
#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STEP_ACTIVE 0x01 ///< Step fires at all.
#define EOS_STEP_TIE 0x02    ///< Sustain into the next step.
#define EOS_STEP_SLIDE 0x04  ///< Glide into the next step.
#define EOS_STEP_FILL 0x08   ///< Only when fill is armed.
#define EOS_STEP_MUTED 0x10  ///< Locally skipped, kept on screen.

#define EOS_GATE_FULL 255
#define EOS_PROB_ALWAYS 127

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uint8_t param;
    uint16_t value;
} t_eos_lock;

typedef struct {
    uint8_t note;       ///< 0..127, EOS_STEP_NO_NOTE for a rest.
    uint8_t vel;        ///< 1..127.
    uint8_t gate;       ///< 1..255, fraction of the step.
    uint8_t flags;      ///< EOS_STEP_*.
    uint8_t prob;       ///< 0..127, probability in 1/127.
    int8_t micro;       ///< -24..24 ticks of 1/24 step.
    uint8_t ratchet;    ///< 1..4 retriggers per step.
    uint8_t lock_count; ///< Number of valid entries in locks.
    t_eos_lock locks[EOS_STEP_LOCK_COUNT];
} t_eos_step;

typedef struct {
    uint8_t length;    ///< 1..EOS_MAX_STEPS.
    uint8_t play_mode; ///< eos_play_mode.
    uint8_t shuffle;   ///< 0..127, per part extra swing.
    uint8_t root_note; ///< 0..11.
    uint8_t scale;     ///< eos_scale, for pad mapping.
    uint8_t flags;
    uint8_t reserved[2];
    t_eos_step steps[EOS_MAX_STEPS];
} t_eos_part_pattern;

/**
 * @brief   Sequencer event.
 *
 * Fires once per ratchet instance. `instance` counts from 0, so the engine
 * can tell the first hit from a retrigger.
 */
typedef void (*t_eos_seq_event_cb)(void *user, uint8_t part, uint8_t step,
                                   const t_eos_step *step_data,
                                   uint32_t duration_us, uint8_t instance,
                                   uint8_t instances);

typedef struct {
    bool playing;
    uint16_t bpm;      ///< 20..300, four steps to a beat.
    uint8_t swing;     ///< 0..100 percent, odd steps delayed.
    uint8_t fill;      ///< Fill armed.
    uint32_t global_step;
    uint32_t accum_us;
    uint16_t gate_mask; ///< Bit set = part audible.
    uint32_t rng;
    t_eos_part_pattern *parts;
    t_eos_seq_event_cb callback;
    void *user;
    uint8_t fired[EOS_PART_COUNT];
} t_eos_seq;

/*----- Extern function prototypes -----------------------------------*/

void eos_seq_init(t_eos_seq *seq);
void eos_seq_bind(t_eos_seq *seq, t_eos_part_pattern *parts);
void eos_seq_set_callback(t_eos_seq *seq, t_eos_seq_event_cb callback,
                          void *user);

void eos_seq_play(t_eos_seq *seq);
void eos_seq_restart(t_eos_seq *seq);
void eos_seq_stop(t_eos_seq *seq);
void eos_seq_set_bpm(t_eos_seq *seq, uint16_t bpm);
void eos_seq_set_swing(t_eos_seq *seq, uint8_t swing);
void eos_seq_set_fill(t_eos_seq *seq, bool fill);
void eos_seq_set_gate_mask(t_eos_seq *seq, uint16_t mask);

uint32_t eos_seq_step_us(const t_eos_seq *seq);
void eos_seq_tick(t_eos_seq *seq, uint32_t us);

uint8_t eos_seq_part_step(const t_eos_seq *seq, uint8_t part);
uint32_t eos_seq_bar(const t_eos_seq *seq);

uint32_t eos_seq_rng(t_eos_seq *seq);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SEQ_H */
