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
 * @brief   The step and part-pattern types shared by the sequencer code.
 *
 * The event sequencer runs on the DSP playhead. This header keeps the stored
 * step fields, flags and part length that the panel, storage and tests share.
 */

#ifndef EOS_SEQ_H
#define EOS_SEQ_H

#include <stdint.h>

#include "eos_pattern.h"
#include "eos_proto.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_STEP_ACTIVE 0x01 ///< Step fires at all.
#define EOS_STEP_TIE 0x02    ///< Sustain into the next step.
#define EOS_STEP_SLIDE 0x04  ///< Glide into the next step.
#define EOS_STEP_FILL 0x08   ///< Only when fill is armed.
#define EOS_STEP_MUTED 0x10  ///< Locally skipped, kept on screen.

#define EOS_PROB_ALWAYS 127

/* Stored indices. The manual names 16 scales and a root note; the tables
 * that consume them are not wired yet, but the file range is fixed. */
#define EOS_SCALE_COUNT 16
#define EOS_ROOT_COUNT 12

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

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SEQ_H */
