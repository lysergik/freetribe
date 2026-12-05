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
 * @file    eos_seq.c
 *
 * @brief   Sequencer clock and event generation.
 *
 * Time is kept in microseconds and integrated in step sized chunks, so a
 * 1 ms control tick never accumulates drift. Events are due-time ordered
 * inside a step: swing first, then the step's micro offset, then ratchets.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_seq.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_BPM_MIN 20
#define EOS_BPM_MAX 300
#define EOS_US_PER_MIN 60000000u
#define EOS_STEPS_PER_BEAT 4

/*----- Static function prototypes -----------------------------------*/

static uint32_t _step_us(const t_eos_seq *seq);
static uint8_t _part_step(const t_eos_seq *seq, uint8_t part);
static bool _step_hit(t_eos_seq *seq, const t_eos_step *step);
static uint32_t _step_offset_us(t_eos_seq *seq, const t_eos_step *step,
                                uint32_t step_us);
static void _fire_due(t_eos_seq *seq, uint32_t position_us, uint32_t step_us);
static void _advance(t_eos_seq *seq);

/*----- Extern function implementations ------------------------------*/

void eos_seq_init(t_eos_seq *seq) {

    if (seq == NULL) {
        return;
    }

    memset(seq, 0, sizeof(*seq));
    seq->bpm = 120;
    seq->swing = 50;
    seq->gate_mask = 0xffff;
    seq->rng = 0x1234567u;
}

void eos_seq_bind(t_eos_seq *seq, t_eos_part_pattern *parts) {

    if (seq != NULL) {
        seq->parts = parts;
    }
}

void eos_seq_set_callback(t_eos_seq *seq, t_eos_seq_event_cb callback,
                          void *user) {

    if (seq == NULL) {
        return;
    }

    seq->callback = callback;
    seq->user = user;
}

void eos_seq_play(t_eos_seq *seq) {

    if (seq == NULL) {
        return;
    }

    seq->playing = true;
    seq->accum_us = 0;
    seq->global_step = 0;
    memset(seq->fired, 0, sizeof(seq->fired));

    _fire_due(seq, 0, _step_us(seq));
}

void eos_seq_restart(t_eos_seq *seq) { eos_seq_play(seq); }

void eos_seq_stop(t_eos_seq *seq) {

    if (seq != NULL) {
        seq->playing = false;
        seq->accum_us = 0;
        seq->global_step = 0;
        memset(seq->fired, 0, sizeof(seq->fired));
    }
}

void eos_seq_set_bpm(t_eos_seq *seq, uint16_t bpm) {

    if (seq == NULL) {
        return;
    }

    if (bpm < EOS_BPM_MIN) {
        bpm = EOS_BPM_MIN;
    }

    if (bpm > EOS_BPM_MAX) {
        bpm = EOS_BPM_MAX;
    }

    seq->bpm = bpm;
}

void eos_seq_set_swing(t_eos_seq *seq, uint8_t swing) {

    if (seq != NULL) {
        seq->swing = (swing > 100) ? 100 : swing;
    }
}

void eos_seq_set_fill(t_eos_seq *seq, bool fill) {

    if (seq != NULL) {
        seq->fill = fill ? 1 : 0;
    }
}

void eos_seq_set_gate_mask(t_eos_seq *seq, uint16_t mask) {

    if (seq != NULL) {
        seq->gate_mask = mask;
    }
}

uint32_t eos_seq_step_us(const t_eos_seq *seq) { return _step_us(seq); }

/**
 * @brief   Advance the sequencer by a slice of time.
 *
 * May span any number of steps; every step crossed is played in full.
 */
void eos_seq_tick(t_eos_seq *seq, uint32_t us) {

    if ((seq == NULL) || (!seq->playing)) {
        return;
    }

    while (us > 0) {

        uint32_t step_us = _step_us(seq);
        uint32_t until_boundary = step_us - seq->accum_us;

        if (us < until_boundary) {

            seq->accum_us += us;
            us = 0;
            _fire_due(seq, seq->accum_us, step_us);

        } else {

            us -= until_boundary;
            _fire_due(seq, step_us, step_us);
            _advance(seq);
        }
    }
}

uint8_t eos_seq_part_step(const t_eos_seq *seq, uint8_t part) {

    return _part_step(seq, part);
}

uint32_t eos_seq_bar(const t_eos_seq *seq) {

    if (seq == NULL) {
        return 0;
    }

    return seq->global_step / 4;
}

