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
 * @file    eos_voice.h
 *
 * @brief   Dynamic voice allocation for 16 parts over 32 voices.
 *
 * Parts are not statically assigned voices. A part declares a ceiling and a
 * playing mode, and the pool hands out voices on demand, stealing the least
 * valuable voice when it is full.
 */

#ifndef EOS_VOICE_H
#define EOS_VOICE_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_proto.h"

/*----- Typedefs -----------------------------------------------------*/

enum eos_voice_state {
    EOS_VOICE_FREE = 0,
    EOS_VOICE_ACTIVE,
    EOS_VOICE_RELEASED
};

typedef struct {
    uint8_t state;
    uint8_t part;
    uint8_t note;
    uint8_t vel;
    uint32_t start_ms;
    uint32_t off_ms; ///< Note off due time, 0xffffffff for "until released".
    uint16_t id;
} t_eos_voice;

typedef struct {
    t_eos_voice voice[EOS_VOICE_COUNT];
    uint8_t cap[EOS_PART_COUNT];
    uint8_t mode[EOS_PART_COUNT];
    uint8_t priority[EOS_PART_COUNT];
    uint16_t next_id;
} t_eos_voice_pool;

/*----- Extern function prototypes -----------------------------------*/

void eos_voice_init(t_eos_voice_pool *pool);
void eos_voice_set_part(t_eos_voice_pool *pool, uint8_t part, uint8_t mode,
                        uint8_t cap);
void eos_voice_set_priority(t_eos_voice_pool *pool, uint8_t part,
                            uint8_t priority);

int16_t eos_voice_alloc(t_eos_voice_pool *pool, uint8_t part, uint8_t note,
                        uint8_t vel, uint32_t now_ms);
void eos_voice_release(t_eos_voice_pool *pool, uint8_t part, uint8_t note);
void eos_voice_release_slot(t_eos_voice_pool *pool, uint8_t slot);
void eos_voice_release_part(t_eos_voice_pool *pool, uint8_t part);
void eos_voice_release_all(t_eos_voice_pool *pool);

void eos_voice_set_off(t_eos_voice_pool *pool, uint8_t slot, uint32_t off_ms);

uint8_t eos_voice_part_count(const t_eos_voice_pool *pool, uint8_t part);
uint8_t eos_voice_active_count(const t_eos_voice_pool *pool);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_VOICE_H */
