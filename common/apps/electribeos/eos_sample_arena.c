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
 * @file    eos_sample_arena.c
 *
 * @brief   First fit allocation over the registered ranges.
 */

/*----- Includes -----------------------------------------------------*/

#include "eos_sample_arena.h"
#include "eos_shared.h"

/*----- Macros -------------------------------------------------------*/

#define EOS_ARENA_WORD 4u

/*----- Static function prototypes -----------------------------------*/

static uint32_t _entry_bytes(const t_eos_sample_entry *entry);
static uint32_t _pcm_bytes(uint32_t frames, uint32_t channels);

/*----- Extern function implementations ------------------------------*/

void eos_sample_registry_init(t_eos_sample_registry *registry) {

    uint8_t i;

    if (registry == 0) {
        return;
    }

    for (i = 0; i < EOS_SAMPLE_REGISTRY_SLOTS; i++) {
        registry->entry[i].used = 0;
    }

    registry->seq++;
}

uint32_t eos_sample_bytes(const t_eos_sample_header *header) {

    uint32_t bytes;

    if (header == 0) {
        return 0;
    }

    bytes = _pcm_bytes(header->frames, header->channels);

    return (bytes + (EOS_ARENA_WORD - 1u)) & ~(EOS_ARENA_WORD - 1u);
}

bool eos_sample_entry_valid(const t_eos_sample_entry *entry) {

    uint32_t bytes;

    if ((entry == 0) || (entry->used == 0)) {
        return false;
    }

    if ((entry->offset < EOS_ARENA_WORD) ||
        ((entry->offset & (EOS_ARENA_WORD - 1u)) != 0) ||
        (entry->rate == 0) ||
        (entry->loop_start > entry->loop_end) ||
        (entry->loop_end > entry->frames)) {
        return false;
    }

    bytes = _pcm_bytes(entry->frames, entry->channels);

    if (bytes == 0) {
        return false;
    }

    return entry->offset <= (EOS_SAMPLE_ARENA_BYTES - bytes);
}

uint32_t eos_sample_arena_alloc(const t_eos_sample_registry *registry,
                                uint32_t bytes) {

    uint32_t cursor = EOS_ARENA_WORD;
    uint8_t pass;

    if ((registry == 0) || (bytes == 0)) {
        return 0;
    }

    if (bytes > (EOS_SAMPLE_ARENA_BYTES - EOS_ARENA_WORD)) {
        return 0;
    }

    /* The registry stores only the PCM range, not the allocated size. Round
     * the request here so the allocator and eos_sample_bytes agree. */
    /* The limit is word aligned, so rounding cannot pass it. */
    bytes = (bytes + (EOS_ARENA_WORD - 1u)) & ~(EOS_ARENA_WORD - 1u);

    /* Move past any registered range that overlaps the candidate window. */
    for (pass = 0; pass <= EOS_SAMPLE_REGISTRY_SLOTS; pass++) {

        uint32_t next = 0;
        uint8_t i;

        for (i = 0; i < EOS_SAMPLE_REGISTRY_SLOTS; i++) {

            const t_eos_sample_entry *entry = &registry->entry[i];
            uint32_t end;

            /* A corrupt entry is not a range the allocator can trust. It is
             * refused at the bank, so treat it as free space. */
            if (!eos_sample_entry_valid(entry)) {
                continue;
            }

            end = entry->offset + _entry_bytes(entry);

            if ((entry->offset < (cursor + bytes)) && (end > cursor) &&
                (end > next)) {
                next = end;
            }
        }

        if (next == 0) {
            break;
        }

        cursor = (next + (EOS_ARENA_WORD - 1u)) & ~(EOS_ARENA_WORD - 1u);
    }

    if ((cursor + bytes) > EOS_SAMPLE_ARENA_BYTES) {
        return 0;
    }

    return cursor;
}

