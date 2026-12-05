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
 * @file    eos_sample_bank.c
 *
 * @brief   Slot table and interpolated reads.
 */

/*----- Includes -----------------------------------------------------*/

#include <string.h>

#include "eos_sample_bank.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_SAMPLE_SCALE (1.0f / 32768.0f)

/*----- Extern function implementations ------------------------------*/

void eos_sample_bank_init(t_eos_sample_bank *bank) {

    if (bank == 0) {
        return;
    }

    memset(bank, 0, sizeof(*bank));
}

/**
 * @brief   Describe a slot.
 *
 * A sample with bad geometry is refused rather than clamped: a loop past
 * the end would read another sample's memory.
 */
bool eos_sample_bank_set(t_eos_sample_bank *bank, uint8_t slot,
                         const int16_t *pcm, uint32_t frames, uint32_t rate,
                         uint32_t loop_start, uint32_t loop_end,
                         uint8_t channels, uint8_t root) {

    t_eos_sample_slot *entry;

    if ((bank == 0) || (pcm == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return false;
    }

    if ((frames == 0) || (rate == 0) ||
        ((channels != 1) && (channels != 2))) {
        return false;
    }

    if ((loop_start > loop_end) || (loop_end > frames)) {
        return false;
    }

    entry = &bank->slot[slot];

    entry->pcm = pcm;
    entry->frames = frames;
    entry->rate = rate;
    entry->loop_start = loop_start;
    entry->loop_end = (loop_end == 0) ? frames : loop_end;
    entry->channels = channels;
    entry->root = root;
    entry->used = true;

    return true;
}

void eos_sample_bank_clear(t_eos_sample_bank *bank, uint8_t slot) {

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return;
    }

    memset(&bank->slot[slot], 0, sizeof(bank->slot[slot]));
}

bool eos_sample_bank_used(const t_eos_sample_bank *bank, uint8_t slot) {

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return false;
    }

    return bank->slot[slot].used;
}

static float _read(const t_eos_sample_bank *bank, uint8_t slot,
                   uint8_t channel, float position, uint32_t loop_start,
                   uint32_t loop_end, bool looped) {

    const t_eos_sample_slot *entry;
    uint32_t index;
    uint32_t next;
    float fraction;
    float first;
    float second;

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return 0.0f;
    }

    entry = &bank->slot[slot];

    if (!entry->used) {
        return 0.0f;
    }

    if (loop_end > entry->frames) {
        loop_end = entry->frames;
    }

    if (loop_start > loop_end) {
        loop_start = loop_end;
    }

    /* One shot playback stops at the end of the play range. */
    if ((!looped) && (position >= (float)loop_end)) {
        return 0.0f;
    }

    if (looped && (loop_end > loop_start)) {

        while (position >= (float)loop_end) {
            position -= (float)(loop_end - loop_start);
        }

        while (position < (float)loop_start) {
            position += (float)(loop_end - loop_start);
        }
    }

    if (position < 0.0f) {
        position = 0.0f;
    }

    if (position >= (float)entry->frames) {
        return 0.0f;
    }

    index = (uint32_t)position;
    fraction = position - (float)index;
    next = index + 1u;

    if (next >= entry->frames) {
        next = looped ? loop_start : index;
    }

    if (channel >= entry->channels) {
        channel = 0;
    }

    first = (float)entry->pcm[(index * entry->channels) + channel];
    second = (float)entry->pcm[(next * entry->channels) + channel];

    return (first + ((second - first) * fraction)) * EOS_SAMPLE_SCALE;
}

float eos_sample_bank_read(const t_eos_sample_bank *bank, uint8_t slot,
                           uint8_t channel, float position, bool looped) {

    uint32_t loop_end;

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS) ||
        (!bank->slot[slot].used)) {
        return 0.0f;
    }

    loop_end = bank->slot[slot].loop_end;

    if (loop_end == 0) {
        loop_end = bank->slot[slot].frames;
    }

    return _read(bank, slot, channel, position, bank->slot[slot].loop_start,
                 loop_end, looped);
}

float eos_sample_bank_read_range(const t_eos_sample_bank *bank, uint8_t slot,
                                 uint8_t channel, float position,
                                 uint32_t start, uint32_t end, bool looped) {

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS) ||
        (!bank->slot[slot].used)) {
        return 0.0f;
    }

    if (end == 0) {
        end = bank->slot[slot].frames;
    }

    if (start >= end) {
        return 0.0f;
    }

    return _read(bank, slot, channel, position, start, end, looped);
}

/*----- End of file --------------------------------------------------*/
