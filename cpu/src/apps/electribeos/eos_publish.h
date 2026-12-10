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
 * @file    eos_publish.h
 *
 * @brief   Editor pattern to shared memory handoff.
 *
 * The editor keeps 128 steps with locks, scenes and chains. The DSP only
 * ever sees the compact pattern in eos_pattern.h. Publishing writes the
 * inactive buffer, then bumps the sequence number, so the playhead can
 * switch buffers at a step boundary without ever reading torn data.
 */

#ifndef EOS_PUBLISH_H
#define EOS_PUBLISH_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_patch.h"
#include "eos_pattern.h"
#include "eos_shared.h"

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    volatile t_eos_shared *shared;
    uint32_t next_seq;
    uint32_t control_seq;
} t_eos_publish;

/*----- Extern function prototypes -----------------------------------*/

void eos_publish_init(t_eos_publish *publish,
                      volatile t_eos_shared *shared);

uint32_t eos_publish_pattern(t_eos_publish *publish,
                             const t_eos_pattern *pattern, uint16_t gate_mask);

/**
 * @brief   Publish the live controls the DSP reads every buffer.
 *
 * @param[in] modwheel    Panel mod wheel, 0..127.
 * @param[in] aftertouch  Panel aftertouch, 0..127.
 */
void eos_publish_control(t_eos_publish *publish, uint16_t gate_mask, bool fill,
                         uint16_t bpm, uint8_t modwheel, uint8_t aftertouch);

const volatile t_eos_playhead_state *eos_publish_playhead(
    const t_eos_publish *publish);

/** Ask the DSP to jump to a step at its next boundary. */
void eos_publish_seek(t_eos_publish *publish, uint32_t step);

/** Publish every part's modulation matrix. */
void eos_publish_mod(t_eos_publish *publish, const t_eos_pattern *pattern);

/** Publish the per part levels a scene fade produces. */
void eos_publish_gain(t_eos_publish *publish, const uint8_t *gain);

/** Publish every part parameter and the master FX parameters. */
void eos_publish_params(t_eos_publish *publish, const t_eos_pattern *pattern);

/** Publish the transport request the DSP follows at its next block. */
void eos_publish_playing(t_eos_publish *publish, bool playing);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_PUBLISH_H */
