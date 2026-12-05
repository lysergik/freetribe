/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

----------------------------------------------------------------------*/

/**
 * @file    eos_lock.h
 *
 * @brief   Parameter locks, queued one step ahead for the DSP.
 *
 * The DSP owns time, so the CPU cannot apply a lock when it feels like it:
 * the value has to exist in shared memory before the step begins. One step
 * of lookahead is one whole step of scheduling slack, which is far more
 * than the control loop needs, and the DSP applies the value on the exact
 * sample the step starts.
 */

#ifndef EOS_LOCK_H
#define EOS_LOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"
#include "eos_pattern.h"

/*----- Extern function prototypes -----------------------------------*/

void eos_lock_init(volatile t_eos_lock_ring *ring);

uint32_t eos_lock_pending(const volatile t_eos_lock_ring *ring);

bool eos_lock_push(volatile t_eos_lock_ring *ring, uint32_t step, uint8_t part,
                   uint8_t param, uint16_t value);

uint32_t eos_lock_schedule(volatile t_eos_lock_ring *ring,
                           const t_eos_pattern *pattern, uint32_t step);

uint32_t eos_lock_service(volatile t_eos_lock_ring *ring,
                          const t_eos_pattern *pattern,
                          const volatile t_eos_playhead_state *state,
                          uint32_t *seen_step);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_LOCK_H */
