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
 * @file    eos_sample_arena.h
 *
 * @brief   Allocate, register and publish uploaded samples.
 *
 * The arena is a fixed window of DSP SDRAM. Entries store offsets into it
 * rather than addresses, so the same code runs on the host with an ordinary
 * buffer as the arena and on the DSP with the real window.
 */

#ifndef EOS_SAMPLE_ARENA_H
#define EOS_SAMPLE_ARENA_H

#include <stdbool.h>
#include <stdint.h>

#include "eos_pattern.h"
#include "eos_sample.h"
#include "eos_sample_bank.h"

/*----- Extern function prototypes -----------------------------------*/

void eos_sample_registry_init(t_eos_sample_registry *registry);

/** Bytes needed for a header's PCM, rounded up to a word. */
uint32_t eos_sample_bytes(const t_eos_sample_header *header);

/** True when a published entry is playable and stays inside the arena. */
bool eos_sample_entry_valid(const t_eos_sample_entry *entry);

/**
 * @brief   Find room for a sample in the arena.
 *
 * @return  Byte offset for the PCM, or 0 when the arena has no room.
 */
uint32_t eos_sample_arena_alloc(const t_eos_sample_registry *registry,
                                uint32_t bytes);

bool eos_sample_register(t_eos_sample_registry *registry, uint8_t slot,
                         const t_eos_sample_header *header, uint32_t offset);

/** Change the root note of a registered slot and publish the registry. */
bool eos_sample_set_root(t_eos_sample_registry *registry, uint8_t slot,
                         uint8_t root);

void eos_sample_unregister(t_eos_sample_registry *registry, uint8_t slot);

/** Rebuild the playback bank from the registry, pointing into the arena. */
uint32_t eos_sample_bank_apply(t_eos_sample_bank *bank,
                               const t_eos_sample_registry *registry,
                               const int16_t *arena);

/*----- End of file --------------------------------------------------*/

#endif /* EOS_SAMPLE_ARENA_H */
