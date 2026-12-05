/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

----------------------------------------------------------------------*/

/**
 * @file    eos_lock.c
 *
 * @brief   Single producer / single consumer lock ring.
 *
 * Only forward parts are scheduled: reverse, pingpong and random walk the
 * pattern with a history the DSP keeps to itself, so the editor cannot
 * name the step that will be next. Those parts keep their live knob values
 * and print "locks off" in the UI rather than firing at a guessed step.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_lock.h"
#include "eos_playhead.h"
#include "eos_seq.h"

/*----- Static function prototypes -----------------------------------*/

static bool _push(volatile t_eos_lock_ring *ring, uint32_t step, uint8_t part,
                  uint8_t param, uint16_t value);

/*----- Extern function implementations ------------------------------*/

void eos_lock_init(volatile t_eos_lock_ring *ring) {

    if (ring == 0) {
        return;
    }

    ring->consumer = 0;
    ring->producer = 0;
}

uint32_t eos_lock_pending(const volatile t_eos_lock_ring *ring) {

    if (ring == 0) {
        return 0;
    }

    return ring->producer - ring->consumer;
}

bool eos_lock_push(volatile t_eos_lock_ring *ring, uint32_t step, uint8_t part,
                   uint8_t param, uint16_t value) {

    return _push(ring, step, part, param, value);
}

uint32_t eos_lock_schedule(volatile t_eos_lock_ring *ring,
                           const t_eos_pattern *pattern, uint32_t step) {

    uint32_t pushed = 0;
    uint8_t part;

    if ((ring == 0) || (pattern == 0)) {
        return 0;
    }

    for (part = 0; part < EOS_PART_COUNT; part++) {

        const t_eos_part_pattern *source = &pattern->pattern[part];
        const t_eos_step *editor_step;
        uint8_t index;
        uint8_t i;

        if (source->length == 0) {
            continue;
        }

        /* Every play mode is scheduled through the same step mapping the
         * playhead uses, so reverse and ping pong parts get their locks. */
        index = eos_playhead_step_index(step, source->length,
                                        source->play_mode, part);
        editor_step = &source->steps[index];

        for (i = 0; i < editor_step->lock_count; i++) {

            if (i >= EOS_STEP_LOCK_COUNT) {
                break;
            }

            if (_push(ring, step, part, editor_step->locks[i].param,
                      editor_step->locks[i].value)) {
                pushed++;
            }
        }
    }

    return pushed;
}

uint32_t eos_lock_service(volatile t_eos_lock_ring *ring,
                          const t_eos_pattern *pattern,
                          const volatile t_eos_playhead_state *state,
                          uint32_t *seen_step) {

    if ((ring == 0) || (pattern == 0) || (state == 0) || (seen_step == 0)) {
        return 0;
    }

    if (state->playing == 0) {
        return 0;
    }

    /* One schedule per step, whatever the control loop rate. */
    if (state->step == *seen_step) {
        return 0;
    }

    *seen_step = state->step;

    return eos_lock_schedule(ring, pattern, state->step + 1u);
}

/*----- Static function implementations ------------------------------*/

static bool _push(volatile t_eos_lock_ring *ring, uint32_t step, uint8_t part,
                  uint8_t param, uint16_t value) {

    uint32_t head;

    if ((ring == 0) || (part >= EOS_PART_COUNT) ||
        (param >= EOS_PART_PARAM_COUNT)) {
        return false;
    }

    if (eos_lock_pending(ring) >= EOS_LOCK_RING) {
        return false;
    }

    head = ring->producer % EOS_LOCK_RING;

    ring->entry[head].step = step;
    ring->entry[head].part = part;
    ring->entry[head].param = param;
    ring->entry[head].value = value;

    /* Publish the entry only once every field is in place. */
    __asm__ volatile("" ::: "memory");
    ring->producer = ring->producer + 1u;

    return true;
}

/*----- End of file --------------------------------------------------*/
