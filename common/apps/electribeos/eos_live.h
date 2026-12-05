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
 * @file    eos_live.h
 *
 * @brief   Played notes, queued for the DSP.
 *
 * Predictable latency matters for a pad, and the panel already goes through
 * the CPU, so presses take the same road as everything else: a small ring
 * in shared memory that the DSP drains every buffer. The note is started on
 * the DSP's next frame instead of waiting for a pattern step.
 */

#ifndef EOS_LIVE_H
#define EOS_LIVE_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_pattern.h"

/*----- Extern function prototypes -----------------------------------*/

void eos_live_init(volatile t_eos_live_ring *ring);

uint32_t eos_live_pending(const volatile t_eos_live_ring *ring);

bool eos_live_note_on(volatile t_eos_live_ring *ring, uint8_t part,
                      uint8_t note, uint8_t vel);

bool eos_live_note_off(volatile t_eos_live_ring *ring, uint8_t part,
                       uint8_t note);

uint8_t eos_live_drain(volatile t_eos_live_ring *ring, t_eos_live_entry *out,
                       uint8_t max);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_LIVE_H */
