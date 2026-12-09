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

    /* The epoch climbs across resets rather than starting again: the engine
     * rebuilds the bank by initialising it and applying the registry, and a
     * head must be able to tell that rebuild from the one it was made in. */
    {
        uint32_t epoch = bank->epoch;

        memset(bank, 0, sizeof(*bank));
        bank->epoch = epoch + 1u;
    }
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

    /* A play head made from the old geometry points at the wrong frames. */
    bank->epoch++;


    return true;
}

void eos_sample_bank_clear(t_eos_sample_bank *bank, uint8_t slot) {

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return;
    }

    memset(&bank->slot[slot], 0, sizeof(bank->slot[slot]));
    bank->epoch++;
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

    /* A position that is not a number, infinite, or further than a billion
     * frames (five hours at 48 kHz, past anything the arena holds) would
     * otherwise reach a cast whose result C does not define. */
    if (!(position > 0.0f) || (position > 1.0e9f)) {
        return 0;
    }

    return (uint64_t)(position * (float)EOS_SAMPLE_FRAC_ONE);
}

bool eos_sample_bank_prepare(const t_eos_sample_bank *bank, uint8_t slot,
                             uint8_t channel, uint32_t start, uint32_t end,
                             uint64_t position, uint64_t step, bool looped,
                             t_eos_sample_head *head) {

    const t_eos_sample_slot *entry;

    if (head == 0) {
        return false;
    }

    memset(head, 0, sizeof(*head));

    if ((bank == 0) || (slot >= EOS_SAMPLE_BANK_SLOTS)) {
        return false;
    }

    entry = &bank->slot[slot];

    if (!entry->used) {
        return false;
    }

    if (end == 0) {
        end = entry->frames;
    }

    if (end > entry->frames) {
        end = entry->frames;
    }

    /* An empty play range has nothing to play, and a head whose span is zero
     * has nowhere to wrap: it would read the frame after the range. Both the
     * float and the fixed entry points have to agree on that, so the refusal
     * lives here rather than in each of them. */
    if (start >= end) {
        return false;
    }

    if (channel >= entry->channels) {
        channel = 0;
    }

    head->pcm = entry->pcm + channel;
    head->stride = entry->channels;
    head->frames = entry->frames;
    head->start = (uint64_t)start << EOS_SAMPLE_FRAC_BITS;
    head->end = (uint64_t)end << EOS_SAMPLE_FRAC_BITS;
    head->span = head->end - head->start;
    head->pos = position;
    head->inc = step;
    head->looped = looped ? 1u : 0u;
    head->ready = 1u;

    return true;
}

float eos_sample_head_next(t_eos_sample_head *head) {

    uint32_t index;
    uint32_t next;
    int32_t fraction;
    int32_t first;
    int32_t second;

    if (head->ready == 0u) {
        return 0.0f;
    }

    if (head->looped == 0u) {

        /* One shot playback stops at the end of the play range, which is
         * already inside the sample, so this is the only bound it needs. */
        if (head->pos >= head->end) {
            return 0.0f;
        }
    } else if (head->span != 0u) {

        uint32_t guard = 0;

        while ((head->pos >= head->end) && (guard++ < 8u)) {
            head->pos -= head->span;
        }

        while ((head->pos < head->start) && (guard++ < 16u)) {
            head->pos += head->span;
        }

        /* A position far outside the range, which only the public read can
         * pass, would make the subtractions above unbounded. One remainder
         * lands it inside instead; a voice's head is always in range and
         * never reaches these. */
        if (head->pos >= head->end) {
            head->pos = head->start +
                        ((head->pos - head->start) % head->span);
        } else if (head->pos < head->start) {

            uint64_t rest = (head->start - head->pos) % head->span;

            /* A remainder is the distance past a whole span. Subtract it
             * from the end, not from the start, so the read lands inside
             * [start, end) rather than below start. */
            head->pos = (rest == 0u) ? head->start : (head->end - rest);
        }
    } else {

        /* A looped head always has a span, because prepare refuses an empty
         * range; a head that says otherwise was not made by prepare. */
        return 0.0f;
    }

    index = (uint32_t)(head->pos >> EOS_SAMPLE_FRAC_BITS);

    /* Fifteen bits of fraction, not sixteen: the widest step between two
     * frames is 65535 and 65535 * 32767 is the last product that still fits
     * a signed 32 bit word. The error that rounding costs is a 32768th of a
     * step, 84 dB down, and it is cheaper than a 64 bit multiply. */
    fraction = (int32_t)((head->pos >> 1) & 0x7fffu);
    next = index + 1u;

    if (head->looped != 0u) {

        /* The interpolation partner after the last loop frame is the loop's
         * first frame. The sample may continue past the loop end, so wrap at
         * the range end, not at the sample length. */
        if (next >= (uint32_t)(head->end >> EOS_SAMPLE_FRAC_BITS)) {
            next = (uint32_t)(head->start >> EOS_SAMPLE_FRAC_BITS);
        }
    } else if (next >= head->frames) {
        next = index;
    }

    first = head->pcm[index * head->stride];
    second = head->pcm[next * head->stride];

    head->pos += head->inc;

    return (float)(first + (((second - first) * fraction) >> 15)) *
           EOS_SAMPLE_SCALE;
}

float eos_sample_bank_read_fixed(const t_eos_sample_bank *bank, uint8_t slot,
                                 uint8_t channel, uint64_t position,
                                 uint32_t start, uint32_t end, bool looped) {

    t_eos_sample_head head;

    if (!eos_sample_bank_prepare(bank, slot, channel, start, end, position, 0,
                                 looped, &head)) {
        return 0.0f;
    }

    return eos_sample_head_next(&head);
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
