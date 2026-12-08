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

/**
 * A float position in frames as a 16.16 head. Negative frames clamp to the
 * start, which is what the voice loop used to do inside the read.
 */
static uint64_t _to_fixed(float position) {

    if (position <= 0.0f) {
        return 0;
    }

    return (uint64_t)(position * (float)EOS_SAMPLE_FRAC_ONE);
}

float eos_sample_bank_read_fixed(const t_eos_sample_bank *bank, uint8_t slot,
                                 uint8_t channel, uint64_t position,
                                 uint32_t loop_start, uint32_t loop_end,
                                 bool looped) {

    const t_eos_sample_slot *entry;
    uint64_t start;
    uint64_t end;
    uint64_t span;
    uint32_t index;
    uint32_t next;
    int32_t fraction;
    int32_t first;
    int32_t second;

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

    start = (uint64_t)loop_start << EOS_SAMPLE_FRAC_BITS;
    end = (uint64_t)loop_end << EOS_SAMPLE_FRAC_BITS;

    /* One shot playback stops at the end of the play range. */
    if ((!looped) && (position >= end)) {
        return 0.0f;
    }

    if (looped && (loop_end > loop_start)) {

        span = end - start;

        while (position >= end) {
            position -= span;
        }

        while (position < start) {
            position += span;
        }
    }

    if (position >= ((uint64_t)entry->frames << EOS_SAMPLE_FRAC_BITS)) {
        return 0.0f;
    }

    index = (uint32_t)(position >> EOS_SAMPLE_FRAC_BITS);

    /* Fifteen bits of fraction, not sixteen: the widest step between two
     * frames is 65535 and 65535 * 32767 is the last product that still fits
     * a signed 32 bit word. The error that rounding costs is a 32768th of a
     * step, 84 dB down, and it is cheaper than a 64 bit multiply. */
    fraction = (int32_t)((position >> 1) & 0x7fffu);
    next = index + 1u;

    if (next >= entry->frames) {
        next = looped ? loop_start : index;
    }

    if (channel >= entry->channels) {
        channel = 0;
    }

    first = entry->pcm[(index * entry->channels) + channel];
    second = entry->pcm[(next * entry->channels) + channel];

    return (float)(first + (((second - first) * fraction) >> 15)) *
           EOS_SAMPLE_SCALE;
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

    return eos_sample_bank_read_fixed(bank, slot, channel, _to_fixed(position),
                                      bank->slot[slot].loop_start, loop_end,
                                      looped);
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

    return eos_sample_bank_read_fixed(bank, slot, channel, _to_fixed(position),
                                      start, end, looped);
}

/*----- End of file --------------------------------------------------*/