uint32_t eos_seq_rng(t_eos_seq *seq) {

    if (seq == NULL) {
        return 0;
    }

    /* xorshift32. */
    uint32_t x = seq->rng;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;

    seq->rng = (x == 0) ? 1 : x;

    return seq->rng;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _step_us(const t_eos_seq *seq) {

    uint32_t bpm = (seq == NULL) ? 120 : seq->bpm;

    if (bpm < EOS_BPM_MIN) {
        bpm = EOS_BPM_MIN;
    }

    return EOS_US_PER_MIN / (bpm * EOS_STEPS_PER_BEAT);
}

static uint8_t _part_step(const t_eos_seq *seq, uint8_t part) {

    const t_eos_part_pattern *p;
    uint32_t length;
    uint32_t position;
    uint32_t period;

    if ((seq == NULL) || (seq->parts == NULL) || (part >= EOS_PART_COUNT)) {
        return 0;
    }

    p = &seq->parts[part];
    length = (p->length == 0) ? 1 : p->length;

    if (length > EOS_MAX_STEPS) {
        length = EOS_MAX_STEPS;
    }

    position = seq->global_step;

    switch (p->play_mode) {

    case EOS_PLAY_REVERSE:
        return (uint8_t)(length - 1 - (position % length));

    case EOS_PLAY_PINGPONG:

        period = (length > 1) ? ((length * 2) - 2) : 1;
        position %= period;

        return (uint8_t)((position < length) ? position
                                             : (period - position));

    case EOS_PLAY_RANDOM: {
        /* Pseudo random but stable for a given step. */
        uint32_t x = (position + 1) * 2654435761u + part;
        x ^= x >> 15;
        return (uint8_t)(x % length);
    }

    case EOS_PLAY_FORWARD:
    default:
        return (uint8_t)(position % length);
    }
}

static bool _step_hit(t_eos_seq *seq, const t_eos_step *step) {

    uint32_t roll;

    if (step->prob >= EOS_PROB_ALWAYS) {
        return true;
    }

    roll = (eos_seq_rng(seq) >> 16) & 0xff;

    /* prob 0 is "never", 127 is "always", and the mapping is linear. */
    return roll < ((uint32_t)step->prob * 2u);
}

static uint32_t _step_offset_us(t_eos_seq *seq, const t_eos_step *step,
                                uint32_t step_us) {

    int32_t offset = 0;
    uint32_t absolute_step;

    if (seq == NULL) {
        return 0;
    }

    absolute_step = seq->global_step;

    /* Swing delays odd numbered steps, up to half a step late. */
    if ((absolute_step & 1) != 0) {
        offset += (int32_t)((step_us * (uint32_t)seq->swing) / 200u);
    }

    offset += ((int32_t)step->micro * (int32_t)step_us) / EOS_TICKS_PER_STEP;

    if (offset < 0) {
        offset = 0;
    }

    if ((uint32_t)offset >= step_us) {
        offset = (int32_t)(step_us - 1);
    }

    return (uint32_t)offset;
}

static void _fire_due(t_eos_seq *seq, uint32_t position_us, uint32_t step_us) {

    uint8_t part;

    if ((seq == NULL) || (seq->parts == NULL) || (seq->callback == NULL)) {
        return;
    }

    if (step_us == 0) {
        return;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        t_eos_part_pattern *pattern = &seq->parts[part];
        uint8_t step_index;
        const t_eos_step *step;
        uint32_t offset_us;
        uint32_t part_shuffle_us;
        uint8_t instances;
        uint8_t instance;

        if ((seq->gate_mask & (1u << part)) == 0) {
            continue;
        }

        if ((seq->fired[part] & 0x80) != 0) {
            /* Already handled this step for this part. */
            continue;
        }

        step_index = _part_step(seq, part);
        step = &pattern->steps[step_index];

        if ((step->flags & EOS_STEP_ACTIVE) == 0) {
            seq->fired[part] |= 0x80;
            continue;
        }

        if (((step->flags & EOS_STEP_FILL) != 0) && (!seq->fill)) {
            seq->fired[part] |= 0x80;
            continue;
        }

        if ((step->flags & EOS_STEP_MUTED) != 0) {
            seq->fired[part] |= 0x80;
            continue;
        }

        offset_us = _step_offset_us(seq, step, step_us);

        /* Per part shuffle nudges this part's steps independently. */
        part_shuffle_us = (step_us * (uint32_t)pattern->shuffle) / 400u;

        if ((seq->global_step & 1) != 0) {
            offset_us += part_shuffle_us;
        }

        if (offset_us >= step_us) {
            offset_us = step_us - 1;
        }

        if (position_us < offset_us) {
            continue;
        }

        /* Probability is rolled once per step, not per ratchet instance. */
        if ((seq->fired[part] & 0x40) == 0) {

            seq->fired[part] |= 0x40;

            if (!_step_hit(seq, step)) {
                seq->fired[part] |= 0x80;
                continue;
            }
        }

        instances = step->ratchet;

        if (instances < 1) {
            instances = 1;
        }

        if (instances > EOS_RATCHET_MAX) {
            instances = EOS_RATCHET_MAX;
        }

        for (instance = 0; instance < instances; instance++) {

            uint32_t due;
            uint32_t gate_us;

            if ((seq->fired[part] & (1u << instance)) != 0) {
                continue;
            }

            due = offset_us + ((uint32_t)instance * step_us) / instances;

            if (position_us < due) {
                continue;
            }

            gate_us = ((uint32_t)step->gate * step_us) / 255u;

            if (gate_us < 1000) {
                gate_us = 1000;
            }

            gate_us /= instances;

            seq->fired[part] |= (uint8_t)(1u << instance);

            seq->callback(seq->user, part, step_index, step, gate_us, instance,
                          instances);
        }
    }
}

static void _advance(t_eos_seq *seq) {

    seq->accum_us = 0;
    seq->global_step++;
    memset(seq->fired, 0, sizeof(seq->fired));

    /* Fire step zero immediately: a step should sound on the downbeat. */
    _fire_due(seq, 0, _step_us(seq));
}

/*----- End of file --------------------------------------------------*/