bool eos_sample_register(t_eos_sample_registry *registry, uint8_t slot,
                         const t_eos_sample_header *header, uint32_t offset) {

    t_eos_sample_entry entry;
    uint32_t bytes;

    if ((registry == 0) || (header == 0) ||
        (slot >= EOS_SAMPLE_REGISTRY_SLOTS)) {
        return false;
    }

    bytes = eos_sample_bytes(header);

    if ((bytes == 0) ||
        (header->magic != EOS_SAMPLE_MAGIC) ||
        (header->version != EOS_SAMPLE_VERSION)) {
        return false;
    }

    entry.offset = offset;
    entry.frames = header->frames;
    entry.rate = header->rate;
    entry.loop_start = header->loop_start;
    entry.loop_end = header->loop_end;
    entry.channels = header->channels;
    entry.root = header->root_note;
    entry.reserved = 0;
    entry.used = 1;

    if (!eos_sample_entry_valid(&entry)) {
        return false;
    }

    registry->entry[slot] = entry;

    __asm__ volatile("" ::: "memory");
    registry->seq++;

    return true;
}

bool eos_sample_set_root(t_eos_sample_registry *registry, uint8_t slot,
                         uint8_t root) {

    if ((registry == 0) || (slot >= EOS_SAMPLE_REGISTRY_SLOTS) ||
        (registry->entry[slot].used == 0) || (root > 127u)) {
        return false;
    }

    registry->entry[slot].root = root;

    __asm__ volatile("" ::: "memory");
    registry->seq++;

    return true;
}

void eos_sample_unregister(t_eos_sample_registry *registry, uint8_t slot) {

    if ((registry == 0) || (slot >= EOS_SAMPLE_REGISTRY_SLOTS)) {
        return;
    }

    registry->entry[slot].used = 0;

    __asm__ volatile("" ::: "memory");
    registry->seq++;
}

/* This lives in the arena file because each entry is checked against
 * EOS_SAMPLE_ARENA_BYTES; eos_sample_bank.c stays hardware free. */
uint32_t eos_sample_bank_apply(t_eos_sample_bank *bank,
                               const t_eos_sample_registry *registry,
                               const int16_t *arena) {

    uint32_t applied = 0;
    uint8_t slot;

    if ((bank == 0) || (registry == 0) || (arena == 0)) {
        return 0;
    }

    for (slot = 0; slot < EOS_SAMPLE_BANK_SLOTS; slot++) {

        const t_eos_sample_entry *entry = &registry->entry[slot];
        const int16_t *pcm;

        if (!entry->used) {
            continue;
        }

        if (!eos_sample_entry_valid(entry)) {
            /* A stale slot from the previous registry must not keep playing
             * memory the new entry no longer owns. */
            if (eos_sample_bank_used(bank, slot)) {
                eos_sample_bank_clear(bank, slot);
            }
            bank->rejected++;
            continue;
        }

        pcm = (const int16_t *)(const void *)((const uint8_t *)arena +
                                              entry->offset);

        if (eos_sample_bank_set(bank, slot, pcm, entry->frames, entry->rate,
                                entry->loop_start, entry->loop_end,
                                entry->channels, entry->root)) {
            applied++;
        } else {
            bank->rejected++;
        }
    }

    return applied;
}

/*----- Static function implementations ------------------------------*/

static uint32_t _entry_bytes(const t_eos_sample_entry *entry) {

    uint32_t bytes;

    if (entry == 0) {
        return 0;
    }

    bytes = _pcm_bytes(entry->frames, entry->channels);

    return (bytes + (EOS_ARENA_WORD - 1u)) & ~(EOS_ARENA_WORD - 1u);
}

static uint32_t _pcm_bytes(uint32_t frames, uint32_t channels) {

    /* frames is capped at 1M, so the largest product is 4 MiB and cannot
     * wrap a 32 bit word. */
    if ((frames == 0) || (frames > EOS_SAMPLE_MAX_FRAMES) ||
        ((channels != 1) && (channels != 2))) {
        return 0;
    }

    return frames * channels * 2u;
}

/*----- End of file --------------------------------------------------*/
