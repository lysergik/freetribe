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
 * @file    eos_voice.c
 *
 * @brief   Voice pool and stealing policy.
 */

/*----- Includes -----------------------------------------------------*/

#include <stddef.h>
#include <string.h>

#include "eos_voice.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_NO_VOICE (-1)

/*----- Static function prototypes -----------------------------------*/

static int16_t _find_free(const t_eos_voice_pool *pool);
static int16_t _find_note(const t_eos_voice_pool *pool, uint8_t part,
                          uint8_t note);
static int16_t _find_released(const t_eos_voice_pool *pool, int8_t part);
static int16_t _find_oldest(const t_eos_voice_pool *pool, int8_t part);

/*----- Extern function implementations ------------------------------*/

void eos_voice_init(t_eos_voice_pool *pool) {

    uint8_t i;

    if (pool == NULL) {
        return;
    }

    memset(pool, 0, sizeof(*pool));

    for (i = 0; i < EOS_PART_COUNT; i++) {
        pool->cap[i] = EOS_VOICE_COUNT / EOS_PART_COUNT;
        pool->mode[i] = EOS_VOICE_POLY;
        pool->priority[i] = 0;
    }
}

void eos_voice_set_part(t_eos_voice_pool *pool, uint8_t part, uint8_t mode,
                        uint8_t cap) {

    if ((pool == NULL) || (part >= EOS_PART_COUNT)) {
        return;
    }

    if (cap < 1) {
        cap = 1;
    }

    if (cap > EOS_VOICE_COUNT) {
        cap = EOS_VOICE_COUNT;
    }

    pool->mode[part] = mode;
    pool->cap[part] = cap;
}

void eos_voice_set_priority(t_eos_voice_pool *pool, uint8_t part,
                            uint8_t priority) {

    if ((pool != NULL) && (part < EOS_PART_COUNT)) {
        pool->priority[part] = priority;
    }
}

/**
 * @brief   Allocate a voice for a note.
 *
 * Mono and legato parts retrigger their single voice. Poly parts get a new
 * voice, stealing from their own released voices first, then from beyond
 * their voice ceiling, then globally.
 *
 * @return  Voice slot index, or EOS_NO_VOICE if the pool cannot help.
 */
int16_t eos_voice_alloc(t_eos_voice_pool *pool, uint8_t part, uint8_t note,
                        uint8_t vel, uint32_t now_ms) {

    int16_t slot;
    uint8_t mode;

    if ((pool == NULL) || (part >= EOS_PART_COUNT)) {
        return EOS_NO_VOICE;
    }

    mode = pool->mode[part];

    if ((mode == EOS_VOICE_MONO) || (mode == EOS_VOICE_LEGATO)) {

        slot = _find_note(pool, part, note);

        if (slot < 0) {
            slot = _find_oldest(pool, (int8_t)part);
        }

        if (slot < 0) {
            slot = _find_oldest(pool, -1);
        }

        if (slot < 0) {
            return EOS_NO_VOICE;
        }

        pool->voice[slot].state = EOS_VOICE_ACTIVE;
        pool->voice[slot].part = part;
        pool->voice[slot].note = note;
        pool->voice[slot].vel = vel;
        pool->voice[slot].start_ms = now_ms;
        pool->voice[slot].off_ms = 0xffffffffu;
        pool->voice[slot].id = pool->next_id++;

        return slot;
    }

    /* Retriggering the same note reuses its voice. */
    slot = _find_note(pool, part, note);

    if (slot >= 0) {
        pool->voice[slot].state = EOS_VOICE_ACTIVE;
        pool->voice[slot].vel = vel;
        pool->voice[slot].start_ms = now_ms;
        pool->voice[slot].off_ms = 0xffffffffu;

        return slot;
    }

    slot = _find_free(pool);

    if (slot < 0) {
        slot = _find_released(pool, (int8_t)part);
    }

    if ((slot < 0) && (eos_voice_part_count(pool, part) < pool->cap[part])) {
        slot = _find_released(pool, -1);
    }

    if (slot < 0) {

        /* Over the part ceiling: steal our own oldest voice. */
        if (eos_voice_part_count(pool, part) >= pool->cap[part]) {
            slot = _find_oldest(pool, (int8_t)part);
        }
    }

    if (slot < 0) {
        slot = _find_oldest(pool, -1);
    }

    if (slot < 0) {
        return EOS_NO_VOICE;
    }

    pool->voice[slot].state = EOS_VOICE_ACTIVE;
    pool->voice[slot].part = part;
    pool->voice[slot].note = note;
    pool->voice[slot].vel = vel;
    pool->voice[slot].start_ms = now_ms;
    pool->voice[slot].off_ms = 0xffffffffu;
    pool->voice[slot].id = pool->next_id++;

    return slot;
}

