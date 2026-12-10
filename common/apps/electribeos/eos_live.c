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
 * @file    eos_live.c
 *
 * @brief   Single producer / single consumer queue of played notes.
 *
 * Overflow drops the newest press rather than overwriting a release still
 * waiting to be read: a stuck note is worse than a missed grace note. A
 * release that arrives when the ring is full replaces the newest event, so
 * the note it releases cannot be left sounding.
 */

/*----- Includes -----------------------------------------------------*/

#include "eos_live.h"

/*----- Static function prototypes -----------------------------------*/

static bool _push(volatile t_eos_live_ring *ring, uint8_t part, uint8_t note,
                  uint8_t vel, uint8_t on);

/*----- Extern function implementations ------------------------------*/

void eos_live_init(volatile t_eos_live_ring *ring) {

    if (ring == 0) {
        return;
    }

    ring->consumer = 0;
    ring->producer = 0;
}

uint32_t eos_live_pending(const volatile t_eos_live_ring *ring) {

    if (ring == 0) {
        return 0;
    }

    return ring->producer - ring->consumer;
}

bool eos_live_note_on(volatile t_eos_live_ring *ring, uint8_t part,
                      uint8_t note, uint8_t vel) {

    if (vel == 0) {
        return eos_live_note_off(ring, part, note);
    }

    return _push(ring, part, note, vel, 1);
}

bool eos_live_note_off(volatile t_eos_live_ring *ring, uint8_t part,
                       uint8_t note) {

    return _push(ring, part, note, 0, 0);
}

uint8_t eos_live_drain(volatile t_eos_live_ring *ring, t_eos_live_entry *out,
                       uint8_t max) {

    uint8_t count = 0;

    if ((ring == 0) || (out == 0)) {
        return 0;
    }

    while ((count < max) && (ring->consumer != ring->producer)) {

        volatile t_eos_live_entry *entry =
            &ring->entry[ring->consumer % EOS_LIVE_RING];

        out[count].part = entry->part;
        out[count].note = entry->note;
        out[count].vel = entry->vel;
        out[count].on = entry->on;
        count++;

        ring->consumer = ring->consumer + 1u;
    }

    return count;
}

/*----- Static function implementations ------------------------------*/

static bool _push(volatile t_eos_live_ring *ring, uint8_t part, uint8_t note,
                  uint8_t vel, uint8_t on) {

    uint32_t head;

    if ((ring == 0) || (part >= EOS_PART_COUNT) || (note > 127)) {
        return false;
    }

    if (eos_live_pending(ring) >= EOS_LIVE_RING) {

        /* A release has to get through. Replace the newest event, which is
         * the one furthest from the consumer, rather than a note-off that
         * is already waiting. */
        if (on == 0) {
            head = (ring->producer - 1u) % EOS_LIVE_RING;
            ring->entry[head].part = part;
            ring->entry[head].note = note;
            ring->entry[head].vel = vel;
            ring->entry[head].on = 0;
            __asm__ volatile("" ::: "memory");
            return true;
        }

        return false;
    }

    head = ring->producer % EOS_LIVE_RING;

    ring->entry[head].part = part;
    ring->entry[head].note = note;
    ring->entry[head].vel = vel;
    ring->entry[head].on = on;

    __asm__ volatile("" ::: "memory");
    ring->producer = ring->producer + 1u;

    return true;
}

/*----- End of file --------------------------------------------------*/