void eos_voice_release(t_eos_voice_pool *pool, uint8_t part, uint8_t note) {

    uint8_t i;

    if (pool == NULL) {
        return;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if ((pool->voice[i].state == EOS_VOICE_ACTIVE) &&
            (pool->voice[i].part == part) && (pool->voice[i].note == note)) {

            pool->voice[i].state = EOS_VOICE_RELEASED;
            pool->voice[i].off_ms = 0;
        }
    }
}

void eos_voice_release_slot(t_eos_voice_pool *pool, uint8_t slot) {

    if ((pool != NULL) && (slot < EOS_VOICE_COUNT)) {
        pool->voice[slot].state = EOS_VOICE_RELEASED;
        pool->voice[slot].off_ms = 0;
    }
}

void eos_voice_release_part(t_eos_voice_pool *pool, uint8_t part) {

    uint8_t i;

    if (pool == NULL) {
        return;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if ((pool->voice[i].state == EOS_VOICE_ACTIVE) &&
            (pool->voice[i].part == part)) {

            pool->voice[i].state = EOS_VOICE_RELEASED;
            pool->voice[i].off_ms = 0;
        }
    }
}

void eos_voice_release_all(t_eos_voice_pool *pool) {

    uint8_t i;

    if (pool == NULL) {
        return;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if (pool->voice[i].state != EOS_VOICE_FREE) {
            pool->voice[i].state = EOS_VOICE_RELEASED;
            pool->voice[i].off_ms = 0;
        }
    }
}

void eos_voice_set_off(t_eos_voice_pool *pool, uint8_t slot, uint32_t off_ms) {

    if ((pool != NULL) && (slot < EOS_VOICE_COUNT)) {
        pool->voice[slot].off_ms = off_ms;
    }
}

uint8_t eos_voice_part_count(const t_eos_voice_pool *pool, uint8_t part) {

    uint8_t i;
    uint8_t count = 0;

    if (pool == NULL) {
        return 0;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {
        if ((pool->voice[i].state != EOS_VOICE_FREE) &&
            (pool->voice[i].part == part)) {
            count++;
        }
    }

    return count;
}

uint8_t eos_voice_active_count(const t_eos_voice_pool *pool) {

    uint8_t i;
    uint8_t count = 0;

    if (pool == NULL) {
        return 0;
    }

    for (i = 0; i < EOS_VOICE_COUNT; i++) {
        if (pool->voice[i].state == EOS_VOICE_ACTIVE) {
            count++;
        }
    }

    return count;
}

/*----- Static function implementations ------------------------------*/

static int16_t _find_free(const t_eos_voice_pool *pool) {

    uint8_t i;

    for (i = 0; i < EOS_VOICE_COUNT; i++) {
        if (pool->voice[i].state == EOS_VOICE_FREE) {
            return (int16_t)i;
        }
    }

    return EOS_NO_VOICE;
}

static int16_t _find_note(const t_eos_voice_pool *pool, uint8_t part,
                          uint8_t note) {

    uint8_t i;

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if ((pool->voice[i].state != EOS_VOICE_FREE) &&
            (pool->voice[i].part == part) && (pool->voice[i].note == note)) {
            return (int16_t)i;
        }
    }

    return EOS_NO_VOICE;
}

static int16_t _find_released(const t_eos_voice_pool *pool, int8_t part) {

    uint8_t i;
    int16_t best = EOS_NO_VOICE;
    uint32_t oldest = 0xffffffffu;

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if (pool->voice[i].state != EOS_VOICE_RELEASED) {
            continue;
        }

        if ((part >= 0) && (pool->voice[i].part != (uint8_t)part)) {
            continue;
        }

        if (pool->voice[i].start_ms <= oldest) {
            oldest = pool->voice[i].start_ms;
            best = (int16_t)i;
        }
    }

    return best;
}

static int16_t _find_oldest(const t_eos_voice_pool *pool, int8_t part) {

    uint8_t i;
    int16_t best = EOS_NO_VOICE;
    uint32_t oldest = 0xffffffffu;
    uint8_t best_priority = 0;

    for (i = 0; i < EOS_VOICE_COUNT; i++) {

        if (pool->voice[i].state == EOS_VOICE_FREE) {
            continue;
        }

        if ((part >= 0) && (pool->voice[i].part != (uint8_t)part)) {
            continue;
        }

        uint8_t priority = pool->priority[pool->voice[i].part];

        if ((best < 0) || (priority < best_priority) ||
            ((priority == best_priority) &&
             (pool->voice[i].start_ms < oldest))) {

            oldest = pool->voice[i].start_ms;
            best_priority = priority;
            best = (int16_t)i;
        }
    }

    return best;
}

/*----- End of file --------------------------------------------------*/
